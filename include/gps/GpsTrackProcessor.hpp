#pragma once

#include "gps/GpsTypes.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vietrace {

class GpsTrackProcessor {
public:
    static double haversineMeters(double lat1, double lon1, double lat2, double lon2);
    static bool isValidCoordinate(double lat, double lon);
    static int64_t parseTimestampMs(const std::string& isoOrEpoch);
    static std::string epochMsToIso(int64_t epochMs);

    static GpsEvaluation evaluateTrack(std::vector<GpsPoint>& points,
                                       const GpsFilterConfig& cfg = GpsFilterConfig{});
};

} // namespace vietrace
