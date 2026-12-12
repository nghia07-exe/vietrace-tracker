#pragma once

#include "core/IImageExtractor.hpp"

#include <stdexcept>
#include <string>

namespace vietrace {

class MockImageExtractor : public IImageExtractor {
public:
    MockImageExtractor(std::string fixedDate, double fixedDistanceKm)
        : fixedDate_(std::move(fixedDate)), fixedDistanceKm_(fixedDistanceKm) {}

    ExtractionResult extract(const std::vector<uint8_t>& imageBytes) override {
        if (imageBytes.empty()) {
            throw std::invalid_argument("Image bytes cannot be empty");
        }
        ExtractionResult res;
        res.runDate = fixedDate_;
        res.distanceKm = fixedDistanceKm_;
        res.rawJson = "{\"date\":\"" + fixedDate_ + "\",\"distance_km\":" +
                      std::to_string(fixedDistanceKm_) + "}";
        return res;
    }

private:
    std::string fixedDate_;
    double fixedDistanceKm_;
};

} // namespace vietrace
