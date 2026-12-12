#pragma once

#include <cstdint>
#include <string>

namespace vietrace {

struct CycleWindow {
    std::string startDate;
    std::string endDate;
    int cycleIndex = 0;
    int daysPassed = 0;
    int daysLeft = 0;
};

class Date {
public:
    Date() = default;
    Date(int year, int month, int day);

    static Date parse(const std::string& isoDate);
    static bool isValid(int year, int month, int day);
    static Date today();
    static Date fromEpochDays(int64_t days);
    static std::string currentTimestampIso();

    int year() const { return year_; }
    int month() const { return month_; }
    int day() const { return day_; }

    int64_t toEpochDays() const;
    Date addDays(int delta) const;
    int64_t daysBetween(const Date& other) const;
    std::string toString() const;

    static CycleWindow computeCycleWindow(const Date& anchor,
                                          const Date& referenceDate,
                                          int cycleDays = 14);

    bool operator==(const Date& other) const {
        return year_ == other.year_ && month_ == other.month_ && day_ == other.day_;
    }
    bool operator!=(const Date& other) const { return !(*this == other); }
    bool operator<(const Date& other) const { return toEpochDays() < other.toEpochDays(); }
    bool operator<=(const Date& other) const { return toEpochDays() <= other.toEpochDays(); }
    bool operator>(const Date& other) const { return toEpochDays() > other.toEpochDays(); }
    bool operator>=(const Date& other) const { return toEpochDays() >= other.toEpochDays(); }

private:
    int year_ = 1970;
    int month_ = 1;
    int day_ = 1;
};

} // namespace vietrace
