#include "History.h"

#include <algorithm>
#include <cmath>

namespace arc {

void PlayRanges::playedTo(double pos)
{
    if (!m_open) {
        m_cur = {pos, pos};
        m_open = true;
        return;
    }
    if (pos < m_cur.end) {   // went backwards without a jump: treat as a jump
        jumpTo(pos);
        return;
    }
    m_cur.end = pos;
}

void PlayRanges::jumpTo(double to)
{
    if (m_open && m_cur.end > m_cur.start)
        m_ranges.push_back(m_cur);
    m_cur = {to, to};
    m_open = true;
}

std::vector<PlayRanges::Range> PlayRanges::ranges() const
{
    std::vector<Range> all = m_ranges;
    if (m_open && m_cur.end > m_cur.start)
        all.push_back(m_cur);
    std::sort(all.begin(), all.end(), [](const Range &a, const Range &b) { return a.start < b.start; });
    std::vector<Range> out;
    for (const auto &r : all) {
        if (!out.empty() && r.start <= out.back().end)
            out.back().end = std::max(out.back().end, r.end);
        else
            out.push_back(r);
    }
    return out;
}

double PlayRanges::playedSeconds() const
{
    double s = 0;
    for (const auto &r : ranges())
        s += r.end - r.start;
    return s;
}

void PlayRanges::clear()
{
    m_ranges.clear();
    m_open = false;
    m_cur = {};
}

loom::base::Json PlayRanges::toJson() const
{
    auto j = loom::base::Json::array();
    for (const auto &r : ranges())
        j.push_back({{"start", std::round(r.start * 1000) / 1000}, {"end", std::round(r.end * 1000) / 1000}});
    return j;
}

bool countsAsPlay(double played, double length) { return played > 30 || (length > 0 && played > length / 3); }

} // namespace arc
