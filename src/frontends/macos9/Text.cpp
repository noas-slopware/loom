#include "Text.h"

#include <algorithm>
#include <cstdint>

namespace loom::macos9 {

namespace {

bool installed(ScriptCode s)
{
    return s == smRoman || (GetScriptManagerVariable(smEnabled) > 0 && GetScriptVariable(s, smScriptEnabled) != 0);
}

// `s` in the script's Mac encoding; how many of its UTF-16 units fit is returned, all of them = nothing lost.
CFIndex encode(CFStringRef s, CFRange range, ScriptCode script, std::string &out)
{
    // The Mac encodings carry the numbers of their scripts.
    const auto encoding = static_cast<CFStringEncoding>(script);
    CFIndex size = 0;
    const CFIndex done = CFStringGetBytes(s, range, encoding, 0, false, nullptr, 0, &size);
    out.resize(size_t(size));
    if (size > 0)
        CFStringGetBytes(s, CFRangeMake(range.location, done), encoding, 0, false, reinterpret_cast<UInt8 *>(out.data()), size, &size);
    return done;
}

// The scripts to try, best first.
std::vector<ScriptCode> candidates(CFStringRef s)
{
    bool hangul = false, kana = false, han = false, cyrillic = false, greek = false;
    const CFIndex n = CFStringGetLength(s);
    for (CFIndex i = 0; i < n; ++i) {
        const UniChar c = CFStringGetCharacterAtIndex(s, i);
        hangul |= (c >= 0xac00 && c <= 0xd7a3) || (c >= 0x1100 && c <= 0x11ff) || (c >= 0x3130 && c <= 0x318f);
        kana |= (c >= 0x3040 && c <= 0x30ff) || (c >= 0xff66 && c <= 0xff9f);
        han |= (c >= 0x3400 && c <= 0x9fff) || (c >= 0x3000 && c <= 0x303f) || (c >= 0xff00 && c <= 0xff65);
        cyrillic |= c >= 0x0400 && c <= 0x04ff;
        greek |= c >= 0x0370 && c <= 0x03ff;
    }
    std::vector<ScriptCode> out;
    if (hangul)
        out.push_back(smKorean);
    if (kana || han)
        out.insert(out.end(), {smJapanese, smTradChinese, smSimpChinese, smKorean});
    if (cyrillic)
        out.push_back(smCyrillic);
    if (greek)
        out.push_back(smGreek);
    if (!hangul && !kana && !han)
        out.insert(out.begin(), smRoman);   // Latin letters first, an accent is not a reason for another font
    out.insert(out.end(), {smRoman, smCentralEuroRoman, smJapanese, smKorean});   // the last two for symbols (a heart, a note)
    std::erase_if(out, [](ScriptCode c) { return !installed(c); });
    return out;
}

void useFont(ThemeFontID font, ScriptCode script)
{
    Str255 name;
    SInt16 size = 0, id = 0;
    Style style = normal;
    if (GetThemeFont(font, script, name, &size, &style) == noErr)
        GetFNum(name, &id);
    if (FontToScript(id) != script) {   // the theme only knows its own languages (Geneva for Cyrillic): the script's small font
        const long fondSize = GetScriptVariable(script, smScriptSmallFondSize);
        id = SInt16(fondSize >> 16);
        size = SInt16(fondSize & 0xffff);
    }
    TextFont(id);
    TextSize(size);
    TextFace(style);
}

} // namespace

std::vector<TextRun> textRuns(std::string_view utf8)
{
    std::vector<TextRun> runs;
    CFStringRef s = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(utf8.data()), CFIndex(utf8.size()), kCFStringEncodingUTF8, false);
    if (!s)
        return runs;
    const CFIndex n = CFStringGetLength(s);
    const std::vector<ScriptCode> scripts = candidates(s);
    std::string bytes;
    for (const ScriptCode c : scripts) {
        if (encode(s, CFRangeMake(0, n), c, bytes) == n) {
            runs.push_back({c, bytes});
            CFRelease(s);
            return runs;
        }
    }
    // No one font has it all: as much as possible with the best one, and on from there.
    for (CFIndex at = 0; at < n;) {
        CFIndex best = 0;
        TextRun run{smRoman, {}};
        for (const ScriptCode c : scripts) {
            const CFIndex done = encode(s, CFRangeMake(at, n - at), c, bytes);
            if (done > best) {
                best = done;
                run = {c, bytes};
                break;   // the first script that has this character keeps it
            }
        }
        if (best == 0) {
            const UniChar u = CFStringGetCharacterAtIndex(s, at);
            best = u >= 0xd800 && u < 0xdc00 && at + 1 < n ? 2 : 1;
            run.bytes = "?";
        }
        if (!runs.empty() && runs.back().script == run.script)
            runs.back().bytes += run.bytes;
        else
            runs.push_back(std::move(run));
        at += best;
    }
    CFRelease(s);
    return runs;
}

void drawText(std::string_view utf8, const Rect &box, ThemeFontID font, SInt16 just)
{
    std::vector<TextRun> runs = textRuns(utf8);
    CGrafPtr port;
    GetPort(&port);
    const SInt16 oldFont = GetPortTextFont(port), oldSize = GetPortTextSize(port);
    const Style oldFace = GetPortTextFace(port);

    const short width = short(box.right - box.left);
    int used = 0;
    short ascent = 0, descent = 0;
    size_t shown = 0;
    for (; shown < runs.size() && used < width; ++shown) {
        TextRun &r = runs[shown];
        useFont(font, r.script);
        FontInfo f;
        GetFontInfo(&f);
        ascent = std::max(ascent, f.ascent);
        descent = std::max(descent, f.descent);
        short length = short(std::min<size_t>(r.bytes.size(), 0x7fff));
        TruncText(short(width - used), r.bytes.data(), &length, truncEnd);   // knows two-byte characters and the script's own "…"
        const bool cut = size_t(length) != r.bytes.size();
        r.bytes.resize(size_t(length));
        used += TextWidth(r.bytes.data(), 0, length);
        if (cut) {
            ++shown;
            break;
        }
    }
    const int left = just == teFlushRight ? box.right - used : just == teCenter ? box.left + (width - used) / 2 : box.left;
    MoveTo(short(left), short(box.top + (box.bottom - box.top - ascent - descent) / 2 + ascent));
    for (size_t i = 0; i < shown; ++i) {
        useFont(font, runs[i].script);
        DrawText(runs[i].bytes.data(), 0, short(runs[i].bytes.size()));
    }
    TextFont(oldFont);
    TextSize(oldSize);
    TextFace(oldFace);
}

} // namespace loom::macos9
