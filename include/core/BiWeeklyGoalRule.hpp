#pragma once

#include "core/IChallengeRule.hpp"

namespace vietrace {

class BiWeeklyGoalRule : public IChallengeRule {
public:
    explicit BiWeeklyGoalRule(Date anchorDate, double targetKm = 28.0, int cycleDays = 14);

    std::pair<Date, Date> getCycleBounds(const Date& referenceDate) const override;

    ChallengeStats evaluate(const std::vector<RunRecord>& runs,
                            const Date& referenceDate) const override;

    const Date& anchorDate() const { return anchorDate_; }
    double targetKm() const { return targetKm_; }
    int cycleDays() const { return cycleDays_; }

private:
    Date anchorDate_;
    double targetKm_;
    int cycleDays_;
};

} // namespace vietrace
