#pragma once

#include "core/IChallengeRule.hpp"
#include "core/IImageExtractor.hpp"
#include "core/IRunRepository.hpp"
#include "domain/ChallengeStats.hpp"
#include "domain/Date.hpp"
#include "domain/RunRecord.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vietrace {

class DuplicateImageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct ExtractPreview {
    std::string runDate;
    double distanceKm = 0.0;
    std::string imageHash;
    bool isDuplicate = false;
    std::string rawJson;
};

class TrackerService {
public:
    TrackerService(IRunRepository& repository,
                   const IChallengeRule& rule,
                   IImageExtractor& extractor);

    ExtractPreview extractFromImage(const std::vector<uint8_t>& imageBytes);

    RunRecord addRun(const std::string& runDate,
                     double distanceKm,
                     const std::string& imageHash = "",
                     const std::string& imagePath = "");

    std::optional<RunRecord> getRunById(int64_t id) const;

    ChallengeStats getStats(const Date& referenceDate) const;

    std::vector<RunRecord> getRunsInCycle(const Date& referenceDate) const;

    std::vector<RunRecord> getRunsByRange(const std::string& fromDate,
                                          const std::string& toDate) const;

    std::vector<RunRecord> getAllRuns() const;

    bool deleteRun(int64_t id);

private:
    IRunRepository& repository_;
    const IChallengeRule& rule_;
    IImageExtractor& extractor_;
};

} // namespace vietrace
