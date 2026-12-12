#pragma once

#include <cstdint>
#include <string>

namespace vietrace {

struct RunRecord {
    int64_t id = 0;
    std::string runDate;      // YYYY-MM-DD
    double distanceKm = 0.0;
    std::string imageHash;    // SHA-256 hex (empty for manual entries)
    std::string createdAt;    // YYYY-MM-DDTHH:MM:SS
    std::string imagePath;    // Filename inside uploads dir (empty for manual entries)
};

} // namespace vietrace
