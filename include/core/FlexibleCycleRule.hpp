#pragma once

#include "core/IChallengeRule.hpp"

#include <mutex>
#include <string>

namespace vietrace {

struct GoalConfig {
    std::string mode = "fixed_cycle"; // "fixed_cycle" or "rolling"
    Date anchorDate = Date(2026, 12, 1);
    double targetKm = 28.0;
    int cycleDays = 14;
};

class FlexibleCycleRule : public IChallengeRule {
public:
    explicit FlexibleCycleRule(GoalConfig config);

    GoalConfig getConfig() const;
    void updateConfig(const GoalConfig& config);

    std::pair<Date, Date> getCycleBounds(const Date& referenceDate) const override;

    ChallengeStats evaluate(const std::vector<RunRecord>& runs,
                            const Date& referenceDate) const override;

    // Evaluate the cycle containing `cycleDate`, calculating daysPassed/daysLeft against `asOfDate`
    ChallengeStats evaluateAsOf(const std::vector<RunRecord>& runs,
                                const Date& cycleDate,
                                const Date& asOfDate) const;

    static void validateConfig(const GoalConfig& config);

private:
    mutable std::mutex mutex_;
    GoalConfig config_;
};

} // namespace vietrace
