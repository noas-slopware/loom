// Text the way Mac OS 9 shows it: in the system's own font for the text's script (Geneva, Osaka, Seoul ...), as set in
// the Appearance control panel. Data Browser's text cells draw every script in the Roman font, so lists draw with this.
#pragma once

#include <Carbon.h>

#include <string>
#include <string_view>
#include <vector>

namespace loom::macos9 {

struct TextRun {
    ScriptCode script;
    std::string bytes;   // in that script's Mac encoding
};

// A text with Korean, Japanese or Chinese in it is one run in that script's font whenever that font has all of it.
// Scripts the system has no fonts for come out as '?'.
std::vector<TextRun> textRuns(std::string_view utf8);

// One line in `box` in the current port and its colours, centred vertically, cut with "…" when too long.
void drawText(std::string_view utf8, const Rect &box, ThemeFontID font = kThemeViewsFont, SInt16 just = teFlushLeft);

} // namespace loom::macos9
