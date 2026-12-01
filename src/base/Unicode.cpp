#include "Unicode.h"

#include "Strings.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace loom::base {

namespace {

enum class CharClass : uint8_t { Letter, Digit, Number };
struct CharClassRange { char32_t first, last; CharClass cls; };
struct CombiningRange { char32_t first, last; uint8_t ccc; };
struct Decomposition { char32_t cp, first, second; };       // second 0: singleton
struct Composition { char32_t first, second, composite; };  // sorted by (first, second)
struct CaseRange { char32_t first, last; int32_t delta; uint8_t step; };   // cp + delta for first, first+step, ... <= last
struct SpecialCase { char32_t cp; char32_t to[3]; };                        // full mapping, 0-terminated when shorter

using enum CharClass;

#include "UnicodeData.inc"

// Hangul syllables (UAX #15 / Unicode ch. 3.12).
constexpr char32_t kSBase = 0xAC00, kLBase = 0x1100, kVBase = 0x1161, kTBase = 0x11A7;
constexpr char32_t kLCount = 19, kVCount = 21, kTCount = 28, kNCount = kVCount * kTCount, kSCount = kLCount * kNCount;

std::optional<CharClass> classOf(char32_t cp)
{
    // The last range starting at or before cp.
    const auto it = std::upper_bound(std::begin(kCharClasses), std::end(kCharClasses), cp,
                                     [](char32_t c, const CharClassRange &r) { return c < r.first; });
    if (it == std::begin(kCharClasses))
        return std::nullopt;
    const CharClassRange &r = *(it - 1);
    if (cp > r.last)
        return std::nullopt;
    return r.cls;
}

const Decomposition *findDecomposition(char32_t cp)
{
    const auto it = std::lower_bound(std::begin(kDecompositions), std::end(kDecompositions), cp,
                                     [](const Decomposition &d, char32_t c) { return d.cp < c; });
    return it != std::end(kDecompositions) && it->cp == cp ? &*it : nullptr;
}

// Full canonical decomposition of one code point, appended.
void decompose(char32_t cp, std::vector<char32_t> &out)
{
    if (cp < 0xC0) {   // nothing below U+00C0 decomposes
        out.push_back(cp);
        return;
    }
    if (cp >= kSBase && cp < kSBase + kSCount) {
        const char32_t s = cp - kSBase;
        out.push_back(kLBase + s / kNCount);
        out.push_back(kVBase + (s % kNCount) / kTCount);
        if (s % kTCount != 0)
            out.push_back(kTBase + s % kTCount);
        return;
    }
    if (const Decomposition *d = findDecomposition(cp)) {
        decompose(d->first, out);
        if (d->second)
            decompose(d->second, out);
        return;
    }
    out.push_back(cp);
}

// The primary composite of a starter and a following code point, or 0.
char32_t compose(char32_t a, char32_t b)
{
    if (a >= kLBase && a < kLBase + kLCount && b >= kVBase && b < kVBase + kVCount)
        return kSBase + ((a - kLBase) * kVCount + (b - kVBase)) * kTCount;
    if (a >= kSBase && a < kSBase + kSCount && (a - kSBase) % kTCount == 0 && b > kTBase && b < kTBase + kTCount)
        return a + (b - kTBase);
    const auto it = std::lower_bound(std::begin(kCompositions), std::end(kCompositions), std::pair{a, b},
                                     [](const Composition &c, const std::pair<char32_t, char32_t> &k) {
                                         return c.first != k.first ? c.first < k.first : c.second < k.second;
                                     });
    return it != std::end(kCompositions) && it->first == a && it->second == b ? it->composite : 0;
}

} // namespace

const char *unicodeDataVersion() { return kUnicodeDataVersion; }

bool isLetter(char32_t cp)
{
    return classOf(cp) == Letter;
}

bool isDigit(char32_t cp)
{
    return classOf(cp) == Digit;
}

bool isLetterOrNumber(char32_t cp)
{
    return classOf(cp).has_value();
}

int combiningClass(char32_t cp)
{
    if (cp < 0x300)   // the first combining mark
        return 0;
    const auto it = std::upper_bound(std::begin(kCombining), std::end(kCombining), cp,
                                     [](char32_t c, const CombiningRange &r) { return c < r.first; });
    if (it == std::begin(kCombining) || cp > (it - 1)->last)
        return 0;
    return (it - 1)->ccc;
}

namespace {

// Full canonical decomposition of UTF-8 text, in canonical order (NFD as code points).
std::vector<char32_t> decomposedOrdered(std::string_view utf8)
{
    std::vector<char32_t> cps;
    cps.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();)
        decompose(utf8Next(utf8, i), cps);

    // Canonical ordering: every run of non-starters is stably sorted by combining class.
    for (size_t i = 0; i < cps.size();) {
        if (combiningClass(cps[i]) == 0) {
            ++i;
            continue;
        }
        size_t j = i;
        while (j < cps.size() && combiningClass(cps[j]) != 0)
            ++j;
        std::stable_sort(cps.begin() + i, cps.begin() + j,
                         [](char32_t a, char32_t b) { return combiningClass(a) < combiningClass(b); });
        i = j;
    }
    return cps;
}

bool isAscii(std::string_view s)
{
    return std::ranges::all_of(s, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

// QString::fromUtf8 drops one leading byte order mark; every function here takes text as that call
// would have read it.
std::string_view stripBom(std::string_view s)
{
    return s.starts_with("\xEF\xBB\xBF") ? s.substr(3) : s;
}

} // namespace

std::string normalizeNfd(std::string_view utf8)
{
    utf8 = stripBom(utf8);
    if (isAscii(utf8))
        return std::string(utf8);
    std::string result;
    result.reserve(utf8.size() + utf8.size() / 2);
    for (const char32_t cp : decomposedOrdered(utf8))
        appendUtf8(result, cp);
    return result;
}

std::string normalizeNfc(std::string_view utf8)
{
    utf8 = stripBom(utf8);
    if (isAscii(utf8))
        return std::string(utf8);

    const std::vector<char32_t> cps = decomposedOrdered(utf8);

    // Canonical composition: each code point composes into the last starter unless something of an
    // equal or higher class sits between them.
    std::vector<char32_t> out;
    out.reserve(cps.size());
    size_t starter = SIZE_MAX;   // index in `out` of the last starter
    int lastClass = 0;           // class of the last code point kept, 0 when it is the starter itself
    for (const char32_t cp : cps) {
        const int cc = combiningClass(cp);
        if (starter != SIZE_MAX && (lastClass < cc || lastClass == 0)) {
            if (const char32_t c = compose(out[starter], cp)) {
                out[starter] = c;
                continue;
            }
        }
        if (cc == 0) {
            starter = out.size();
            lastClass = 0;
        } else {
            lastClass = cc;
        }
        out.push_back(cp);
    }

    std::string result;
    result.reserve(utf8.size());
    for (const char32_t cp : out)
        appendUtf8(result, cp);
    return result;
}

// ---- case ----------------------------------------------------------------------------------------

namespace {

// The simple (one code point) mapping of cp in one of the CaseRange tables, or cp itself.
template <size_t N>
char32_t simpleMap(const CaseRange (&table)[N], char32_t cp)
{
    const auto it = std::upper_bound(std::begin(table), std::end(table), cp,
                                     [](char32_t c, const CaseRange &r) { return c < r.first; });
    if (it == std::begin(table))
        return cp;
    const CaseRange &r = *(it - 1);
    if (cp > r.last || (cp - r.first) % r.step != 0)
        return cp;
    return static_cast<char32_t>(static_cast<int64_t>(cp) + r.delta);
}

template <size_t N>
const SpecialCase *findSpecial(const SpecialCase (&table)[N], char32_t cp)
{
    const auto it = std::lower_bound(std::begin(table), std::end(table), cp,
                                     [](const SpecialCase &c, char32_t v) { return c.cp < v; });
    return it != std::end(table) && it->cp == cp ? &*it : nullptr;
}

// QString::toLower / toUpper of one code point: the full mapping when it is longer than one code point,
// else the simple one (QChar::toLower / toUpper).
template <size_t NS, size_t NP>
void appendFull(std::string &out, const CaseRange (&simple)[NS], const SpecialCase (&special)[NP], char32_t cp)
{
    if (const SpecialCase *sp = findSpecial(special, cp)) {
        for (const char32_t c : sp->to)
            if (c)
                appendUtf8(out, c);
        return;
    }
    appendUtf8(out, simpleMap(simple, cp));
}

// The UTF-16 units a QString would hold for UTF-8 text.
std::u16string toUtf16(std::string_view utf8)
{
    std::u16string out;
    out.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();) {
        const char32_t cp = utf8Next(utf8, i);
        if (cp >= 0x10000) {
            out.push_back(static_cast<char16_t>(0xD800 + ((cp - 0x10000) >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + ((cp - 0x10000) & 0x3FF)));
        } else {
            out.push_back(static_cast<char16_t>(cp));
        }
    }
    return out;
}

bool isHighSurrogate(char32_t c) { return (c & 0xFFFFFC00) == 0xD800; }
bool isLowSurrogate(char32_t c) { return (c & 0xFFFFFC00) == 0xDC00; }
char32_t surrogateToUcs4(char32_t high, char32_t low) { return (high << 10) + low - ((0xD800u << 10) + 0xDC00u - 0x10000u); }

char32_t foldCp(char32_t cp) { return simpleMap(kFoldSimple, cp); }

// qstring.cpp foldCase(char16_t ch, char32_t &last): fold a unit, a low surrogate after a high one
// as the whole pair.
char32_t foldCaseTracking(char16_t ch, char32_t &last)
{
    char32_t ucs4 = ch;
    if (isLowSurrogate(ucs4) && isHighSurrogate(last))
        ucs4 = surrogateToUcs4(last, ucs4);
    last = ch;
    return foldCp(ucs4);
}

// qstring.cpp foldCase(const char16_t *ch, const char16_t *start).
char32_t foldCaseAt(const char16_t *ch, const char16_t *start)
{
    char32_t ucs4 = *ch;
    if (isLowSurrogate(ucs4) && ch > start && isHighSurrogate(*(ch - 1)))
        ucs4 = surrogateToUcs4(*(ch - 1), ucs4);
    return foldCp(ucs4);
}

// qstring.cpp ucstricmp.
int ucsIcmp(const char16_t *a, size_t alen, const char16_t *b, size_t blen)
{
    char32_t alast = 0, blast = 0;
    const size_t l = std::min(alen, blen);
    size_t i = 0;
    for (; i < l; ++i) {
        const int diff = static_cast<int>(foldCaseTracking(a[i], alast) - foldCaseTracking(b[i], blast));
        if (diff)
            return diff;
    }
    if (i == alen)
        return i == blen ? 0 : -1;
    return 1;
}

// s[0] = s.at(0).toUpper() / toLower(): QChar::toUpper maps one UTF-16 unit, so a first code point
// outside the BMP (a surrogate pair) stays as it is.
template <size_t N>
std::string mapFirst(std::string_view utf8, const CaseRange (&table)[N])
{
    utf8 = stripBom(utf8);
    if (utf8.empty())
        return {};
    std::string out;
    out.reserve(utf8.size() + 2);
    bool first = true;
    for (size_t i = 0; i < utf8.size();) {
        char32_t cp = utf8Next(utf8, i);
        if (first && cp < 0x10000)
            cp = simpleMap(table, cp);
        first = false;
        appendUtf8(out, cp);
    }
    return out;
}

} // namespace

std::string toLowerUnicode(std::string_view utf8)
{
    utf8 = stripBom(utf8);
    if (isAscii(utf8)) {
        std::string out(utf8);
        for (char &c : out)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c + 32);
        return out;
    }
    std::string out;
    out.reserve(utf8.size() + 4);
    for (size_t i = 0; i < utf8.size();)
        appendFull(out, kLowerSimple, kLowerSpecial, utf8Next(utf8, i));
    return out;
}

std::string toUpperUnicode(std::string_view utf8)
{
    utf8 = stripBom(utf8);
    if (isAscii(utf8)) {
        std::string out(utf8);
        for (char &c : out)
            if (c >= 'a' && c <= 'z')
                c = static_cast<char>(c - 32);
        return out;
    }
    std::string out;
    out.reserve(utf8.size() + 4);
    for (size_t i = 0; i < utf8.size();)
        appendFull(out, kUpperSimple, kUpperSpecial, utf8Next(utf8, i));
    return out;
}

std::string caseFolded(std::string_view utf8)
{
    utf8 = stripBom(utf8);
    std::string out;
    out.reserve(utf8.size());
    for (size_t i = 0; i < utf8.size();)
        appendUtf8(out, foldCp(utf8Next(utf8, i)));
    return out;
}

bool containsCaseInsensitive(std::string_view haystack, std::string_view needle)
{
    // qstring.cpp QtPrivate::findString(haystack, 0, needle, Qt::CaseInsensitive), the non
    // Boyer-Moore branch (Qt switches to Boyer-Moore above 500 units; it finds the same match for text
    // whose case pairs sit in the BMP).
    const std::u16string h16 = toUtf16(stripBom(haystack)), n16 = toUtf16(stripBom(needle));
    const size_t l = h16.size(), sl = n16.size();
    if (sl > l)
        return false;
    if (sl == 0)
        return true;
    if (l == 0)
        return false;
    if (sl == 1) {
        const char32_t c = foldCp(n16[0]);
        return std::ranges::any_of(h16, [c](char16_t u) { return foldCp(u) == c; });
    }
    // Qt searches haystacks over 500 units for needles over 5 units with Boyer-Moore, and its case
    // insensitive Boyer-Moore never matches a needle that holds a surrogate pair (measured against Qt
    // 6.12: even an identical needle and haystack, even an emoji). For every other needle it finds what
    // the hashed scan below finds.
    if (l > 500 && sl > 5 && std::ranges::any_of(n16, [](char16_t u) { return isHighSurrogate(u) || isLowSurrogate(u); }))
        return false;
    const char16_t *needleP = n16.data();
    const char16_t *start = h16.data();
    const char16_t *hay = start;
    const char16_t *end = start + (l - sl);
    const size_t slMinus1 = sl - 1;
    size_t hashNeedle = 0, hashHay = 0;
    for (size_t idx = 0; idx < sl; ++idx) {
        hashNeedle = (hashNeedle << 1) + foldCaseAt(needleP + idx, needleP);
        hashHay = (hashHay << 1) + foldCaseAt(hay + idx, start);
    }
    hashHay -= foldCaseAt(hay + slMinus1, start);
    while (hay <= end) {
        hashHay += foldCaseAt(hay + slMinus1, start);
        if (hashHay == hashNeedle && ucsIcmp(needleP, sl, hay, sl) == 0)
            return true;
        if (slMinus1 < sizeof(size_t) * 8)
            hashHay -= size_t(foldCaseAt(hay, start)) << slMinus1;
        hashHay <<= 1;
        ++hay;
    }
    return false;
}

int compareCaseInsensitive(std::string_view a, std::string_view b)
{
    const std::u16string a16 = toUtf16(stripBom(a)), b16 = toUtf16(stripBom(b));
    return ucsIcmp(a16.data(), a16.size(), b16.data(), b16.size());
}

std::string upperFirst(std::string_view utf8) { return mapFirst(utf8, kUpperSimple); }
std::string lowerFirst(std::string_view utf8) { return mapFirst(utf8, kLowerSimple); }

} // namespace loom::base
