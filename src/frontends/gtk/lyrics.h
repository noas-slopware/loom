// LRC parsing like src/core/Lyrics.cpp: several timestamps per line, [ar:..] tags skipped.
#pragma once

#include <glib.h>

#include <string>
#include <vector>

namespace loom::gtk {

struct LyricLine {
    gint64 ms = 0;
    std::string text;
};

std::vector<LyricLine> parseLrc(const std::string &lrc);
// Index of the line that plays at positionMs (-1 before the first).
int lyricIndexAt(const std::vector<LyricLine> &lines, gint64 positionMs);

} // namespace loom::gtk
