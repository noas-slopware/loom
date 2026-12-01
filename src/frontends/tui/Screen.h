// A cell grid with styles, drawn into a back buffer each frame and flushed as the difference
// against what the terminal shows (cursor moves + SGR + text only where cells changed).
// Image areas are reserved cells: the text pass leaves them alone (blanking them once), the
// image layer (Images) draws into them.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace loom::tui {

struct Color {
    enum Kind : uint8_t { Default, Rgb } kind = Default;
    uint32_t rgb = 0;
    static Color def() { return {}; }
    static Color of(uint32_t v) { return {Rgb, v}; }
    bool operator==(const Color &) const = default;
};

enum Attr : uint8_t { AttrBold = 1, AttrDim = 2, AttrItalic = 4, AttrUnderline = 8, AttrReverse = 16 };

struct Style {
    Color fg, bg;
    uint8_t attrs = 0;
    bool operator==(const Style &) const = default;
    Style with(uint8_t a) const
    {
        Style s = *this;
        s.attrs |= a;
        return s;
    }
    Style withFg(uint32_t c) const
    {
        Style s = *this;
        s.fg = Color::of(c);
        return s;
    }
    Style withBg(uint32_t c) const
    {
        Style s = *this;
        s.bg = Color::of(c);
        return s;
    }
};

struct Cell {
    std::string ch = " ";   // one code point (plus combining marks); "" = right half of a wide char
    uint8_t width = 1;
    Style style;
    uint32_t image = 0;     // != 0: reserved for image placement #image
    bool operator==(const Cell &) const = default;
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    bool intersects(const Rect &o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
};

class Screen {
public:
    void resize(int cols, int rows);
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    void setTruecolor(bool on) { m_truecolor = on; }

    // Start a frame: the back buffer is cleared to blanks.
    void clear();
    // Text at (x, y), at most maxCols columns (-1 = to the right edge); returns the columns used.
    // Wide characters that don't fit become a space; control characters a space.
    int text(int x, int y, std::string_view s, const Style &st, int maxCols = -1);
    // Like text(), truncated with "…" when too long, then padded with spaces to exactly cols.
    void field(int x, int y, std::string_view s, const Style &st, int cols, bool right = false);
    void fill(const Rect &r, const Style &st, std::string_view ch = " ");
    void hline(int x, int y, int w, const Style &st, std::string_view ch = "─");
    void box(const Rect &r, const Style &st);
    void setCell(int x, int y, std::string_view ch, const Style &st);
    void reserve(const Rect &r, uint32_t imageId);
    const Cell &at(int x, int y) const;
    // The back buffer as plain text, one line per row (tests, --dump).
    std::string plainText() const;

    // Diff against the front buffer; returns the escape stream and makes back the new front.
    std::string flush();
    // Forget what the terminal shows (after a resize or clear): the next flush redraws all.
    void invalidate();
    // Cells of image #id in the front buffer were overwritten (an image went away).
    bool frontHasImage(uint32_t id) const;

    std::string sgrFor(const Style &s) const;

private:
    Cell &cell(int x, int y) { return m_back[size_t(y) * size_t(m_cols) + size_t(x)]; }
    int m_cols = 0, m_rows = 0;
    bool m_truecolor = true;
    bool m_valid = false;
    std::vector<Cell> m_back, m_front;
};

uint8_t rgbTo256(uint32_t rgb);

} // namespace loom::tui
