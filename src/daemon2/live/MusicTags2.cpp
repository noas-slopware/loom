// Port of Roon's MusicTags; see MusicTags2.h. Source: client RoonApp/Roon/MusicTags.cs (+ MusicTagsSettings.cs,
// MusicTagsUtils.cs, MusicTagDelimiters.cs, Extensions.cs GetValues/AddNoDups) and server Base/MultiDictionary.cs,
// Base/CheapSet.cs, Roon.Primitives/NullDateValue.cs, Sooid.cs.
#include "daemon2/live/MusicTags2.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <initializer_list>
#include <limits>
#include <regex>
#include <string_view>

namespace loom::daemon2::media {

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Text helpers. The C# works on UTF-16 strings; here text is UTF-8 and the helpers below do the Unicode-aware parts that
// matter (Trim / IsWhiteSpace). ToUpper/ToLowerInvariant are ASCII-only: non-ASCII letters are left alone, which only
// differs from .NET for keys/values that contain non-ASCII letters (none of the keys MusicTags compares against has any,
// except the "(c)" sign in "(c)WRK", which has no case).
// ---------------------------------------------------------------------------------------------------------------------

std::string upperAscii(std::string s) {
    for (char &c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return s;
}

std::string lowerAscii(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// char.IsWhiteSpace / string.Trim whitespace set.
bool isWsCp(char32_t c) {
    return (c >= 9 && c <= 13) || c == 32 || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
           c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

// Decodes the UTF-8 sequence at s[i]; len = bytes consumed (1 for an invalid byte, which decodes as itself).
char32_t decodeCp(std::string_view s, size_t i, size_t &len) {
    const auto b0 = static_cast<unsigned char>(s[i]);
    len = 1;
    if (b0 < 0x80) return b0;
    size_t need = 0;
    char32_t cp = 0;
    if ((b0 & 0xE0) == 0xC0) { need = 1; cp = b0 & 0x1F; }
    else if ((b0 & 0xF0) == 0xE0) { need = 2; cp = b0 & 0x0F; }
    else if ((b0 & 0xF8) == 0xF0) { need = 3; cp = b0 & 0x07; }
    else return b0;
    if (i + need >= s.size()) return b0;
    for (size_t k = 1; k <= need; ++k) {
        const auto b = static_cast<unsigned char>(s[i + k]);
        if ((b & 0xC0) != 0x80) return b0;
        cp = (cp << 6) | (b & 0x3F);
    }
    len = need + 1;
    return cp;
}

std::string trim(std::string_view s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e) {
        size_t len = 0;
        const char32_t cp = decodeCp(s, b, len);
        if (!isWsCp(cp)) break;
        b += len;
    }
    while (e > b) {
        size_t j = e - 1;
        while (j > b && (static_cast<unsigned char>(s[j]) & 0xC0) == 0x80) --j;
        size_t len = 0;
        const char32_t cp = decodeCp(s, j, len);
        if (j + len != e || !isWsCp(cp)) break;
        e = j;
    }
    return std::string(s.substr(b, e - b));
}

bool isNullOrWhiteSpace(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        size_t len = 0;
        if (!isWsCp(decodeCp(s, i, len))) return false;
        i += len;
    }
    return true;
}

// string.Split(string[] separators, RemoveEmptyEntries or None): at each position the first separator (in array order)
// that matches wins.
std::vector<std::string> splitAny(const std::string &s, const std::vector<std::string> &seps, bool removeEmpty) {
    std::vector<std::string> out;
    size_t start = 0;
    size_t i = 0;
    while (i < s.size()) {
        size_t hit = 0;
        for (const auto &sep : seps) {
            if (!sep.empty() && s.compare(i, sep.size(), sep) == 0) {
                hit = sep.size();
                break;
            }
        }
        if (hit == 0) {
            ++i;
            continue;
        }
        if (!removeEmpty || i > start) out.push_back(s.substr(start, i - start));
        i += hit;
        start = i;
    }
    if (!removeEmpty || s.size() > start) out.push_back(s.substr(start));
    return out;
}

std::vector<std::string> splitChars(const std::string &s, const std::string &chars, bool removeEmpty) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (chars.find(s[i]) == std::string::npos) continue;
        if (!removeEmpty || i > start) out.push_back(s.substr(start, i - start));
        start = i + 1;
    }
    if (!removeEmpty || s.size() > start) out.push_back(s.substr(start));
    return out;
}

bool endsWithOrdinal(const std::string &s, const char *suffix) {
    const std::string_view sv(suffix);
    return s.size() >= sv.size() && s.compare(s.size() - sv.size(), sv.size(), sv) == 0;
}

bool containsIgnoreCase(const std::string &s, const char *other) {  // Contains(other, OrdinalIgnoreCase), ASCII fold
    return lowerAscii(s).find(lowerAscii(other)) != std::string::npos;
}

std::string join(const std::vector<std::string> &v, const char *sep) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += sep;
        out += v[i];
    }
    return out;
}

// UTF-8 <-> UTF-16, for the few places where C# indexes by UTF-16 code unit (TXXX, file name digits).
std::u16string toU16(std::string_view s) {
    std::u16string out;
    size_t i = 0;
    while (i < s.size()) {
        size_t len = 0;
        const char32_t cp = decodeCp(s, i, len);
        i += len;
        if (cp >= 0x10000) {
            const char32_t v = cp - 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (v >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + (v & 0x3FF)));
        } else {
            out.push_back(static_cast<char16_t>(cp));
        }
    }
    return out;
}

std::string toU8(std::u16string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        char32_t cp = s[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            ++i;
        }
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

bool isDigit16(char16_t c) { return c >= u'0' && c <= u'9'; }  // char.IsDigit; ASCII only (other Nd digits fail int.Parse anyway)

// ---------------------------------------------------------------------------------------------------------------------
// Number parsing. int.Parse / int.TryParse(NumberStyles.Number|Integer, InvariantCulture) and double.TryParse(Number).
// ---------------------------------------------------------------------------------------------------------------------

struct NumScan {
    bool neg = false;
    std::string ip;  // integer digits
    std::string fp;  // fraction digits
};

// numberStyle = NumberStyles.Number (leading/trailing white, leading/trailing sign, thousands ",", decimal "."); otherwise
// NumberStyles.Integer (leading/trailing white, leading sign). Trailing NUL characters are tolerated like .NET does.
bool scanNumber(std::string_view s, bool numberStyle, NumScan &r) {
    size_t i = 0;
    const size_t n = s.size();
    auto isw = [](char c) { return (c >= 9 && c <= 13) || c == ' '; };
    while (i < n && isw(s[i])) ++i;
    bool signSeen = false;
    if (i < n && (s[i] == '+' || s[i] == '-')) {
        signSeen = true;
        r.neg = s[i] == '-';
        ++i;
    }
    bool dec = false;
    while (i < n) {
        const char c = s[i];
        if (c >= '0' && c <= '9') {
            (dec ? r.fp : r.ip).push_back(c);
            ++i;
        } else if (numberStyle && c == ',' && !dec && !r.ip.empty()) {
            ++i;
        } else if (numberStyle && c == '.' && !dec) {
            dec = true;
            ++i;
        } else {
            break;
        }
    }
    if (r.ip.empty() && r.fp.empty()) return false;
    while (i < n && isw(s[i])) ++i;
    if (numberStyle && !signSeen && i < n && (s[i] == '+' || s[i] == '-')) {
        r.neg = s[i] == '-';
        ++i;
        while (i < n && isw(s[i])) ++i;
    }
    while (i < n && s[i] == '\0') ++i;
    return i == n;
}

// Parses into an integer type of range [lo, hi]. Fraction digits must all be zero.
bool parseIntegral(std::string_view s, bool numberStyle, int64_t lo, int64_t hi, int64_t &out) {
    NumScan r;
    if (!scanNumber(s, numberStyle, r)) return false;
    for (char c : r.fp) {
        if (c != '0') return false;
    }
    unsigned long long mag = 0;
    for (char c : r.ip) {
        const unsigned d = static_cast<unsigned>(c - '0');
        if (mag > (std::numeric_limits<unsigned long long>::max() - d) / 10) return false;
        mag = mag * 10 + d;
    }
    if (r.neg) {
        if (mag > static_cast<unsigned long long>(-(lo + 1)) + 1ULL) return false;
        out = (mag == 0) ? 0 : -static_cast<int64_t>(mag - 1) - 1;
    } else {
        if (mag > static_cast<unsigned long long>(hi)) return false;
        out = static_cast<int64_t>(mag);
    }
    return true;
}

// int.Parse(s) / int.TryParse(s, out) (current culture, NumberStyles.Integer; invariant here).
std::optional<int> parseIntInteger(std::string_view s) {
    int64_t v = 0;
    if (!parseIntegral(s, false, std::numeric_limits<int>::min(), std::numeric_limits<int>::max(), v)) return std::nullopt;
    return static_cast<int>(v);
}

// int.TryParse(s, NumberStyles.Number, InvariantCulture, out) == Utils.TryParseInt.
std::optional<int> parseIntNumber(std::string_view s) {
    int64_t v = 0;
    if (!parseIntegral(s, true, std::numeric_limits<int>::min(), std::numeric_limits<int>::max(), v)) return std::nullopt;
    return static_cast<int>(v);
}

// long.Parse(s, NumberStyles.Number, InvariantCulture) == Utils.ParseLong.
std::optional<int64_t> parseLongNumber(std::string_view s) {
    int64_t v = 0;
    if (!parseIntegral(s, true, std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max(), v)) return std::nullopt;
    return v;
}

// double.TryParse(s, NumberStyles.Number, InvariantCulture, out): no exponent; "NaN"/"Infinity" symbols are accepted.
std::optional<double> parseDoubleNumber(std::string_view s) {
    {
        const std::string t = lowerAscii(trim(s));
        if (t == "nan") return std::numeric_limits<double>::quiet_NaN();
        if (t == "infinity" || t == "+infinity") return std::numeric_limits<double>::infinity();
        if (t == "-infinity") return -std::numeric_limits<double>::infinity();
    }
    NumScan r;
    if (!scanNumber(s, true, r)) return std::nullopt;
    std::string text = r.ip.empty() ? "0" : r.ip;
    if (!r.fp.empty()) text += "." + r.fp;
    double v = 0;
    const auto res = std::from_chars(text.data(), text.data() + text.size(), v);
    if (res.ec == std::errc::result_out_of_range) {
        const bool big = r.ip.find_first_not_of('0') != std::string::npos;
        v = big ? std::numeric_limits<double>::infinity() : 0.0;
    } else if (res.ec != std::errc()) {
        return std::nullopt;
    }
    return r.neg ? -v : v;
}

// ---------------------------------------------------------------------------------------------------------------------
// DateTime support: civil <-> ticks, local time zone offset, and a DateTime.TryParse subset.
// ---------------------------------------------------------------------------------------------------------------------

constexpr int64_t kTicksPerSecond = 10000000LL;
constexpr int64_t kTicksPerDay = 864000000000LL;
constexpr int64_t kMaxTicks = 3155378975999999999LL;
constexpr int64_t kUnixEpochTicks = 621355968000000000LL;

int64_t floorDiv(int64_t a, int64_t b) {
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

int64_t daysFromCivil(int64_t y, int m, int d) {  // days since 1970-01-01 (proleptic Gregorian)
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void civilFromDays(int64_t z, int &y, int &m, int &d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t yy = yoe + era * 400;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yy + (m <= 2));
}

bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int y, int m) {
    static const int dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (m == 2 && isLeap(y)) ? 29 : dim[m - 1];
}

int64_t ticksFromCivil(int y, int m, int d, int h = 0, int mi = 0, int s = 0, int64_t frac = 0) {
    const int64_t days = daysFromCivil(y, m, d) - daysFromCivil(1, 1, 1);
    return days * kTicksPerDay + (static_cast<int64_t>(h) * 3600 + mi * 60 + s) * kTicksPerSecond + frac;
}

// Offset (seconds east of UTC) the machine's local time zone has at a given UTC instant.
int localOffsetSeconds(int64_t unixSeconds) {
    const std::time_t t = static_cast<std::time_t>(unixSeconds);
    std::tm tmv{};
    if (!localtime_r(&t, &tmv)) return 0;
    return static_cast<int>(tmv.tm_gmtoff);
}

int64_t unixSecondsOfTicks(int64_t ticks) { return floorDiv(ticks - kUnixEpochTicks, kTicksPerSecond); }

// Offset of the local zone at a local wall-clock time (what DateTime.ToUniversalTime uses).
int localOffsetForLocalTicks(int64_t ticks) {
    const int64_t unixLocal = unixSecondsOfTicks(ticks);
    const int guess = localOffsetSeconds(unixLocal);
    return localOffsetSeconds(unixLocal - guess);
}

bool validCivil(int y, int m, int d) { return y >= 1 && y <= 9999 && m >= 1 && m <= 12 && d >= 1 && d <= daysInMonth(y, m); }

// Builds a DateTime from parsed parts; zone: nullopt = Unspecified, otherwise UTC offset in seconds (the result is then
// converted to local time, as DateTime.Parse does without AdjustTo* styles).
bool makeDateTime(int y, int mo, int d, int h, int mi, int s, int64_t frac, const std::optional<int> &zoneSeconds,
                  DateTimeValue &out) {
    if (!validCivil(y, mo, d) || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) return false;
    int64_t ticks = ticksFromCivil(y, mo, d, h, mi, s, frac);
    DateTimeValue::Kind kind = DateTimeValue::Kind::Unspecified;
    if (zoneSeconds) {
        const int64_t utc = ticks - static_cast<int64_t>(*zoneSeconds) * kTicksPerSecond;
        ticks = utc + static_cast<int64_t>(localOffsetSeconds(unixSecondsOfTicks(utc))) * kTicksPerSecond;
        kind = DateTimeValue::Kind::Local;
    }
    if (ticks < 0 || ticks > kMaxTicks) return false;
    out.ticks = ticks;
    out.kind = kind;
    return true;
}

// Zone/AM-PM/time pieces shared by the numeric date patterns.
struct TimeParts {
    int h = 0, mi = 0, s = 0;
    int64_t frac = 0;
    std::optional<int> zone;
    bool pm = false, am = false;
};

bool parseZoneToken(const std::string &zIn, TimeParts &t) {
    const std::string z = upperAscii(zIn);
    if (z == "AM") { t.am = true; return true; }
    if (z == "PM") { t.pm = true; return true; }
    if (z == "Z" || z == "UTC" || z == "GMT") { t.zone = 0; return true; }
    if (!z.empty() && (z[0] == '+' || z[0] == '-')) {
        const int sign = z[0] == '-' ? -1 : 1;
        std::string rest = z.substr(1);
        const auto colon = rest.find(':');
        int hh = 0, mm = 0;
        if (colon != std::string::npos) {
            hh = std::stoi(rest.substr(0, colon));
            mm = std::stoi(rest.substr(colon + 1));
        } else if (rest.size() <= 2) {
            hh = std::stoi(rest);
        } else {
            hh = std::stoi(rest.substr(0, rest.size() - 2));
            mm = std::stoi(rest.substr(rest.size() - 2));
        }
        if (hh > 14 || mm > 59) return false;
        t.zone = sign * (hh * 3600 + mm * 60);
        return true;
    }
    return false;
}

bool finishDateTime(int y, int mo, int d, TimeParts t, DateTimeValue &out) {
    if (t.am || t.pm) {
        if (t.h < 1 || t.h > 12) return false;
        if (t.h == 12) t.h = 0;
        if (t.pm) t.h += 12;
    }
    return makeDateTime(y, mo, d, t.h, t.mi, t.s, t.frac, t.zone, out);
}

// Reads the optional time part of a regex match (groups g..g+4: h, mi, s, frac, zone).
bool timeFromMatch(const std::smatch &m, size_t g, TimeParts &t) {
    if (!m[g].matched) return true;
    t.h = std::stoi(m[g].str());
    t.mi = std::stoi(m[g + 1].str());
    if (m[g + 2].matched) t.s = std::stoi(m[g + 2].str());
    if (m[g + 3].matched) {
        std::string f = m[g + 3].str();
        while (f.size() < 7) f.push_back('0');
        t.frac = std::stoll(f);
    }
    if (m[g + 4].matched && !parseZoneToken(m[g + 4].str(), t)) return false;
    return true;
}

int expandYear(const std::string &y) {  // 2-digit years: the invariant calendar's TwoDigitYearMax is 2029
    const int v = std::stoi(y);
    if (y.size() > 2) return v;
    return v <= 29 ? 2000 + v : 1900 + v;
}

int monthFromName(const std::string &lower) {
    static const char *full[12] = {"january", "february", "march", "april", "may", "june",
                                   "july", "august", "september", "october", "november", "december"};
    static const char *abbr[12] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
    for (int i = 0; i < 12; ++i) {
        if (lower == full[i] || lower == abbr[i]) return i + 1;
    }
    return 0;
}

bool isWeekdayName(const std::string &lower) {
    static const char *names[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday",
                                  "sun", "mon", "tue", "wed", "thu", "fri", "sat"};
    for (const char *n : names) {
        if (lower == n) return true;
    }
    return false;
}

// DateTime.TryParse(s, InvariantCulture, DateTimeStyles.None, out result), a subset: ISO "yyyy-MM[-dd][Thh:mm[:ss[.f]]][zone]"
// (and "/" separators), "M/d/yyyy [time]" (invariant = US order), and "Month d, yyyy" / "d Month yyyy" / "Month yyyy" with an
// optional weekday and time. Forms outside this (e.g. "M/d" assuming the current year, era or calendar names) are rejected.
bool tryParseDateTime(const std::string &input, DateTimeValue &out) {
    const std::string t = trim(input);
    if (t.empty()) return false;
    const std::regex::flag_type fl = std::regex::ECMAScript | std::regex::icase;
    static const std::string kTime = R"re((?:(?:T|\s+)\s*(\d{1,2}):(\d{2})(?::(\d{2})(?:[.,](\d{1,7})\d*)?)?\s*(AM|PM|Z|UTC|GMT|[+-]\d{1,2}(?::?\d{2})?)?)?)re";
    static const std::regex iso("^(\\d{4})[-/](\\d{1,2})(?:[-/](\\d{1,2}))?" + kTime + "$", fl);
    static const std::regex us("^(\\d{1,2})/(\\d{1,2})/(\\d{4}|\\d{2})" + kTime + "$", fl);
    std::smatch m;
    try {
        if (std::regex_match(t, m, iso)) {
            TimeParts tp;
            if (!timeFromMatch(m, 4, tp)) return false;
            const int d = m[3].matched ? std::stoi(m[3].str()) : 1;
            return finishDateTime(std::stoi(m[1].str()), std::stoi(m[2].str()), d, tp, out);
        }
        if (std::regex_match(t, m, us)) {
            TimeParts tp;
            if (!timeFromMatch(m, 4, tp)) return false;
            return finishDateTime(expandYear(m[3].str()), std::stoi(m[1].str()), std::stoi(m[2].str()), tp, out);
        }
        // Textual month.
        int month = 0;
        std::vector<std::string> nums;
        TimeParts tp;
        bool haveTime = false;
        for (const std::string &tokRaw : splitChars(t, " ,", true)) {
            const std::string tok = lowerAscii(tokRaw);
            if (isWeekdayName(tok)) continue;
            if (const int mm = monthFromName(tok)) {
                if (month) return false;
                month = mm;
            } else if (tok.find_first_not_of("0123456789") == std::string::npos) {
                nums.push_back(tok);
            } else if (tok.find(':') != std::string::npos) {
                static const std::regex timeTok(R"re(^(\d{1,2}):(\d{2})(?::(\d{2})(?:[.,](\d{1,7})\d*)?)?(Z|[+-]\d{1,2}(?::?\d{2})?)?$)re", fl);
                std::smatch tm;
                if (haveTime || !std::regex_match(tokRaw, tm, timeTok)) return false;
                haveTime = true;
                if (!timeFromMatch(tm, 1, tp)) return false;
            } else if (!parseZoneToken(tokRaw, tp)) {
                return false;
            }
        }
        if (!month) return false;
        int day = 1, year = 0;
        if (nums.size() == 1 && nums[0].size() == 4) {
            year = std::stoi(nums[0]);
        } else if (nums.size() == 2) {
            const bool firstIsYear = nums[0].size() == 4;
            const bool secondIsYear = nums[1].size() == 4;
            if (firstIsYear == secondIsYear && !(nums[1].size() == 2 && !firstIsYear)) return false;
            if (firstIsYear) {
                year = std::stoi(nums[0]);
                day = std::stoi(nums[1]);
            } else {
                day = std::stoi(nums[0]);
                year = expandYear(nums[1]);
            }
        } else {
            return false;
        }
        return finishDateTime(year, month, day, tp, out);
    } catch (const std::exception &) {  // std::stoi on an absurdly long digit run
        return false;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// MusicTagsUtils (MusicTagsUtils.cs) and the two Utils number-word helpers it calls.
// ---------------------------------------------------------------------------------------------------------------------

// Base.Utils.RomanToNumber.
std::optional<int> romanToNumber(std::string roman) {
    roman = upperAscii(trim(roman));
    if (roman == "N") return 0;
    auto count = [&](char c) { return static_cast<int>(std::count(roman.begin(), roman.end(), c)) + 1; };  // Split(c).Length
    if (count('V') > 2 || count('L') > 2 || count('D') > 2) return std::nullopt;  // Rule 4
    auto digit = [](char c) -> int {
        switch (c) {
        case 'I': return 1;
        case 'V': return 5;
        case 'X': return 10;
        case 'L': return 50;
        case 'C': return 100;
        case 'D': return 500;
        case 'M': return 1000;
        default: return 0;
        }
    };
    int run = 1;
    char prev = 'Z';
    for (char c : roman) {
        if (std::string("IVXLCDM").find(c) == std::string::npos) return std::nullopt;  // Invalid numeral
        if (c == prev) {
            if (++run == 4) return std::nullopt;  // Rule 1
        } else {
            run = 1;
            prev = c;
        }
    }
    std::vector<int> values;
    int limit = 1000;
    for (size_t j = 0; j < roman.size(); ++j) {
        const char c3 = roman[j];
        int num3 = digit(c3);
        if (num3 > limit) return std::nullopt;  // Rule 3
        if (j + 1 < roman.size()) {
            const int num4 = digit(roman[j + 1]);
            if (num4 > num3) {
                if (std::string("IXC").find(c3) == std::string::npos || num4 > num3 * 10 || count(c3) > 3) return std::nullopt;
                limit = num3 - 1;
                num3 = num4 - num3;
                ++j;
            }
        }
        values.push_back(num3);
    }
    for (size_t k = 0; k + 1 < values.size(); ++k) {
        if (values[k] < values[k + 1]) return std::nullopt;  // Rule 5
    }
    int sum = 0;
    for (int v : values) sum += v;
    return sum;
}

// Sooloos.Utils.ParseEnglishNumber.
std::optional<int> parseEnglishNumber(const std::string &number) {
    static const char *ones[9] = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
    static const char *teens[9] = {"eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static const char *tens[9] = {"ten", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    auto indexOf = [](const char *const *arr, const std::string &w) {
        for (int i = 0; i < 9; ++i) {
            if (w == arr[i]) return i;
        }
        return -1;
    };
    const std::vector<std::string> words = splitChars(lowerAscii(number), " -,", true);
    if (number == "eleventy billion") return std::numeric_limits<int>::max();
    int64_t num = 0, num2 = 0, num3 = 1;
    for (const std::string &w : words) {
        int64_t mult = 0;
        if (w == "billion") mult = 1000000000;
        else if (w == "million") mult = 1000000;
        else if (w == "thousand") mult = 1000;
        else if (w == "hundred") mult = 100;
        if (mult) {
            num3 *= mult;
            continue;
        }
        if (num3 > 1) {
            num += num2 * num3;
            num3 = 1;
            num2 = 0;
        }
        int idx = 0;
        if ((idx = indexOf(ones, w) + 1) > 0) num2 += idx;
        else if ((idx = indexOf(teens, w) + 1) > 0) num2 += idx + 10;
        else if ((idx = indexOf(tens, w) + 1) > 0) num2 += idx * 10;
        else if (w != "and") return std::nullopt;  // Unrecognized word
    }
    return static_cast<int>(num + num2 * num3);
}

// Path helpers (LongPath.GetFileName / GetDirectoryName / GetFileNameWithoutExtension). The C# separators are
// Path.DirectorySeparatorChar and AltDirectorySeparatorChar ('/' on Linux), with a fallback to the last backslash.
size_t lastSeparator(const std::string &fn) {
    size_t n = fn.find_last_of('/');
    if (n == std::string::npos) n = fn.find_last_of('\\');
    return n;
}

std::string getFileName(const std::string &fn) {
    const size_t n = lastSeparator(fn);
    return n == std::string::npos ? fn : fn.substr(n + 1);
}

std::string getDirectoryName(const std::string &fn) {
    const size_t n = lastSeparator(fn);
    return n == std::string::npos ? fn : fn.substr(0, n);
}

std::string getFileNameWithoutExtension(const std::string &fn) {
    const std::string name = getFileName(fn);
    const size_t n = name.find_last_of('.');
    return n == std::string::npos ? name : name.substr(0, n);
}

// MusicTagsUtils._leading_disc_marker_regex. .NET's named group (?<disc>) is group 1 here; the dash class [-en/em dash:_] is an
// alternation because std::regex works on bytes. \s, \d and \S are ASCII-only here.
const std::regex &leadingDiscMarkerRegex() {
    static const std::regex re(
        R"re(^\s*[\[(]?\s*(?:cd|disc|disk)[\s._-]*(\d{1,3})(?:\s*(?:of|/)\s*\d{1,3})?\s*[\])]?(?:\s*(?:-|–|—|:|_|\.(?!\d))+\s*|\s+)(?=\S))re",
        std::regex::ECMAScript | std::regex::icase);
    return re;
}

bool tryGetLeadingDiscMarker(const std::string &name, int &medianum) {
    medianum = 0;
    std::smatch m;
    if (std::regex_search(name, m, leadingDiscMarkerRegex())) {
        const auto v = parseIntInteger(m[1].str());
        if (v) medianum = *v;
        return v.has_value();
    }
    return false;
}

// MusicTagsUtils.TryGetMediaNumberFromTitle. normalized stays empty (C# null) when it returns false.
bool tryGetMediaNumberFromTitle(const std::string &title, std::string &normalized, std::optional<int> &medianum,
                                bool supportNakedNumbers = false) {
    normalized.clear();
    medianum.reset();
    if (supportNakedNumbers) {
        bool allDigits = true;
        for (char c : title) {
            if (c < '0' || c > '9') {
                allDigits = false;
                break;
            }
        }
        if (allDigits) {
            const auto d = parseIntNumber(title);
            if (d) {
                normalized = "";
                medianum = d;
                return true;
            }
        }
    }
    if (!containsIgnoreCase(title, "disc") && !containsIgnoreCase(title, "disk") && !containsIgnoreCase(title, "cd")) return false;
    // _title_regex: (?:[(<\[{]|\b)(?i:disc|disk|cd)[\s-]*([\w\-]+)(?:[)>\]}]|\b), ASCII \w.
    static const std::regex titleRe(R"re((?:[(<\[{]|\b)(?:disc|disk|cd)[\s-]*([\w\-]+)(?:[)>\]}]|\b))re",
                                    std::regex::ECMAScript | std::regex::icase);
    std::smatch m;
    if (std::regex_search(title, m, titleRe) && m[1].matched) {
        bool isNum = true;
        bool isWord = true;
        const std::string g = m[1].str();
        for (char c : g) {
            if (c < '0' || c > '9') isNum = false;
            const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            if (!letter && c != '-') isWord = false;
        }
        if (isNum) {
            medianum = parseIntNumber(g);  // Base.Utils.ParseInt inside try/catch: overflow leaves it null
        } else if (isWord) {
            medianum = parseEnglishNumber(g);
            if (!medianum) medianum = romanToNumber(g);
        }
    }
    if (!medianum) return false;
    const size_t idx = static_cast<size_t>(m.position(0));
    if (idx == 0) {
        normalized = trim(title.substr(static_cast<size_t>(m.length(0))));
    } else {
        normalized = trim(title.substr(0, idx));
    }
    return true;
}

// MusicTagsUtils.TryGetDiscFolder.
bool tryGetDiscFolder(const std::string &name, std::optional<int> &medianum, std::string &normalizedName) {
    int m = 0;
    if (tryGetLeadingDiscMarker(name, m)) {
        medianum = m;
        normalizedName = "";
        return true;
    }
    return tryGetMediaNumberFromTitle(name, normalizedName, medianum);
}

std::optional<int> intTryParse16(std::u16string_view s) { return parseIntInteger(toU8(s)); }

// MusicTagsUtils.TryGetMediaTrackNumbersFromPath.
bool tryGetMediaTrackNumbersFromPath(const std::string &path, std::optional<int> &medianum, std::optional<int> &tracknum) {
    medianum.reset();
    tracknum.reset();
    const std::string fileU8 = getFileNameWithoutExtension(path);
    const std::u16string file = toU16(fileU8);  // C# indexes this by UTF-16 code unit
    std::string normalizedName;
    tryGetDiscFolder(getFileName(getDirectoryName(path)), medianum, normalizedName);
    if ((file.size() == 1 && isDigit16(file[0])) || (file.size() == 2 && isDigit16(file[0]) && isDigit16(file[1]))) {
        tracknum = intTryParse16(file);
        return tracknum.has_value();
    }
    // _path_regex: ^\s*(?:(\d{1,2})[\s_\-\.]+)?(\d{1,2})(?:\D.*)?$
    static const std::regex pathRe(R"re(^\s*(?:(\d{1,2})[\s_\-\.]+)?(\d{1,2})(?:\D.*)?$)re", std::regex::ECMAScript);
    std::smatch m;
    if (std::regex_match(fileU8, m, pathRe)) {
        if (!medianum && m[1].matched) medianum = parseIntInteger(m[1].str());
        if (m[2].matched) tracknum = parseIntInteger(m[2].str());
        if (tracknum && *tracknum == 0) tracknum.reset();
        if (medianum && *medianum == 0) medianum.reset();
    }
    if (!tracknum) {
        size_t num = 0;
        size_t num2 = 0;
        for (char16_t c : file) {
            if (num2 == 0 && isWsCp(c)) {
                ++num;
                continue;
            }
            if (!isDigit16(c)) break;
            ++num2;
        }
        switch (num2) {
        case 3:
            medianum = intTryParse16(file.substr(num, 1));
            tracknum = intTryParse16(file.substr(num + 1, 2));
            break;
        case 4:
            medianum = intTryParse16(file.substr(num, 2));
            tracknum = intTryParse16(file.substr(num + 2, 2));
            break;
        default:
            break;
        }
    }
    if (!tracknum) {
        size_t num3 = file.size();
        while (num3 > 0 && isWsCp(file[num3 - 1])) --num3;
        if (num3 > 0 && isDigit16(file[num3 - 1])) {
            // char.IsDigit(s, num3 - 2) throws for num3 == 1 in C#; unreachable in practice (the 1 and 2 digit names and
            // the regex above already matched).
            if (num3 < 2) throw ParseError("ArgumentOutOfRangeException in TryGetMediaTrackNumbersFromPath");
            if (num3 > 0 && isDigit16(file[num3 - 2])) {
                tracknum = intTryParse16(file.substr(num3 - 2));
            } else {
                tracknum = intTryParse16(file.substr(num3 - 1));
            }
        }
        if (tracknum && *tracknum == 0) tracknum.reset();
    }
    if (!tracknum) {
        // IndexOf("track", OrdinalIgnoreCase) on the UTF-16 name (ASCII case folding).
        const std::u16string lower16 = [&] {
            std::u16string l = file;
            for (char16_t &c : l) {
                if (c >= u'A' && c <= u'Z') c = static_cast<char16_t>(c - u'A' + u'a');
            }
            return l;
        }();
        const size_t num4 = lower16.find(u"track");
        if (num4 != std::u16string::npos && file.size() >= num4 + 5 + 2 && isDigit16(file[num4 + 5])) {
            if (isDigit16(file[num4 + 6])) {
                tracknum = intTryParse16(file.substr(num4 + 5, 2));
            } else {
                tracknum = intTryParse16(file.substr(num4 + 5, 1));
            }
        }
    }
    if (tracknum && *tracknum <= 0) tracknum.reset();
    return tracknum.has_value();
}

// ---------------------------------------------------------------------------------------------------------------------
// MusicTags private helpers.
// ---------------------------------------------------------------------------------------------------------------------

// Extensions.AddNoDups.
void addNoDups(std::vector<std::string> &items, const std::string &item) {
    if (std::find(items.begin(), items.end(), item) == items.end()) items.push_back(item);
}

// Extensions.GetValues(params string[] keys): non-blank values, trimmed, key by key.
std::vector<std::string> getValuesTrim(const MultiDict &d, std::initializer_list<const char *> keys) {
    std::vector<std::string> out;
    for (const char *key : keys) {
        for (const std::string &v : d.getValues(key)) {
            if (!isNullOrWhiteSpace(v)) out.push_back(trim(v));
        }
    }
    return out;
}

// Extensions.GetValues(string[] delimiters, params string[] keys): each value split on the delimiters, empty pieces
// dropped, the rest trimmed.
std::vector<std::string> getValuesSplit(const MultiDict &d, const std::vector<std::string> &delims,
                                        std::initializer_list<const char *> keys) {
    std::vector<std::string> out;
    for (const char *key : keys) {
        for (const std::string &v : d.getValues(key)) {
            for (const std::string &piece : splitAny(v, delims, true)) {
                if (!isNullOrWhiteSpace(piece)) out.push_back(trim(piece));
            }
        }
    }
    return out;
}

// _TryGetValue.
std::optional<std::string> tryGetValue(const MultiDict &d, const std::string &key) {
    const std::string *v = d.tryGetValue(key);
    if (!v) return std::nullopt;
    std::string t = trim(*v);
    if (t.empty()) return std::nullopt;
    return t;
}

// _TryGetValue_ConcatMulti.
std::optional<std::string> tryGetValueConcatMulti(const MultiDict &tags, const std::vector<std::string> &delim, const char *key) {
    std::vector<std::string> list;
    for (const std::string &v : getValuesSplit(tags, delim, {key})) {
        if (std::find(list.begin(), list.end(), v) == list.end()) list.push_back(v);
    }
    std::optional<std::string> text;
    if (!list.empty()) text = list.size() == 1 ? list[0] : join(list, " / ");
    if (text && isNullOrWhiteSpace(*text)) text.reset();
    return text;
}

bool isBooleanTrue(const std::string &sval) {  // IsBooleanTrue
    const std::string s = lowerAscii(trim(sval));
    return s == "1" || s == "yes" || s == "true";
}

std::optional<bool> tryParseBool(const MultiDict &tags, const char *name) {
    const std::string *v = tags.tryGetValue(name);
    if (!v) return std::nullopt;
    return isBooleanTrue(*v);
}

std::optional<std::vector<std::string>> tryParsePipeDelimitedString(const MultiDict &tags, const char *name) {
    const std::string *v = tags.tryGetValue(name);
    if (!v) return std::nullopt;
    return splitChars(*v, "|", true);
}

std::optional<std::vector<std::string>> tryParseCommaDelimitedString(const MultiDict &tags, const char *name) {
    const std::string *v = tags.tryGetValue(name);
    if (!v) return std::nullopt;
    return splitChars(*v, ",", true);
}

std::optional<double> tryParseDouble(const MultiDict &tags, const char *name, bool removedb = false) {
    const std::string *p = tags.tryGetValue(name);
    if (!p) return std::nullopt;
    std::string value = *p;
    if (removedb && endsWithOrdinal(upperAscii(value), "DB")) value = trim(value.substr(0, value.size() - 2));
    return parseDoubleNumber(value);
}

std::optional<int> tryParseInt(const std::string &sval) {  // _TryParseInt(string)
    if (isNullOrWhiteSpace(sval)) return std::nullopt;
    return parseIntNumber(sval);
}

std::optional<int> tryParseInt(const MultiDict &tags, const char *name) {  // _TryParseInt(tags, name)
    const std::string *v = tags.tryGetValue(name);
    if (!v) return std::nullopt;
    return parseIntNumber(*v);
}

std::optional<std::vector<int>> tryParseToc(const MultiDict &tags, const char *name) {
    const std::string *v = tags.tryGetValue(name);
    if (!v || v->empty()) return std::nullopt;
    std::vector<int> list;
    for (const std::string &piece : splitChars(*v, ",", false)) {
        const auto r = parseIntInteger(trim(piece));  // int.TryParse(string, out) = Integer style
        if (!r) return std::nullopt;
        list.push_back(*r);
    }
    if (list.size() < 2) return std::nullopt;
    return list;
}

// _TryParseNumCount: "3/12" -> 3, 12.
bool tryParseNumCount(const std::string &s, std::optional<int> &num, std::optional<int> &count) {
    num.reset();
    count.reset();
    const std::vector<std::string> arr = splitChars(s, "/", true);
    if (arr.empty()) return false;  // IndexOutOfRangeException, caught
    num = parseIntInteger(arr[0]);
    if (!num) return false;
    if (arr.size() == 2) {
        count = parseIntInteger(arr[1]);
        if (!count) return false;
    }
    return true;
}

// IsLRCish (local function of _ParseRawTags).
bool isLrcish(const std::string &val) {
    int num12 = 0;
    int num13 = 0;
    for (const std::string &raw : splitChars(val, "\n", true)) {
        const std::string text = trim(raw);
        if (text.empty()) continue;
        ++num13;
        if (text[0] != '[') continue;
        const size_t c = text.find(':', 1);
        if (c == std::string::npos) continue;
        const size_t d = text.find('.', c + 1);
        if (d == std::string::npos) continue;
        const size_t e = text.find(']', d + 1);
        if (e == std::string::npos) continue;
        if (parseIntInteger(text.substr(1, c - 1)) && parseIntInteger(text.substr(c + 1, d - c - 1)) &&
            parseIntInteger(text.substr(d + 1, e - d - 1))) {
            ++num12;
        }
    }
    return num12 > num13 * 3 / 4;
}

}  // namespace

// =====================================================================================================================
// MultiDict
// =====================================================================================================================

MultiDict::MultiDict(const TagList &tags) {
    for (const auto &kv : tags) add(kv.first, kv.second);
}

const MultiDict::Slot *MultiDict::find(const std::string &key) const {
    const auto it = index_.find(key);
    return it == index_.end() ? nullptr : &slots_[it->second];
}

MultiDict::Slot *MultiDict::find(const std::string &key) {
    const auto it = index_.find(key);
    return it == index_.end() ? nullptr : &slots_[it->second];
}

void MultiDict::add(const std::string &key, const std::string &value) {
    if (Slot *s = find(key)) {
        s->values.push_back(value);
        return;
    }
    size_t idx = 0;
    if (!freeList_.empty()) {
        idx = freeList_.back();
        freeList_.pop_back();
    } else {
        idx = slots_.size();
        slots_.emplace_back();
    }
    Slot &s = slots_[idx];
    s.key = key;
    s.values.assign(1, value);
    s.live = true;
    index_[key] = idx;
}

void MultiDict::replace(const std::string &key, const std::string &value) {
    remove(key);
    add(key, value);
}

bool MultiDict::remove(const std::string &key) {
    const auto it = index_.find(key);
    if (it == index_.end()) return false;
    Slot &s = slots_[it->second];
    s.live = false;
    s.key.clear();
    s.values.clear();
    freeList_.push_back(it->second);
    index_.erase(it);
    return true;
}

void MultiDict::remove(const std::string &key, const std::string &value) {
    Slot *s = find(key);
    if (!s) return;
    // CheapSet.Remove nulls the slot and a later Add refills the first hole; this keeps plain insertion order instead.
    const auto it = std::find(s->values.begin(), s->values.end(), value);
    if (it != s->values.end()) s->values.erase(it);
    if (s->values.empty()) remove(key);
}

void MultiDict::clear() {
    slots_.clear();
    freeList_.clear();
    index_.clear();
}

bool MultiDict::contains(const std::string &key) const { return find(key) != nullptr; }

bool MultiDict::containsKey(const std::string &key) const { return tryGetValue(key) != nullptr; }

const std::string &MultiDict::first(const std::string &key) const {
    const Slot *s = find(key);
    if (!s || s->values.empty()) throw std::out_of_range("MultiDict::first: key not present: " + key);
    return s->values.front();
}

const std::string *MultiDict::tryGetValue(const std::string &key) const {
    const Slot *s = find(key);
    return (s && !s->values.empty()) ? &s->values.front() : nullptr;
}

const std::vector<std::string> &MultiDict::getValues(const std::string &key) const {
    static const std::vector<std::string> none;
    const Slot *s = find(key);
    return s ? s->values : none;
}

int MultiDict::count() const { return static_cast<int>(index_.size()); }

int MultiDict::valueCount() const {
    int n = 0;
    for (const Slot &s : slots_) {
        if (s.live) n += static_cast<int>(s.values.size());
    }
    return n;
}

std::vector<std::string> MultiDict::keys() const {
    std::vector<std::string> out;
    for (const Slot &s : slots_) {
        if (s.live) out.push_back(s.key);
    }
    return out;
}

std::vector<MultiDict::Group> MultiDict::groups() const {
    std::vector<Group> out;
    for (const Slot &s : slots_) {
        if (s.live) out.push_back(Group{s.key, s.values});
    }
    return out;
}

TagList MultiDict::toTagList() const {
    TagList out;
    for (const Slot &s : slots_) {
        if (!s.live) continue;
        for (const std::string &v : s.values) out.emplace_back(s.key, v);
    }
    return out;
}

// =====================================================================================================================
// DateTimeValue / NullDate / Sooid
// =====================================================================================================================

int DateTimeValue::year() const {
    int y = 0, m = 0, d = 0;
    civilFromDays(floorDiv(ticks, kTicksPerDay) + daysFromCivil(1, 1, 1), y, m, d);
    return y;
}

int DateTimeValue::month() const {
    int y = 0, m = 0, d = 0;
    civilFromDays(floorDiv(ticks, kTicksPerDay) + daysFromCivil(1, 1, 1), y, m, d);
    return m;
}

int DateTimeValue::day() const {
    int y = 0, m = 0, d = 0;
    civilFromDays(floorDiv(ticks, kTicksPerDay) + daysFromCivil(1, 1, 1), y, m, d);
    return d;
}

int64_t DateTimeValue::toBinary() const {
    constexpr uint64_t kUtcFlag = 0x4000000000000000ULL;
    constexpr uint64_t kLocalFlag = 0x8000000000000000ULL;
    switch (kind) {
    case Kind::Utc:
        return static_cast<int64_t>(static_cast<uint64_t>(ticks) | kUtcFlag);
    case Kind::Local: {
        int64_t utc = ticks - static_cast<int64_t>(localOffsetForLocalTicks(ticks)) * kTicksPerSecond;
        if (utc < 0) utc += 0x4000000000000000LL;
        return static_cast<int64_t>(static_cast<uint64_t>(utc) | kLocalFlag);
    }
    case Kind::Unspecified:
    default:
        return ticks;
    }
}

DateTimeValue DateTimeValue::fromBinary(int64_t bin) {
    const uint64_t u = static_cast<uint64_t>(bin);
    const unsigned kindBits = static_cast<unsigned>((u >> 62) & 3);
    int64_t t = static_cast<int64_t>(u & 0x3FFFFFFFFFFFFFFFULL);
    DateTimeValue r;
    if (kindBits <= 1) {
        if (t > kMaxTicks) throw ParseError("DateTime.FromBinary: ticks out of range");
        r.ticks = t;
        r.kind = kindBits == 1 ? Kind::Utc : Kind::Unspecified;
        return r;
    }
    // Local: the stored ticks are UTC; values above ceiling - 1 day encode negative UTC ticks. Converted with the machine's
    // zone and clamped to the DateTime range, like .NET.
    if (t > 0x3FFFFFFFFFFFFFFFLL - kTicksPerDay) t -= 0x4000000000000000LL;
    int64_t local = t + static_cast<int64_t>(localOffsetSeconds(unixSecondsOfTicks(t))) * kTicksPerSecond;
    if (local < 0) local = 0;
    if (local > kMaxTicks) local = kMaxTicks;
    r.ticks = local;
    r.kind = Kind::Local;
    return r;
}

std::string DateTimeValue::toRoundTripString() const {
    const int64_t days = floorDiv(ticks, kTicksPerDay);
    const int64_t rem = ticks - days * kTicksPerDay;
    int y = 0, m = 0, d = 0;
    civilFromDays(days + daysFromCivil(1, 1, 1), y, m, d);
    const int64_t secs = rem / kTicksPerSecond;
    const int64_t frac = rem % kTicksPerSecond;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%07lld", y, m, d, static_cast<int>(secs / 3600),
                  static_cast<int>(secs / 60 % 60), static_cast<int>(secs % 60), static_cast<long long>(frac));
    std::string out = buf;
    if (kind == Kind::Utc) {
        out += "Z";
    } else if (kind == Kind::Local) {
        const int off = localOffsetForLocalTicks(ticks);
        const int a = std::abs(off);
        std::snprintf(buf, sizeof buf, "%c%02d:%02d", off < 0 ? '-' : '+', a / 3600, a / 60 % 60);
        out += buf;
    }
    return out;
}

NullDate::NullDate(int y) : year(static_cast<uint16_t>(y)) {}

NullDate::NullDate(int y, int m) : year(static_cast<uint16_t>(y)), month(static_cast<uint8_t>(m)) {
    if (year == 0) month = 0;
}

NullDate::NullDate(int y, int m, int d)
    : year(static_cast<uint16_t>(y)), month(static_cast<uint8_t>(m)), day(static_cast<uint8_t>(d)) {
    if (year == 0) month = 0;
    if (month == 0) day = 0;
}

NullDate::NullDate(const DateTimeValue &d)
    : year(static_cast<uint16_t>(d.year())), month(static_cast<uint8_t>(d.month())), day(static_cast<uint8_t>(d.day())) {
    if (year == 0) month = 0;
    if (month == 0) day = 0;
}

NullDate NullDate::fromBinary(uint64_t bin) {
    NullDate r;
    r.day = static_cast<uint8_t>(bin & 0xFF);
    r.month = static_cast<uint8_t>((bin >> 8) & 0xFF);
    r.year = static_cast<uint16_t>((bin >> 16) & 0xFFFF);
    return r;
}

uint64_t NullDate::toBinary() const {
    return 0x8000000000000000ULL | ((static_cast<uint64_t>(year) << 16) & 0xFFFF0000ULL) |
           ((static_cast<uint64_t>(month) << 8) & 0xFF00ULL) | (static_cast<uint64_t>(day) & 0xFFULL);
}

std::string NullDate::toTagString() const {
    static const char *names[12] = {"January", "February", "March", "April", "May", "June",
                                    "July", "August", "September", "October", "November", "December"};
    auto validDay = [](int mo, int d) {  // IsValidDay (February is fixed at 28 there)
        static const int max[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return d >= 1 && mo >= 1 && mo <= 12 && d <= max[mo - 1];
    };
    if (year > 0 && month > 0 && month <= 12 && validDay(month, day)) {
        return std::string(names[month - 1]) + " " + std::to_string(day) + " " + std::to_string(year);
    }
    if (year > 0 && month > 0 && month <= 12) return std::string(names[month - 1]) + " " + std::to_string(year);
    if (year > 0) return std::to_string(year);
    return "";
}

DateTimeValue NullDate::toDateTime() const {
    const int y = year;
    const int m = month != 0 ? month : 1;
    const int d = day != 0 ? day : 1;
    if (!validCivil(y, m, d)) throw std::invalid_argument("NullDate::toDateTime: not a valid date");
    DateTimeValue r;
    r.ticks = ticksFromCivil(y, m, d);
    return r;
}

std::string NullDate::toShortDateString() const {
    // DateTime.ToShortDateString(): culture dependent in C#; this is the invariant culture's "MM/dd/yyyy".
    const DateTimeValue dt = toDateTime();
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02d/%02d/%04d", dt.month(), dt.day(), dt.year());
    return buf;
}

NullDate NullDate::tryParseDate(const std::optional<std::string> &s) { return tryParseDate(s ? &*s : nullptr); }

// MusicTags._TryParseDate.
NullDate NullDate::tryParseDate(const std::string *sp) {
    static const char *fullMonths[12] = {"january", "february", "march", "april", "may", "june",
                                         "july", "august", "september", "october", "november", "december"};
    static const char *abbrMonths[12] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
    if (!sp) return NullDate();
    const std::string &s = *sp;
    auto allDigits = [](const std::string &x) {
        return !x.empty() && x.find_first_not_of("0123456789") == std::string::npos;
    };
    const std::vector<std::string> parts = splitChars(s, " /:", true);  // DateDelimiters
    if (parts.size() == 2) {
        const std::string text = lowerAscii(parts[0]);
        const std::string &text2 = parts[1];
        if (text2.size() == 4 && allDigits(text2)) {
            if (const auto result = parseIntNumber(text2)) {
                if (allDigits(text)) {
                    if (const auto result2 = parseIntNumber(text)) return NullDate(*result, *result2);
                }
                for (int i = 0; i < 12; ++i) {
                    if (text == fullMonths[i]) return NullDate(*result, i + 1);
                }
                for (int i = 0; i < 12; ++i) {
                    if (text == abbrMonths[i]) return NullDate(*result, i + 1);
                }
            }
        }
    }
    if (s.size() == 4 && allDigits(s)) {
        if (const auto result3 = parseIntNumber(s)) return NullDate(*result3);
    }
    DateTimeValue dt;
    if (tryParseDateTime(s, dt)) return NullDate(dt);
    return NullDate();
}

std::string Sooid::encode() const {
    static const char *hex = "0123456789abcdef";
    std::string out;
    auto put = [&](unsigned char b) {
        out.push_back(hex[b >> 4]);
        out.push_back(hex[b & 15]);
    };
    put(type);
    put(dataType);
    for (char c : payload) put(static_cast<unsigned char>(c));
    return out;
}

std::optional<Sooid> Sooid::tryDecode(const std::string &s) {
    if (s.size() % 2 != 0) return std::nullopt;  // _FromBase16: odd length throws
    std::string bytes;
    auto nib = [](char c) -> int {  // only lower-case hex is accepted
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (size_t i = 0; i < s.size(); i += 2) {
        const int hi = nib(s[i]);
        const int lo = nib(s[i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        bytes.push_back(static_cast<char>(hi * 16 + lo));
    }
    if (bytes.size() < 2) return std::nullopt;  // new Sooid(byte[]) reads b[0] and b[1]
    const auto dt = static_cast<unsigned char>(bytes[1]);
    if (dt > 2) return std::nullopt;  // _ValidateDataType
    Sooid r;
    r.type = static_cast<uint8_t>(bytes[0]);
    r.dataType = dt;
    r.payload = bytes.substr(2);
    return r;
}

// =====================================================================================================================
// MusicTags
// =====================================================================================================================

int MusicTags::bestEffortLengthMs() const {
    int result = 0;
    if (frameCount && *frameCount > 0 && sampleRate && *sampleRate > 0) {
        result = static_cast<int>(1000.0 * static_cast<double>(*frameCount) / static_cast<double>(*sampleRate));
    } else if (lengthMs && *lengthMs > 0) {
        result = *lengthMs;
    } else if (length) {
        result = static_cast<int>(static_cast<uint32_t>(*length) * 1000u);
    }
    return result;
}

MusicTags MusicTags::fromRawTags(const TagList &tags, const std::string &originalPath, const MusicTagsSettings &settings) {
    MusicTags mt;
    mt.settings_ = settings;
    if (!originalPath.empty()) mt.originalPath = originalPath;

    // normalizekeys: true. Keys are upper-cased (ASCII only here; .NET ToUpper() is culture sensitive).
    const MultiDict original(tags);
    MultiDict norm;
    for (const auto &g : original.groups()) {
        for (const std::string &v : g.values) norm.add(upperAscii(g.key), v);
    }
    for (const std::string &value : original.getValues("TXXX")) {
        // "[KEY]" prefix: key = text between the brackets, val = Substring(4 + 2 * keyLength). Offsets are UTF-16 units.
        const std::u16string u = toU16(value);
        const size_t num = u.find(u'[');
        if (num == std::u16string::npos) continue;
        const size_t num2 = u.find(u']');
        if (num2 == std::u16string::npos || num2 <= num) continue;
        const size_t num3 = num2 - num - 1;
        const size_t start = 4 + 2 * num3;
        if (start > u.size()) continue;  // Substring throws, caught by the C# try/catch
        norm.add(upperAscii(toU8(u.substr(num + 1, num3))), toU8(u.substr(start)));
    }
    mt.parseRawTags(norm);
    mt.parseCleanTags(norm);
    mt.fixMissingMediaTrackNumbers(mt.originalPath);
    if (mt.mediaCount && mt.mediaNumber && *mt.mediaCount < *mt.mediaNumber) mt.mediaCount = mt.mediaNumber;
    if (mt.trackNumber && *mt.trackNumber <= 0) mt.trackNumber.reset();
    if (mt.trackNumberFromFilename && *mt.trackNumberFromFilename <= 0) mt.trackNumberFromFilename.reset();
    if (mt.mediaNumberFromFilename && *mt.mediaNumberFromFilename <= 0) mt.mediaNumberFromFilename.reset();
    if (mt.length && *mt.length <= 0) mt.length.reset();
    if (mt.lengthMs && *mt.lengthMs <= 0) mt.lengthMs.reset();
    if (mt.cdSectorLength && *mt.cdSectorLength <= 0) mt.cdSectorLength.reset();
    return mt;
}

// ToCleanTags(), same order of operations.
MultiDict MusicTags::toCleanTagsDict() const {
    MultiDict d;
    auto rep = [&](const char *key, const std::string &value) { d.replace(key, value); };
    auto repInt = [&](const char *key, const std::optional<int> &v) {
        if (v) d.replace(key, std::to_string(*v));
    };
    auto repStr = [&](const char *key, const std::optional<std::string> &v) {
        if (v) d.replace(key, *v);
    };
    auto addAll = [&](const char *key, const std::vector<std::string> &v) {
        for (const std::string &s : v) d.add(key, s);
    };
    repInt("CDSECTORLENGTH", cdSectorLength);
    repInt("CDTRACKCOUNT", cdTrackCount);
    repInt("CDTRACKNUMBER", cdTrackNumber);
    repStr("TITLE", title);
    repStr("ALBUM", album);
    repStr("ALBUMARTIST", albumArtist);
    repStr("ARTIST", artist);
    repInt("TRACKCOUNT", trackCount);
    repInt("TRACKNUMBER", trackNumber);
    repInt("TRACKNUMBERFROMFILENAME", trackNumberFromFilename);
    repInt("MEDIANUMBERFROMFILENAME", mediaNumberFromFilename);
    repInt("LENGTH", length);
    repInt("LENGTHMS", lengthMs);
    repInt("MEDIACOUNT", mediaCount);
    repInt("MEDIANUMBER", mediaNumber);
    repStr("COMMENT", comment);
    repStr("VERSION", version);
    repStr("WORK", work);
    repStr("PART", part);
    repStr("SECTION", section);
    repStr("WORKID", workId);
    repStr("DISCSUBTITLE", discSubtitle);
    if (importDate) rep("IMPORTDATE", importDate->toRoundTripString());
    if (!userTags.empty()) rep("USERTAGS", join(userTags, ","));
    repStr("ALBUMUID", albumUid);
    if (tidalAlbumId) rep("TIDALALBUMID", tidalAlbumId->stringData());
    if (tidalTrackId) rep("TIDALTRACKID", tidalTrackId->stringData());
    if (qobuzAlbumId) rep("QOBUZALBUMID", qobuzAlbumId->stringData());
    if (qobuzTrackId) rep("QOBUZTRACKID", qobuzTrackId->stringData());
    if (kkboxAlbumId) rep("KKBOXALBUMID", kkboxAlbumId->stringData());
    if (kkboxTrackId) rep("KKBOXTRACKID", kkboxTrackId->stringData());
    repStr("ORIGINALPATH", originalPath);
    if (isSingle) rep("ISSINGLE", "1");
    if (isLive) rep("LIVE", *isLive ? "1" : "0");
    if (isBootleg) rep("BOOTLEG", *isBootleg ? "1" : "0");
    if (isCompilation) rep("ISCOMPILATION", "1");
    if (isExtendedPlay) rep("ISEXTENDEDPLAY", "1");
    if (isSoundtrack) rep("ISSOUNDTRACK", "1");
    if (isPrimaryVersion) rep("ISPRIMARYVERSION", "1");
    if (!imageFileKeys.empty()) {
        std::vector<std::string> enc;
        for (const Sooid &k : imageFileKeys) enc.push_back(k.encode());
        rep("IMAGEFILEKEYS", join(enc, "|"));
    }
    if (!imageUrls.empty()) rep("IMAGEURLS", join(imageUrls, "|"));
    repInt("FORMATDETECTVERSION", formatDetectVersion);
    repStr("FORMAT", format);
    repInt("SAMPLERATE", sampleRate);
    repInt("MQASAMPLERATE", mqaSampleRate);
    repInt("BITSPERSAMPLE", bitsPerSample);
    repStr("CHANNELLAYOUT", channelLayout);
    repInt("CHANNELS", channels);
    if (frameCount) rep("FRAMECOUNT", std::to_string(*frameCount));
    repInt("BITRATE", bitRate);
    if (isRadioBan) rep("ROONRADIOBAN", "1");
    if (toc) {
        std::vector<std::string> v;
        for (int x : *toc) v.push_back(std::to_string(x));
        rep("TOC", join(v, ","));
    }
    repInt("TOCINDEX", tocIndex);
    repStr("TIDALTRACKCOPYRIGHT", trackRights);
    if (tidalImportDate) rep("TIDALIMPORTDATE", std::to_string(tidalImportDate->toBinary()));
    if (qobuzImportDate) rep("QOBUZIMPORTDATE", std::to_string(qobuzImportDate->toBinary()));
    if (kkboxImportDate) rep("KKBOXIMPORTDATE", std::to_string(kkboxImportDate->toBinary()));
    addAll("GENRE", genres);
    addAll("COMPOSER", composers);
    addAll("PERFORMER", performers);
    addAll("ALBUMPERFORMER", albumPerformers);
    addAll("SOLOIST", soloists);
    addAll("LYRICIST", lyricists);
    addAll("LIBRETTO", librettists);
    addAll("VOCALIST", vocalists);
    addAll("REMIXED BY", remixedBy);
    addAll("DJMIXER", djMixers);
    addAll("MIXER", mixers);
    addAll("ARRANGER", arrangers);
    addAll("ENSEMBLE", ensembles);
    addAll("ORCHESTRA", orchestras);
    addAll("ENGINEER", engineers);
    addAll("AUTHOR", authors);
    addAll("WRITER", writers);
    for (const auto &p : personnel) d.add("PERSONNEL", p.first + "\t" + p.second);
    addAll("PRODUCER", producers);
    addAll("FEATURING", featuring);
    addAll("CONDUCTOR", conductors);
    addAll("ROONTRACKTAG", roonTrackTags);
    addAll("ROONALBUMTAG", roonAlbumTags);
    try {
        if (releaseDate.hasValue()) rep("RELEASEDATE", releaseDate.toShortDateString());
    } catch (const std::invalid_argument &) {  // ArgumentException
    }
    try {
        if (originalReleaseDate.hasValue()) rep("ORIGINALRELEASEDATE", originalReleaseDate.toShortDateString());
    } catch (const std::invalid_argument &) {
    }
    repStr("PRODUCTCODE", productCode);
    repStr("COUNTRY", country);
    repStr("ISRC", isrc);
    addAll("LABEL", labels);
    repStr("CATALOGNUMBER", catalogNumber);
    if (performanceDate.hasValue()) rep("RECORDINGDATE", performanceDate.toTagString());
    if (performanceStartDate.hasValue()) rep("RECORDINGSTARTDATE", performanceStartDate.toTagString());
    if (performanceEndDate.hasValue()) rep("RECORDINGENDDATE", performanceEndDate.toTagString());
    repStr("RECORDINGLOCATION", performanceLocation);
    repStr("LYRICS", lyrics);
    repStr("SYNCED LYRICS", syncedLyrics);
    return d;
}

TagList MusicTags::toCleanTags() const { return toCleanTagsDict().toTagList(); }

// _ParseCleanTags.
void MusicTags::parseCleanTags(const MultiDict &tags) {
    if (auto v = tryGetValue(tags, "TITLE")) title = v;
    if (auto v = tryGetValue(tags, "ALBUM")) album = v;
    if (auto v = tryGetValue(tags, "ARTIST")) artist = v;
    if (auto v = tryGetValue(tags, "ALBUMARTIST")) albumArtist = v;
    if (auto v = tryParseInt(tags, "TRACKNUMBER")) trackNumber = v;
    if (auto v = tryParseInt(tags, "TRACKCOUNT")) trackCount = v;
    if (auto v = tryParseInt(tags, "LENGTH")) length = v;
    if (auto v = tryParseInt(tags, "LENGTHMS")) lengthMs = v;
    if (auto v = tryParseInt(tags, "MEDIANUMBER")) mediaNumber = v;
    if (auto v = tryParseInt(tags, "MEDIACOUNT")) mediaCount = v;
    if (auto v = tryParseInt(tags, "CDTRACKNUMBER")) cdTrackNumber = v;
    if (auto v = tryParseInt(tags, "CDSECTORLENGTH")) cdSectorLength = v;
    if (auto v = tryParseInt(tags, "CDTRACKCOUNT")) cdTrackCount = v;
    {
        const NullDate rd = NullDate::tryParseDate(tryGetValue(tags, "RELEASEDATE"));
        if (rd.hasValue()) releaseDate = rd;
    }
    if (auto v = tryParseCommaDelimitedString(tags, "USERTAGS")) userTags = *v;
    if (auto v = tryGetValue(tags, "ALBUMUID")) albumUid = v;
    if (!originalPath) {
        if (auto v = tryGetValue(tags, "ORIGINALPATH")) originalPath = v;
    }
    if (auto v = tryGetValue(tags, "TIDALTRACKID")) tidalTrackId = Sooid(168, *v);
    if (auto v = tryGetValue(tags, "TIDALALBUMID")) tidalAlbumId = Sooid(166, *v);
    if (auto v = tryGetValue(tags, "QOBUZTRACKID")) qobuzTrackId = Sooid(202, *v);
    if (auto v = tryGetValue(tags, "QOBUZALBUMID")) qobuzAlbumId = Sooid(200, *v);
    // The C# stores the KKBOX ids into the Qobuz properties (copy/paste bug), overwriting the Qobuz ones; kept as is.
    if (auto v = tryGetValue(tags, "KKBOXTRACKID")) qobuzTrackId = Sooid(207, *v);
    if (auto v = tryGetValue(tags, "KKBOXALBUMID")) qobuzAlbumId = Sooid(205, *v);
    if (auto v = tryParseBool(tags, "ISSINGLE")) isSingle = v;
    if (auto v = tryParseBool(tags, "LIVE")) isLive = v;
    if (auto v = tryParseBool(tags, "BOOTLEG")) isBootleg = v;
    if (auto v = tryParseBool(tags, "ISEXTENDEDPLAY")) isExtendedPlay = v;
    if (auto v = tryParseBool(tags, "ISSOUNDTRACK")) isSoundtrack = v;
    {
        std::optional<bool> pv = tryParseBool(tags, "PRIMARYVERSION");
        if (!pv) pv = tryParseBool(tags, "BESTVERSION");
        if (pv) isPrimaryVersion = pv;
    }
    for (const std::string &value : getValuesTrim(tags, {"ISCOMPILATION", "COMPILATION", "TCMP"})) {
        if (isBooleanTrue(value)) isCompilation = true;
        if (lowerAscii(value) == "compilation") isCompilation = true;
    }
    if (auto arr = tryParsePipeDelimitedString(tags, "IMAGEFILEKEYS")) {
        imageFileKeys.clear();
        for (const std::string &x : *arr) {
            if (auto k = Sooid::tryDecode(x)) imageFileKeys.push_back(*k);
        }
    }
    if (auto arr = tryParsePipeDelimitedString(tags, "IMAGEURLS")) imageUrls = *arr;
    for (const std::string &value2 : tags.getValues("FORMAT")) {  // GetValues(K): raw values
        const std::string f = lowerAscii(value2);
        if (f == "flac") format = "flac";
        else if (f == "mp3") format = "mp3";
        else if (f == "dsf") format = "dsf";
        else if (f == "dff") format = "dff";
        else if (f == "aac") format = "aac";
        else if (f == "alac") format = "alac";
        else if (f == "wav") format = "wav";
        else if (f == "ogg") format = "ogg";
        else if (f == "aiff") format = "aiff";
        else if (f == "wma") format = "Wma";
    }
    if (auto v = tryGetValue(tags, "TIDALTRACKCOPYRIGHT")) trackRights = v;
    if (auto v = tryParseInt(tags, "FORMATDETECTVERSION")) formatDetectVersion = v;
    for (const std::string &value3 : tags.getValues("SAMPLERATE")) {
        const auto sr = tryParseInt(value3);
        if (sr && (*sr % 44100 == 0 || *sr % 48000 == 0 || *sr == 8000 || *sr == 11025 || *sr == 12000 || *sr == 16000 ||
                   *sr == 22050 || *sr == 24000 || *sr == 32000)) {
            sampleRate = sr;
        }
    }
    for (const std::string &value4 : tags.getValues("MQASAMPLERATE")) {
        const auto sr = tryParseInt(value4);
        if (sr && (*sr % 44100 == 0 || *sr % 48000 == 0)) mqaSampleRate = sr;
    }
    if (auto v = tryParseInt(tags, "BITSPERSAMPLE")) bitsPerSample = v;
    if (auto v = tryGetValue(tags, "CHANNELLAYOUT")) channelLayout = v;
    if (auto v = tryParseInt(tags, "CHANNELS")) channels = v;
    if (auto v = tryParseInt(tags, "BITRATE")) bitRate = v;
    if (auto v = tryParseInt(tags, "FRAMECOUNT")) frameCount = static_cast<int64_t>(*v);
    if (auto v = tryParseToc(tags, "TOC")) toc = v;
    if (auto v = tryParseInt(tags, "TOCINDEX")) tocIndex = v;
    {
        std::optional<std::string> w = tryGetValue(tags, "WORK");
        if (!w) w = tryGetValue(tags, "COMPOSITION");
        if (!w) w = tryGetValue(tags, "\xC2\xA9WRK");  // "(c)WRK"
        if (!w) w = tryGetValue(tags, "MVNM");
        if (w) work = w;
    }
    {
        std::optional<std::string> s = tryGetValue(tags, "DISCSUBTITLE");
        if (!s) s = tryGetValue(tags, "SETSUBTITLE");
        if (!s) s = tryGetValue(tags, "SET SUBTITLE");
        if (!s) s = tryGetValue(tags, "TSST");
        if (!s) s = tryGetValue(tags, "DISCNAME");
        if (s) discSubtitle = s;
    }
    {
        std::optional<std::string> p = tryGetValue(tags, "PART");
        if (!p) p = tryGetValue(tags, "MOVEMENT");
        if (!p) p = tryGetValue(tags, "\xC2\xA9MVN");  // "(c)MVN"
        if (!p) p = tryGetValue(tags, "MVIN");
        if (p) part = p;
    }
    if (auto v = tryGetValue(tags, "SECTION")) section = v;
    if (auto v = tryGetValue(tags, "WORKID")) workId = v;
    if (auto v = tryGetValue(tags, "IMPORTDATE")) {
        DateTimeValue dt;
        if (tryParseDateTime(*v, dt)) importDate = dt;  // else: Log.WriteWarning("[musictags] invalid import date")
    }
    if (auto v = tryGetValue(tags, "VERSION")) version = v;
    if (auto v = tryParseDouble(tags, "REPLAYGAIN_TRACK_GAIN", true)) replayGainTrackGainDb = v;
    if (auto v = tryParseDouble(tags, "REPLAYGAIN_TRACK_PEAK")) replayGainTrackPeakLinear = v;
    if (auto v = tryParseDouble(tags, "REPLAYGAIN_ALBUM_GAIN", true)) replayGainAlbumGainDb = v;
    if (auto v = tryParseDouble(tags, "REPLAYGAIN_ALBUM_PEAK")) replayGainAlbumPeakLinear = v;
    {
        std::optional<double> ref;
        if (auto text = tryGetValue(tags, "REPLAYGAIN_REFERENCE_LOUDNESS")) {
            const std::string up = upperAscii(*text);
            if (endsWithOrdinal(up, "LUFS")) {
                if (auto d = parseDoubleNumber(trim(text->substr(0, text->size() - 4)))) ref = *d;
            } else if (endsWithOrdinal(up, "DB")) {
                if (auto d = parseDoubleNumber(trim(text->substr(0, text->size() - 2)))) ref = *d - 107.0;
            }
        }
        if (ref) replayGainReferenceLoudnessLUFS = ref;
    }
}

// _ParseRawTags.
void MusicTags::parseRawTags(const MultiDict &rawtags) {
    const std::vector<std::string> &artistDelims = settings_.artistDelimiters;
    const std::vector<std::string> &genreDelims = settings_.genreDelimiters;
    const std::vector<std::string> newlineSeps{"\n"};

    // TIT2/TITLE, TALB/ALBUM, TDOR, TDRC, TDRL, RELEASED, DATE, YEAR: first one that yields a value wins.
    if (!title) title = tryGetValue(rawtags, "TIT2");
    if (!title) title = tryGetValue(rawtags, "TITLE");
    if (!album) album = tryGetValue(rawtags, "TALB");
    if (!album) album = tryGetValue(rawtags, "ALBUM");
    for (const char *key : {"TDOR", "TDRC", "TDRL", "TDRL", "RELEASED", "DATE", "YEAR"}) {
        if (!releaseDate.hasValue()) releaseDate = NullDate::tryParseDate(tryGetValue(rawtags, key));
    }
    auto firstOf = [&](std::initializer_list<const char *> keys) {
        std::optional<std::string> text;
        for (const char *k : keys) {
            if (!text) text = tryGetValue(rawtags, k);
        }
        return text;
    };

    // Track number / count.
    std::optional<std::string> text = firstOf({"TRCK", "TRACK", "TRACKNUMBER"});
    {
        std::optional<int> num, count;
        if (text && tryParseNumCount(*text, num, count)) {
            if (num) trackNumber = num;
            if (count) trackCount = count;
        }
    }
    if (!trackCount) {
        text = firstOf({"TRACKTOTAL", "TRACKCOUNT", "TOTALTRACKS"});
        if (text) {
            if (const auto v = parseIntInteger(*text)) trackCount = v;  // int.Parse inside try/catch
        }
    }
    if (trackNumber && *trackNumber <= 0) trackNumber.reset();

    // Disc number / count.
    text = firstOf({"TPOS", "DISCNUMBER", "DISC", "MEDIA", "DISC #"});
    {
        std::optional<int> num2, count2;
        if (text && tryParseNumCount(*text, num2, count2)) {
            if (num2) mediaNumber = num2;
            if (count2) mediaCount = count2;
        }
    }
    if (!mediaCount) {
        text = firstOf({"DISCTOTAL", "DISCCOUNT", "TOTALDISCS", "DISCC"});
        if (text) {
            if (const auto v = parseIntInteger(*text)) mediaCount = v;
        }
    }

    // LENGTH is seconds, LENGTHMS / TLEN milliseconds.
    if (const auto text2 = tryGetValue(rawtags, "LENGTH")) {
        if (const auto v = parseIntInteger(*text2)) lengthMs = static_cast<int>(static_cast<uint32_t>(*v) * 1000u);
    }
    if (const auto text3 = tryGetValue(rawtags, "LENGTHMS")) {
        if (const auto v = parseIntInteger(*text3); v && *v > 0) lengthMs = v;
    }
    if (const auto text4 = tryGetValue(rawtags, "TLEN")) {
        if (const auto v = parseIntInteger(*text4); v && *v > 0) lengthMs = v;
    }

    // Album artist (and the performers it implies), falling back down the list.
    if (!albumArtist) {
        albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "TPE2");
        for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"TPE2"})) addNoDups(albumPerformers, v);
    }
    if (!albumArtist) albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "ALBUMARTIST");
    if (!albumArtist) albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "ALBUM_ARTIST");
    if (!albumArtist) albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "ALBUM ARTIST");
    if (!albumArtist) {
        albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "ARTIST");
        for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ARTIST"})) addNoDups(albumPerformers, v);
    }
    if (!albumArtist) {
        albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "TPE1");
        for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"TPE1"})) addNoDups(albumPerformers, v);
    }
    if (!albumArtist) {
        albumArtist = tryGetValueConcatMulti(rawtags, artistDelims, "PERFORMER");
        for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"PERFORMER"})) addNoDups(albumPerformers, v);
    }
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"COMPOSER", "TCOM"})) addNoDups(composers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ARTIST"})) addNoDups(performers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"PERFORMER", "TPE1"})) addNoDups(performers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ALBUM ARTIST"})) addNoDups(albumPerformers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ALBUMARTIST"})) addNoDups(albumPerformers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ALBUM_ARTIST"})) addNoDups(albumPerformers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ALBUMPERFORMER"})) addNoDups(albumPerformers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"SOLOIST", "SOLOISTS", "\xC2\xA9PRF"})) addNoDups(soloists, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"LYRICIST"})) addNoDups(lyricists, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"LIBRETTO", "LIBRETTIST"})) addNoDups(librettists, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"VOCALS", "VOCALIST"})) addNoDups(vocalists, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"REMIXED BY", "MIXARTIST", "REMIXER"})) addNoDups(remixedBy, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"DJMIXER"})) addNoDups(djMixers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"MIXER"})) addNoDups(mixers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ARRANGER"})) addNoDups(arrangers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ENSEMBLE"})) addNoDups(ensembles, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ORCHESTRA"})) addNoDups(orchestras, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"ENGINEER"})) addNoDups(engineers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"AUTHOR", "IWRI"})) addNoDups(authors, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"WRITER"})) addNoDups(writers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"CONDUCTOR", "TPE3", "\xC2\xA9" "CON"})) addNoDups(conductors, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"PRODUCER", "IPRO"})) addNoDups(producers, v);
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"FEATURING"})) addNoDups(featuring, v);
    for (const std::string &v : getValuesSplit(rawtags, genreDelims, {"GENRE", "STYLE"})) addNoDups(genres, v);
    for (const std::string &v : getValuesSplit(rawtags, genreDelims, {"STYLES"})) addNoDups(genres, v);
    for (const std::string &v : getValuesSplit(rawtags, genreDelims, {"GENRES"})) addNoDups(genres, v);
    for (const std::string &v : getValuesSplit(rawtags, semiLineDelimiters(), {"ROONTRACKTAG"})) addNoDups(roonTrackTags, v);
    for (const std::string &v : getValuesSplit(rawtags, semiLineDelimiters(), {"ROONALBUMTAG"})) addNoDups(roonAlbumTags, v);

    // Lyrics: LRC-looking text goes to SyncedLyrics, the rest to Lyrics (last one of each kind wins).
    for (const std::string &value33 :
         getValuesTrim(rawtags, {"SYLT", "SYNCED LYRICS", "LYRICS", "\xC2\xA9LYR", "UNSYNCED LYRICS", "USLT"})) {
        const std::string t = trim(value33);
        if (!t.empty()) {
            if (isLrcish(t)) syncedLyrics = t;
            else lyrics = t;
        }
    }

    // PERSONNEL: "Name<TAB>Role" lines (also "Name  Role" and "Name - Role").
    for (const std::string &value34 : getValuesSplit(rawtags, newlineSeps, {"PERSONNEL"})) {
        size_t num5 = value34.find('\t');
        size_t num6 = 1;
        if (num5 == std::string::npos) {
            num5 = value34.find("  ");
            num6 = 2;
        }
        if (num5 == std::string::npos) {
            num5 = value34.find(" - ");
            num6 = 3;
        }
        if (num5 == std::string::npos) continue;
        const std::string text6 = trim(value34.substr(0, num5));
        const std::string text7 = trim(value34.substr(num5 + num6));
        if (!isNullOrWhiteSpace(text6) && !isNullOrWhiteSpace(text7)) {
            // The C# adds the whole text7 once per comma-separated piece (not the piece itself).
            const std::vector<std::string> pieces = splitChars(text7, ",", true);
            for (size_t i = 0; i < pieces.size(); ++i) personnel.emplace_back(text6, trim(text7));
        }
    }
    // INVOLVEDPEOPLE / TIPL / IPLS / TMCL.
    for (const std::string &value35 : getValuesSplit(rawtags, newlineSeps, {"INVOLVEDPEOPLE", "TIPL", "IPLS", "TMCL"})) {
        static const std::regex re1(R"re(([^\(]+)\(([^\)]+)\))re", std::regex::ECMAScript);
        static const std::regex re2(R"re(([^\[]+)\[([^\]]+)\])re", std::regex::ECMAScript);
        std::smatch match;
        const std::string trimmed = trim(value35);
        if (std::regex_search(trimmed, match, re1)) {
            const std::string item = match[1].str();
            std::string text8 = match[2].str();
            const std::string t8 = trim(text8);
            std::smatch match2;
            if (std::regex_search(t8, match2, re2)) text8 = trim(match2[1].str()) + " [" + trim(match2[2].str()) + "]";
            personnel.emplace_back(item, text8);
            continue;
        }
        if (value35.find("0x00") != std::string::npos) {
            std::vector<std::string> array2 = splitAny(value35, {"0x00"}, false);
            for (std::string &x : array2) x = trim(x);
            if (array2.size() % 2 == 0) {
                for (size_t i = 0; i < array2.size(); i += 2) personnel.emplace_back(trim(array2[i + 1]), trim(array2[i]));
                continue;
            }
        }
        if (value35.find(';') == std::string::npos) continue;
        std::vector<std::string> array3 = splitChars(value35, ";", false);
        for (std::string &x : array3) x = trim(x);
        const bool allColon = std::all_of(array3.begin(), array3.end(), [](const std::string &x) { return x.find(':') != std::string::npos; });
        if (allColon) {
            for (const std::string &obj6 : array3) {
                const size_t n8 = obj6.find(':');
                const std::string item4 = trim(obj6.substr(0, n8));
                const std::string item5 = trim(obj6.substr(n8 + 1));
                personnel.emplace_back(item5, item4);
            }
        } else if (array3.size() % 2 == 0) {
            for (size_t i = 0; i < array3.size(); i += 2) personnel.emplace_back(trim(array3[i + 1]), trim(array3[i]));
        }
    }

    for (const std::string &v : getValuesTrim(rawtags, {"BARCODE", "UPC", "EAN/UPN"})) productCode = v;
    for (const std::string &v : getValuesTrim(rawtags, {"CATALOGNUMBER", "CATALOGUE #", "CATALOGNO", "CATALOG NUMBER",
                                                       "CATALOGUE NUMBER", "CATALOG", "CATALOGUE", "LABELNO"})) {
        catalogNumber = v;
    }
    for (const std::string &v : getValuesSplit(rawtags, artistDelims, {"TPUB", "ORGANIZATION", "LABEL"})) labels.push_back(v);
    for (const std::string &v : getValuesTrim(rawtags, {"TSRC", "ISRC"})) isrc = v;
    for (const std::string &v : getValuesTrim(rawtags, {"RELEASECOUNTRY", "COUNTRY", "RELEASE COUNTRY"})) country = v;
    for (const std::string &v : getValuesTrim(rawtags, {"ORIGINALDATE", "TDOR", "TORY", "ORIGINALRELEASEDATE"})) {
        originalReleaseDate = NullDate::tryParseDate(&v);
    }
    for (const std::string &v : getValuesTrim(rawtags, {"RECORDING DATE", "PERFORMANCE DATE", "RECORDINGDATE", "PERFORMANCEDATE"})) {
        performanceDate = NullDate::tryParseDate(&v);
    }
    for (const std::string &v : getValuesTrim(rawtags, {"RECORDING END DATE", "PERFORMANCE END DATE", "RECORDINGENDDATE", "PERFORMANCEENDDATE"})) {
        performanceEndDate = NullDate::tryParseDate(&v);
    }
    for (const std::string &v : getValuesTrim(rawtags, {"RECORDING START DATE", "PERFORMANCE START DATE", "RECORDINGSTARTDATE", "PERFORMANCESTARTDATE"})) {
        performanceStartDate = NullDate::tryParseDate(&v);
    }
    for (const std::string &v : getValuesTrim(rawtags, {"RECORDING LOCATION", "PERFORMANCE LOCATION", "RECORDINGLOCATION", "PERFORMANCELOCATION", "LOCATION"})) {
        performanceLocation = v;
    }

    if (const auto text9 = tryGetValue(rawtags, "ITUNESIMPORTDATE")) {
        DateTimeValue dt;
        if (tryParseDateTime(*text9, dt)) itunesImportDate = dt;  // else: Log.WriteWarning("[musictags] invalid itunes import date")
    }
    // The three store import dates are DateTime.FromBinary(Utils.ParseLong(text)); a bad number or range throws out of the ctor.
    auto importDateOf = [&](const char *key) -> std::optional<DateTimeValue> {
        const auto t = tryGetValue(rawtags, key);
        if (!t) return std::nullopt;
        const auto bin = parseLongNumber(*t);
        if (!bin) throw ParseError(std::string("long.Parse failed for ") + key);
        return DateTimeValue::fromBinary(*bin);
    };
    if (auto v = importDateOf("TIDALIMPORTDATE")) tidalImportDate = v;
    if (auto v = importDateOf("QOBUZIMPORTDATE")) qobuzImportDate = v;
    if (auto v = importDateOf("KKBOXIMPORTDATE")) kkboxImportDate = v;
    if (const auto text13 = tryGetValue(rawtags, "ITUNESPLAYCOUNT")) {
        const auto v = parseIntInteger(*text13);  // Convert.ToInt32: FormatException / OverflowException escape
        if (!v) throw ParseError("Convert.ToInt32 failed for ITUNESPLAYCOUNT");
        itunesPlayCount = v;
    }

    const std::optional<std::string> tcon = tryGetValue(rawtags, "TCON");
    if (rawtags.containsKey("PCST") || (tcon && *tcon == "Podcast") || rawtags.containsKey("ISPODCAST")) {
        isMusic = false;
        isPodcast = true;
    }
    // "PCSp" is mixed case in the C#; the normalized keys are all upper-case, so it never matches there either.
    if (rawtags.containsKey("PCSp") || (tcon && *tcon == "Literature") || rawtags.containsKey("ISAUDIOBOOK")) {
        isMusic = false;
        isAudioBook = true;
    }
    if (rawtags.containsKey("ISOTHERNONMUSIC")) isMusic = false;
    if (rawtags.contains("ROONRADIOBAN")) {
        const auto v = tryGetValue(rawtags, "ROONRADIOBAN");
        if (!v) throw ParseError("NullReferenceException: blank ROONRADIOBAN");  // IsBooleanTrue(null)
        if (isBooleanTrue(*v)) isRadioBan = true;
    }
    for (const std::string &value46 : getValuesTrim(rawtags, {"ENCODER", "ENCODEDBY"})) {
        if (value46.find("MQAEncode") != std::string::npos) {
            if (const auto n10 = tryParseInt(rawtags, "ORFS")) mqaSampleRate = n10;
            if (const auto n11 = tryParseInt(rawtags, "ORIGINALSAMPLERATE")) mqaSampleRate = n11;
        }
    }
    for (const char *key : {"MEDIATYPE", "MEDIA_TYPE", "RELEASETYPE", "RELEASE_TYPE", "MUSICBRAINZ ALBUM TYPE"}) {
        const auto t = tryGetValue(rawtags, key);
        if (t && lowerAscii(*t) == "bootleg") isBootleg = true;
    }
}

// _FixMissingMediaTrackNumbers.
void MusicTags::fixMissingMediaTrackNumbers(const std::optional<std::string> &originalpath) {
    std::optional<int> mediaNumberFromTitle;
    if (originalpath) {
        std::optional<int> medianum, tracknum;
        tryGetMediaTrackNumbersFromPath(*originalpath, medianum, tracknum);
        trackNumberFromFilename = tracknum;
        mediaNumberFromFilename = medianum;
    }
    if (album) {
        std::string normalized;
        std::optional<int> medianum2;
        if (tryGetMediaNumberFromTitle(*album, normalized, medianum2)) {
            album = normalized;
            mediaNumberFromTitle = medianum2;
        }
    }
    if (!mediaNumber && mediaNumberFromTitle) mediaNumber = mediaNumberFromTitle;
    if (mediaCount && mediaNumber && *mediaCount < *mediaNumber) mediaCount = mediaNumber;
}

}  // namespace loom::daemon2::media
