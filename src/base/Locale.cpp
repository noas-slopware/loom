#include "Locale.h"

#include "Strings.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <format>

#ifdef LOOM_OS9
#include "os9/Syscalls.h"   // timegm
#endif

namespace loom::base {

namespace {

constexpr const char *kMonthNames[] = {"January", "February", "March",     "April",   "May",      "June",
                                       "July",    "August",   "September", "October", "November", "December"};
constexpr const char *kMonthAbbrev[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr const char *kDayNames[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
constexpr const char *kDayAbbrev[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

// Days since 1970-01-01 of a valid proleptic Gregorian date (floor arithmetic, so any year works;
// Date::toJulianDay truncates for years before -4800). QDate has no year 0: -1 is 1 BCE.
int64_t daysFromCivil(const Date &d)
{
    const int64_t y = (d.year < 0 ? d.year + 1 : d.year) - (d.month <= 2 ? 1 : 0);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (d.month + (d.month > 2 ? -3 : 9)) + 2) / 5 + d.day - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// QDate::dayOfWeek(): 1 = Monday ... 7 = Sunday (1970-01-01 was a Thursday).
int dayOfWeek(const Date &d)
{
    return static_cast<int>(((daysFromCivil(d) + 3) % 7 + 7) % 7) + 1;
}

// The decimal digits of n, zero-padded to at least `width` characters, a '-' counting towards the width
// (QString::number(n).rightJustified(width, '0') as Qt's date formatter pads).
std::string padded(int64_t n, size_t width)
{
    std::string s = std::to_string(n);
    if (s.size() < width)
        s.insert(n < 0 ? 1 : 0, width - s.size(), '0');
    return s;
}

// "yyyy" for a QDate year (no year 0; BCE years negative): four digits, more with a sign.
std::string year4(int y)
{
    const int64_t a = y < 0 ? -static_cast<int64_t>(y) : y;
    std::string out = padded(a, 4);
    if (y < 0)
        out.insert(out.begin(), '-');
    else if (y > 9999)
        out.insert(out.begin(), '+');
    return out;
}

// "yy": the year modulo 100, padded to two characters (the sign counts for one).
std::string year2(int y)
{
    return padded(y % 100, 2);
}

// Qt's single-quote escapes in a format string (qt_readEscapedFormatString): at `i` there is a quote.
std::string readEscaped(std::string_view f, size_t &i)
{
    ++i;
    if (i == f.size())
        return {};
    if (f[i] == '\'') {   // "''" outside a quoted string
        ++i;
        return "'";
    }
    std::string out;
    while (i < f.size()) {
        if (f[i] == '\'') {
            if (i + 1 < f.size() && f[i + 1] == '\'') {   // "''" inside
                out += '\'';
                i += 2;
            } else {
                break;
            }
        } else {
            out += f[i++];
        }
    }
    if (i < f.size())
        ++i;
    return out;
}

// v with `precision` decimals, an exact tie rounded away from zero (Qt: 2.5 -> "3", where printf's
// round-half-even gives "2"). The exact decimal expansion of a double is finite, so the tie test is exact.
std::string fixedHalfAway(double v, int precision)
{
    std::string buf(1600, '\0');   // a double has at most 1074 fractional digits
    const int n = std::snprintf(buf.data(), buf.size(), "%.1100f", std::fabs(v));
    buf.resize(static_cast<size_t>(n));
    const size_t dot = buf.find('.');
    std::string frac = buf.substr(dot + 1);
    const size_t keep = static_cast<size_t>(std::max(precision, 0));
    const bool roundUp = frac.size() > keep && frac[keep] >= '5';   // half or more rounds away from zero
    frac.resize(keep);
    std::string digits = buf.substr(0, dot) + frac;
    if (roundUp) {
        size_t k = digits.size();
        while (k > 0 && digits[k - 1] == '9')
            digits[--k] = '0';
        if (k > 0)
            ++digits[k - 1];
        else
            digits.insert(digits.begin(), '1');
    }
    std::string out = digits.substr(0, digits.size() - keep);
    if (keep)
        out += "." + digits.substr(digits.size() - keep);
    const bool zero = out.find_first_not_of("0.") == std::string::npos;
    return (std::signbit(v) && !zero ? "-" : "") + out;
}

// QLocale::toString(double, 'f', precision) in en_US: digits grouped by thousands with ','.
std::string groupedFixed(double v, int precision)
{
    std::string s = fixedHalfAway(v, precision);
    const size_t start = s[0] == '-' ? 1 : 0;
    size_t end = s.find('.');
    if (end == std::string::npos)
        end = s.size();
    for (size_t pos = end; pos > start + 3;) {
        pos -= 3;
        s.insert(pos, ",");
    }
    return s;
}

std::string groupedInt(int64_t v)
{
    std::string s = std::to_string(v);
    const size_t start = v < 0 ? 1 : 0;
    for (size_t pos = s.size(); pos > start + 3;) {
        pos -= 3;
        s.insert(pos, ",");
    }
    return s;
}

} // namespace

// ---- DateTime ------------------------------------------------------------------------------------

DateTime DateTime::fromMSecsSinceEpoch(int64_t ms)
{
    DateTime dt;
    // Floor division: -1 ms is 23:59:59.999 of the previous second.
    int64_t secs = ms / 1000;
    int64_t rem = ms % 1000;
    if (rem < 0) {
        rem += 1000;
        --secs;
    }
    const time_t t = static_cast<time_t>(secs);
    tzset();   // the TZ of the moment, like QDateTime (tests switch zones with setenv)
    tm local{};
    if (static_cast<int64_t>(t) != secs || !localtime_r(&t, &local))
        return dt;
    const int year = local.tm_year + 1900;   // astronomical: 0 = 1 BCE
    dt.date = Date{year <= 0 ? year - 1 : year, local.tm_mon + 1, local.tm_mday};
    dt.hour = local.tm_hour;
    dt.minute = local.tm_min;
    dt.second = std::min(local.tm_sec, 59);   // a leap second reads as :59
    dt.msec = static_cast<int>(rem);
    dt.msecsSinceEpoch = ms;
#ifdef LOOM_OS9
    dt.offsetSeconds = static_cast<int>(timegm(&local) - t);   // newlib's tm has no tm_gmtoff
#else
    dt.offsetSeconds = static_cast<int>(local.tm_gmtoff);
#endif
    dt.valid = dt.date.isValid();
    return dt;
}

DateTime DateTime::currentDateTime()
{
    return fromMSecsSinceEpoch(currentMSecsSinceEpoch());
}

int64_t DateTime::daysTo(const DateTime &other) const
{
    // QDateTime::daysTo is QDate::daysTo of the two local dates: 0 when either is invalid.
    if (!date.isValid() || !other.date.isValid())
        return 0;
    return daysFromCivil(other.date) - daysFromCivil(date);
}

DateTime fromDotnetTicks(int64_t raw)
{
    const int64_t ticks = raw & ((int64_t(1) << 62) - 1);
    return DateTime::fromMSecsSinceEpoch((ticks - 621355968000000000LL) / 10000);
}

std::string dateTimeToJsonString(const DateTime &dt)
{
    // QVariant(QDateTime).toString() is toString(Qt::ISODateWithMs): "yyyy-MM-ddTHH:mm:ss.zzz" for a local
    // time (no offset). Years outside 0..9999 and an invalid QDateTime give an empty string, which
    // QJsonValue::fromVariant turns into null: "" here.
    if (!dt.valid || !dt.date.isValid() || dt.date.year < 0 || dt.date.year > 9999)
        return {};
    return std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}.{:03}", dt.date.year, dt.date.month, dt.date.day, dt.hour,
                       dt.minute, dt.second, dt.msec);
}

// ---- en_US formats -------------------------------------------------------------------------------

std::string localeDateShort(const Date &d)
{
    if (!d.isValid())
        return {};
    return std::format("{}/{}/{}", d.month, d.day, year2(d.year));
}

std::string localeTimeShort(int hour, int minute)
{
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59)
        return {};
    // CLDR en: "h:mm a" with U+202F NARROW NO-BREAK SPACE before AM / PM.
    const int h12 = hour % 12 == 0 ? 12 : hour % 12;
    return std::format("{}:{:02}\xE2\x80\xAF{}", h12, minute, hour < 12 ? "AM" : "PM");
}

std::string localeDateFormat(const Date &d, std::string_view f)
{
    if (!d.isValid())
        return {};
    std::string out;
    size_t i = 0;
    while (i < f.size()) {
        const char c = f[i];
        if (c == '\'') {
            out += readEscaped(f, i);
            continue;
        }
        size_t rep = 1;
        while (i + rep < f.size() && f[i + rep] == c)
            ++rep;
        size_t used = 0;   // how many of the repeated characters this token takes
        switch (c) {
        case 'd':
            used = std::min<size_t>(rep, 4);
            switch (used) {
            case 1: out += std::to_string(d.day); break;
            case 2: out += padded(d.day, 2); break;
            case 3: out += kDayAbbrev[dayOfWeek(d) - 1]; break;
            default: out += kDayNames[dayOfWeek(d) - 1]; break;
            }
            break;
        case 'M':
            used = std::min<size_t>(rep, 4);
            switch (used) {
            case 1: out += std::to_string(d.month); break;
            case 2: out += padded(d.month, 2); break;
            case 3: out += kMonthAbbrev[d.month - 1]; break;
            default: out += kMonthNames[d.month - 1]; break;
            }
            break;
        case 'y':
            if (rep >= 4) {
                used = 4;
                out += year4(d.year);
            } else if (rep >= 2) {
                used = 2;
                out += year2(d.year);
            } else {
                used = 1;   // a lone y is literal
                out += 'y';
            }
            break;
        default:
            used = 1;
            out += c;
            break;
        }
        i += used;
    }
    return out;
}

std::string englishMonthName(int month)
{
    return month >= 1 && month <= 12 ? kMonthNames[month - 1] : std::string();
}

std::string localeFormattedDataSize(int64_t bytes, int precision)
{
    static constexpr const char *units[] = {"bytes", "kB", "MB", "GB", "TB", "PB", "EB"};
    // QLocale::formattedDataSize: power = floor(log2(|bytes|) / 10), value = bytes / 1024^power with
    // min(precision, 3 * power) decimals; below 1 kB the plain count.
    const uint64_t mag = bytes < 0 ? 0 - static_cast<uint64_t>(bytes) : static_cast<uint64_t>(bytes);
    const int power = mag == 0 ? 0 : (63 - std::countl_zero(mag)) / 10;
    if (power == 0)
        return groupedInt(bytes) + " bytes";
    const double value = static_cast<double>(bytes) / static_cast<double>(uint64_t(1) << (10 * power));
    return groupedFixed(value, std::min(precision, 3 * power)) + " " + units[power];
}

std::string cLocaleDoubleG(double v, int precision)
{
    // QLocale::c(): no digit grouping, "inf" / "-inf" / "nan" (never "-nan"), else C's %g.
    if (std::isnan(v))
        return "nan";
    if (std::isinf(v))
        return v < 0 ? "-inf" : "inf";
    if (v == 0)
        return "0";   // -0.0 too
    // C's %g, except that an exact tie rounds away from zero (printf: to even; Qt: 2.5 -> "3", 0.125 at
    // two digits -> "0.13"), worked out on the exact decimal expansion of the double.
    const size_t p = precision < 0 ? 6 : precision == 0 ? 1 : static_cast<size_t>(precision);
    std::string buf(1600, '\0');
    const int n = std::snprintf(buf.data(), buf.size(), "%.1100f", std::fabs(v));
    buf.resize(static_cast<size_t>(n));
    const size_t dot = buf.find('.');
    const std::string all = buf.substr(0, dot) + buf.substr(dot + 1);
    const size_t first = all.find_first_not_of('0');   // v != 0, so there is one
    int exp10 = static_cast<int>(dot) - 1 - static_cast<int>(first);
    std::string digits = all.substr(first);
    const bool roundUp = digits.size() > p && digits[p] >= '5';
    digits.resize(p, '0');
    if (roundUp) {
        size_t k = p;
        while (k > 0 && digits[k - 1] == '9')
            digits[--k] = '0';
        if (k > 0) {
            ++digits[k - 1];
        } else {
            digits.insert(digits.begin(), '1');   // 9.99 -> 10.0: one more digit, one more power of ten
            digits.pop_back();
            ++exp10;
        }
    }
    std::string out = std::signbit(v) ? "-" : "";
    if (exp10 < -4 || exp10 >= static_cast<int>(p)) {
        out += digits[0];
        std::string frac = digits.substr(1);
        while (!frac.empty() && frac.back() == '0')
            frac.pop_back();
        if (!frac.empty())
            out += "." + frac;
        out += std::format("e{}{:02}", exp10 < 0 ? '-' : '+', exp10 < 0 ? -exp10 : exp10);
    } else if (exp10 >= 0) {
        out += digits.substr(0, static_cast<size_t>(exp10) + 1);
        std::string frac = digits.substr(static_cast<size_t>(exp10) + 1);
        while (!frac.empty() && frac.back() == '0')
            frac.pop_back();
        if (!frac.empty())
            out += "." + frac;
    } else {
        std::string frac = std::string(static_cast<size_t>(-exp10 - 1), '0') + digits;
        while (!frac.empty() && frac.back() == '0')
            frac.pop_back();
        out += "0." + frac;
    }
    return out;
}

} // namespace loom::base
