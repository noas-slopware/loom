// String helpers for UTF-8 std::string, with the semantics of the Qt calls they replace
// (QString::trimmed, QString::number, QString::toInt, QString::left on UTF-16 units, ...).
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace loom::base {

// ---- ASCII ---------------------------------------------------------------------------------------
std::string toLowerAscii(std::string_view s);
std::string toUpperAscii(std::string_view s);
bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b);
bool startsWithIgnoreCaseAscii(std::string_view s, std::string_view prefix);
inline bool isAsciiDigit(char c) { return c >= '0' && c <= '9'; }
inline bool isAsciiSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

// ---- whitespace ----------------------------------------------------------------------------------
// QString::trimmed(): strips QChar::isSpace() code points (ASCII whitespace, U+0085, U+00A0, U+1680,
// U+2000..U+200A, U+2028, U+2029, U+202F, U+205F, U+3000) from both ends.
std::string trimmed(std::string_view s);
// QString::simplified(): trimmed, and every inner run of whitespace becomes one ' '.
std::string simplified(std::string_view s);
std::string_view trimmedAscii(std::string_view s);
bool isSpaceCodePoint(char32_t c);

// ---- split / join / replace ----------------------------------------------------------------------
// QString::split(sep, KeepEmptyParts) unless skipEmpty.
std::vector<std::string> split(std::string_view s, std::string_view sep, bool skipEmpty = false);
std::vector<std::string> split(std::string_view s, char sep, bool skipEmpty = false);
std::string join(const std::vector<std::string> &parts, std::string_view sep);
std::string replaceAll(std::string_view s, std::string_view from, std::string_view to);
inline bool contains(std::string_view s, std::string_view needle) { return s.find(needle) != std::string_view::npos; }
bool containsIgnoreCaseAscii(std::string_view s, std::string_view needle);

// ---- numbers (QString::number / QString::toXxx) --------------------------------------------------
// QString::number(double) / QVariant(double).toString(): shortest round-trip digits, fixed or
// scientific whichever is shorter (fixed on a tie), exponent with at least two digits, "-0" -> "0".
std::string formatDouble(double v);
// printf-style "%.*g" (QString::number(v, 'g', precision)).
std::string formatDoubleG(double v, int precision);
// QString::toLongLong / toULongLong / toInt (base 10, surrounding whitespace allowed, nothing else).
std::optional<int64_t> parseInt64(std::string_view s);
std::optional<uint64_t> parseUInt64(std::string_view s);
std::optional<int32_t> parseInt32(std::string_view s);
// QString::toDouble(): surrounding whitespace allowed, C locale.
std::optional<double> parseDouble(std::string_view s);
// qEnvironmentVariableIntValue(): base auto-detected (0x.., 0..), 0 when unset or invalid.
int envInt(const char *name, bool *ok = nullptr);
std::string envString(const char *name);

// ---- UTF-8 ---------------------------------------------------------------------------------------
// QString::fromUtf8(...).toUtf8(): every invalid sequence becomes U+FFFD.
std::string utf8Sanitized(std::string_view s);
bool isValidUtf8(std::string_view s);
// Decode one code point at s[i]; advances i. Invalid bytes decode as U+FFFD (one byte consumed).
char32_t utf8Next(std::string_view s, size_t &i);
void appendUtf8(std::string &out, char32_t cp);
// Lengths and cuts in UTF-16 code units, the unit of QString::size()/left()/mid(). A cut never
// splits a surrogate pair (Qt's would; the result here stays valid UTF-8, one unit shorter).
size_t utf16Length(std::string_view s);
std::string utf16Left(std::string_view s, size_t units);
std::string utf16Mid(std::string_view s, size_t pos, size_t units = SIZE_MAX);
// Same in code points.
size_t codePointLength(std::string_view s);
std::string codePointLeft(std::string_view s, size_t n);
std::string codePointMid(std::string_view s, size_t pos, size_t n = SIZE_MAX);
// QString comparison order (UTF-16 code units), for keys sorted like QMap<QString, ...>.
int compareUtf16(std::string_view a, std::string_view b);

// ---- locale ---------------------------------------------------------------------------------------
// QString::localeAwareCompare(): strcoll() under setlocale(LC_COLLATE, ""), which initCollation()
// sets once (only LC_COLLATE; numbers keep the C locale). Qt itself uses ICU's collator: see
// docs in Strings.cpp for where the two orders differ.
void initCollation();
int localeAwareCompare(std::string_view a, std::string_view b);

} // namespace loom::base
