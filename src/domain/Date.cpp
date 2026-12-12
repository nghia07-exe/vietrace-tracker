#include "domain/Date.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace vietrace {

namespace {

bool isLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int daysInMonth(int y, int m) {
    static constexpr int kDays[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && isLeapYear(y)) return 29;
    return kDays[m];
}

int64_t floorDiv(int64_t a, int64_t b) {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) {
        --q;
    }
    return q;
}

} // namespace

Date::Date(int year, int month, int day) : year_(year), month_(month), day_(day) {
    if (!isValid(year, month, day)) {
        throw std::invalid_argument("Invalid calendar date: " + std::to_string(year) + "-" +
                                    std::to_string(month) + "-" + std::to_string(day));
    }
}

bool Date::isValid(int year, int month, int day) {
    if (year < 1900 || year > 9999) return false;
    if (month < 1 || month > 12) return false;
    int maxDay = daysInMonth(year, month);
    return day >= 1 && day <= maxDay;
}

Date Date::parse(const std::string& isoDate) {
    if (isoDate.size() != 10 || isoDate[4] != '-' || isoDate[7] != '-') {
        throw std::invalid_argument("Date must follow YYYY-MM-DD format: " + isoDate);
    }
    for (size_t i = 0; i < isoDate.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (isoDate[i] < '0' || isoDate[i] > '9') {
            throw std::invalid_argument("Date contains non-digit characters: " + isoDate);
        }
    }
    int y = std::stoi(isoDate.substr(0, 4));
    int m = std::stoi(isoDate.substr(5, 2));
    int d = std::stoi(isoDate.substr(8, 2));
    return Date(y, m, d);
}

Date Date::today() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
#if defined(_WIN32)
    localtime_s(&localTm, &t);
#else
    localtime_r(&t, &localTm);
#endif
    return Date(localTm.tm_year + 1900, localTm.tm_mon + 1, localTm.tm_mday);
}

std::string Date::currentTimestampIso() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
#if defined(_WIN32)
    localtime_s(&localTm, &t);
#else
    localtime_r(&t, &localTm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&localTm, "%Y-%m-%dT%H:%M:%S");
    return oss.str();
}

// Howard Hinnant's civil-to-days algorithm (days since 1970-01-01)
int64_t Date::toEpochDays() const {
    int64_t y = year_ - (month_ <= 2 ? 1 : 0);
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    uint64_t yoe = static_cast<uint64_t>(y - era * 400);
    uint64_t m = static_cast<uint64_t>(month_);
    uint64_t doy = (153 * (m + (m > 2 ? static_cast<uint64_t>(-3) : 9)) + 2) / 5 +
                   static_cast<uint64_t>(day_) - 1;
    uint64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

Date Date::fromEpochDays(int64_t days) {
    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint64_t doe = static_cast<uint64_t>(z - era * 146097);
    uint64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = static_cast<int64_t>(yoe) + era * 400;
    uint64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint64_t mp = (5 * doy + 2) / 153;
    uint64_t d = doy - (153 * mp + 2) / 5 + 1;
    uint64_t m = mp + (mp < 10 ? 3 : static_cast<uint64_t>(-9));
    y += (m <= 2 ? 1 : 0);
    return Date(static_cast<int>(y), static_cast<int>(m), static_cast<int>(d));
}

Date Date::addDays(int delta) const {
    return fromEpochDays(toEpochDays() + delta);
}

int64_t Date::daysBetween(const Date& other) const {
    return other.toEpochDays() - toEpochDays();
}

std::string Date::toString() const {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year_, month_, day_);
    return std::string(buf);
}

CycleWindow Date::computeCycleWindow(const Date& anchor,
                                     const Date& referenceDate,
                                     int cycleDays) {
    if (cycleDays <= 0) {
        throw std::invalid_argument("cycleDays must be positive");
    }
    int64_t diff = anchor.daysBetween(referenceDate);
    int64_t cycleIndex = floorDiv(diff, cycleDays);
    Date start = anchor.addDays(static_cast<int>(cycleIndex * cycleDays));
    Date end = start.addDays(cycleDays - 1);
    int daysPassed = static_cast<int>(start.daysBetween(referenceDate)) + 1;
    int daysLeft = cycleDays - daysPassed;

    CycleWindow window;
    window.startDate = start.toString();
    window.endDate = end.toString();
    window.cycleIndex = static_cast<int>(cycleIndex);
    window.daysPassed = daysPassed;
    window.daysLeft = daysLeft;
    return window;
}

} // namespace vietrace
