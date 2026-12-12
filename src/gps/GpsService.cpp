#include "gps/GpsService.hpp"

#include "domain/Date.hpp"
#include "gps/GpsTrackProcessor.hpp"
#include "gps/GpxCodec.hpp"

#include <chrono>
#include <cmath>
#include <stdexcept>

namespace vietrace {

GpsService::GpsService(IGpsRepository& gpsRepo, TrackerService& trackerService)
    : gpsRepo_(gpsRepo), trackerService_(trackerService) {}

std::string GpsService::generateSessionId() {
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::system_clock::now().time_since_epoch())
                  .count();
    uint64_t seq = ++idCounter_;
    return "gps-" + std::to_string(ms) + "-" + std::to_string(seq);
}

GpsSessionDetail GpsService::evaluateAndPersistSession(GpsSession session) {
    std::vector<GpsPoint> points = gpsRepo_.getPoints(session.id);
    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);

    session.distanceKm = std::round(eval.distanceKm * 1000.0) / 1000.0;
    session.movingSeconds = eval.movingSeconds;
    session.elapsedSeconds = eval.elapsedSeconds;
    session.avgPaceSecPerKm = eval.avgPaceSecPerKm;
    session.elevationGainM = std::round(eval.elevationGainM * 10.0) / 10.0;
    session.maxSpeedMps = eval.maxSpeedMps;
    session.acceptedPoints = eval.acceptedPoints;
    session.filteredPoints = eval.filteredPoints;

    gpsRepo_.updateSession(session);
    return {std::move(session), std::move(points), std::move(eval)};
}

GpsSession GpsService::startSession(const std::string& source) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto active = gpsRepo_.getActiveSession();
    if (active.has_value()) {
        throw std::runtime_error("An active GPS session already exists: " + active->id);
    }

    GpsSession session;
    session.id = generateSessionId();
    session.status = "active";
    session.source = source.empty() ? "web_gps" : source;
    session.startedAt = Date::currentTimestampIso();
    return gpsRepo_.createSession(session);
}

std::optional<GpsSessionDetail> GpsService::getActiveSessionWithPoints() const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto active = gpsRepo_.getActiveSession();
    if (!active.has_value()) {
        return std::nullopt;
    }
    std::vector<GpsPoint> points = gpsRepo_.getPoints(active->id);
    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);
    return GpsSessionDetail{std::move(*active), std::move(points), std::move(eval)};
}

std::optional<GpsSessionDetail> GpsService::getSessionDetail(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        return std::nullopt;
    }
    std::vector<GpsPoint> points = gpsRepo_.getPoints(sess->id);
    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);
    return GpsSessionDetail{std::move(*sess), std::move(points), std::move(eval)};
}

std::optional<GpsSession> GpsService::getSessionByRunId(int64_t runId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return gpsRepo_.getSessionByRunId(runId);
}

GpsSessionDetail GpsService::appendPoints(const std::string& sessionId,
                                          std::vector<GpsPoint> newPoints) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        throw std::invalid_argument("GPS session not found: " + sessionId);
    }
    if (sess->status != "active") {
        throw std::invalid_argument("GPS session is not active (status=" + sess->status + ")");
    }

    for (auto& pt : newPoints) {
        pt.sessionId = sessionId;
        if (pt.timestampMs <= 0 && !pt.recordedAt.empty()) {
            pt.timestampMs = GpsTrackProcessor::parseTimestampMs(pt.recordedAt);
        }
        if (pt.timestampMs <= 0) {
            pt.timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::system_clock::now().time_since_epoch())
                                 .count();
        }
        if (pt.recordedAt.empty()) {
            pt.recordedAt = GpsTrackProcessor::epochMsToIso(pt.timestampMs);
        }
    }

    gpsRepo_.appendPoints(sessionId, newPoints);
    return evaluateAndPersistSession(*sess);
}

GpsSessionDetail GpsService::ingestExternalPoint(const std::string& source,
                                                 GpsPoint pt,
                                                 bool autoStart) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getActiveSession();
    if (!sess.has_value()) {
        if (!autoStart) {
            throw std::invalid_argument("No active GPS session to ingest point");
        }
        GpsSession created;
        created.id = generateSessionId();
        created.status = "active";
        created.source = source.empty() ? "owntracks" : source;
        created.startedAt = Date::currentTimestampIso();
        sess = gpsRepo_.createSession(created);
    }

    if (sess->status != "active") {
        std::vector<GpsPoint> points = gpsRepo_.getPoints(sess->id);
        GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);
        return GpsSessionDetail{std::move(*sess), std::move(points), std::move(eval)};
    }

    pt.sessionId = sess->id;
    if (pt.timestampMs <= 0 && !pt.recordedAt.empty()) {
        pt.timestampMs = GpsTrackProcessor::parseTimestampMs(pt.recordedAt);
    }
    if (pt.timestampMs <= 0) {
        pt.timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
    }
    if (pt.recordedAt.empty()) {
        pt.recordedAt = GpsTrackProcessor::epochMsToIso(pt.timestampMs);
    }

    gpsRepo_.appendPoints(sess->id, {pt});
    return evaluateAndPersistSession(*sess);
}

GpsSession GpsService::pauseSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        throw std::invalid_argument("GPS session not found: " + sessionId);
    }
    if (sess->status == "finished") {
        throw std::invalid_argument("Cannot pause an already finished GPS session");
    }
    sess->status = "paused";
    gpsRepo_.updateSession(*sess);
    return *sess;
}

GpsSession GpsService::resumeSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        throw std::invalid_argument("GPS session not found: " + sessionId);
    }
    if (sess->status == "finished") {
        throw std::invalid_argument("Cannot resume an already finished GPS session");
    }
    sess->status = "active";
    gpsRepo_.updateSession(*sess);
    return *sess;
}

GpsFinishResult GpsService::finishSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        throw std::invalid_argument("GPS session not found: " + sessionId);
    }
    if (sess->status == "finished") {
        throw std::invalid_argument("GPS session already finished");
    }

    std::vector<GpsPoint> points = gpsRepo_.getPoints(sessionId);
    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);
    double roundedKm = std::round(eval.distanceKm * 100.0) / 100.0;
    if (roundedKm < 0.01) {
        throw std::invalid_argument(
            "Total valid GPS distance is too short (< 0.01 km) to record a run");
    }

    std::string runDate = Date::today().toString();
    if (sess->startedAt.size() >= 10) {
        try {
            Date startedDate = Date::parse(sess->startedAt.substr(0, 10));
            if (startedDate <= Date::today()) {
                runDate = startedDate.toString();
            }
        } catch (...) {}
    }

    RunRecord savedRun = trackerService_.addRun(runDate, roundedKm);

    sess->status = "finished";
    sess->endedAt = Date::currentTimestampIso();
    sess->distanceKm = roundedKm;
    sess->movingSeconds = eval.movingSeconds;
    sess->elapsedSeconds = eval.elapsedSeconds;
    sess->avgPaceSecPerKm = eval.avgPaceSecPerKm;
    sess->elevationGainM = std::round(eval.elevationGainM * 10.0) / 10.0;
    sess->maxSpeedMps = eval.maxSpeedMps;
    sess->acceptedPoints = eval.acceptedPoints;
    sess->filteredPoints = eval.filteredPoints;
    sess->runId = savedRun.id;
    gpsRepo_.updateSession(*sess);

    return {std::move(*sess), std::move(savedRun), std::move(eval)};
}

bool GpsService::discardSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    return gpsRepo_.deleteSession(sessionId);
}

bool GpsService::deleteByRunId(int64_t runId) {
    std::lock_guard<std::mutex> lock(mutex_);
    return gpsRepo_.deleteSessionByRunId(runId);
}

GpsFinishResult GpsService::importGpx(const std::string& gpxXml) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<GpsPoint> points = GpxCodec::parseGpxXml(gpxXml);
    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(points);
    double roundedKm = std::round(eval.distanceKm * 100.0) / 100.0;
    if (roundedKm < 0.01) {
        throw std::invalid_argument("GPX track total distance is < 0.01 km");
    }

    std::string runDate = Date::today().toString();
    for (const auto& pt : points) {
        if (pt.accepted && pt.recordedAt.size() >= 10) {
            try {
                Date d = Date::parse(pt.recordedAt.substr(0, 10));
                if (d > Date::today()) {
                    throw std::invalid_argument("Cannot import GPX track dated in the future");
                }
                runDate = d.toString();
                break;
            } catch (const std::invalid_argument&) {
                throw;
            } catch (...) {}
        }
    }

    RunRecord savedRun = trackerService_.addRun(runDate, roundedKm);

    GpsSession session;
    session.id = generateSessionId();
    session.status = "finished";
    session.source = "gpx_import";
    session.startedAt = (!points.front().recordedAt.empty()) ? points.front().recordedAt
                                                             : Date::currentTimestampIso();
    session.endedAt = (!points.back().recordedAt.empty()) ? points.back().recordedAt
                                                          : Date::currentTimestampIso();
    session.distanceKm = roundedKm;
    session.movingSeconds = eval.movingSeconds;
    session.elapsedSeconds = eval.elapsedSeconds;
    session.avgPaceSecPerKm = eval.avgPaceSecPerKm;
    session.elevationGainM = std::round(eval.elevationGainM * 10.0) / 10.0;
    session.maxSpeedMps = eval.maxSpeedMps;
    session.acceptedPoints = eval.acceptedPoints;
    session.filteredPoints = eval.filteredPoints;
    session.runId = savedRun.id;

    gpsRepo_.createSession(session);
    gpsRepo_.appendPoints(session.id, points);

    return {std::move(session), std::move(savedRun), std::move(eval)};
}

std::string GpsService::exportGpx(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto sess = gpsRepo_.getSession(sessionId);
    if (!sess.has_value()) {
        throw std::invalid_argument("GPS session not found: " + sessionId);
    }
    std::vector<GpsPoint> points = gpsRepo_.getPoints(sessionId);
    return GpxCodec::toGpxXml(*sess, points);
}

} // namespace vietrace
