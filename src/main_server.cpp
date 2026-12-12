#include "core/FlexibleCycleRule.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "net/HttpServer.hpp"
#include "net/SocketOcrClient.hpp"
#include "net/WinsockGuard.hpp"
#include "storage/ImageStore.hpp"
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

json runToJson(const RunRecord& r) {
    bool hasImg = !r.imagePath.empty();
    return json{
        {"id", r.id},
        {"run_date", r.runDate},
        {"distance_km", r.distanceKm},
        {"image_hash", r.imageHash},
        {"has_image", hasImg},
        {"image_url", hasImg ? ("/api/runs/" + std::to_string(r.id) + "/image") : ""},
        {"created_at", r.createdAt}
    };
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
        ImageStore imageStore(cfg.uploadsDir);

        GoalConfig initialGoal;
        initialGoal.mode = cfg.mode;
        initialGoal.anchorDate = Date::parse(cfg.cycleStartDate);
        initialGoal.targetKm = cfg.targetKm;
        initialGoal.cycleDays = cfg.cycleDays;

        FlexibleCycleRule rule(initialGoal);
        SocketOcrClient ocrClient(cfg.ocrHost, cfg.ocrPort);
        TrackerService service(repo, rule, ocrClient);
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
                    for (const auto& r : runs) arr.push_back(runToJson(r));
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
                    bool imageDeleted = false;
                    if (!existing->imagePath.empty()) {
                        imageDeleted = imageStore.deletePermanent(existing->imagePath);
                    }
                    return HttpResponse::json(200, json{
                        {"deleted", true},
                        {"id", id},
                        {"image_deleted", imageDeleted}
                    }.dump());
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
