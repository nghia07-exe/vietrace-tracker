#include "gps/GpsTrackProcessor.hpp"

#include "domain/Date.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace vietrace {

namespace {
constexpr double kEarthRadiusMeters = 6371000.0;
constexpr double kPi = 3.14159265358979323846;

double degToRad(double deg) {
    return deg * (kPi / 180.0);
}
} // namespace

double GpsTrackProcessor::haversineMeters(double lat1, double lon1, double lat2, double lon2) {
    double dLat = degToRad(lat2 - lat1);
    double dLon = degToRad(lon2 - lon1);
    double rLat1 = degToRad(lat1);
    double rLat2 = degToRad(lat2);

    double sinHalfLat = std::sin(dLat / 2.0);
    double sinHalfLon = std::sin(dLon / 2.0);
    double a = sinHalfLat * sinHalfLat +
               std::cos(rLat1) * std::cos(rLat2) * sinHalfLon * sinHalfLon;
    a = std::clamp(a, 0.0, 1.0);
    double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
    return kEarthRadiusMeters * c;
}

bool GpsTrackProcessor::isValidCoordinate(double lat, double lon) {
    return std::isfinite(lat) && std::isfinite(lon) &&
           lat >= -90.0 && lat <= 90.0 &&
           lon >= -180.0 && lon <= 180.0 &&
           !(lat == 0.0 && lon == 0.0);
}

int64_t GpsTrackProcessor::parseTimestampMs(const std::string& isoOrEpoch) {
    if (isoOrEpoch.empty()) return 0;

    bool allDigits = true;
    for (char c : isoOrEpoch) {
        if (c < '0' || c > '9') {
            allDigits = false;
            break;
        }
    }
    if (allDigits) {
        int64_t val = std::stoll(isoOrEpoch);
        return (val > 100000000000LL) ? val : val * 1000LL;
    }

    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (std::sscanf(isoOrEpoch.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 6 ||
        std::sscanf(isoOrEpoch.c_str(), "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) >= 6) {
        if (!Date::isValid(y, mo, d)) return 0;
        Date dt(y, mo, d);
        int64_t days = dt.toEpochDays();
        int64_t totalSec = days * 86400LL + h * 3600LL + mi * 60LL + s;
        return totalSec * 1000LL;
    }
    return 0;
}

std::string GpsTrackProcessor::epochMsToIso(int64_t epochMs) {
    int64_t totalSec = epochMs / 1000LL;
    int64_t days = totalSec / 86400LL;
    int64_t rem = totalSec % 86400LL;
    if (rem < 0) {
        rem += 86400LL;
        --days;
    }
    Date dt = Date::fromEpochDays(days);
    int h = static_cast<int>(rem / 3600LL);
    int mi = static_cast<int>((rem % 3600LL) / 60LL);
    int s = static_cast<int>(rem % 60LL);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  dt.year(), dt.month(), dt.day(), h, mi, s);
    return std::string(buf);
}

GpsEvaluation GpsTrackProcessor::evaluateTrack(std::vector<GpsPoint>& points,
                                               const GpsFilterConfig& cfg) {
    GpsEvaluation eval;
    if (points.empty()) return eval;

    for (auto& pt : points) {
        if (pt.timestampMs <= 0 && !pt.recordedAt.empty()) {
            pt.timestampMs = parseTimestampMs(pt.recordedAt);
        }
        pt.accepted = false;
        pt.rejectReason.clear();
    }

    const GpsPoint* lastAccepted = nullptr;
    int64_t firstAcceptedTs = 0;
    int64_t lastAcceptedTs = 0;

    double totalMeters = 0.0;
    double nextSplitMeters = 1000.0;
    double lastSplitMovingSec = 0.0;
    int splitIndex = 1;

    bool hasBaselineAlt = false;
    double baselineAlt = 0.0;

    for (auto& pt : points) {
        if (!isValidCoordinate(pt.lat, pt.lon)) {
            pt.rejectReason = "invalid_coords";
            eval.lastRejectReason = pt.rejectReason;
            ++eval.filteredPoints;
            continue;
        }
        if (pt.accuracyM > 0.0 && pt.accuracyM > cfg.maxAccuracyM) {
            pt.rejectReason = "low_accuracy";
            eval.lastRejectReason = pt.rejectReason;
            ++eval.filteredPoints;
            continue;
        }

        if (lastAccepted == nullptr) {
            pt.accepted = true;
            eval.lastRejectReason.clear();
            lastAccepted = &pt;
            firstAcceptedTs = pt.timestampMs;
            lastAcceptedTs = pt.timestampMs;
            if (pt.hasAltitude) {
                hasBaselineAlt = true;
                baselineAlt = pt.altitudeM;
            }
            ++eval.acceptedPoints;
            continue;
        }

        double stepMeters = haversineMeters(lastAccepted->lat, lastAccepted->lon, pt.lat, pt.lon);
        double dtSec = (pt.timestampMs > lastAccepted->timestampMs)
                           ? static_cast<double>(pt.timestampMs - lastAccepted->timestampMs) / 1000.0
                           : 0.0;

        double impliedSpeed = (dtSec > 0.05) ? (stepMeters / dtSec) : 0.0;

        // Reject GPS teleport spikes / vehicles
        if (dtSec > 0.05 && impliedSpeed > cfg.maxHumanSpeedMps) {
            pt.rejectReason = "teleport_spike";
            eval.lastRejectReason = pt.rejectReason;
            ++eval.filteredPoints;
            continue;
        }

        // Reject stationary GPS jitter
        double effectiveMinStep = cfg.minStepMeters;
        if (pt.accuracyM > 0.0) {
            effectiveMinStep = std::max(effectiveMinStep, std::min(8.0, pt.accuracyM * 0.35));
        }
        if (stepMeters < effectiveMinStep && impliedSpeed < cfg.minMovingSpeedMps) {
            pt.rejectReason = "stationary_jitter";
            eval.lastRejectReason = pt.rejectReason;
            ++eval.filteredPoints;
            continue;
        }

        pt.accepted = true;
        eval.lastRejectReason.clear();
        ++eval.acceptedPoints;
        totalMeters += stepMeters;

        if (dtSec > 0.0 && dtSec <= cfg.maxGapSecondsForMoving) {
            if (impliedSpeed >= cfg.minMovingSpeedMps || stepMeters >= effectiveMinStep) {
                eval.movingSeconds += dtSec;
            }
        }

        double reportedSpeed = (pt.speedMps >= 0.0 && pt.speedMps <= cfg.maxHumanSpeedMps)
                                   ? pt.speedMps
                                   : impliedSpeed;
        if (reportedSpeed > eval.maxSpeedMps) {
            eval.maxSpeedMps = reportedSpeed;
        }
        eval.currentSpeedMps = reportedSpeed;

        if (pt.hasAltitude) {
            if (!hasBaselineAlt) {
                hasBaselineAlt = true;
                baselineAlt = pt.altitudeM;
            } else {
                double diffAlt = pt.altitudeM - baselineAlt;
                if (diffAlt >= cfg.elevationHysteresisM) {
                    eval.elevationGainM += diffAlt;
                    baselineAlt = pt.altitudeM;
                } else if (diffAlt <= -cfg.elevationHysteresisM) {
                    baselineAlt = pt.altitudeM;
                }
            }
        }

        while (totalMeters >= nextSplitMeters) {
            double splitDur = std::max(0.0, eval.movingSeconds - lastSplitMovingSec);
            eval.splits.push_back({splitIndex, splitDur, splitDur});
            lastSplitMovingSec = eval.movingSeconds;
            nextSplitMeters += 1000.0;
            ++splitIndex;
        }

        lastAccepted = &pt;
        if (pt.timestampMs > lastAcceptedTs) {
            lastAcceptedTs = pt.timestampMs;
        }
    }

    eval.distanceKm = totalMeters / 1000.0;
    if (firstAcceptedTs > 0 && lastAcceptedTs > firstAcceptedTs) {
        eval.elapsedSeconds = static_cast<double>(lastAcceptedTs - firstAcceptedTs) / 1000.0;
    } else {
        eval.elapsedSeconds = eval.movingSeconds;
    }
    if (eval.distanceKm >= 0.01 && eval.movingSeconds > 0.0) {
        eval.avgPaceSecPerKm = eval.movingSeconds / eval.distanceKm;
    }
    return eval;
}

} // namespace vietrace
