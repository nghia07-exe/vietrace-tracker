#include "core/BiWeeklyGoalRule.hpp"
#include "core/MockImageExtractor.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "storage/SqliteRunRepository.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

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

void testSqliteRepositoryContract() {
    const std::string dbPath = "build/test_runs_part3.db";
    std::filesystem::remove(dbPath);

    {
        const Date today = Date::today();
        const std::string todayStr = today.toString();
        SqliteRunRepository repo(dbPath);
        BiWeeklyGoalRule rule(today.addDays(-3), 28.0, 14);
        MockImageExtractor extractor(todayStr, 4.2);
        TrackerService service(repo, rule, extractor);

        // Multiple manual runs (empty imageHash -> NULL in SQLite) must succeed
        RunRecord m1 = service.addRun(today.addDays(-2).toString(), 3.0);
        RunRecord m2 = service.addRun(today.addDays(-1).toString(), 2.5);
        expectTrue(m1.id == 1 && m2.id == 2, "Multiple manual entries with empty hash succeed");

        // Screenshot run with SHA-256 hash
        std::vector<uint8_t> img = {'P', 'N', 'G', 1, 2, 3};
        auto prev = service.extractFromImage(img);
        expectTrue(!prev.isDuplicate, "New screenshot not duplicate in SQLite");
        RunRecord s1 = service.addRun(prev.runDate, prev.distanceKm, prev.imageHash,
                                      prev.imageHash + ".png");
        expectTrue(s1.id == 3, "Screenshot run saved with id 3");
        expectTrue(repo.existsByImageHash(prev.imageHash), "existsByImageHash returns true");
        auto foundS1 = service.getRunById(s1.id);
        expectTrue(foundS1.has_value() && foundS1->imagePath == prev.imageHash + ".png",
                   "findById returns persisted imagePath");

        // Duplicate hash must be rejected by TrackerService AND by SQLite UNIQUE constraint
        bool rejectedByService = false;
        try {
            service.addRun(todayStr, 5.0, prev.imageHash);
        } catch (const DuplicateImageError&) {
            rejectedByService = true;
        }
        expectTrue(rejectedByService, "TrackerService rejects duplicate hash on SQLite");

        bool rejectedByDb = false;
        try {
            RunRecord dup{0, todayStr, 5.0, prev.imageHash, "", ""};
            repo.save(dup);
        } catch (const std::runtime_error&) {
            rejectedByDb = true;
        }
        expectTrue(rejectedByDb, "SQLite UNIQUE constraint enforces duplicate image_hash rejection");

        // Date range filtering & stats calculation
        service.addRun(today.addDays(-20).toString(), 10.0); // previous cycle
        auto cycleRuns = service.getRunsInCycle(today);
        expectTrue(cycleRuns.size() == 3, "findByDateRange returns only 3 runs in current cycle");

        auto stats = service.getStats(today);
        expectTrue(std::fabs(stats.totalKm - 9.7) < 1e-6, "SQLite stats totalKm == 9.7");

        // Delete
        expectTrue(service.deleteRun(m2.id), "deleteRun deletes existing SQLite row");
        expectTrue(!service.deleteRun(m2.id), "deleteRun returns false for missing row");
        expectTrue(service.getAllRuns().size() == 3, "3 runs remain in SQLite after delete");
    }

    // Re-open database to verify persistence across sessions
    {
        SqliteRunRepository reopened(dbPath);
        expectTrue(reopened.findAll().size() == 3, "SQLite data persists after reopen");
    }

    std::filesystem::remove(dbPath);
}

} // namespace

int main() {
    try {
        testSqliteRepositoryContract();
    } catch (const std::exception& ex) {
        std::cerr << "[ERROR] Uncaught exception: " << ex.what() << "\n";
        return 1;
    }

    std::cout << "\nPart 3 Summary: " << (gTestsRun - gTestsFailed) << "/" << gTestsRun
              << " tests passed.\n";
    return gTestsFailed == 0 ? 0 : 1;
}
