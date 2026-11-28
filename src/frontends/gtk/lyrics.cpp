#include "lyrics.h"

#include <algorithm>
#include <cmath>
#include <regex>

namespace loom::gtk {

std::vector<LyricLine> parseLrc(const std::string &lrc)
{
    static const std::regex stamp(R"(^\[(\d+):(\d+(?:[.:]\d+)?)\])");
    std::vector<LyricLine> out;
    size_t pos = 0;
    while (pos <= lrc.size()) {
        size_t nl = lrc.find('\n', pos);
        if (nl == std::string::npos)
            nl = lrc.size();
        std::string row = lrc.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t a = row.find_first_not_of(" \t\r");
        const size_t b = row.find_last_not_of(" \t\r");
        row = a == std::string::npos ? std::string() : row.substr(a, b - a + 1);
        std::vector<gint64> times;
        std::smatch m;
        while (std::regex_search(row, m, stamp)) {
            std::string sec = m[2].str();
            std::replace(sec.begin(), sec.end(), ':', '.');
            const gint64 min = std::stoll(m[1].str());
            times.push_back(min * 60000 + gint64(std::llround(g_ascii_strtod(sec.c_str(), nullptr) * 1000.0)));
            row = row.substr(size_t(m.length(0)));
        }
        if (!times.empty()) {
            const size_t t0 = row.find_first_not_of(" \t");
            const std::string text = t0 == std::string::npos ? std::string() : row.substr(t0);
            for (gint64 t : times)
                out.push_back({t, text});
        }
        if (nl == lrc.size())
            break;
    }
    std::stable_sort(out.begin(), out.end(), [](const LyricLine &x, const LyricLine &y) { return x.ms < y.ms; });
    return out;
}

int lyricIndexAt(const std::vector<LyricLine> &lines, gint64 positionMs)
{
    int idx = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].ms <= positionMs)
            idx = int(i);
        else
            break;
    }
    return idx;
}

} // namespace loom::gtk
