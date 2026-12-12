#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vietrace {

struct GpsPoint {
    int64_t id = 0;
    std::string sessionId;
    int seq = 0;
    double lat = 0.0;
    double lon = 0.0;
    double altitudeM = 0.0;
    bool hasAltitude = false;
    double accuracyM = 0.0;      // 0 means unknown/trusted (e.g. GPX)
    double speedMps = -1.0;      // < 0 means compute from delta dist / delta time
    std::string recordedAt;      // ISO-8601 UTC/local timestamp
    int64_t timestampMs = 0;     // Epoch ms
    bool accepted = true;
    std::string rejectReason;
};

struct KmSplit {
    int kmIndex = 0;             // 1, 2, 3...
    double splitSeconds = 0.0;   // Duration of this km
    double paceSecPerKm = 0.0;
};

struct GpsFilterConfig {
    double maxAccuracyM = 65.0;           // Drop points with accuracy > 65m (blocks Wi-Fi/IP, allows urban GPS)
    double minStepMeters = 2.5;           // Ignore stationary GPS drift < 2.5m
    double maxHumanSpeedMps = 11.5;       // Reject spikes/vehicles > 41.4 km/h
    double minMovingSpeedMps = 0.5;       // Speed below 0.5 m/s (~1.8 km/h) counts as paused
    double maxGapSecondsForMoving = 30.0; // Large gaps don't count as moving time
    double elevationHysteresisM = 3.0;    // Ignore altitude noise < 3m
};

struct GpsSession {
    std::string id;
    std::string status = "active";       // active | paused | finished | discarded
    std::string source = "web_gps";      // web_gps | owntracks | gpslogger | gpx_import | mobile_app
    std::string startedAt;
    std::string endedAt;
    double distanceKm = 0.0;
    double movingSeconds = 0.0;
    double elapsedSeconds = 0.0;
    double avgPaceSecPerKm = 0.0;
    double elevationGainM = 0.0;
    double maxSpeedMps = 0.0;
    int acceptedPoints = 0;
    int filteredPoints = 0;
    int64_t runId = 0;                   // Linked runs.id once finished
};

struct GpsEvaluation {
    double distanceKm = 0.0;
    double movingSeconds = 0.0;
    double elapsedSeconds = 0.0;
    double avgPaceSecPerKm = 0.0;
    double currentSpeedMps = 0.0;
    double maxSpeedMps = 0.0;
    double elevationGainM = 0.0;
    int acceptedPoints = 0;
    int filteredPoints = 0;
    std::string lastRejectReason;
    std::vector<KmSplit> splits;
};

} // namespace vietrace
