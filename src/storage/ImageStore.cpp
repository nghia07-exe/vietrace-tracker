#include "storage/ImageStore.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace vietrace {

namespace fs = std::filesystem;

ImageStore::ImageStore(std::string uploadsDir)
    : uploadsDir_(std::move(uploadsDir)),
      pendingDir_((fs::path(uploadsDir_) / "pending").string()) {
    fs::create_directories(uploadsDir_);
    fs::create_directories(pendingDir_);
}

bool ImageStore::isSafeSingleFilename(const std::string& name) {
    if (name.empty()) return false;
    if (name.find("..") != std::string::npos) return false;
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos) return false;
    return true;
}

std::string ImageStore::detectExtension(const std::vector<uint8_t>& bytes) {
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' &&
        bytes[3] == 'G' && bytes[4] == '\r' && bytes[5] == '\n' && bytes[6] == 0x1A &&
        bytes[7] == '\n') {
        return ".png";
    }
    if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) {
        return ".jpg";
    }
    if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' &&
        bytes[3] == 'F' && bytes[8] == 'W' && bytes[9] == 'E' && bytes[10] == 'B' &&
        bytes[11] == 'P') {
        return ".webp";
    }
    return ".png";
}

std::string ImageStore::mimeTypeForFilename(const std::string& filename) {
    std::string ext = fs::path(filename).extension().string();
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".webp") return "image/webp";
    return "image/png";
}

std::string ImageStore::findPendingFilenameUnlocked(const std::string& hash) const {
    if (!isSafeSingleFilename(hash)) return "";
    static const char* kExts[] = {".png", ".jpg", ".webp"};
    for (const char* ext : kExts) {
        std::string candidate = hash + ext;
        if (fs::is_regular_file(fs::path(pendingDir_) / candidate)) {
            return candidate;
        }
    }
    return "";
}

std::string ImageStore::stagePending(const std::string& hash, const std::vector<uint8_t>& bytes) {
    if (!isSafeSingleFilename(hash)) {
        throw std::invalid_argument("Invalid image hash for staging");
    }
    if (bytes.empty()) {
        throw std::invalid_argument("Cannot stage empty image");
    }

    std::lock_guard<std::mutex> lock(mutex_);
    std::string filename = hash + detectExtension(bytes);
    fs::path target = fs::path(pendingDir_) / filename;
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("Failed to write pending image: " + target.string());
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
        throw std::runtime_error("Failed while writing pending image: " + target.string());
    }
    return filename;
}

std::string ImageStore::findPendingFilename(const std::string& hash) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return findPendingFilenameUnlocked(hash);
}

std::string ImageStore::commitPending(const std::string& hash) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string filename = findPendingFilenameUnlocked(hash);
    if (filename.empty()) {
        return "";
    }
    fs::path src = fs::path(pendingDir_) / filename;
    fs::path dst = fs::path(uploadsDir_) / filename;
    std::error_code ec;
    fs::rename(src, dst, ec);
    if (ec) {
        // Fallback copy + remove across filesystems
        fs::copy_file(src, dst, fs::copy_options::overwrite_existing);
        fs::remove(src);
    }
    return filename;
}

bool ImageStore::discardPending(const std::string& hash) {
    if (!isSafeSingleFilename(hash)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    bool removedAny = false;
    static const char* kExts[] = {".png", ".jpg", ".webp"};
    for (const char* ext : kExts) {
        std::error_code ec;
        if (fs::remove(fs::path(pendingDir_) / (hash + ext), ec)) {
            removedAny = true;
        }
    }
    return removedAny;
}

bool ImageStore::deletePermanent(const std::string& filename) {
    if (!isSafeSingleFilename(filename)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    std::error_code ec;
    return fs::remove(fs::path(uploadsDir_) / filename, ec);
}

std::pair<std::string, std::vector<uint8_t>> ImageStore::readPermanent(
    const std::string& filename) const {
    if (!isSafeSingleFilename(filename)) {
        throw std::invalid_argument("Invalid image filename");
    }
    std::lock_guard<std::mutex> lock(mutex_);
    fs::path target = fs::path(uploadsDir_) / filename;
    if (!fs::is_regular_file(target)) {
        throw std::runtime_error("Image file not found on disk: " + filename);
    }
    std::ifstream in(target, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error("Cannot open image file: " + filename);
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    return {mimeTypeForFilename(filename), std::move(data)};
}

} // namespace vietrace
