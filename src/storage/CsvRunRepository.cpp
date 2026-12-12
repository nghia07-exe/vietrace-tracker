#include "storage/CsvRunRepository.hpp"

#include "domain/Date.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace vietrace {

namespace {

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> cols;
    std::string current;
    for (char c : line) {
        if (c == ',') {
            cols.push_back(current);
            current.clear();
        } else if (c != '\r') {
            current.push_back(c);
        }
    }
    cols.push_back(current);
    return cols;
}

} // namespace

CsvRunRepository::CsvRunRepository(std::string filePath) : filePath_(std::move(filePath)) {
    std::filesystem::path p(filePath_);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }
}

std::vector<RunRecord> CsvRunRepository::loadAllUnlocked() const {
    std::vector<RunRecord> records;
    std::ifstream in(filePath_);
    if (!in.is_open()) {
        return records;
    }

    std::string line;
    bool isFirst = true;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (isFirst) {
            isFirst = false;
            if (line.rfind("id,", 0) == 0) continue;
        }
        auto cols = splitCsvLine(line);
        if (cols.size() < 5) continue;

        RunRecord rec;
        rec.id = std::stoll(cols[0]);
        rec.runDate = cols[1];
        rec.distanceKm = std::stod(cols[2]);
        rec.imageHash = cols[3];
        rec.createdAt = cols[4];
        if (cols.size() >= 6) {
            rec.imagePath = cols[5];
        }
        records.push_back(std::move(rec));
    }

    std::sort(records.begin(), records.end(), [](const RunRecord& a, const RunRecord& b) {
        if (a.runDate != b.runDate) return a.runDate < b.runDate;
        return a.id < b.id;
    });
    return records;
}

void CsvRunRepository::writeAllUnlocked(const std::vector<RunRecord>& records) const {
    std::ofstream out(filePath_, std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("Failed to open CSV file for writing: " + filePath_);
    }
    out << "id,run_date,distance_km,image_hash,created_at,image_path\n";
    out << std::fixed << std::setprecision(3);
    for (const auto& rec : records) {
        out << rec.id << ','
            << rec.runDate << ','
            << rec.distanceKm << ','
            << rec.imageHash << ','
            << rec.createdAt << ','
            << rec.imagePath << '\n';
    }
}

RunRecord CsvRunRepository::save(const RunRecord& record) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto records = loadAllUnlocked();

    if (!record.imageHash.empty()) {
        for (const auto& existing : records) {
            if (existing.imageHash == record.imageHash) {
                throw std::runtime_error("Duplicate image_hash: " + record.imageHash);
            }
        }
    }

    int64_t nextId = 1;
    for (const auto& existing : records) {
        if (existing.id >= nextId) {
            nextId = existing.id + 1;
        }
    }

    RunRecord saved = record;
    saved.id = nextId;
    if (saved.createdAt.empty()) {
        saved.createdAt = Date::currentTimestampIso();
    }

    records.push_back(saved);
    writeAllUnlocked(records);
    return saved;
}

std::optional<RunRecord> CsvRunRepository::findById(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto all = loadAllUnlocked();
    for (const auto& rec : all) {
        if (rec.id == id) return rec;
    }
    return std::nullopt;
}

std::vector<RunRecord> CsvRunRepository::findByDateRange(const std::string& fromDate,
                                                         const std::string& toDate) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto all = loadAllUnlocked();
    std::vector<RunRecord> filtered;
    for (const auto& rec : all) {
        if (rec.runDate >= fromDate && rec.runDate <= toDate) {
            filtered.push_back(rec);
        }
    }
    return filtered;
}

std::vector<RunRecord> CsvRunRepository::findAll() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return loadAllUnlocked();
}

bool CsvRunRepository::existsByImageHash(const std::string& imageHash) const {
    if (imageHash.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    auto all = loadAllUnlocked();
    for (const auto& rec : all) {
        if (rec.imageHash == imageHash) return true;
    }
    return false;
}

bool CsvRunRepository::deleteById(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto records = loadAllUnlocked();
    auto oldSize = records.size();
    records.erase(std::remove_if(records.begin(), records.end(),
                                 [id](const RunRecord& r) { return r.id == id; }),
                  records.end());
    if (records.size() == oldSize) {
        return false;
    }
    writeAllUnlocked(records);
    return true;
}

} // namespace vietrace
