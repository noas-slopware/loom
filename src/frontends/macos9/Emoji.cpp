#include "Emoji.h"

#include <algorithm>

namespace loom::macos9 {

namespace {

constexpr int kLongest = 16;

// -1, 0, 1 as `e` sorts before, the same as or after the `n` characters at `c`.
int compare(const Emoji &e, const char32_t *c, int n)
{
    const char32_t *a = emojiCodes + e.codes;
    for (int i = 0; i < e.length && i < n; ++i) {
        if (a[i] != c[i])
            return a[i] < c[i] ? -1 : 1;
    }
    return e.length < n ? -1 : e.length > n ? 1 : 0;
}

bool isTone(char32_t c)
{
    return c >= 0x1f3fb && c <= 0x1f3ff;
}

const Emoji *exact(const char32_t *c, int n)
{
    const Emoji *end = emojiTable + emojiCount;
    const Emoji *e = std::lower_bound(emojiTable, end, 0, [&](const Emoji &x, int) { return compare(x, c, n) < 0; });
    return e != end && compare(*e, c, n) == 0 ? e : nullptr;
}

} // namespace

const Emoji *findEmoji(const UniChar *text, CFIndex length, CFIndex at, bool any, CFIndex &used)
{
    // Plain text leaves here: nothing below U+203C but digits, #, *, © and ® is an emoji.
    if (!any && text[at] < 0x203c && (at + 1 >= length || (text[at + 1] != 0xfe0f && text[at + 1] != 0x20e3)))
        return nullptr;
    // Kana, Han and Hangul neither.
    if (text[at] >= 0x3040 && text[at] < 0xd800 && text[at] != 0x3297 && text[at] != 0x3299)
        return nullptr;
    char32_t c[kLongest];
    CFIndex ends[kLongest];
    int n = 0;
    bool asked = false;   // U+FE0F right after the first character
    for (CFIndex i = at; i < length && n < kLongest;) {
        char32_t u = text[i++];
        if (u >= 0xd800 && u < 0xdc00 && i < length && text[i] >= 0xdc00 && text[i] < 0xe000)
            u = 0x10000 + ((u - 0xd800) << 10) + (text[i++] - 0xdc00);
        if (u == 0xfe0f) {
            if (n == 0)
                return nullptr;
            asked |= n == 1;
            ends[n - 1] = i;
            continue;
        }
        c[n] = u;
        ends[n++] = i;
    }
    const bool plain = ends[0] < length && text[ends[0]] == 0xfe0e;   // U+FE0E asks for text
    for (const bool tones : {true, false}) {
        if (!tones) {   // no picture in that skin tone: the one without
            int kept = 1;
            for (int i = 1; i < n; ++i) {
                if (isTone(c[i])) {
                    ends[kept - 1] = ends[i];
                } else {
                    c[kept] = c[i];
                    ends[kept++] = ends[i];
                }
            }
            if (kept == n)
                break;
            n = kept;
        }
        for (int k = n; k > 0; --k) {
            const Emoji *e = exact(c, k);
            if (!e || (k == 1 && (plain || !(e->shown || asked || any))))
                continue;
            if (tones && k < n && isTone(c[k]))
                break;
            CFIndex end = ends[k - 1];
            if (end < length && text[end] == 0x200d)   // joined to something there is no picture of together
                ++end;
            used = end - at;
            return e;
        }
    }
    return nullptr;
}

int emojiScale(int fontSize)
{
    return std::max(1, (fontSize + 3) / 12);
}

void drawEmoji(const Emoji &e, short left, short baseline, int scale)
{
    static PixMapHandle pix = [] {
        PixMapHandle p = NewPixMap();
        if (!p)
            return p;
        HLockHi(Handle(p));   // for good: CopyMask reads the record itself and may move memory
        (*p)->pixelType = RGBDirect;
        (*p)->pixelSize = 16;
        (*p)->cmpCount = 3;
        (*p)->cmpSize = 5;
        return p;
    }();
    if (!pix)
        return;
    const uint16_t *px = emojiPixels + e.pixels;
    const Rect src = {0, 0, short(e.height), short(e.width)};
    (*pix)->baseAddr = reinterpret_cast<Ptr>(const_cast<uint16_t *>(px));
    (*pix)->rowBytes = short(e.width * 2 | 0x8000);
    (*pix)->bounds = src;

    // A mask instead of a transparent colour: right on every screen depth.
    uint16_t rows[16] = {};
    for (int y = 0; y < e.height; ++y) {
        for (int x = 0; x < e.width; ++x)
            rows[y] |= uint16_t((px[y * e.width + x] >> 15) << (15 - x));
    }
    const BitMap mask = {reinterpret_cast<Ptr>(rows), 2, src};

    const short top = short(baseline + scale - e.height * scale);   // one pixel under the baseline, as drawn letters sit
    const Rect dst = {top, left, short(top + e.height * scale), short(left + e.width * scale)};
    CGrafPtr port;
    GetPort(&port);
    RGBColor fore, back;
    GetForeColor(&fore);
    GetBackColor(&back);
    ForeColor(blackColor);   // CopyMask tints with the port's colours
    BackColor(whiteColor);
    LockPixels(pix);
    CopyMask(reinterpret_cast<const BitMap *>(*pix), &mask, GetPortBitMapForCopyBits(port), &src, &src, &dst);
    UnlockPixels(pix);
    RGBForeColor(&fore);
    RGBBackColor(&back);
}

} // namespace loom::macos9
