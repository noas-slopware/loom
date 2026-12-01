#include "Unicode.h"

#include "Strings.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace loom::base {

namespace {

enum class CharClass : uint8_t { Letter, Digit, Number };
struct CharClassRange { char32_t first, last; CharClass cls; };
struct CombiningRange { char32_t first, last; uint8_t ccc; };
struct Decomposition { char32_t cp, first, second; };       // second 0: singleton
struct Composition { char32_t first, second, composite; };  // sorted by (first, second)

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

std::string normalizeNfc(std::string_view utf8)
{
    if (std::ranges::all_of(utf8, [](char c) { return static_cast<unsigned char>(c) < 0x80; }))
        return std::string(utf8);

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

} // namespace loom::base
