#pragma once

#include "domain/ChallengeStats.hpp"
#include "domain/Date.hpp"
#include "domain/RunRecord.hpp"

#include <utility>
#include <vector>

namespace vietrace {

class IChallengeRule {
public:
    virtual ~IChallengeRule() = default;

    virtual std::pair<Date, Date> getCycleBounds(const Date& referenceDate) const = 0;

    virtual ChallengeStats evaluate(const std::vector<RunRecord>& runs,
                                    const Date& referenceDate) const = 0;
};

} // namespace vietrace
