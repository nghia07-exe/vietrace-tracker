#include "core/BiWeeklyGoalRule.hpp"
#include "core/FlexibleCycleRule.hpp"
#include "core/MockImageExtractor.hpp"
#include "core/TrackerService.hpp"
#include "domain/Date.hpp"
#include "storage/CsvRunRepository.hpp"
#include "util/Sha256.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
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

void expectNear(double actual, double expected, double eps, const std::string& name) {
    expectTrue(std::fabs(actual - expected) <= eps,
               name + " (actual=" + std::to_string(actual) +
                   ", expected=" + std::to_string(expected) + ")");
}

void testDateAndCycles() {
    Date d = Date::parse("2026-12-01");
    expectTrue(d.toString() == "2026-12-01", "Date parse/toString");
    expectTrue(d.addDays(13).toString() == "2026-12-14", "Date addDays");
    expectTrue(Date::parse("2024-02-28").addDays(1).toString() == "2024-02-29", "Leap year Feb 29");
    expectTrue(!Date::isValid(2025, 2, 29), "Non-leap year rejects Feb 29");

    // Fixed 14-day cycle from anchor 2026-12-01
    CycleWindow w1 = Date::computeCycleWindow(d, Date::parse("2026-12-05"), 14);
    expectTrue(w1.startDate == "2026-12-01" && w1.endDate == "2026-12-14", "Cycle 0 bounds");
    expectTrue(w1.daysPassed == 5 && w1.daysLeft == 9 && w1.cycleIndex == 0, "Cycle 0 day counts");

    // Second cycle
    CycleWindow w2 = Date::computeCycleWindow(d, Date::parse("2026-12-15"), 14);
    expectTrue(w2.startDate == "2026-12-15" && w2.endDate == "2026-12-28", "Cycle 1 bounds");
    expectTrue(w2.daysPassed == 1 && w2.daysLeft == 13 && w2.cycleIndex == 1, "Cycle 1 day counts");

    // Previous cycle before anchor
    CycleWindow wPrev = Date::computeCycleWindow(d, Date::parse("2026-11-30"), 14);
    expectTrue(wPrev.startDate == "2026-11-17" && wPrev.endDate == "2026-11-30", "Cycle -1 bounds");
    expectTrue(wPrev.daysPassed == 14 && wPrev.daysLeft == 0 && wPrev.cycleIndex == -1, "Cycle -1 day counts");
}

void testSha256() {
    // Official NIST SHA-256 test vectors
    expectTrue(
        Sha256::hashString("") ==
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "SHA-256 empty string");
    expectTrue(
        Sha256::hashString("abc") ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "SHA-256 'abc'");
}

void testBiWeeklyGoalRule() {
    BiWeeklyGoalRule rule(Date::parse("2026-12-01"), 28.0, 14);

    // Day 5 (expected 10 km), actual 7 km => behind by -3 km, 9 days left, pace = 21/9 = 2.333...
    std::vector<RunRecord> runs = {
        {1, "2026-12-01", 3.0, "", "", ""},
        {2, "2026-12-03", 4.0, "", "", ""},
        {3, "2026-11-25", 10.0, "", "", ""} // outside cycle, must be ignored
    };
    ChallengeStats behind = rule.evaluate(runs, Date::parse("2026-12-05"));
    expectNear(behind.totalKm, 7.0, 1e-6, "BiWeekly totalKm ignores out-of-cycle runs");
    expectNear(behind.progressPercent, 25.0, 1e-6, "BiWeekly progressPercent (7/28 = 25%)");
    expectNear(behind.deltaKm, -3.0, 1e-6, "BiWeekly deltaKm (-3 km behind)");
    expectNear(behind.requiredDailyPace, 21.0 / 9.0, 1e-6, "BiWeekly requiredDailyPace");
    expectTrue(!behind.isCompleted, "BiWeekly not yet completed");
    expectTrue(behind.dailyTotals.size() == 14, "BiWeekly returns 14 daily buckets");

    // Ahead and completed
    runs.push_back({4, "2026-12-06", 22.0, "", "", ""});
    ChallengeStats done = rule.evaluate(runs, Date::parse("2026-12-06"));
    expectNear(done.totalKm, 29.0, 1e-6, "BiWeekly completed totalKm");
    expectTrue(done.isCompleted, "BiWeekly isCompleted == true");
    expectNear(done.deltaKm, 17.0, 1e-6, "BiWeekly ahead deltaKm (+17 km)");
    expectNear(done.requiredDailyPace, 0.0, 1e-6, "BiWeekly completed pace == 0");
}

void testFlexibleCycleRule() {
    // 1. Custom 7-day / 21 km goal (3 km/day)
    FlexibleCycleRule flex({ "fixed_cycle", Date::parse("2026-12-10"), 21.0, 7 });
    std::vector<RunRecord> runs = {
        {1, "2026-12-10", 4.0, "", "", ""},
        {2, "2026-12-12", 5.0, "", "", ""}
    };
    ChallengeStats s7 = flex.evaluateAsOf(runs, Date::parse("2026-12-12"), Date::parse("2026-12-12"));
    expectTrue(s7.cycleDays == 7 && s7.dailyTotals.size() == 7, "Flexible 7-day cycle has 7 daily buckets");
    expectNear(s7.totalKm, 9.0, 1e-6, "Flexible 7-day totalKm == 9.0");
    expectNear(s7.expectedKmSoFar, 9.0, 1e-6, "Flexible 7-day expected on day 3 (3 * 3km = 9km)");
    expectNear(s7.deltaKm, 0.0, 1e-6, "Flexible 7-day deltaKm == 0.0");

    // 2. Runtime update to Rolling 30-day / 90 km window
    flex.updateConfig({ "rolling", Date::parse("2026-12-01"), 90.0, 30 });
    ChallengeStats s30 = flex.evaluate(runs, Date::parse("2026-12-12"));
    expectTrue(s30.cycleStart == "2026-11-13" && s30.cycleEnd == "2026-12-12",
               "Rolling 30-day window ends on reference date");
    expectTrue(s30.cycleDays == 30 && s30.daysPassed == 30 && s30.daysLeft == 0,
               "Rolling 30-day window day counts");

    // 3. Past cycle viewed from future real-time date has daysPassed == cycleDays, daysLeft == 0
    flex.updateConfig({ "fixed_cycle", Date::parse("2026-12-01"), 28.0, 14 });
    ChallengeStats pastCycle = flex.evaluateAsOf(runs, Date::parse("2026-12-05"), Date::parse("2026-12-25"));
    expectTrue(pastCycle.daysPassed == 14 && pastCycle.daysLeft == 0,
               "Past cycle evaluated as-of future date marks all 14 days passed");
}

void testCsvRepoAndTrackerService() {
    std::string testCsv = "build/test_runs_part1.csv";
    std::filesystem::remove(testCsv);

    const Date today = Date::today();
    const std::string todayStr = today.toString();

    CsvRunRepository repo(testCsv);
    BiWeeklyGoalRule rule(today.addDays(-3), 28.0, 14);
    MockImageExtractor extractor(todayStr, 5.25);
    TrackerService service(repo, rule, extractor);

    std::vector<uint8_t> fakePng = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    auto preview1 = service.extractFromImage(fakePng);
    expectTrue(!preview1.isDuplicate, "First screenshot extract is not duplicate");
    expectTrue(preview1.runDate == todayStr, "Extracted date matches mock today");
    expectNear(preview1.distanceKm, 5.25, 1e-6, "Extracted distance matches mock");

    RunRecord saved = service.addRun(preview1.runDate, preview1.distanceKm, preview1.imageHash);
    expectTrue(saved.id == 1, "First saved run gets id 1");

    // Re-extracting same image should flag duplicate
    auto preview2 = service.extractFromImage(fakePng);
    expectTrue(preview2.isDuplicate, "Re-extracting same image flags isDuplicate");

    // Saving duplicate image hash must throw DuplicateImageError
    bool threwDuplicate = false;
    try {
        service.addRun(todayStr, 5.25, preview2.imageHash);
    } catch (const DuplicateImageError&) {
        threwDuplicate = true;
    }
    expectTrue(threwDuplicate, "TrackerService rejects duplicate image_hash");

    // Non-today OCR screenshot must be rejected
    bool threwNonTodayOcr = false;
    try {
        service.addRun(today.addDays(-2).toString(), 4.0, "non_today_ocr_hash");
    } catch (const std::invalid_argument&) {
        threwNonTodayOcr = true;
    }
    expectTrue(threwNonTodayOcr, "TrackerService rejects non-today OCR screenshot");

    // Multiple runs on the same day accumulate cleanly
    RunRecord sameDayA = service.addRun(todayStr, 2.10);
    RunRecord sameDayB = service.addRun(todayStr, 1.40);
    auto cycleStats = service.getStats(today);
    expectNear(cycleStats.totalKm, 5.25 + 2.10 + 1.40, 1e-6,
               "Multiple runs on same day accumulate in cycle totalKm");
    double todayTotal = 0.0;
    for (const auto& d : cycleStats.dailyTotals) {
        if (d.date == todayStr) todayTotal = d.distanceKm;
    }
    expectNear(todayTotal, 5.25 + 2.10 + 1.40, 1e-6,
               "Multiple runs on today accumulate into single daily bucket");

    // Future dates must be rejected
    bool threwFuture = false;
    try {
        service.addRun(today.addDays(1).toString(), 3.0);
    } catch (const std::invalid_argument&) {
        threwFuture = true;
    }
    expectTrue(threwFuture, "TrackerService rejects future run_date (> today)");

    // Delete & verify
    expectTrue(service.deleteRun(sameDayA.id), "deleteRun succeeds for sameDayA");
    expectTrue(service.deleteRun(sameDayB.id), "deleteRun succeeds for sameDayB");
    expectTrue(service.deleteRun(saved.id), "deleteRun succeeds for existing id");
    expectTrue(!service.deleteRun(saved.id), "deleteRun returns false for already deleted id");
    expectTrue(service.getAllRuns().empty(), "Repository is empty after deletion");

    std::filesystem::remove(testCsv);
}

} // namespace

int main() {
    testDateAndCycles();
    testSha256();
    testBiWeeklyGoalRule();
    testFlexibleCycleRule();
    testCsvRepoAndTrackerService();

    std::cout << "\nPart 1 Summary: " << (gTestsRun - gTestsFailed) << "/" << gTestsRun
              << " tests passed.\n";
    return gTestsFailed == 0 ? 0 : 1;
}
