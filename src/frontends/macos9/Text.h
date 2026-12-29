// Text the way Mac OS 9 shows it: in the system's own font for the text's script (Geneva, Osaka, Seoul ...), as set in
// the Appearance control panel. Data Browser's text cells draw every script in the Roman font, so lists draw with this.
#pragma once

#include <Carbon.h>

#include <string>
#include <string_view>
#include <vector>

namespace loom::macos9 {

struct Emoji;

struct TextRun {
    ScriptCode script;
    std::string bytes;   // in that script's Mac encoding
    const Emoji *emoji = nullptr;   // this picture instead of the bytes
};

// A text with Korean, Japanese or Chinese in it is one run in that script's font whenever that font has all of it.
// Emoji are pictures and don't change the font around them. What neither fonts nor pictures have comes out as '?'.
// `first`: the script to try before the others, for a piece of a longer text.
const ScriptCode kAnyScript = -10;
std::vector<TextRun> textRuns(std::string_view utf8, ScriptCode first = kAnyScript);
// The script most of a text is drawn in.
ScriptCode textScript(std::string_view utf8);

// One line in `box` in the current port and its colours, centred vertically, cut with "…" when too long.
void drawText(std::string_view utf8, const Rect &box, ThemeFontID font = kThemeViewsFont, SInt16 just = teFlushLeft, ScriptCode first = kAnyScript);

int textWidth(std::string_view utf8, ThemeFontID font = kThemeViewsFont, ScriptCode first = kAnyScript);

// Until the end of the block text is drawn and measured one size larger: 14 instead of 12, which every font here has as a bitmap.
struct Larger {
    Larger();
    ~Larger();
    Larger(const Larger &) = delete;
    Larger &operator=(const Larger &) = delete;
};

inline std::string counted(int n, const std::string &one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

} // namespace loom::macos9
