#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace vietrace {

class ImageStore {
public:
    explicit ImageStore(std::string uploadsDir = "data/uploads");

    static std::string detectExtension(const std::vector<uint8_t>& bytes);
    static std::string mimeTypeForFilename(const std::string& filename);

    std::string stagePending(const std::string& hash, const std::vector<uint8_t>& bytes);
    std::string findPendingFilename(const std::string& hash) const;
    std::string commitPending(const std::string& hash);
    bool discardPending(const std::string& hash);

    bool deletePermanent(const std::string& filename);
    std::pair<std::string, std::vector<uint8_t>> readPermanent(const std::string& filename) const;

    const std::string& uploadsDir() const { return uploadsDir_; }

private:
    static bool isSafeSingleFilename(const std::string& name);
    std::string findPendingFilenameUnlocked(const std::string& hash) const;

    std::string uploadsDir_;
    std::string pendingDir_;
    mutable std::mutex mutex_;
};

} // namespace vietrace
