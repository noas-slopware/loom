#include "Text.h"

#include "base/Strings.h"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cwchar>

namespace loom::client2 {

void initLocale()
{
    if (!std::setlocale(LC_CTYPE, "") || MB_CUR_MAX < 2)
        if (!std::setlocale(LC_CTYPE, "C.UTF-8"))
            std::setlocale(LC_CTYPE, "en_US.UTF-8");
}

int charWidth(char32_t cp)
{
    if (cp == 0)
        return 0;
    if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0))
        return 0;
    if (cp < 0x7f)
        return 1;
#ifndef LOOM_OS9   // its C library has no wcwidth
    const int w = ::wcwidth(wchar_t(cp));
    if (w >= 0)
        return w;
#endif
    // Emoji presentation and the wide ranges wcwidth may not know under a C locale.
    if ((cp >= 0x1100 && cp <= 0x115f) || (cp >= 0x2e80 && cp <= 0xa4cf) || (cp >= 0xac00 && cp <= 0xd7a3)
        || (cp >= 0xf900 && cp <= 0xfaff) || (cp >= 0xfe30 && cp <= 0xfe4f) || (cp >= 0xff00 && cp <= 0xff60)
        || (cp >= 0xffe0 && cp <= 0xffe6) || (cp >= 0x1f300 && cp <= 0x1faff) || (cp >= 0x20000 && cp <= 0x3fffd))
        return 2;
    return 1;
}

int displayWidth(std::string_view s)
{
    int w = 0;
    for (size_t i = 0; i < s.size();)
        w += charWidth(base::utf8Next(s, i));
    return w;
}

std::string truncateCols(std::string_view s, int cols, std::string_view ellipsis)
{
    if (cols <= 0)
        return {};
    if (displayWidth(s) <= cols)
        return std::string(s);
    const int ew = displayWidth(ellipsis);
    const int room = std::max(0, cols - ew);
    std::string out;
    int w = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t at = i;
        const char32_t cp = base::utf8Next(s, i);
        const int cw = charWidth(cp);
        if (w + cw > room)
            break;
        out.append(s.substr(at, i - at));
        w += cw;
    }
    if (ew <= cols)
        out.append(ellipsis);
    return out;
}

std::string fitCols(std::string_view s, int cols, bool right)
{
    std::string t = truncateCols(s, cols);
    const int pad = cols - displayWidth(t);
    if (pad <= 0)
        return t;
    return right ? std::string(size_t(pad), ' ') + t : t + std::string(size_t(pad), ' ');
}

std::string sanitize(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const size_t at = i;
        const char32_t cp = base::utf8Next(s, i);
        if (cp < 0x20 || cp == 0x7f || (cp >= 0x80 && cp < 0xa0))
            out.push_back(' ');
        else
            out.append(s.substr(at, i - at));
    }
    return out;
}

std::string formatTime(double seconds)
{
    if (!(seconds > 0))
        seconds = 0;
    const long t = long(seconds);
    const long h = t / 3600, m = (t / 60) % 60, s = t % 60;
    char buf[32];
    if (h > 0)
        std::snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", h, m, s);
    else
        std::snprintf(buf, sizeof buf, "%ld:%02ld", m, s);
    return buf;
}

std::vector<LyricLine> parseLrc(std::string_view lrc)
{
    std::vector<LyricLine> out;
    double offset = 0;
    for (const std::string &raw : base::split(lrc, '\n')) {
        std::string_view line = base::trimmedAscii(raw);
        std::vector<double> stamps;
        bool meta = false;
        while (!line.empty() && line.front() == '[') {
            const size_t close = line.find(']');
            if (close == std::string_view::npos)
                break;
            const std::string_view tag = line.substr(1, close - 1);
            const size_t colon = tag.find(':');
            if (colon != std::string_view::npos && colon > 0 && base::isAsciiDigit(tag[0])) {
                const auto mm = base::parseInt32(tag.substr(0, colon));
                const auto ss = base::parseDouble(tag.substr(colon + 1));
                if (mm && ss)
                    stamps.push_back(*mm * 60.0 + *ss);
            } else if (colon != std::string_view::npos) {
                meta = true;
                if (base::toLowerAscii(tag.substr(0, colon)) == "offset")
                    if (const auto ms = base::parseDouble(tag.substr(colon + 1)))
                        offset = *ms / 1000.0;
            }
            line = line.substr(close + 1);
        }
        const std::string text = base::trimmed(line);
        if (stamps.empty()) {
            if (!meta && !text.empty())
                out.push_back({-1, text});
            continue;
        }
        for (double t : stamps)
            out.push_back({t, text});
    }
    // An LRC offset is positive when the lyrics should come sooner.
    for (auto &l : out)
        if (l.time >= 0)
            l.time = std::max(0.0, l.time - offset);
    std::stable_sort(out.begin(), out.end(), [](const LyricLine &a, const LyricLine &b) { return a.time < b.time; });
    return out;
}

int lyricIndexAt(const std::vector<LyricLine> &lines, double sec)
{
    int found = -1;
    for (int i = 0; i < int(lines.size()); ++i) {
        if (lines[size_t(i)].time < 0)
            continue;
        if (lines[size_t(i)].time <= sec + 1e-6)
            found = i;
        else
            break;
    }
    return found;
}

std::string artUrl(const std::string &artBase, const std::string &key, int size, const std::string &aspect)
{
    if (key.starts_with("http://") || key.starts_with("https://"))
        return key;
    if (key.starts_with("//"))
        return "https:" + key;
    if (artBase.empty() || key.empty())
        return {};
    if (key.starts_with("api:")) {
        const int s = size > 0 ? size : 1000;
        return artBase + "/api/image/" + key.substr(4) + "?scale=fit&width=" + std::to_string(s) + "&height=" + std::to_string(s);
    }
    const std::string asp = aspect.empty() ? "1by1" : aspect;
    return size > 0 ? artBase + "/image/" + key + "." + asp + "_" + std::to_string(size) + ".jpg" : artBase + "/image/" + key + ".jpg";
}

std::string firstStr(const Json &row, std::initializer_list<const char *> keys)
{
    for (const char *k : keys) {
        std::string v = base::jstr(row, k);
        if (!v.empty())
            return v;
    }
    return {};
}

bool rowMatches(const Json &row, const std::string &needleLower, std::initializer_list<const char *> keys)
{
    if (needleLower.empty())
        return true;
    for (const char *k : keys)
        if (base::toLowerAscii(base::jstr(row, k)).find(needleLower) != std::string::npos)
            return true;
    return false;
}

} // namespace loom::client2
