#include "Screen.h"

#include "client2/Text.h"

#include "base/Strings.h"

#include <algorithm>
#include <cstdio>

namespace loom::tui {

namespace {
const Cell kBlank;

bool isCombining(char32_t cp)
{
    return (cp >= 0x300 && cp <= 0x36f) || (cp >= 0x1ab0 && cp <= 0x1aff) || (cp >= 0x20d0 && cp <= 0x20ff)
        || (cp >= 0xfe20 && cp <= 0xfe2f) || cp == 0x200d || (cp >= 0xfe00 && cp <= 0xfe0f) || cp == 0x3099 || cp == 0x309a;
}
} // namespace

uint8_t rgbTo256(uint32_t rgb)
{
    const int r = int(rgb >> 16 & 0xff), g = int(rgb >> 8 & 0xff), b = int(rgb & 0xff);
    auto q = [](int v) { return v < 48 ? 0 : v < 115 ? 1 : (v - 35) / 40; };
    const int ci = 16 + 36 * q(r) + 6 * q(g) + q(b);
    // Greys: the 24-step ramp is closer for near-neutral colours.
    if (std::abs(r - g) < 12 && std::abs(g - b) < 12) {
        const int avg = (r + g + b) / 3;
        if (avg > 8 && avg < 238)
            return uint8_t(232 + (avg - 8) / 10);
    }
    return uint8_t(ci);
}

void Screen::resize(int cols, int rows)
{
    m_cols = std::max(1, cols);
    m_rows = std::max(1, rows);
    m_back.assign(size_t(m_cols) * size_t(m_rows), kBlank);
    m_front.assign(m_back.size(), kBlank);
    m_valid = false;
}

void Screen::clear()
{
    std::fill(m_back.begin(), m_back.end(), kBlank);
}

void Screen::invalidate()
{
    m_valid = false;
}

const Cell &Screen::at(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_cols || y >= m_rows)
        return kBlank;
    return m_back[size_t(y) * size_t(m_cols) + size_t(x)];
}

void Screen::setCell(int x, int y, std::string_view ch, const Style &st)
{
    if (x < 0 || y < 0 || x >= m_cols || y >= m_rows)
        return;
    Cell &c = cell(x, y);
    // Overwriting half of a wide character blanks the other half.
    if (c.width == 0 && x > 0)
        cell(x - 1, y) = Cell{" ", 1, cell(x - 1, y).style, 0};
    if (c.width == 2 && x + 1 < m_cols)
        cell(x + 1, y) = Cell{" ", 1, c.style, 0};
    c = Cell{std::string(ch), 1, st, 0};
}

int Screen::text(int x, int y, std::string_view s, const Style &st, int maxCols)
{
    if (y < 0 || y >= m_rows)
        return 0;
    const int limit = maxCols < 0 ? m_cols - x : std::min(maxCols, m_cols - x);
    int used = 0;
    for (size_t i = 0; i < s.size() && used < limit;) {
        const size_t at = i;
        char32_t cp = base::utf8Next(s, i);
        if (cp < 0x20 || cp == 0x7f || (cp >= 0x80 && cp < 0xa0))
            cp = ' ';
        // Combining marks join the previous cell.
        if (isCombining(cp) && used > 0) {
            int px = x + used - 1;
            if (px >= 0 && cell(px, y).width == 0)
                --px;
            if (px >= 0 && px < m_cols)
                cell(px, y).ch.append(s.substr(at, i - at));
            continue;
        }
        const int w = std::max(1, client2::charWidth(cp));
        const int cx = x + used;
        if (cx < 0) {
            used += w;
            continue;
        }
        if (w == 2 && used + 2 > limit) {
            setCell(cx, y, " ", st);
            ++used;
            break;
        }
        std::string ch;
        if (cp == ' ')
            ch = " ";
        else
            ch.assign(s.substr(at, i - at));
        setCell(cx, y, ch, st);
        if (w == 2) {
            cell(cx, y).width = 2;
            if (cx + 1 < m_cols) {
                Cell &r = cell(cx + 1, y);
                if (r.width == 2 && cx + 2 < m_cols)
                    cell(cx + 2, y) = Cell{" ", 1, r.style, 0};
                r = Cell{"", 0, st, 0};
            }
        }
        used += w;
    }
    return used;
}

void Screen::field(int x, int y, std::string_view s, const Style &st, int cols, bool right)
{
    if (cols <= 0)
        return;
    const std::string t = client2::truncateCols(s, cols);
    const int w = client2::displayWidth(t);
    int cx = x;
    if (right && w < cols) {
        fill({x, y, cols - w, 1}, st);
        cx = x + cols - w;
    }
    const int used = text(cx, y, t, st, cols - (cx - x));
    if (!right && used < cols)
        fill({x + used, y, cols - used, 1}, st);
}

void Screen::fill(const Rect &r, const Style &st, std::string_view ch)
{
    for (int y = std::max(0, r.y); y < std::min(m_rows, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(m_cols, r.x + r.w); ++x)
            setCell(x, y, ch, st);
}

void Screen::hline(int x, int y, int w, const Style &st, std::string_view ch)
{
    fill({x, y, w, 1}, st, ch);
}

void Screen::box(const Rect &r, const Style &st)
{
    if (r.w < 2 || r.h < 2)
        return;
    hline(r.x + 1, r.y, r.w - 2, st, "─");
    hline(r.x + 1, r.y + r.h - 1, r.w - 2, st, "─");
    for (int y = r.y + 1; y < r.y + r.h - 1; ++y) {
        setCell(r.x, y, "│", st);
        setCell(r.x + r.w - 1, y, "│", st);
    }
    setCell(r.x, r.y, "╭", st);
    setCell(r.x + r.w - 1, r.y, "╮", st);
    setCell(r.x, r.y + r.h - 1, "╰", st);
    setCell(r.x + r.w - 1, r.y + r.h - 1, "╯", st);
}

void Screen::reserve(const Rect &r, uint32_t imageId)
{
    for (int y = std::max(0, r.y); y < std::min(m_rows, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(m_cols, r.x + r.w); ++x)
            cell(x, y) = Cell{" ", 1, Style{}, imageId};
}

bool Screen::frontHasImage(uint32_t id) const
{
    return std::any_of(m_front.begin(), m_front.end(), [id](const Cell &c) { return c.image == id; });
}

std::string Screen::plainText() const
{
    std::string out;
    for (int y = 0; y < m_rows; ++y) {
        std::string line;
        for (int x = 0; x < m_cols; ++x) {
            const Cell &c = at(x, y);
            if (c.width == 0)
                continue;
            line += c.image ? "▒" : c.ch;
        }
        while (!line.empty() && line.back() == ' ')
            line.pop_back();
        out += line + "\n";
    }
    return out;
}

std::string Screen::sgrFor(const Style &s) const
{
    std::string out = "\x1b[0";
    if (s.attrs & AttrBold)
        out += ";1";
    if (s.attrs & AttrDim)
        out += ";2";
    if (s.attrs & AttrItalic)
        out += ";3";
    if (s.attrs & AttrUnderline)
        out += ";4";
    if (s.attrs & AttrReverse)
        out += ";7";
    char buf[32];
    auto color = [&](const Color &c, bool fg) {
        if (c.kind != Color::Rgb)
            return;
        if (m_truecolor)
            std::snprintf(buf, sizeof buf, ";%d;2;%u;%u;%u", fg ? 38 : 48, c.rgb >> 16 & 0xff, c.rgb >> 8 & 0xff, c.rgb & 0xff);
        else
            std::snprintf(buf, sizeof buf, ";%d;5;%u", fg ? 38 : 48, rgbTo256(c.rgb));
        out += buf;
    };
    color(s.fg, true);
    color(s.bg, false);
    return out + "m";
}

std::string Screen::flush()
{
    std::string out;
    if (!m_valid) {
        out += "\x1b[0m\x1b[H\x1b[2J";
        std::fill(m_front.begin(), m_front.end(), Cell{"\x01", 1, Style{}, 0});   // nothing matches
    }
    int curX = -1, curY = -1;
    Style cur;
    bool styleKnown = false;
    char buf[32];
    for (int y = 0; y < m_rows; ++y) {
        for (int x = 0; x < m_cols; ++x) {
            const size_t i = size_t(y) * size_t(m_cols) + size_t(x);
            const Cell &b = m_back[i];
            if (b == m_front[i])
                continue;
            if (b.width == 0) {
                // Right half changed: redraw from its left half.
                if (x == 0)
                    continue;
                const size_t li = i - 1;
                if (m_back[li].width != 2)
                    continue;
                m_front[li] = Cell{"\x01", 1, Style{}, 0};
                x -= 2;
                continue;
            }
            // Never write the bottom-right cell (some terminals scroll even with autowrap off).
            if (y == m_rows - 1 && x == m_cols - 1 && b.width == 1) {
                m_front[i] = b;
                continue;
            }
            if (curX != x || curY != y) {
                std::snprintf(buf, sizeof buf, "\x1b[%d;%dH", y + 1, x + 1);
                out += buf;
            }
            const Style st = b.image ? Style{} : b.style;
            if (!styleKnown || !(st == cur)) {
                out += sgrFor(st);
                cur = st;
                styleKnown = true;
            }
            out += b.image ? std::string(" ") : b.ch;
            m_front[i] = b;
            curX = x + b.width;
            curY = y;
            if (b.width == 2 && x + 1 < m_cols) {
                m_front[i + 1] = m_back[i + 1];
                ++x;
            }
        }
    }
    if (!out.empty())
        out += "\x1b[0m";
    m_valid = true;
    return out;
}

} // namespace loom::tui
