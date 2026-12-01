// Terminal text helpers shared by the CLI and the TUI: display width (wcwidth, so CJK counts two
// columns), truncation and padding in columns, times, LRC lyrics, art URLs and small row helpers.
#pragma once

#include "base/Json.h"

#include <string>
#include <string_view>
#include <vector>

namespace loom::client2 {

using base::Json;

// Call once at startup (setlocale LC_CTYPE from the environment, falling back to C.UTF-8).
void initLocale();
// Columns one code point takes: 0 (combining, control), 1 or 2.
int charWidth(char32_t cp);
int displayWidth(std::string_view s);
// Cut to at most `cols` columns; `ellipsis` replaces the tail when something was cut.
std::string truncateCols(std::string_view s, int cols, std::string_view ellipsis = "…");
// Truncate, then pad with spaces to exactly `cols` (right-aligned when `right`).
std::string fitCols(std::string_view s, int cols, bool right = false);
// Control characters (and ESC) become spaces: text from the Core never reaches the terminal raw.
std::string sanitize(std::string_view s);

// 75 -> "1:15", 3725 -> "1:02:05". Negative -> "0:00".
std::string formatTime(double seconds);

struct LyricLine {
    double time = -1;   // seconds, -1 for an untimed line
    std::string text;
};
// [mm:ss.xx] lines (several stamps per line allowed); metadata tags ([ar:], [offset:]...) skipped,
// [offset:+/-ms] applied. Sorted by time.
std::vector<LyricLine> parseLrc(std::string_view lrc);
// The line on at `sec` (last line with time <= sec), -1 before the first.
int lyricIndexAt(const std::vector<LyricLine> &lines, double sec);

// The Core image URL for an art key (RoonController::artUrl): http(s) keys as they are,
// "api:<hex>" through the extension API, else <artBase>/image/<key>.<aspect>_<size>.jpg.
std::string artUrl(const std::string &artBase, const std::string &key, int size, const std::string &aspect = "1by1");

// The first non-empty string member of `row` among `keys`.
std::string firstStr(const Json &row, std::initializer_list<const char *> keys);
// Case-insensitive (ASCII) substring match over the given members.
bool rowMatches(const Json &row, const std::string &needleLower, std::initializer_list<const char *> keys);

} // namespace loom::client2
