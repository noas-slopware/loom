// Loom GTK's spacing, in one place: GNOME HIG's 6 / 12 / 18 / 24 px scale (plus the 3 px half step for stacked text lines).
// Every margin, padding and box spacing the pages and the stylesheet use comes from here; style.cpp spells the same names as
// $tokens in its CSS (see expandSpacing). tools/measure.py checks the result on screenshots against exactly this scale.
#pragma once

#include <string>

namespace loom::gtk::sp {

// the scale
constexpr int xs = 3;    // stacked text lines (title -> subtitle -> meta), icon beside a tight label
constexpr int s = 6;     // a row of buttons, an icon and its label, a cover and its title
constexpr int m = 12;    // a heading and what it heads, cards side by side, rows of a form
constexpr int l = 18;    // cells of a shelf or grid, groups inside a section
constexpr int xl = 24;   // sections of a page, the page gutter

// roles
constexpr int text = xs;            // in-card text rhythm
constexpr int toolbar = s;          // gap between controls in a toolbar / header / player bar group
constexpr int card = m;             // gap between cards and tiles, a card's padding
constexpr int group = m;            // a section heading to its content
constexpr int cell = l;             // gap between the cells of a shelf or a grid
constexpr int section = xl;         // gap between the sections of a page
constexpr int gutter = xl;          // the page's left, right, top and bottom margin
constexpr int gutterNarrow = m;     // the same on a phone
constexpr int cellHalf = cell / 2;               // a grid cell's own padding: two of them make the gap between cells
constexpr int gridInset = gutter - cellHalf;     // a cell grid's padding, so the first cover sits on the gutter
constexpr int gridInsetNarrow = gutterNarrow - cellHalf;
constexpr int gridInsetTop = l - s - cellHalf;   // under a toolbar row (its own 6 px) the first cover row sits 18 px down

// "$m" -> "12px" and so on, for the stylesheet.
inline std::string expand(std::string css)
{
    struct T {
        const char *name;
        int px;
    };
    // longest names first: "$gutter_narrow" before "$gutter", "$xs" before "$s"
    static const T tokens[] = {{"$gutter_narrow", gutterNarrow}, {"$gutter", gutter}, {"$section", section}, {"$group", group},
                               {"$gridinset_narrow", gridInsetNarrow}, {"$gridinset_top", gridInsetTop}, {"$gridinset", gridInset}, {"$cellhalf", cellHalf}, {"$card", card}, {"$cell", cell}, {"$text", text}, {"$toolbar", toolbar},
                               {"$xs", xs}, {"$xl", xl}, {"$s", s}, {"$m", m}, {"$l", l}};
    for (const T &t : tokens) {
        const std::string key = t.name, val = std::to_string(t.px) + "px";
        for (size_t at = 0; (at = css.find(key, at)) != std::string::npos; at += val.size())
            css.replace(at, key.size(), val);
    }
    return css;
}

} // namespace loom::gtk::sp
