#include "core/BiWeeklyGoalRule.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace vietrace {

BiWeeklyGoalRule::BiWeeklyGoalRule(Date anchorDate, double targetKm, int cycleDays)
    : anchorDate_(anchorDate), targetKm_(targetKm), cycleDays_(cycleDays) {
    if (targetKm_ <= 0.0) {
        throw std::invalid_argument("targetKm must be positive");
    }
    if (cycleDays_ <= 0) {
        throw std::invalid_argument("cycleDays must be positive");
    }
}

std::pair<Date, Date> BiWeeklyGoalRule::getCycleBounds(const Date& referenceDate) const {
    CycleWindow window = Date::computeCycleWindow(anchorDate_, referenceDate, cycleDays_);
    return {Date::parse(window.startDate), Date::parse(window.endDate)};
}

ChallengeStats BiWeeklyGoalRule::evaluate(const std::vector<RunRecord>& runs,
                                          const Date& referenceDate) const {
    CycleWindow window = Date::computeCycleWindow(anchorDate_, referenceDate, cycleDays_);
    Date startDate = Date::parse(window.startDate);
    Date endDate = Date::parse(window.endDate);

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
    stats.cycleStart = window.startDate;
    stats.cycleEnd = window.endDate;
    stats.referenceDate = referenceDate.toString();
    stats.cycleIndex = window.cycleIndex;
    stats.targetKm = targetKm_;
    stats.cycleDays = cycleDays_;
    stats.daysPassed = window.daysPassed;
    stats.daysLeft = window.daysLeft;
    stats.totalKm = totalKm;
    stats.progressPercent = (totalKm / targetKm_) * 100.0;

    double dailyTarget = targetKm_ / static_cast<double>(cycleDays_);
    stats.expectedKmSoFar = static_cast<double>(window.daysPassed) * dailyTarget;
    stats.deltaKm = totalKm - stats.expectedKmSoFar;
    stats.isCompleted = (totalKm >= targetKm_);

    if (!stats.isCompleted && window.daysLeft > 0) {
        stats.requiredDailyPace = (targetKm_ - totalKm) / static_cast<double>(window.daysLeft);
    } else if (!stats.isCompleted && window.daysLeft == 0) {
        stats.requiredDailyPace = targetKm_ - totalKm;
    } else {
        stats.requiredDailyPace = 0.0;
    }

    stats.dailyTotals.reserve(static_cast<size_t>(cycleDays_));
    for (int i = 0; i < cycleDays_; ++i) {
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
