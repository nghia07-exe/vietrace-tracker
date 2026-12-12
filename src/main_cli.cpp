#include "core/FlexibleCycleRule.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "net/SocketOcrClient.hpp"
#include "net/WinsockGuard.hpp"
#include "storage/SqliteRunRepository.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using namespace vietrace;
using json = nlohmann::json;

namespace {

std::string formatDmy(const std::string& iso) {
    if (iso.size() != 10) return iso;
    return iso.substr(8, 2) + "/" + iso.substr(5, 2) + "/" + iso.substr(0, 4);
}

void printUsage() {
    std::cout << "VietRace365 Running Tracker CLI (Flexible Goal & Real-Time)\n"
              << "Usage:\n"
              << "  vietrace_cli add <YYYY-MM-DD> <distance_km>\n"
              << "  vietrace_cli extract <image_path>\n"
              << "  vietrace_cli list\n"
              << "  vietrace_cli stats [YYYY-MM-DD]\n"
              << "  vietrace_cli config [--mode fixed_cycle|rolling] [--anchor YYYY-MM-DD] [--days N] [--target KM]\n"
              << "  vietrace_cli delete <id>\n"
              << "Options:\n"
              << "  --config <path>         Config JSON path (default: config.json)\n"
              << "  --mode <mode>           fixed_cycle or rolling\n"
              << "  --anchor <YYYY-MM-DD>   Cycle start anchor date\n"
              << "  --days <N>              Cycle length in days (1..366)\n"
              << "  --target <km>           Target distance in km\n"
              << "  --db <path>             SQLite DB path (default from config.json)\n"
              << "  --ocr-host <host>       OCR worker host (default: 127.0.0.1)\n"
              << "  --ocr-port <port>       OCR worker port (default: 9001)\n";
}

void printStats(const ChallengeStats& s, const GoalConfig& cfg) {
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "\n=== VietRace365 Progress (" << s.cycleDays << " days / "
              << s.targetKm << " km | " << cfg.mode << ") ===\n";
    std::cout << "Cycle        : " << formatDmy(s.cycleStart) << " -> " << formatDmy(s.cycleEnd)
              << " (Day " << s.daysPassed << "/" << s.cycleDays << ", "
              << s.daysLeft << " days left)\n";
    std::cout << "Reference    : " << formatDmy(s.referenceDate) << "\n";
    std::cout << "Completed    : " << s.totalKm << " / " << s.targetKm << " km ("
              << s.progressPercent << "%)\n";
    std::cout << "Expected now : " << s.expectedKmSoFar << " km\n";
    std::cout << "Delta        : " << (s.deltaKm >= 0 ? "+" : "") << s.deltaKm << " km ("
              << (s.deltaKm >= 0 ? "AHEAD" : "BEHIND") << ")\n";
    if (s.isCompleted) {
        std::cout << "Status       : GOAL COMPLETED!\n";
    } else {
        std::cout << "Catch-up pace: " << s.requiredDailyPace << " km/day\n";
    }
    std::cout << "\nDaily Breakdown:\n";
    for (const auto& d : s.dailyTotals) {
        int bars = static_cast<int>(d.distanceKm * 4.0);
        std::cout << "  " << formatDmy(d.date) << " | " << std::setw(6) << d.distanceKm << " km | "
                  << std::string(static_cast<size_t>(bars), '#') << '\n';
    }
    std::cout << "====================================================\n";
}

std::vector<uint8_t> readFileBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error("Cannot open file: " + path);
    }
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>());
}

} // namespace

int main(int argc, char* argv[]) {
    std::string configPath = "config.json";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--config") {
            configPath = argv[i + 1];
        }
    }

    json cfgJson = json::object();
    {
        std::ifstream in(configPath);
        if (in.is_open()) {
            try { cfgJson = json::parse(in); } catch (...) {}
        }
    }

    std::string mode = cfgJson.value("mode", "fixed_cycle");
    std::string anchorStr = cfgJson.value("cycle_start_date", Date::today().toString());
    int cycleDays = cfgJson.value("cycle_days", 14);
    double targetKm = cfgJson.value("target_km", 28.0);
    std::string dbPath = cfgJson.value("db_path", "data/runs.db");
    std::string ocrHost = cfgJson.value("ocr_host", "127.0.0.1");
    uint16_t ocrPort = static_cast<uint16_t>(cfgJson.value("ocr_port", 9001));

    bool hasGoalFlag = false;
    std::vector<std::string> positional;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--config" && i + 1 < argc) { ++i; }
        else if (arg == "--mode" && i + 1 < argc) { mode = argv[++i]; hasGoalFlag = true; }
        else if (arg == "--anchor" && i + 1 < argc) { anchorStr = argv[++i]; hasGoalFlag = true; }
        else if (arg == "--days" && i + 1 < argc) { cycleDays = std::stoi(argv[++i]); hasGoalFlag = true; }
        else if (arg == "--target" && i + 1 < argc) { targetKm = std::stod(argv[++i]); hasGoalFlag = true; }
        else if (arg == "--db" && i + 1 < argc) { dbPath = argv[++i]; }
        else if (arg == "--ocr-host" && i + 1 < argc) { ocrHost = argv[++i]; }
        else if (arg == "--ocr-port" && i + 1 < argc) { ocrPort = static_cast<uint16_t>(std::stoi(argv[++i])); }
        else { positional.push_back(arg); }
    }

    if (positional.empty()) {
        printUsage();
        return 0;
    }

    try {
        WinsockGuard wsa;
        SqliteRunRepository repo(dbPath);
        GoalConfig goalCfg{mode, Date::parse(anchorStr), targetKm, cycleDays};
        FlexibleCycleRule rule(goalCfg);
        SocketOcrClient ocrClient(ocrHost, ocrPort);
        TrackerService service(repo, rule, ocrClient);

        const std::string& cmd = positional[0];
        if (cmd == "config") {
            if (hasGoalFlag) {
                cfgJson["mode"] = goalCfg.mode;
                cfgJson["cycle_start_date"] = goalCfg.anchorDate.toString();
                cfgJson["cycle_days"] = goalCfg.cycleDays;
                cfgJson["target_km"] = goalCfg.targetKm;
                std::ofstream out(configPath, std::ios::trunc);
                out << std::setw(2) << cfgJson << "\n";
                std::cout << "Saved updated goal config to " << configPath << "\n";
            }
            std::cout << std::fixed << std::setprecision(2)
                      << "Mode       : " << goalCfg.mode << "\n"
                      << "Start Date : " << formatDmy(goalCfg.anchorDate.toString())
                      << " (" << goalCfg.anchorDate.toString() << ")\n"
                      << "Cycle Days : " << goalCfg.cycleDays << " days\n"
                      << "Target     : " << goalCfg.targetKm << " km ("
                      << (goalCfg.targetKm / goalCfg.cycleDays) << " km/day)\n";
        } else if (cmd == "add" && positional.size() >= 3) {
            double km = std::stod(positional[2]);
            RunRecord saved = service.addRun(positional[1], km);
            std::cout << "Saved run #" << saved.id << ": " << formatDmy(saved.runDate)
                      << " - " << saved.distanceKm << " km\n";
            printStats(service.getStats(Date::parse(saved.runDate)), goalCfg);
        } else if (cmd == "extract" && positional.size() >= 2) {
            auto bytes = readFileBytes(positional[1]);
            auto preview = service.extractFromImage(bytes);
            std::cout << "Extracted Date : " << formatDmy(preview.runDate)
                      << " (" << preview.runDate << ")\n"
                      << "Distance (km)  : " << preview.distanceKm << "\n"
                      << "SHA-256        : " << preview.imageHash << "\n"
                      << "Duplicate?     : " << (preview.isDuplicate ? "YES" : "NO") << "\n";
        } else if (cmd == "list") {
            auto runs = service.getAllRuns();
            std::cout << std::fixed << std::setprecision(2);
            std::cout << "ID | Date       | Distance | Created At\n";
            std::cout << "---+------------+----------+--------------------\n";
            for (const auto& r : runs) {
                std::cout << std::setw(2) << r.id << " | " << formatDmy(r.runDate) << " | "
                          << std::setw(5) << r.distanceKm << " km | " << r.createdAt << '\n';
            }
            if (runs.empty()) {
                std::cout << "(no runs recorded yet)\n";
            }
        } else if (cmd == "stats") {
            Date ref = (positional.size() >= 2) ? Date::parse(positional[1]) : Date::today();
            printStats(service.getStats(ref), goalCfg);
        } else if (cmd == "delete" && positional.size() >= 2) {
            int64_t id = std::stoll(positional[1]);
            if (service.deleteRun(id)) {
                std::cout << "Deleted run #" << id << "\n";
            } else {
                std::cout << "Run #" << id << " not found.\n";
                return 1;
            }
        } else {
            printUsage();
            return 1;
        }
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
    return 0;
}
