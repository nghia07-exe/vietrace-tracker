#include "core/TrackerService.hpp"

#include "util/Sha256.hpp"

#include <cmath>
#include <stdexcept>

namespace vietrace {

TrackerService::TrackerService(IRunRepository& repository,
                               const IChallengeRule& rule,
                               IImageExtractor& extractor)
    : repository_(repository), rule_(rule), extractor_(extractor) {}

ExtractPreview TrackerService::extractFromImage(const std::vector<uint8_t>& imageBytes) {
    if (imageBytes.empty()) {
        throw std::invalid_argument("Image payload is empty");
    }

    std::string hash = Sha256::hashBytes(imageBytes);
    bool duplicate = repository_.existsByImageHash(hash);

    ExtractionResult extracted = extractor_.extract(imageBytes);

    ExtractPreview preview;
    preview.runDate = extracted.runDate;
    preview.distanceKm = extracted.distanceKm;
    preview.imageHash = std::move(hash);
    preview.isDuplicate = duplicate;
    preview.rawJson = std::move(extracted.rawJson);
    return preview;
}

RunRecord TrackerService::addRun(const std::string& runDate,
                                 double distanceKm,
                                 const std::string& imageHash,
                                 const std::string& imagePath) {
    // Validate date format & calendar validity
    Date parsedDate = Date::parse(runDate);
    Date today = Date::today();
    if (parsedDate > today) {
        throw std::invalid_argument("Cannot record a run in the future (run_date > today)");
    }
    if (!imageHash.empty() && parsedDate != today) {
        throw std::invalid_argument(
            "OCR screenshot must be from today (" + today.toString() +
            "); got " + parsedDate.toString());
    }

    if (!std::isfinite(distanceKm) || distanceKm <= 0.0 || distanceKm > 500.0) {
        throw std::invalid_argument("distanceKm must be in (0, 500]");
    }

    if (!imageHash.empty() && repository_.existsByImageHash(imageHash)) {
        throw DuplicateImageError("This screenshot has already been recorded (duplicate image_hash)");
    }

    RunRecord rec;
    rec.runDate = parsedDate.toString();
    rec.distanceKm = distanceKm;
    rec.imageHash = imageHash;
    rec.imagePath = imagePath;
    rec.createdAt = Date::currentTimestampIso();
    return repository_.save(rec);
}

std::optional<RunRecord> TrackerService::getRunById(int64_t id) const {
    return repository_.findById(id);
}

ChallengeStats TrackerService::getStats(const Date& referenceDate) const {
    auto [startDate, endDate] = rule_.getCycleBounds(referenceDate);
    auto runs = repository_.findByDateRange(startDate.toString(), endDate.toString());
    return rule_.evaluate(runs, referenceDate);
}

std::vector<RunRecord> TrackerService::getRunsInCycle(const Date& referenceDate) const {
    auto [startDate, endDate] = rule_.getCycleBounds(referenceDate);
    return repository_.findByDateRange(startDate.toString(), endDate.toString());
}

std::vector<RunRecord> TrackerService::getRunsByRange(const std::string& fromDate,
                                                      const std::string& toDate) const {
    Date::parse(fromDate);
    Date::parse(toDate);
    return repository_.findByDateRange(fromDate, toDate);
}

std::vector<RunRecord> TrackerService::getAllRuns() const {
    return repository_.findAll();
}

bool TrackerService::deleteRun(int64_t id) {
    return repository_.deleteById(id);
}

} // namespace vietrace
