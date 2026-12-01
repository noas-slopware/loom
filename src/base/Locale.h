// Dates, times and sizes the way the Qt daemon wrote them through QDateTime and QLocale().
//
// loomd ran under the user's locale (QLocale() = the system locale, from LANG / LC_*). Qt takes its
// formats from CLDR, not from glibc, so these functions carry the CLDR data themselves. The locale
// is en_US (what Qt picks for en_US.UTF-8, and for C / POSIX, whose CLDR formats loomd's texts
// match): any other LANG gets the en_US texts. Each function names the Qt call it replaces.
#pragma once

#include "System.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace loom::base {

// A local date and time (QDateTime with Qt::LocalTime), from the TZ / localtime() rules.
struct DateTime {
    Date date;
    int hour = 0, minute = 0, second = 0, msec = 0;
    int64_t msecsSinceEpoch = 0;
    int offsetSeconds = 0;   // local offset from UTC at that instant
    bool valid = false;

    // QDateTime::fromMSecsSinceEpoch(ms) (local time).
    static DateTime fromMSecsSinceEpoch(int64_t ms);
    // QDateTime::currentDateTime().
    static DateTime currentDateTime();
    // QDateTime::daysTo(other): calendar days from this local date to other's.
    int64_t daysTo(const DateTime &other) const;
    // QDateTime::addSecs.
    DateTime addSecs(int64_t s) const { return fromMSecsSinceEpoch(msecsSinceEpoch + s * 1000); }
    bool isValid() const { return valid; }
};

// .NET DateTime ticks (with the Kind bits in the top two) -> local DateTime, the way LiveSource's
// fromTicks did it: QDateTime::fromMSecsSinceEpoch((ticks - 621355968000000000) / 10000) after
// masking the kind bits.
DateTime fromDotnetTicks(int64_t raw);

// QVariant(QDateTime).toString() / QJsonValue::fromVariant(QDateTime): what a QDateTime prop became
// on the wire (Qt::ISODateWithMs of a local time, no offset): "2025-12-01T22:05:00.123". "" (a JSON
// null on the wire) for an invalid DateTime and for years outside 0..9999.
std::string dateTimeToJsonString(const DateTime &dt);

// QLocale().toString(date, QLocale::ShortFormat): "12/1/26" (en_US "M/d/yy").
std::string localeDateShort(const Date &d);
// QLocale().toString(time, QLocale::ShortFormat): en_US CLDR "h:mm a" with U+202F NARROW NO-BREAK
// SPACE before AM/PM, as Qt prints it (LiveSource replaces it with a plain space). "" for an hour
// or minute outside 0..23 / 0..59.
std::string localeTimeShort(int hour, int minute);
// QLocale().toString(date, pattern): d, dd, ddd, dddd, M, MM, MMM, MMMM, yy, yyyy, 'quoted' text and
// literal characters, as Qt reads them (runs longer than a token split: "ddddd" is dddd + d, "yyy" is
// yy + a literal y); English month and day names; "" for an invalid date.
std::string localeDateFormat(const Date &d, std::string_view pattern);
// QLocale(QLocale::English).monthName(m) ("January" ... "December"), "" outside 1..12.
std::string englishMonthName(int month);
// QLocale().formattedDataSize(bytes, precision, QLocale::DataSizeTraditionalFormat):
// "512 bytes", "1.5 MB" (powers of 1024, SI-looking unit names). Digits grouped with "," ("1,023
// bytes", "1,024.0 kB"), at most 3 decimals per power of 1024, an exact .5 rounded away from zero.
std::string localeFormattedDataSize(int64_t bytes, int precision = 2);
// QLocale::c().toString(v, 'g', precision): C's %g with an exact tie rounded away from zero, "0" for
// -0.0, "nan", "inf" / "-inf".
std::string cLocaleDoubleG(double v, int precision);

} // namespace loom::base
