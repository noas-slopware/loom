// The few Unicode facts the Qt calls we replaced relied on: QChar::isLetter / isDigit /
// isLetterOrNumber and QString::normalized(NormalizationForm_C). Self-contained: the tables are
// generated from Python's unicodedata (tools/gen-unicode-tables.py -> UnicodeData.inc, Unicode 16.0),
// so loom_base needs no ICU, no libunistring and no libc locale data.
#pragma once

#include <string>
#include <string_view>

namespace loom::base {

// The Unicode version of the tables ("16.0.0").
const char *unicodeDataVersion();

// General category of one code point (not a UTF-16 unit: a surrogate is Cs, neither letter nor digit,
// which is how QChar sees each half of a pair).
// isLetter:         Lu Ll Lt Lm Lo                 (QChar::isLetter)
// isDigit:          Nd                             (QChar::isDigit)
// isLetterOrNumber: Lu Ll Lt Lm Lo, Nd Nl No       (QChar::isLetterOrNumber)
bool isLetter(char32_t cp);
bool isDigit(char32_t cp);
bool isLetterOrNumber(char32_t cp);

// Canonical combining class (0 for starters and for anything unassigned).
int combiningClass(char32_t cp);

// NFC of UTF-8 text: full canonical decomposition, canonical ordering, canonical composition,
// Hangul algorithmically (UAX #15). Invalid UTF-8 becomes U+FFFD first (QString::fromUtf8 does the
// same). Code points unassigned in this Unicode version pass through unchanged.
std::string normalizeNfc(std::string_view utf8);

} // namespace loom::base
