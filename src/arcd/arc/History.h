// What a play actually covered, for the playHistory mutation (docs/arc-protocol.md 11.4):
// `ranges` are the stretches heard, split by seeks; `playedSeconds` is their sum.
#pragma once

#include "base/Json.h"

#include <string>
#include <vector>

namespace arc {

class PlayRanges {
public:
    struct Range {
        double start = 0, end = 0;
    };

    // Playback reached `pos` continuously from the last known position (or starts there).
    void playedTo(double pos);
    // Position jumped: the current stretch ends where it was, the next starts at `to`.
    void jumpTo(double to);
    // Merge overlaps and return them sorted.
    std::vector<Range> ranges() const;
    double playedSeconds() const;
    bool empty() const { return m_ranges.empty() && !m_open; }
    void clear();

    loom::base::Json toJson() const;   // [{"start":..,"end":..}]

private:
    std::vector<Range> m_ranges;
    bool m_open = false;
    Range m_cur;
};

// Roon's own "counts as a play" gate (section 7.3): > 30 s, or more than a third of the length.
bool countsAsPlay(double playedSeconds, double lengthSeconds);

} // namespace arc
