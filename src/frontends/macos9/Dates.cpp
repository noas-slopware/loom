#include "Dates.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include <ctime>
#include <format>

namespace loom::macos9 {

std::string dayText(const std::string &iso)
{
    const base::Date d = base::Date::fromIsoString(std::string_view(iso).substr(0, 10));
    return d.isValid() ? base::englishMonthName(d.month) + " " + std::to_string(d.day) : std::string();
}

std::string dateText(const std::string &iso)
{
    const base::Date d = base::Date::fromIsoString(std::string_view(iso).substr(0, 10));
    return d.isValid() ? std::format("{} {} {}", d.day, base::englishMonthName(d.month), d.year) : iso;
}

std::string dayAndTime(double ms)
{
    const std::time_t at = std::time_t(ms / 1000);
    const std::tm *t = std::localtime(&at);
    if (!t || ms <= 0)
        return {};
    return std::format("{} {} {}, {}:{:02} {}", t->tm_mday, base::englishMonthName(t->tm_mon + 1), t->tm_year + 1900, t->tm_hour % 12 ? t->tm_hour % 12 : 12, t->tm_min, t->tm_hour < 12 ? "AM" : "PM");
}

std::string agoText(const std::string &iso)
{
    const base::Date d = base::Date::fromIsoString(std::string_view(iso).substr(0, 10));
    if (!d.isValid() || iso.size() < 19)
        return {};
    const auto two = [&](size_t at) { return base::parseInt32(iso.substr(at, 2)).value_or(0); };
    std::tm t{};
    t.tm_year = d.year - 1900, t.tm_mon = d.month - 1, t.tm_mday = d.day;
    t.tm_hour = two(11), t.tm_min = two(14), t.tm_sec = two(17), t.tm_isdst = -1;
    const int64_t epochDay = base::Date{1970, 1, 1}.toJulianDay();
    const int64_t at = iso.ends_with('Z') ? (d.toJulianDay() - epochDay) * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec : int64_t(std::mktime(&t));
    const int64_t minutes = (base::currentMSecsSinceEpoch() / 1000 - at) / 60, hours = minutes / 60, days = hours / 24;
    const auto ago = [](int64_t n, const char *unit) { return std::format("{} {}{} ago", n, unit, n == 1 ? "" : "s"); };
    if (minutes > -60) {   // else this Mac's clock is wrong, as with an empty battery, and the date says more
        if (minutes < 1)
            return "Just now";
        if (minutes < 60)
            return ago(minutes, "minute");
        if (hours < 24)
            return ago(hours, "hour");
        if (days < 7)
            return ago(days, "day");
    }
    return base::localeDateFormat(d, d.year == base::Date::currentDate().year ? "MMM d" : "MMM d, yyyy");
}

} // namespace loom::macos9
