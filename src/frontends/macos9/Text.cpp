#include "Text.h"

#include "Emoji.h"

#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <cstdint>
#include <iterator>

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

// Spaces and hyphens of special widths, and marks nobody sees: no font here has them. True: something changed.
bool plainer(std::vector<UniChar> &u)
{
    bool changed = false;
    std::erase_if(u, [&](UniChar &c) {
        if (c < 0xad || (c > 0xad && c < 0x2000))
            return false;
        // 0x200d stays, it joins emoji.
        if (c == 0xad || c == 0x200b || c == 0x200c || c == 0x200e || c == 0x200f || (c >= 0x202a && c <= 0x202e) || c == 0x2060 || c == 0xfeff)
            return changed = true;
        const UniChar plain = (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f ? ' ' : c == 0x2010 || c == 0x2011 ? '-' : c == 0x2713 ? 0x221a : c;   // no Mac encoding has the check mark; the square root sign was used for it
        changed |= plain != c;
        c = plain;
        return false;
    });
    return changed;
}

// "S" for "Ś", where no font has the letter itself (the Central European ones aren't on every Mac). Empty: it isn't one.
std::string withoutAccent(UniChar c)
{
    if (c < 0xc0 || c > 0x1eff)
        return {};
    switch (c) {   // Unicode doesn't take these apart
    case 0x110: return "D";
    case 0x111: return "d";
    case 0x126: return "H";
    case 0x127: return "h";
    case 0x141: return "L";
    case 0x142: return "l";
    case 0x166: return "T";
    case 0x167: return "t";
    }
    std::string utf8;
    base::appendUtf8(utf8, c);
    const std::string apart = base::normalizeNfd(utf8);
    const unsigned char first = apart.empty() ? 0 : static_cast<unsigned char>(apart[0]);
    return first >= 'A' && first <= 'z' ? std::string(1, char(first)) : std::string();
}

// The Latin letters none of the Latin fonts here has, as their plain ones. The Korean encoding has a few of them ("ł"), as wide
// as a syllable, and would take the whole name. True: something changed.
bool plainLetters(std::vector<UniChar> &u)
{
    bool changed = false;
    for (UniChar &c : u) {
        if (c < 0xdd || c > 0x1eff || (c < 0x100 && c != 0xdd && c != 0xfd) || (c >= 0x250 && c < 0x1e00))   // the rest of Latin-1 is in Mac Roman
            continue;
        const std::string letter = withoutAccent(c);
        if (letter.empty())
            continue;
        const CFStringRef one = CFStringCreateWithCharacters(nullptr, &c, 1);
        std::string bytes;
        const bool there = encode(one, CFRangeMake(0, 1), smRoman, bytes) == 1 || (installed(smCentralEuroRoman) && encode(one, CFRangeMake(0, 1), smCentralEuroRoman, bytes) == 1);
        CFRelease(one);
        if (there)
            continue;
        c = UniChar(letter[0]);
        changed = true;
    }
    return changed;
}

int g_larger = 0;

// The traditional form of a simplified character, for a Mac without the Chinese fonts; 0: it has none.
UniChar otherForm(UniChar c)
{
    static constexpr UniChar forms[][2] = {
#include "Variants.inc"
    };
    const auto at = std::lower_bound(std::begin(forms), std::end(forms), c, [](const UniChar (&f)[2], UniChar x) { return f[0] < x; });
    return at != std::end(forms) && (*at)[0] == c ? (*at)[1] : 0;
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
    TextSize(short(size + (g_larger ? 2 : 0)));
    TextFace(style);
}

} // namespace

Larger::Larger() { ++g_larger; }
Larger::~Larger() { --g_larger; }

std::vector<TextRun> textRuns(std::string_view utf8, ScriptCode first)
{
    std::vector<TextRun> runs;
    // The same in every encoding, and most of what is drawn: nothing to look up.
    if ((first == kAnyScript || first == smRoman) && std::all_of(utf8.begin(), utf8.end(), [](char c) { return static_cast<signed char>(c) >= 0; })) {
        if (!utf8.empty())
            runs.push_back({smRoman, std::string(utf8)});
        return runs;
    }
    CFStringRef s = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(utf8.data()), CFIndex(utf8.size()), kCFStringEncodingUTF8, false);
    if (!s)
        return runs;
    CFIndex n = CFStringGetLength(s);
    std::vector<UniChar> u(static_cast<size_t>(n));
    CFStringGetCharacters(s, CFRangeMake(0, n), u.data());
    if (const bool marks = plainer(u), letters = plainLetters(u); marks || letters) {
        CFRelease(s);
        n = CFIndex(u.size());
        s = CFStringCreateWithCharacters(nullptr, u.data(), n);
        if (!s)
            return runs;
    }

    // The text between the emoji.
    struct Piece {
        CFIndex at, length;
        const Emoji *emoji;
    };
    std::vector<Piece> pieces;
    for (CFIndex i = 0, used = 0; i < n; i += used) {
        const Emoji *e = findEmoji(u.data(), n, i, false, used);
        if (!e)
            used = 1;
        if (e || pieces.empty() || pieces.back().emoji)
            pieces.push_back({i, used, e});
        else
            pieces.back().length += used;
    }

    std::vector<ScriptCode> scripts = candidates(s);
    if (first != kAnyScript)
        scripts.insert(scripts.begin(), first);
    std::string bytes;
    const auto has = [&](ScriptCode c) {
        return std::all_of(pieces.begin(), pieces.end(), [&](const Piece &p) {
            return p.emoji || encode(s, CFRangeMake(p.at, p.length), c, bytes) == p.length;
        });
    };
    const auto whole = std::find_if(scripts.begin(), scripts.end(), has);

    const auto addText = [&](ScriptCode script, std::string text) {
        if (!runs.empty() && !runs.back().emoji && runs.back().script == script)
            runs.back().bytes += text;
        else
            runs.push_back({script, std::move(text)});
    };
    for (const Piece &p : pieces) {
        if (p.emoji) {
            runs.push_back({smRoman, {}, p.emoji});
            continue;
        }
        if (whole != scripts.end()) {
            encode(s, CFRangeMake(p.at, p.length), *whole, bytes);
            addText(*whole, bytes);
            continue;
        }
        // No one font has it all: as much as possible with the first that has the next character, and on from there.
        const CFIndex end = p.at + p.length;
        for (CFIndex at = p.at, used = 0; at < end; at += used) {
            used = 0;
            for (const ScriptCode c : scripts) {
                used = encode(s, CFRangeMake(at, end - at), c, bytes);
                if (used > 0) {
                    addText(c, bytes);
                    break;
                }
            }
            if (used > 0)
                continue;
            if (const Emoji *e = findEmoji(u.data(), end, at, true, used)) {
                runs.push_back({smRoman, {}, e});
                continue;
            }
            used = u[at] >= 0xd800 && u[at] < 0xdc00 && at + 1 < end ? 2 : 1;
            if (const UniChar form = used == 1 ? otherForm(u[at]) : UniChar(0)) {
                const CFStringRef other = CFStringCreateWithCharacters(nullptr, &form, 1);
                const auto c = std::ranges::find_if(scripts, [&](ScriptCode x) { return encode(other, CFRangeMake(0, 1), x, bytes) == 1; });
                CFRelease(other);
                if (c != scripts.end()) {
                    addText(*c, bytes);
                    continue;
                }
            }
            if (u[at] != 0xfe0e && u[at] != 0xfe0f && u[at] != 0x200d)   // these only join or pick a style
                addText(runs.empty() || runs.back().emoji ? ScriptCode(smRoman) : runs.back().script, "?");
        }
    }
    CFRelease(s);
    return runs;
}

ScriptCode textScript(std::string_view utf8)
{
    // The beginning of a long text tells; a word of another script further on gets its own font when it is drawn.
    if (constexpr size_t kEnough = 600; utf8.size() > kEnough) {
        size_t n = kEnough;
        while (n > 0 && (static_cast<unsigned char>(utf8[n]) & 0xc0) == 0x80)
            --n;
        utf8 = utf8.substr(0, n);
    }
    ScriptCode script = smRoman;
    size_t most = 0;
    for (const TextRun &r : textRuns(utf8))
        if (!r.emoji && r.bytes.size() > most) {
            most = r.bytes.size();
            script = r.script;
        }
    return script;
}

void drawText(std::string_view utf8, const Rect &box, ThemeFontID font, SInt16 just, ScriptCode first)
{
    std::vector<TextRun> runs = textRuns(utf8, first);
    CGrafPtr port;
    GetPort(&port);
    const SInt16 oldFont = GetPortTextFont(port), oldSize = GetPortTextSize(port);
    const Style oldFace = GetPortTextFace(port);

    useFont(font, smRoman);
    const int scale = emojiScale(GetPortTextSize(port));
    const TextRun more{smRoman, "\xc9"};   // "…"
    const int moreWidth = TextWidth(more.bytes.data(), 0, 1);

    int ascent = 0, descent = 0, all = 0;
    std::vector<int> widths;
    for (const TextRun &r : runs) {
        if (r.emoji) {
            widths.push_back((r.emoji->width + 1) * scale);   // the art has no space around it
            ascent = std::max(ascent, (r.emoji->height - 1) * scale);
        } else {
            useFont(font, r.script);
            FontInfo f;
            GetFontInfo(&f);
            ascent = std::max<int>(ascent, f.ascent);
            descent = std::max<int>(descent, f.descent);
            widths.push_back(TextWidth(r.bytes.data(), 0, short(std::min<size_t>(r.bytes.size(), 0x7fff))));
        }
        all += widths.back();
    }

    const int width = box.right - box.left;
    if (all > width) {
        int used = 0;
        for (size_t i = 0; i < runs.size(); ++i) {
            if (used + widths[i] + moreWidth <= width) {
                used += widths[i];
                continue;
            }
            runs.resize(i + 1);
            widths.resize(i + 1);
            TextRun &r = runs[i];
            if (r.emoji) {
                r = more;
                widths[i] = moreWidth;
            } else {
                useFont(font, r.script);
                short length = short(std::min<size_t>(r.bytes.size(), 0x7fff));
                // Knows two-byte characters and the script's own "…". One pixel less than it needs, so that it always cuts.
                TruncText(short(std::min(width - used, widths[i] - 1)), r.bytes.data(), &length, truncEnd);
                r.bytes.resize(size_t(length));
                widths[i] = TextWidth(r.bytes.data(), 0, length);
            }
            all = used + widths[i];
            break;
        }
    }

    int x = just == teFlushRight ? box.right - all : just == teCenter ? box.left + (width - all) / 2 : box.left;
    const short baseline = short(box.top + (box.bottom - box.top - ascent - descent) / 2 + ascent);
    for (size_t i = 0; i < runs.size(); ++i) {
        if (runs[i].emoji) {
            drawEmoji(*runs[i].emoji, short(x), baseline, scale);
        } else {
            useFont(font, runs[i].script);
            MoveTo(short(x), baseline);
            DrawText(runs[i].bytes.data(), 0, short(runs[i].bytes.size()));
        }
        x += widths[i];
    }
    TextFont(oldFont);
    TextSize(oldSize);
    TextFace(oldFace);
}

int textWidth(std::string_view utf8, ThemeFontID font, ScriptCode first)
{
    CGrafPtr port;
    GetPort(&port);
    const SInt16 oldFont = GetPortTextFont(port), oldSize = GetPortTextSize(port);
    const Style oldFace = GetPortTextFace(port);
    useFont(font, smRoman);
    const int scale = emojiScale(GetPortTextSize(port));
    int all = 0;
    for (const TextRun &r : textRuns(utf8, first)) {
        if (r.emoji) {
            all += (r.emoji->width + 1) * scale;
            continue;
        }
        useFont(font, r.script);
        all += TextWidth(r.bytes.data(), 0, short(std::min<size_t>(r.bytes.size(), 0x7fff)));
    }
    TextFont(oldFont);
    TextSize(oldSize);
    TextFace(oldFace);
    return all;
}

} // namespace loom::macos9
