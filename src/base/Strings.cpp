#include "Strings.h"

#include <cstdint>
#include <charconv>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace loom::base {

// ---- ASCII ---------------------------------------------------------------------------------------

std::string toLowerAscii(std::string_view s)
{
    std::string out(s);
    for (char &c : out)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return out;
}

std::string toUpperAscii(std::string_view s)
{
    std::string out(s);
    for (char &c : out)
        if (c >= 'a' && c <= 'z')
            c = char(c - 'a' + 'A');
    return out;
}

namespace {
char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c; }
} // namespace

bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (lowerAscii(a[i]) != lowerAscii(b[i]))
            return false;
    return true;
}

bool startsWithIgnoreCaseAscii(std::string_view s, std::string_view prefix)
{
    return s.size() >= prefix.size() && equalsIgnoreCaseAscii(s.substr(0, prefix.size()), prefix);
}

bool containsIgnoreCaseAscii(std::string_view s, std::string_view needle)
{
    if (needle.empty())
        return true;
    if (needle.size() > s.size())
        return false;
    for (size_t i = 0; i + needle.size() <= s.size(); ++i)
        if (equalsIgnoreCaseAscii(s.substr(i, needle.size()), needle))
            return true;
    return false;
}

// ---- UTF-8 ---------------------------------------------------------------------------------------

char32_t utf8Next(std::string_view s, size_t &i)
{
    const auto b0 = static_cast<unsigned char>(s[i]);
    if (b0 < 0x80) {
        ++i;
        return b0;
    }
    int len = 0;
    char32_t cp = 0;
    char32_t min = 0;
    if ((b0 & 0xe0) == 0xc0) { len = 2; cp = b0 & 0x1f; min = 0x80; }
    else if ((b0 & 0xf0) == 0xe0) { len = 3; cp = b0 & 0x0f; min = 0x800; }
    else if ((b0 & 0xf8) == 0xf0) { len = 4; cp = b0 & 0x07; min = 0x10000; }
    else {
        ++i;
        return 0xfffd;
    }
    if (i + size_t(len) > s.size()) {
        ++i;
        return 0xfffd;
    }
    for (int k = 1; k < len; ++k) {
        const auto b = static_cast<unsigned char>(s[i + size_t(k)]);
        if ((b & 0xc0) != 0x80) {
            ++i;
            return 0xfffd;
        }
        cp = (cp << 6) | (b & 0x3f);
    }
    if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
        ++i;
        return 0xfffd;
    }
    i += size_t(len);
    return cp;
}

void appendUtf8(std::string &out, char32_t cp)
{
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xc0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3f));
    } else if (cp < 0x10000) {
        out += char(0xe0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3f));
        out += char(0x80 | (cp & 0x3f));
    } else {
        out += char(0xf0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3f));
        out += char(0x80 | ((cp >> 6) & 0x3f));
        out += char(0x80 | (cp & 0x3f));
    }
}

bool isValidUtf8(std::string_view s)
{
    size_t i = 0;
    while (i < s.size()) {
        if (uint64_t eight; s.size() - i >= sizeof eight && (std::memcpy(&eight, s.data() + i, sizeof eight), !(eight & 0x8080808080808080u))) {
            i += sizeof eight;
            continue;
        }
        if (static_cast<unsigned char>(s[i]) < 0x80) {
            ++i;
            continue;
        }
        const size_t before = i;
        const char32_t cp = utf8Next(s, i);
        if (cp == 0xfffd && !(i - before == 3 && s.substr(before, 3) == "\xef\xbf\xbd"))
            return false;
    }
    return true;
}

std::string utf8Sanitized(std::string_view s)
{
    if (isValidUtf8(s))
        return std::string(s);
    std::string out;
    out.reserve(s.size() + 8);
    size_t i = 0;
    while (i < s.size())
        appendUtf8(out, utf8Next(s, i));
    return out;
}

size_t utf16Length(std::string_view s)
{
    size_t n = 0;
    size_t i = 0;
    while (i < s.size())
        n += utf8Next(s, i) >= 0x10000 ? 2 : 1;
    return n;
}

std::string utf16Mid(std::string_view s, size_t pos, size_t units)
{
    size_t i = 0;
    size_t at = 0;
    while (i < s.size() && at < pos) {
        const size_t before = i;
        const char32_t cp = utf8Next(s, i);
        at += cp >= 0x10000 ? 2 : 1;
        if (at > pos) {   // pos fell inside a pair: start after it
            (void)before;
            break;
        }
    }
    std::string out;
    size_t taken = 0;
    while (i < s.size()) {
        size_t j = i;
        const char32_t cp = utf8Next(s, j);
        const size_t w = cp >= 0x10000 ? 2 : 1;
        if (units != SIZE_MAX && taken + w > units)
            break;
        out.append(s.substr(i, j - i));
        taken += w;
        i = j;
    }
    return out;
}

std::string utf16Left(std::string_view s, size_t units) { return utf16Mid(s, 0, units); }

size_t codePointLength(std::string_view s)
{
    size_t n = 0;
    size_t i = 0;
    while (i < s.size()) {
        utf8Next(s, i);
        ++n;
    }
    return n;
}

std::string codePointMid(std::string_view s, size_t pos, size_t n)
{
    size_t i = 0;
    for (size_t k = 0; k < pos && i < s.size(); ++k)
        utf8Next(s, i);
    const size_t start = i;
    for (size_t k = 0; (n == SIZE_MAX || k < n) && i < s.size(); ++k)
        utf8Next(s, i);
    return std::string(s.substr(start, i - start));
}

std::string codePointLeft(std::string_view s, size_t n) { return codePointMid(s, 0, n); }

int compareUtf16(std::string_view a, std::string_view b)
{
    // Code point order equals UTF-16 order except that U+E000..U+FFFF sort after the surrogate
    // pairs (U+10000 and up) in UTF-16. Map each code point to its first UTF-16 unit, then the second.
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const char32_t ca = utf8Next(a, i);
        const char32_t cb = utf8Next(b, j);
        if (ca == cb)
            continue;
        auto unit = [](char32_t c) -> uint32_t {
            return c >= 0x10000 ? 0xd800 + ((c - 0x10000) >> 10) : c;
        };
        const uint32_t ua = unit(ca), ub = unit(cb);
        if (ua != ub)
            return ua < ub ? -1 : 1;
        // Same high surrogate: compare low surrogates.
        return ca < cb ? -1 : 1;
    }
    if (i < a.size())
        return 1;
    if (j < b.size())
        return -1;
    return 0;
}

// ---- whitespace ----------------------------------------------------------------------------------

bool isSpaceCodePoint(char32_t c)
{
    return (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0x85 || c == 0xa0 || c == 0x1680
        || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f
        || c == 0x3000;
}

std::string trimmed(std::string_view s)
{
    size_t i = 0;
    size_t start = s.size();
    size_t end = 0;
    while (i < s.size()) {
        const size_t before = i;
        const char32_t cp = utf8Next(s, i);
        if (!isSpaceCodePoint(cp)) {
            if (start == s.size())
                start = before;
            end = i;
        }
    }
    if (start == s.size())
        return {};
    return std::string(s.substr(start, end - start));
}

std::string simplified(std::string_view s)
{
    std::string out;
    bool pendingSpace = false;
    size_t i = 0;
    while (i < s.size()) {
        const size_t before = i;
        const char32_t cp = utf8Next(s, i);
        if (isSpaceCodePoint(cp)) {
            pendingSpace = !out.empty();
            continue;
        }
        if (pendingSpace) {
            out += ' ';
            pendingSpace = false;
        }
        out.append(s.substr(before, i - before));
    }
    return out;
}

std::string_view trimmedAscii(std::string_view s)
{
    while (!s.empty() && isAsciiSpace(s.front()))
        s.remove_prefix(1);
    while (!s.empty() && isAsciiSpace(s.back()))
        s.remove_suffix(1);
    return s;
}

// ---- split / join --------------------------------------------------------------------------------

std::vector<std::string> split(std::string_view s, std::string_view sep, bool skipEmpty)
{
    std::vector<std::string> out;
    if (sep.empty()) {
        out.emplace_back(s);
        return out;
    }
    size_t start = 0;
    for (;;) {
        const size_t at = s.find(sep, start);
        const std::string_view part = s.substr(start, at == std::string_view::npos ? std::string_view::npos : at - start);
        if (!skipEmpty || !part.empty())
            out.emplace_back(part);
        if (at == std::string_view::npos)
            break;
        start = at + sep.size();
    }
    return out;
}

std::vector<std::string> split(std::string_view s, char sep, bool skipEmpty)
{
    return split(s, std::string_view(&sep, 1), skipEmpty);
}

std::string join(const std::vector<std::string> &parts, std::string_view sep)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i)
            out.append(sep);
        out.append(parts[i]);
    }
    return out;
}

std::string replaceAll(std::string_view s, std::string_view from, std::string_view to)
{
    if (from.empty())
        return std::string(s);
    std::string out;
    size_t start = 0;
    for (;;) {
        const size_t at = s.find(from, start);
        if (at == std::string_view::npos) {
            out.append(s.substr(start));
            return out;
        }
        out.append(s.substr(start, at - start));
        out.append(to);
        start = at + from.size();
    }
}

// ---- numbers -------------------------------------------------------------------------------------

std::string formatDouble(double v)
{
    if (std::isnan(v))
        return "nan";
    if (std::isinf(v))
        return v < 0 ? "-inf" : "inf";
    if (v == 0)
        return "0";
    char buf[64];
    const auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    const std::string sci(buf, r.ptr);
    const bool neg = sci[0] == '-';
    size_t p = neg ? 1 : 0;
    std::string digits;
    while (p < sci.size() && sci[p] != 'e') {
        if (sci[p] != '.')
            digits += sci[p];
        ++p;
    }
    const int exp = std::atoi(sci.c_str() + p + 1);
    const size_t n = digits.size();
    size_t fixedLen;
    if (exp >= 0)
        fixedLen = n <= size_t(exp) + 1 ? size_t(exp) + 1 : n + 1;
    else
        fixedLen = 2 + size_t(-exp - 1) + n;
    const size_t sciLen = sci.size() - (neg ? 1 : 0);
    if (fixedLen > sciLen)
        return sci;
    std::string out = neg ? "-" : "";
    if (exp >= 0) {
        if (n <= size_t(exp) + 1) {
            out += digits;
            out.append(size_t(exp) + 1 - n, '0');
        } else {
            out += digits.substr(0, size_t(exp) + 1);
            out += '.';
            out += digits.substr(size_t(exp) + 1);
        }
    } else {
        out += "0.";
        out.append(size_t(-exp - 1), '0');
        out += digits;
    }
    return out;
}

std::string formatDoubleG(double v, int precision)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*g", precision, v);
    return buf;
}

std::optional<int64_t> parseInt64(std::string_view s)
{
    s = trimmedAscii(s);
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    if (s.empty() || s.front() == '+')
        return std::nullopt;
    int64_t v = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 10);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size())
        return std::nullopt;
    return v;
}

std::optional<uint64_t> parseUInt64(std::string_view s)
{
    s = trimmedAscii(s);
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    if (s.empty() || s.front() == '-' || s.front() == '+')
        return std::nullopt;
    uint64_t v = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 10);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size())
        return std::nullopt;
    return v;
}

std::optional<int32_t> parseInt32(std::string_view s)
{
    const auto v = parseInt64(s);
    if (!v || *v < INT32_MIN || *v > INT32_MAX)
        return std::nullopt;
    return int32_t(*v);
}

std::optional<double> parseDouble(std::string_view s)
{
    s = trimmedAscii(s);
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    if (s.empty() || s.front() == '+')
        return std::nullopt;
    double v = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), v, std::chars_format::general);
    if (r.ec != std::errc() || r.ptr != s.data() + s.size())
        return std::nullopt;
    return v;
}

int envInt(const char *name, bool *ok)
{
    if (ok)
        *ok = false;
    const char *v = std::getenv(name);
    if (!v || !*v)
        return 0;
    char *end = nullptr;
    const long long n = std::strtoll(v, &end, 0);
    if (!end || *end != '\0' || n < INT32_MIN || n > INT32_MAX)
        return 0;
    if (ok)
        *ok = true;
    return int(n);
}

std::string envString(const char *name)
{
    const char *v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

// ---- locale ---------------------------------------------------------------------------------------
//
// Qt (built with ICU on Arch) collates with ICU's root/locale collator; glibc's strcoll uses the
// ISO 14651 tables of the LC_COLLATE locale. Both put letters case- and accent-insensitively first,
// but they differ in details: glibc ignores punctuation and spaces at the first level for most
// locales ("Ab C" vs "AbC"), orders CJK ideographs by code point while ICU's root collation uses the
// radical-stroke/UCA order, and in the C/POSIX locale strcoll is plain byte order.

void initCollation()
{
    static std::once_flag once;
    std::call_once(once, [] { std::setlocale(LC_COLLATE, ""); });
}

int localeAwareCompare(std::string_view a, std::string_view b)
{
    initCollation();
    const std::string sa(a), sb(b);
    const int r = std::strcoll(sa.c_str(), sb.c_str());
    return r < 0 ? -1 : r > 0 ? 1 : 0;
}

} // namespace loom::base
