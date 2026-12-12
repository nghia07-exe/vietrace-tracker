#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vietrace {

struct ExtractionResult {
    std::string runDate;    // YYYY-MM-DD
    double distanceKm = 0.0;
    std::string rawJson;
};

class IImageExtractor {
public:
    virtual ~IImageExtractor() = default;

    virtual ExtractionResult extract(const std::vector<uint8_t>& imageBytes) = 0;
};

} // namespace vietrace
