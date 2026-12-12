#include "core/FlexibleCycleRule.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "gps/GpsService.hpp"
#include "gps/GpsTrackProcessor.hpp"
#include "net/HttpServer.hpp"
#include "net/SocketOcrClient.hpp"
#include "net/WinsockGuard.hpp"
#include "storage/ImageStore.hpp"
#include "storage/SqliteGpsRepository.hpp"
#include "storage/SqliteRunRepository.hpp"

#include <csignal>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

using namespace vietrace;
using json = nlohmann::json;

namespace {

HttpServer* gServerPtr = nullptr;

void handleSignal(int) {
    if (gServerPtr) {
        gServerPtr->stop();
    }
}

json runToJson(const RunRecord& r, const std::string& gpsSessionId = "") {
    bool hasImg = !r.imagePath.empty();
    bool hasGps = !gpsSessionId.empty();
    std::string source = hasGps ? "gps" : (!r.imageHash.empty() ? "ocr" : "manual");
    return json{
        {"id", r.id},
        {"run_date", r.runDate},
        {"distance_km", r.distanceKm},
        {"image_hash", r.imageHash},
        {"has_image", hasImg},
        {"image_url", hasImg ? ("/api/runs/" + std::to_string(r.id) + "/image") : ""},
        {"gps_session_id", gpsSessionId},
        {"has_gps", hasGps},
        {"source", source},
        {"created_at", r.createdAt}
    };
}

json gpsSessionToJson(const GpsSession& s) {
    return json{
        {"id", s.id},
        {"status", s.status},
        {"source", s.source},
        {"started_at", s.startedAt},
        {"ended_at", s.endedAt},
        {"distance_km", s.distanceKm},
        {"moving_seconds", s.movingSeconds},
        {"elapsed_seconds", s.elapsedSeconds},
        {"avg_pace_sec_per_km", s.avgPaceSecPerKm},
        {"elevation_gain_m", s.elevationGainM},
        {"max_speed_mps", s.maxSpeedMps},
        {"accepted_points", s.acceptedPoints},
        {"filtered_points", s.filteredPoints},
        {"run_id", s.runId}
    };
}

json gpsDetailToJson(const GpsSessionDetail& d) {
    json pts = json::array();
    for (const auto& p : d.points) {
        if (!p.accepted) continue;
        pts.push_back({
            {"seq", p.seq},
            {"lat", p.lat},
            {"lon", p.lon},
            {"altitude_m", p.hasAltitude ? json(p.altitudeM) : json(nullptr)},
            {"accuracy_m", p.accuracyM},
            {"recorded_at", p.recordedAt},
            {"timestamp_ms", p.timestampMs}
        });
    }
    json splits = json::array();
    for (const auto& sp : d.evaluation.splits) {
        splits.push_back({
            {"km", sp.kmIndex},
            {"split_seconds", sp.splitSeconds},
            {"pace_sec_per_km", sp.paceSecPerKm}
        });
    }
    double wallSeconds = d.evaluation.elapsedSeconds;
    if (!d.session.startedAt.empty() && d.session.status == "active") {
        int64_t startMs = GpsTrackProcessor::parseTimestampMs(d.session.startedAt);
        int64_t nowMs = GpsTrackProcessor::parseTimestampMs(Date::currentTimestampIso());
        if (startMs > 0 && nowMs >= startMs) {
            wallSeconds = std::max(wallSeconds, static_cast<double>(nowMs - startMs) / 1000.0);
        }
    }
    return json{
        {"session", gpsSessionToJson(d.session)},
        {"points", pts},
        {"splits", splits},
        {"current_speed_mps", d.evaluation.currentSpeedMps},
        {"last_reject_reason", d.evaluation.lastRejectReason},
        {"elapsed_wall_seconds", wallSeconds}
    };
}

GpsPoint parseGpsPointJson(const json& j) {
    GpsPoint pt;
    pt.lat = j.at("lat").get<double>();
    pt.lon = j.at("lon").get<double>();
    if (j.contains("altitude_m") && !j["altitude_m"].is_null()) {
        pt.altitudeM = j["altitude_m"].get<double>();
        pt.hasAltitude = true;
    } else if (j.contains("alt") && !j["alt"].is_null()) {
        pt.altitudeM = j["alt"].get<double>();
        pt.hasAltitude = true;
    }
    if (j.contains("accuracy_m") && !j["accuracy_m"].is_null()) {
        pt.accuracyM = j["accuracy_m"].get<double>();
    } else if (j.contains("acc") && !j["acc"].is_null()) {
        pt.accuracyM = j["acc"].get<double>();
    }
    if (j.contains("speed_mps") && !j["speed_mps"].is_null()) {
        pt.speedMps = j["speed_mps"].get<double>();
    }
    if (j.contains("timestamp_ms") && !j["timestamp_ms"].is_null()) {
        pt.timestampMs = j["timestamp_ms"].get<int64_t>();
    } else if (j.contains("tst") && !j["tst"].is_null()) {
        pt.timestampMs = j["tst"].get<int64_t>() * 1000LL;
    }
    if (j.contains("recorded_at") && !j["recorded_at"].is_null()) {
        pt.recordedAt = j["recorded_at"].get<std::string>();
    }
    return pt;
}

json statsToJson(const ChallengeStats& s, const GoalConfig& cfg) {
    json daily = json::array();
    for (const auto& d : s.dailyTotals) {
        daily.push_back({{"date", d.date}, {"distance_km", d.distanceKm}});
    }
    return json{
        {"mode", cfg.mode},
        {"anchor_date", cfg.anchorDate.toString()},
        {"cycle_start", s.cycleStart},
        {"cycle_end", s.cycleEnd},
        {"reference_date", s.referenceDate},
        {"server_today", Date::today().toString()},
        {"server_time_iso", Date::currentTimestampIso()},
        {"cycle_index", s.cycleIndex},
        {"target_km", s.targetKm},
        {"cycle_days", s.cycleDays},
        {"daily_target_km", s.targetKm / static_cast<double>(s.cycleDays)},
        {"days_passed", s.daysPassed},
        {"days_left", s.daysLeft},
        {"total_km", s.totalKm},
        {"progress_percent", s.progressPercent},
        {"expected_km_so_far", s.expectedKmSoFar},
        {"delta_km", s.deltaKm},
        {"required_daily_pace", s.requiredDailyPace},
        {"is_completed", s.isCompleted},
        {"daily_totals", daily}
    };
}

json goalConfigToJson(const GoalConfig& cfg) {
    return json{
        {"mode", cfg.mode},
        {"cycle_start_date", cfg.anchorDate.toString()},
        {"cycle_days", cfg.cycleDays},
        {"target_km", cfg.targetKm},
        {"daily_target_km", cfg.targetKm / static_cast<double>(cfg.cycleDays)},
        {"server_today", Date::today().toString()},
        {"server_time_iso", Date::currentTimestampIso()}
    };
}

struct ServerConfig {
    std::string mode = "fixed_cycle";
    std::string cycleStartDate = Date::today().toString();
    double targetKm = 28.0;
    int cycleDays = 14;
    std::string serverHost = "127.0.0.1";
    uint16_t serverPort = 8080;
    std::string ocrHost = "127.0.0.1";
    uint16_t ocrPort = 9001;
    std::string dbPath = "data/runs.db";
    std::string csvPath = "data/runs.csv";
    std::string uploadsDir = "data/uploads";
    std::string webDir = "web";
};

ServerConfig loadConfig(const std::string& path) {
    ServerConfig cfg;
    std::ifstream in(path);
    if (!in.is_open()) return cfg;
    try {
        json j = json::parse(in);
        if (j.contains("mode")) cfg.mode = j["mode"].get<std::string>();
        if (j.contains("cycle_start_date")) cfg.cycleStartDate = j["cycle_start_date"].get<std::string>();
        if (j.contains("target_km")) cfg.targetKm = j["target_km"].get<double>();
        if (j.contains("cycle_days")) cfg.cycleDays = j["cycle_days"].get<int>();
        if (j.contains("server_host")) cfg.serverHost = j["server_host"].get<std::string>();
        if (j.contains("server_port")) cfg.serverPort = j["server_port"].get<uint16_t>();
        if (j.contains("ocr_host")) cfg.ocrHost = j["ocr_host"].get<std::string>();
        if (j.contains("ocr_port")) cfg.ocrPort = j["ocr_port"].get<uint16_t>();
        if (j.contains("db_path")) cfg.dbPath = j["db_path"].get<std::string>();
        if (j.contains("csv_path")) cfg.csvPath = j["csv_path"].get<std::string>();
        if (j.contains("uploads_dir")) cfg.uploadsDir = j["uploads_dir"].get<std::string>();
    } catch (const std::exception& ex) {
        std::cerr << "[config] Warning: failed to parse " << path << ": " << ex.what() << "\n";
    }
    return cfg;
}

void saveGoalConfigToFile(const std::string& path,
                          const ServerConfig& baseCfg,
                          const GoalConfig& goalCfg) {
    if (path.empty()) return;
    json j = {
        {"mode", goalCfg.mode},
        {"cycle_start_date", goalCfg.anchorDate.toString()},
        {"target_km", goalCfg.targetKm},
        {"cycle_days", goalCfg.cycleDays},
        {"server_host", baseCfg.serverHost},
        {"server_port", baseCfg.serverPort},
        {"ocr_host", baseCfg.ocrHost},
        {"ocr_port", baseCfg.ocrPort},
        {"db_path", baseCfg.dbPath},
        {"csv_path", baseCfg.csvPath},
        {"uploads_dir", baseCfg.uploadsDir}
    };
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("Cannot write config file: " + path);
    }
    out << std::setw(2) << j << "\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::string configPath = "config.json";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--config") {
            configPath = argv[i + 1];
        }
    }

    ServerConfig cfg = loadConfig(configPath);

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--config" && i + 1 < argc) { ++i; }
        else if (arg == "--host" && i + 1 < argc) cfg.serverHost = argv[++i];
        else if (arg == "--port" && i + 1 < argc) cfg.serverPort = static_cast<uint16_t>(std::stoi(argv[++i]));
        else if (arg == "--ocr-host" && i + 1 < argc) cfg.ocrHost = argv[++i];
        else if (arg == "--ocr-port" && i + 1 < argc) cfg.ocrPort = static_cast<uint16_t>(std::stoi(argv[++i]));
        else if (arg == "--db" && i + 1 < argc) cfg.dbPath = argv[++i];
        else if (arg == "--anchor" && i + 1 < argc) cfg.cycleStartDate = argv[++i];
        else if (arg == "--days" && i + 1 < argc) cfg.cycleDays = std::stoi(argv[++i]);
        else if (arg == "--target" && i + 1 < argc) cfg.targetKm = std::stod(argv[++i]);
        else if (arg == "--mode" && i + 1 < argc) cfg.mode = argv[++i];
        else if (arg == "--uploads-dir" && i + 1 < argc) cfg.uploadsDir = argv[++i];
        else if (arg == "--web-dir" && i + 1 < argc) cfg.webDir = argv[++i];
    }

    try {
        WinsockGuard wsa;
        SqliteRunRepository repo(cfg.dbPath);
        SqliteGpsRepository gpsRepo(cfg.dbPath);
        ImageStore imageStore(cfg.uploadsDir);

        GoalConfig initialGoal;
        initialGoal.mode = cfg.mode;
        initialGoal.anchorDate = Date::parse(cfg.cycleStartDate);
        initialGoal.targetKm = cfg.targetKm;
        initialGoal.cycleDays = cfg.cycleDays;

        FlexibleCycleRule rule(initialGoal);
        SocketOcrClient ocrClient(cfg.ocrHost, cfg.ocrPort);
        TrackerService service(repo, rule, ocrClient);
        GpsService gpsService(gpsRepo, service);
        std::mutex configFileMutex;

        HttpServer server(cfg.serverHost, cfg.serverPort, cfg.webDir);
        gServerPtr = &server;
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);

        auto computeStatsForRequest = [&](const HttpRequest& req) -> ChallengeStats {
            std::string cycleDateParam = req.getQuery("cycle_date");
            std::string dateParam = req.getQuery("date");

            if (!cycleDateParam.empty()) {
                Date cycleDate = Date::parse(cycleDateParam);
                Date asOfDate = dateParam.empty() ? Date::today() : Date::parse(dateParam);
                auto [start, end] = rule.getCycleBounds(cycleDate);
                auto runs = service.getRunsByRange(start.toString(), end.toString());
                return rule.evaluateAsOf(runs, cycleDate, asOfDate);
            }

            Date ref = dateParam.empty() ? Date::today() : Date::parse(dateParam);
            return service.getStats(ref);
        };

        server.setApiHandler([&](const HttpRequest& req) -> HttpResponse {
            try {
                // GET /api/config
                if (req.method == "GET" && req.path == "/api/config") {
                    return HttpResponse::json(200, goalConfigToJson(rule.getConfig()).dump());
                }

                // POST /api/config
                if (req.method == "POST" && req.path == "/api/config") {
                    json body = json::parse(req.bodyAsString());
                    GoalConfig updated = rule.getConfig();
                    if (body.contains("mode")) {
                        updated.mode = body["mode"].get<std::string>();
                    }
                    if (body.contains("cycle_start_date")) {
                        updated.anchorDate = Date::parse(body["cycle_start_date"].get<std::string>());
                    }
                    if (body.contains("cycle_days")) {
                        updated.cycleDays = body["cycle_days"].get<int>();
                    }
                    if (body.contains("target_km")) {
                        updated.targetKm = body["target_km"].get<double>();
                    }

                    rule.updateConfig(updated);
                    {
                        std::lock_guard<std::mutex> lock(configFileMutex);
                        saveGoalConfigToFile(configPath, cfg, updated);
                    }

                    Date today = Date::today();
                    ChallengeStats stats = service.getStats(today);
                    json out = {
                        {"config", goalConfigToJson(updated)},
                        {"stats", statsToJson(stats, updated)}
                    };
                    return HttpResponse::json(200, out.dump());
                }

                // GET /api/stats?date=YYYY-MM-DD  or  GET /api/stats?cycle_date=YYYY-MM-DD
                if (req.method == "GET" && req.path == "/api/stats") {
                    auto stats = computeStatsForRequest(req);
                    return HttpResponse::json(200, statsToJson(stats, rule.getConfig()).dump());
                }

                // GET /api/runs?date=YYYY-MM-DD  or  GET /api/runs?cycle_date=...  or  from/to
                if (req.method == "GET" && req.path == "/api/runs") {
                    std::string from = req.getQuery("from");
                    std::string to = req.getQuery("to");
                    std::vector<RunRecord> runs;
                    if (!from.empty() && !to.empty()) {
                        runs = service.getRunsByRange(from, to);
                    } else {
                        std::string dateParam = req.getQuery("cycle_date");
                        if (dateParam.empty()) dateParam = req.getQuery("date");
                        Date ref = dateParam.empty() ? Date::today() : Date::parse(dateParam);
                        runs = service.getRunsInCycle(ref);
                    }
                    json arr = json::array();
                    for (const auto& r : runs) {
                        auto gpsSess = gpsService.getSessionByRunId(r.id);
                        arr.push_back(runToJson(r, gpsSess ? gpsSess->id : ""));
                    }
                    return HttpResponse::json(200, json{{"runs", arr}}.dump());
                }

                // POST /api/extract  (raw binary image body)
                if (req.method == "POST" && req.path == "/api/extract") {
                    if (req.body.empty()) {
                        return HttpResponse::error(400, "Empty image body");
                    }
                    auto preview = service.extractFromImage(req.body);
                    std::string todayStr = Date::today().toString();
                    bool isToday = (preview.runDate == todayStr);
                    if (!preview.isDuplicate && isToday) {
                        imageStore.stagePending(preview.imageHash, req.body);
                    }
                    json out = {
                        {"run_date", preview.runDate},
                        {"distance_km", preview.distanceKm},
                        {"image_hash", preview.imageHash},
                        {"is_duplicate", preview.isDuplicate},
                        {"is_today", isToday},
                        {"server_today", todayStr}
                    };
                    return HttpResponse::json(200, out.dump());
                }

                // DELETE /api/extract/{hash}  (discard cancelled pending image)
                const std::string extractPrefix = "/api/extract/";
                if (req.method == "DELETE" && req.path.rfind(extractPrefix, 0) == 0) {
                    std::string hash = req.path.substr(extractPrefix.size());
                    bool discarded = imageStore.discardPending(hash);
                    return HttpResponse::json(200, json{{"discarded", discarded}}.dump());
                }

                // POST /api/runs  (JSON body: {run_date, distance_km, image_hash?})
                if (req.method == "POST" && req.path == "/api/runs") {
                    json body = json::parse(req.bodyAsString());
                    if (!body.contains("run_date") || !body.contains("distance_km")) {
                        return HttpResponse::error(400, "Missing required fields: run_date, distance_km");
                    }
                    std::string runDate = body["run_date"].get<std::string>();
                    double distanceKm = body["distance_km"].get<double>();
                    std::string imageHash = body.value("image_hash", "");
                    std::string pendingFile = imageHash.empty() ? "" : imageStore.findPendingFilename(imageHash);

                    RunRecord saved = service.addRun(runDate, distanceKm, imageHash, pendingFile);
                    if (!pendingFile.empty()) {
                        imageStore.commitPending(imageHash);
                    }
                    auto [start, end] = rule.getCycleBounds(Date::parse(saved.runDate));
                    auto runs = service.getRunsByRange(start.toString(), end.toString());
                    ChallengeStats stats = rule.evaluateAsOf(runs, Date::parse(saved.runDate), Date::today());
                    json out = {
                        {"run", runToJson(saved)},
                        {"stats", statsToJson(stats, rule.getConfig())}
                    };
                    return HttpResponse::json(201, out.dump());
                }

                // GET /api/runs/{id}/image  (serve saved evidence image)
                const std::string runsPrefix = "/api/runs/";
                if (req.method == "GET" && req.path.rfind(runsPrefix, 0) == 0) {
                    std::string rest = req.path.substr(runsPrefix.size());
                    const std::string imgSuffix = "/image";
                    if (rest.size() > imgSuffix.size() &&
                        rest.compare(rest.size() - imgSuffix.size(), imgSuffix.size(), imgSuffix) == 0) {
                        int64_t id = std::stoll(rest.substr(0, rest.size() - imgSuffix.size()));
                        auto existing = service.getRunById(id);
                        if (!existing || existing->imagePath.empty()) {
                            return HttpResponse::error(404, "Evidence image not found");
                        }
                        try {
                            auto [mime, imgBytes] = imageStore.readPermanent(existing->imagePath);
                            return HttpResponse::bytes(200, mime, std::move(imgBytes));
                        } catch (const std::exception&) {
                            return HttpResponse::error(404, "Evidence image file missing on disk");
                        }
                    }
                }

                // DELETE /api/runs/{id}  (permanently delete DB row + evidence image file)
                if (req.method == "DELETE" && req.path.rfind(runsPrefix, 0) == 0) {
                    std::string idStr = req.path.substr(runsPrefix.size());
                    int64_t id = std::stoll(idStr);
                    auto existing = service.getRunById(id);
                    if (!existing) {
                        return HttpResponse::error(404, "Run not found");
                    }
                    if (!service.deleteRun(id)) {
                        return HttpResponse::error(404, "Run not found");
                    }
                    bool gpsDeleted = gpsService.deleteByRunId(id);
                    bool imageDeleted = false;
                    if (!existing->imagePath.empty()) {
                        imageDeleted = imageStore.deletePermanent(existing->imagePath);
                    }
                    return HttpResponse::json(200, json{
                        {"deleted", true},
                        {"id", id},
                        {"image_deleted", imageDeleted},
                        {"gps_deleted", gpsDeleted}
                    }.dump());
                }

                // =============================================================
                // Multi-Device GPS Tracking & GPX Endpoints
                // =============================================================

                // POST /api/gps/sessions  (start a new live GPS session)
                if (req.method == "POST" && req.path == "/api/gps/sessions") {
                    std::string source = "web_gps";
                    if (!req.body.empty()) {
                        json body = json::parse(req.bodyAsString());
                        source = body.value("source", "web_gps");
                    }
                    GpsSession created = gpsService.startSession(source);
                    return HttpResponse::json(201, json{{"session", gpsSessionToJson(created)}}.dump());
                }

                // GET /api/gps/sessions/active
                if (req.method == "GET" && req.path == "/api/gps/sessions/active") {
                    auto detail = gpsService.getActiveSessionWithPoints();
                    if (!detail.has_value()) {
                        return HttpResponse::json(200, json{{"active", false}}.dump());
                    }
                    json out = gpsDetailToJson(*detail);
                    out["active"] = true;
                    return HttpResponse::json(200, out.dump());
                }

                // POST /api/gps/import-gpx  (raw GPX XML body)
                if (req.method == "POST" && req.path == "/api/gps/import-gpx") {
                    GpsFinishResult res = gpsService.importGpx(req.bodyAsString());
                    auto [start, end] = rule.getCycleBounds(Date::parse(res.run.runDate));
                    auto runs = service.getRunsByRange(start.toString(), end.toString());
                    ChallengeStats stats = rule.evaluateAsOf(runs, Date::parse(res.run.runDate), Date::today());
                    json out = {
                        {"session", gpsSessionToJson(res.session)},
                        {"run", runToJson(res.run, res.session.id)},
                        {"stats", statsToJson(stats, rule.getConfig())}
                    };
                    return HttpResponse::json(201, out.dump());
                }

                // POST /api/gps/owntracks  (OwnTracks iOS/Android background webhook)
                if (req.method == "POST" && req.path == "/api/gps/owntracks") {
                    json body = json::parse(req.bodyAsString());
                    std::string type = body.value("_type", "");
                    if (type != "location") {
                        return HttpResponse::json(200, "[]");
                    }
                    GpsPoint pt = parseGpsPointJson(body);
                    if (body.contains("vel") && !body["vel"].is_null()) {
                        pt.speedMps = body["vel"].get<double>() / 3.6; // OwnTracks vel is km/h
                    }
                    gpsService.ingestExternalPoint("owntracks", pt, true);
                    return HttpResponse::json(200, "[]");
                }

                // GET or POST /api/gps/gpslogger  (GPSLogger Android background webhook)
                if ((req.method == "GET" || req.method == "POST") && req.path == "/api/gps/gpslogger") {
                    std::string latStr = req.getQuery("lat");
                    std::string lonStr = req.getQuery("lon");
                    if (latStr.empty() || lonStr.empty()) {
                        return HttpResponse::error(400, "Missing lat or lon query parameters");
                    }
                    GpsPoint pt;
                    pt.lat = std::stod(latStr);
                    pt.lon = std::stod(lonStr);
                    std::string altStr = req.getQuery("alt");
                    if (!altStr.empty()) {
                        try { pt.altitudeM = std::stod(altStr); pt.hasAltitude = true; } catch (...) {}
                    }
                    std::string accStr = req.getQuery("acc");
                    if (!accStr.empty()) {
                        try { pt.accuracyM = std::stod(accStr); } catch (...) {}
                    }
                    std::string spdStr = req.getQuery("spd");
                    if (!spdStr.empty()) {
                        try { pt.speedMps = std::stod(spdStr); } catch (...) {}
                    }
                    std::string timeStr = req.getQuery("time");
                    if (!timeStr.empty()) {
                        pt.recordedAt = timeStr;
                        pt.timestampMs = GpsTrackProcessor::parseTimestampMs(timeStr);
                    }
                    auto detail = gpsService.ingestExternalPoint("gpslogger", pt, true);
                    return HttpResponse::json(200, json{
                        {"ok", true},
                        {"session_id", detail.session.id},
                        {"distance_km", detail.session.distanceKm}
                    }.dump());
                }

                // /api/gps/sessions/{id}[/points|/pause|/resume|/finish|/gpx]
                const std::string gpsPrefix = "/api/gps/sessions/";
                if (req.path.rfind(gpsPrefix, 0) == 0) {
                    std::string rest = req.path.substr(gpsPrefix.size());
                    auto slashPos = rest.find('/');
                    std::string sessId = (slashPos == std::string::npos) ? rest : rest.substr(0, slashPos);
                    std::string subAction = (slashPos == std::string::npos) ? "" : rest.substr(slashPos);

                    if (req.method == "GET" && subAction.empty()) {
                        auto detail = gpsService.getSessionDetail(sessId);
                        if (!detail.has_value()) {
                            return HttpResponse::error(404, "GPS session not found");
                        }
                        return HttpResponse::json(200, gpsDetailToJson(*detail).dump());
                    }

                    if (req.method == "GET" && subAction == "/gpx") {
                        std::string gpxXml = gpsService.exportGpx(sessId);
                        HttpResponse resp = HttpResponse::bytes(
                            200,
                            "application/gpx+xml; charset=utf-8",
                            std::vector<uint8_t>(gpxXml.begin(), gpxXml.end()));
                        resp.headers["Content-Disposition"] =
                            "attachment; filename=\"run-" + sessId + ".gpx\"";
                        return resp;
                    }

                    if (req.method == "POST" && subAction == "/points") {
                        json body = json::parse(req.bodyAsString());
                        std::vector<GpsPoint> newPts;
                        if (body.is_array()) {
                            for (const auto& item : body) newPts.push_back(parseGpsPointJson(item));
                        } else if (body.contains("points") && body["points"].is_array()) {
                            for (const auto& item : body["points"]) newPts.push_back(parseGpsPointJson(item));
                        } else {
                            newPts.push_back(parseGpsPointJson(body));
                        }
                        auto detail = gpsService.appendPoints(sessId, std::move(newPts));
                        return HttpResponse::json(200, gpsDetailToJson(detail).dump());
                    }

                    if (req.method == "POST" && subAction == "/pause") {
                        auto sess = gpsService.pauseSession(sessId);
                        return HttpResponse::json(200, json{{"session", gpsSessionToJson(sess)}}.dump());
                    }

                    if (req.method == "POST" && subAction == "/resume") {
                        auto sess = gpsService.resumeSession(sessId);
                        return HttpResponse::json(200, json{{"session", gpsSessionToJson(sess)}}.dump());
                    }

                    if (req.method == "POST" && subAction == "/finish") {
                        GpsFinishResult res = gpsService.finishSession(sessId);
                        auto [start, end] = rule.getCycleBounds(Date::parse(res.run.runDate));
                        auto runs = service.getRunsByRange(start.toString(), end.toString());
                        ChallengeStats stats = rule.evaluateAsOf(runs, Date::parse(res.run.runDate), Date::today());
                        json out = {
                            {"session", gpsSessionToJson(res.session)},
                            {"run", runToJson(res.run, res.session.id)},
                            {"stats", statsToJson(stats, rule.getConfig())}
                        };
                        return HttpResponse::json(201, out.dump());
                    }

                    if (req.method == "DELETE" && subAction.empty()) {
                        if (!gpsService.discardSession(sessId)) {
                            return HttpResponse::error(404, "GPS session not found");
                        }
                        return HttpResponse::json(200, json{{"discarded", true}, {"id", sessId}}.dump());
                    }
                }

                return HttpResponse::error(404, "Unknown API endpoint: " + req.method + " " + req.path);
            } catch (const DuplicateImageError& ex) {
                return HttpResponse::error(409, ex.what());
            } catch (const std::invalid_argument& ex) {
                return HttpResponse::error(400, ex.what());
            } catch (const json::exception& ex) {
                return HttpResponse::error(400, std::string("Invalid JSON: ") + ex.what());
            } catch (const std::exception& ex) {
                return HttpResponse::error(500, ex.what());
            }
        });

        server.start();
    } catch (const std::exception& ex) {
        std::cerr << "[server] Fatal error: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}
