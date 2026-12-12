#pragma once

#include <string>
#include <vector>

namespace vietrace {

struct DailyTotal {
    std::string date;
    double distanceKm = 0.0;
};

struct ChallengeStats {
    std::string cycleStart;
    std::string cycleEnd;
    std::string referenceDate;
    int cycleIndex = 0;
    double targetKm = 28.0;
    int cycleDays = 14;
    int daysPassed = 0;
    int daysLeft = 0;
    double totalKm = 0.0;
    double progressPercent = 0.0;
    double expectedKmSoFar = 0.0;
    double deltaKm = 0.0;             // > 0 ahead, < 0 behind
    double requiredDailyPace = 0.0;   // km/day needed for remaining days
    bool isCompleted = false;
    std::vector<DailyTotal> dailyTotals;
};

} // namespace vietrace
