#pragma once

#include "core/TrackerService.hpp"
#include "gps/GpsTypes.hpp"
#include "gps/IGpsRepository.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace vietrace {

struct GpsSessionDetail {
    GpsSession session;
    std::vector<GpsPoint> points;
    GpsEvaluation evaluation;
};

struct GpsFinishResult {
    GpsSession session;
    RunRecord run;
    GpsEvaluation evaluation;
};

class GpsService {
public:
    GpsService(IGpsRepository& gpsRepo, TrackerService& trackerService);

    GpsSession startSession(const std::string& source = "web_gps");

    std::optional<GpsSessionDetail> getActiveSessionWithPoints() const;
    std::optional<GpsSessionDetail> getSessionDetail(const std::string& sessionId) const;
    std::optional<GpsSession> getSessionByRunId(int64_t runId) const;

    GpsSessionDetail appendPoints(const std::string& sessionId,
                                  std::vector<GpsPoint> newPoints);

    // For locked-screen external apps (OwnTracks on iOS/Android, GPSLogger on Android)
    GpsSessionDetail ingestExternalPoint(const std::string& source,
                                         GpsPoint pt,
                                         bool autoStart = true);

    GpsSession pauseSession(const std::string& sessionId);
    GpsSession resumeSession(const std::string& sessionId);

    GpsFinishResult finishSession(const std::string& sessionId);
    bool discardSession(const std::string& sessionId);
    bool deleteByRunId(int64_t runId);

    GpsFinishResult importGpx(const std::string& gpxXml);
    std::string exportGpx(const std::string& sessionId) const;

private:
    std::string generateSessionId();
    GpsSessionDetail evaluateAndPersistSession(GpsSession session);

    IGpsRepository& gpsRepo_;
    TrackerService& trackerService_;
    mutable std::mutex mutex_;
    std::atomic<uint64_t> idCounter_{0};
};

} // namespace vietrace
