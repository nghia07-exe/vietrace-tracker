#include "core/BiWeeklyGoalRule.hpp"
#include "core/MockImageExtractor.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "gps/GpsService.hpp"
#include "gps/GpsTrackProcessor.hpp"
#include "gps/GpxCodec.hpp"
#include "storage/SqliteGpsRepository.hpp"
#include "storage/SqliteRunRepository.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace vietrace;

namespace {

int gTestsRun = 0;
int gTestsFailed = 0;

void expectTrue(bool cond, const std::string& name) {
    ++gTestsRun;
    if (!cond) {
        ++gTestsFailed;
        std::cerr << "[FAIL] " << name << "\n";
    } else {
        std::cout << "[PASS] " << name << "\n";
    }
}

void expectNear(double actual, double expected, double eps, const std::string& name) {
    expectTrue(std::fabs(actual - expected) <= eps,
               name + " (actual=" + std::to_string(actual) +
                   ", expected=" + std::to_string(expected) + ")");
}

void testHaversineAndFiltering() {
    // 1 degree of latitude is ~111.19 km
    double oneDegLat = GpsTrackProcessor::haversineMeters(10.0, 106.0, 11.0, 106.0);
    expectNear(oneDegLat, 111194.9, 100.0, "Haversine 1-deg latitude ~111.19 km");

    // Simulated track along ~1.2 km straight path with noise points injected
    // 0.001 deg lat ~ 111.19 m; 11 steps of 0.001 deg = ~1.223 km
    std::vector<GpsPoint> pts;
    int64_t baseMs = 1797062400000LL; // 2026-12-12T08:00:00Z
    for (int i = 0; i <= 11; ++i) {
        GpsPoint p;
        p.lat = 10.7700 + i * 0.001;
        p.lon = 106.7000;
        p.altitudeM = 10.0 + i * 1.5; // +16.5m total elevation gain
        p.hasAltitude = true;
        p.accuracyM = 6.0;
        p.timestampMs = baseMs + i * 35000LL; // 35s per 111m (~3.17 m/s = 5:15/km)
        p.recordedAt = GpsTrackProcessor::epochMsToIso(p.timestampMs);
        pts.push_back(p);

        if (i == 2) {
            // Inject low-accuracy point (80m > 35m) -> must be dropped
            GpsPoint noisy = p;
            noisy.accuracyM = 80.0;
            noisy.lat += 0.005;
            noisy.timestampMs += 5000LL;
            pts.push_back(noisy);

            // Inject stationary jitter (< 1m step, low speed) -> must be dropped
            GpsPoint jitter = p;
            jitter.lat += 0.000005; // ~0.55m
            jitter.timestampMs += 10000LL;
            pts.push_back(jitter);
        }
        if (i == 5) {
            // Inject GPS teleport spike (500m in 2s = 250 m/s) -> must be dropped
            GpsPoint spike = p;
            spike.lat += 0.005;
            spike.timestampMs += 2000LL;
            pts.push_back(spike);
        }
    }

    GpsEvaluation eval = GpsTrackProcessor::evaluateTrack(pts);
    expectTrue(eval.acceptedPoints == 12, "All 12 valid trackpoints accepted");
    expectTrue(eval.filteredPoints == 3, "All 3 noisy points (accuracy/jitter/teleport) filtered");
    expectNear(eval.distanceKm, 1.223, 0.015, "Filtered distance matches ~1.223 km");
    expectTrue(eval.splits.size() == 1 && eval.splits[0].kmIndex == 1, "1st km split recorded");
    expectTrue(eval.elevationGainM >= 12.0, "Elevation gain tracked with hysteresis");
}

void testGpxCodecAndSqliteGpsService() {
    const std::string dbPath = "build/test_gps_runs.db";
    std::filesystem::remove(dbPath);

    {
        const Date today = Date::today();
        SqliteRunRepository runRepo(dbPath);
        SqliteGpsRepository gpsRepo(dbPath);
        BiWeeklyGoalRule rule(today.addDays(-3), 28.0, 14);
        MockImageExtractor mockOcr(today.toString(), 2.0);
        TrackerService trackerService(runRepo, rule, mockOcr);
        GpsService gpsService(gpsRepo, trackerService);

        // Start a live web GPS session
        GpsSession sess = gpsService.startSession("web_gps");
        expectTrue(sess.status == "active" && !sess.id.empty(), "startSession creates active session");

        // Append ~556m track in two batches
        std::vector<GpsPoint> batch;
        int64_t t0 = GpsTrackProcessor::parseTimestampMs(today.toString() + "T07:00:00Z");
        for (int i = 0; i <= 5; ++i) {
            GpsPoint p;
            p.lat = 10.7700 + i * 0.001;
            p.lon = 106.7000;
            p.accuracyM = 5.0;
            p.timestampMs = t0 + i * 35000LL;
            p.recordedAt = GpsTrackProcessor::epochMsToIso(p.timestampMs);
            batch.push_back(p);
        }
        auto detail = gpsService.appendPoints(sess.id, batch);
        expectNear(detail.session.distanceKm, 0.556, 0.015, "appendPoints updates live distanceKm");

        // Pause & Resume
        auto paused = gpsService.pauseSession(sess.id);
        expectTrue(paused.status == "paused", "pauseSession marks paused");
        auto resumed = gpsService.resumeSession(sess.id);
        expectTrue(resumed.status == "active", "resumeSession marks active");

        // Finish session -> creates RunRecord linked via run_id
        auto finished = gpsService.finishSession(sess.id);
        expectTrue(finished.session.status == "finished" && finished.run.id > 0,
                   "finishSession creates linked RunRecord");
        expectNear(finished.run.distanceKm, 0.56, 0.02, "RunRecord stores rounded GPS km");

        // Export GPX 1.1 & re-import as new GPS run
        std::string gpxXml = gpsService.exportGpx(sess.id);
        expectTrue(gpxXml.find("<gpx version=\"1.1\"") != std::string::npos &&
                       gpxXml.find("<trkpt") != std::string::npos,
                   "exportGpx produces valid GPX 1.1 XML");

        auto imported = gpsService.importGpx(gpxXml);
        expectTrue(imported.session.source == "gpx_import" && imported.run.id != finished.run.id,
                   "importGpx creates new RunRecord + GpsSession");

        // External webhook auto-start (OwnTracks)
        GpsPoint otPt;
        otPt.lat = 10.7800;
        otPt.lon = 106.7050;
        otPt.accuracyM = 8.0;
        otPt.timestampMs = t0 + 500000LL;
        auto otDetail = gpsService.ingestExternalPoint("owntracks", otPt, true);
        expectTrue(otDetail.session.source == "owntracks" && otDetail.session.acceptedPoints == 1,
                   "ingestExternalPoint auto-starts OwnTracks session");

        // Delete finished run -> cascades GPS session deletion
        expectTrue(gpsService.deleteByRunId(finished.run.id), "deleteByRunId removes linked GPS session");
        expectTrue(!gpsService.getSessionDetail(sess.id).has_value(),
                   "Deleted GPS session is gone from SQLite");
    }

    std::filesystem::remove(dbPath);
}

} // namespace

int main() {
    try {
        testHaversineAndFiltering();
        testGpxCodecAndSqliteGpsService();
    } catch (const std::exception& ex) {
        std::cerr << "[ERROR] Uncaught exception: " << ex.what() << "\n";
        return 1;
    }

    std::cout << "\nGPS Unit Test Summary: " << (gTestsRun - gTestsFailed) << "/" << gTestsRun
              << " tests passed.\n";
    return gTestsFailed == 0 ? 0 : 1;
}
