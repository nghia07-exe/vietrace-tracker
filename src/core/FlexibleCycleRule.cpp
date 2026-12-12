#include "core/FlexibleCycleRule.hpp"

#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace vietrace {

FlexibleCycleRule::FlexibleCycleRule(GoalConfig config) {
    validateConfig(config);
    config_ = std::move(config);
}

void FlexibleCycleRule::validateConfig(const GoalConfig& config) {
    if (config.mode != "fixed_cycle" && config.mode != "rolling") {
        throw std::invalid_argument("mode must be 'fixed_cycle' or 'rolling'");
    }
    if (!std::isfinite(config.targetKm) || config.targetKm <= 0.0 || config.targetKm > 10000.0) {
        throw std::invalid_argument("target_km must be between 0.01 and 10000");
    }
    if (config.cycleDays < 1 || config.cycleDays > 366) {
        throw std::invalid_argument("cycle_days must be between 1 and 366");
    }
}

GoalConfig FlexibleCycleRule::getConfig() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

void FlexibleCycleRule::updateConfig(const GoalConfig& config) {
    validateConfig(config);
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
}

std::pair<Date, Date> FlexibleCycleRule::getCycleBounds(const Date& referenceDate) const {
    GoalConfig cfg = getConfig();
    if (cfg.mode == "rolling") {
        Date start = referenceDate.addDays(-(cfg.cycleDays - 1));
        return {start, referenceDate};
    }
    CycleWindow window = Date::computeCycleWindow(cfg.anchorDate, referenceDate, cfg.cycleDays);
    return {Date::parse(window.startDate), Date::parse(window.endDate)};
}

ChallengeStats FlexibleCycleRule::evaluate(const std::vector<RunRecord>& runs,
                                           const Date& referenceDate) const {
    return evaluateAsOf(runs, referenceDate, referenceDate);
}

ChallengeStats FlexibleCycleRule::evaluateAsOf(const std::vector<RunRecord>& runs,
                                               const Date& cycleDate,
                                               const Date& asOfDate) const {
    GoalConfig cfg = getConfig();

    Date startDate;
    Date endDate;
    int cycleIndex = 0;
    int daysPassed = 0;
    int daysLeft = 0;

    if (cfg.mode == "rolling") {
        endDate = cycleDate;
        startDate = cycleDate.addDays(-(cfg.cycleDays - 1));
        cycleIndex = 0;
        if (asOfDate < startDate) {
            daysPassed = 0;
            daysLeft = cfg.cycleDays;
        } else if (asOfDate >= endDate) {
            daysPassed = cfg.cycleDays;
            daysLeft = 0;
        } else {
            daysPassed = static_cast<int>(startDate.daysBetween(asOfDate)) + 1;
            daysLeft = cfg.cycleDays - daysPassed;
        }
    } else {
        CycleWindow window = Date::computeCycleWindow(cfg.anchorDate, cycleDate, cfg.cycleDays);
        startDate = Date::parse(window.startDate);
        endDate = Date::parse(window.endDate);
        cycleIndex = window.cycleIndex;

        if (asOfDate < startDate) {
            daysPassed = 0;
            daysLeft = cfg.cycleDays;
        } else if (asOfDate > endDate) {
            daysPassed = cfg.cycleDays;
            daysLeft = 0;
        } else {
            daysPassed = static_cast<int>(startDate.daysBetween(asOfDate)) + 1;
            daysLeft = cfg.cycleDays - daysPassed;
        }
    }

    std::unordered_map<std::string, double> dailyMap;
    double totalKm = 0.0;
    for (const auto& run : runs) {
        Date runDate = Date::parse(run.runDate);
        if (runDate >= startDate && runDate <= endDate) {
            totalKm += run.distanceKm;
            dailyMap[run.runDate] += run.distanceKm;
        }
    }

    ChallengeStats stats;
    stats.cycleStart = startDate.toString();
    stats.cycleEnd = endDate.toString();
    stats.referenceDate = asOfDate.toString();
    stats.cycleIndex = cycleIndex;
    stats.targetKm = cfg.targetKm;
    stats.cycleDays = cfg.cycleDays;
    stats.daysPassed = daysPassed;
    stats.daysLeft = daysLeft;
    stats.totalKm = totalKm;
    stats.progressPercent = (totalKm / cfg.targetKm) * 100.0;

    double dailyTarget = cfg.targetKm / static_cast<double>(cfg.cycleDays);
    stats.expectedKmSoFar = static_cast<double>(daysPassed) * dailyTarget;
    stats.deltaKm = totalKm - stats.expectedKmSoFar;
    stats.isCompleted = (totalKm >= cfg.targetKm);

    if (!stats.isCompleted && daysLeft > 0) {
        stats.requiredDailyPace = (cfg.targetKm - totalKm) / static_cast<double>(daysLeft);
    } else if (!stats.isCompleted && daysLeft == 0) {
        stats.requiredDailyPace = cfg.targetKm - totalKm;
    } else {
        stats.requiredDailyPace = 0.0;
    }

    stats.dailyTotals.reserve(static_cast<size_t>(cfg.cycleDays));
    for (int i = 0; i < cfg.cycleDays; ++i) {
        std::string dayStr = startDate.addDays(i).toString();
        double km = 0.0;
        auto it = dailyMap.find(dayStr);
        if (it != dailyMap.end()) {
            km = it->second;
        }
        stats.dailyTotals.push_back({dayStr, km});
    }

    return stats;
}

} // namespace vietrace
