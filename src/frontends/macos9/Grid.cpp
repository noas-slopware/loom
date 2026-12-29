#include "Grid.h"

#include "App.h"
#include "Page.h"
#include "Drag.h"
#include "Text.h"

#include <algorithm>
#include <map>
#include <utility>

namespace loom::macos9 {

namespace {
const int kTop = 8;
int g_side = 0;
}

int coverSide()
{
    if (!g_side)
        g_side = App::get().prefs.boolValue("smallCovers") ? 64 : 100;
    return g_side;
}

base::Signal<> &coversResized()
{
    static base::Signal<> s;
    return s;
}

void setSmallCovers(bool on)
{
    App::get().prefs.setValue("smallCovers", on);
    App::get().prefs.sync();
    g_side = 0;
    coversResized()();
}

namespace {

// A title that is too long for one line on two; the second is cut where it is drawn. What was found is kept: a page is
// painted far more often than its titles change.
std::pair<std::string, std::string> halves(const std::string &title, int width)
{
    static std::map<std::pair<std::string, int>, size_t> known;
    const auto key = std::pair(title, width);
    auto at = known.find(key);
    if (at == known.end()) {
        size_t first = title.size();
        if (textWidth(title) > width) {
            std::vector<Piece> pieces;
            int script = 0;
            bool cut = false;
            wrapText({{title}}, width, 1, pieces, script, cut);
            first = 0;
            for (const Piece &p : pieces)
                first += p.text.size();
            if (!cut || !first)
                first = title.size();
        }
        if (known.size() > 600)
            known.clear();
        at = known.emplace(key, first).first;
    }
    return {title.substr(0, at->second), title.substr(at->second)};
}

} // namespace

int coverHeight(const CellText &t)
{
    return coverSide() + 32 + (halves(t.title, coverCell() - 8).second.empty() ? 0 : 14) + (t.note.empty() ? t.subtitle.empty() ? 0 : 14 : 27);
}

void paintCover(const CellText &t, const Rect &c, Icon icon, bool selected, bool noted)
{
    const int kSide = coverSide(), kWidth = coverCell();
    const Rect art = box(c.left + (kWidth - kSide) / 2, c.top, kSide, kSide);
    drawCover({t.image, kSide}, art, icon);
    if (selected) {
        RGBColor hilite;
        LMGetHiliteRGB(&hilite);
        RGBForeColor(&hilite);
        PenSize(3, 3);
        const Rect ring = inset(art, -3, -3);
        FrameRect(&ring);
        PenNormal();
        ForeColor(blackColor);
    }
    const auto [first, second] = halves(t.title, kWidth - 8);
    Rect line = box(c.left + 2, art.bottom + 6, kWidth - 4, 14);
    for (const std::string &text : {first, second}) {
        if (text.empty())
            continue;
        if (selected) {
            const int w = std::min(widthOf(line), textWidth(text) + 6);
            const Rect mark = box(line.left + (widthOf(line) - w) / 2, line.top, w, 14);
            PaintRect(&mark);
            ForeColor(whiteColor);
            BackColor(blackColor);
        }
        drawText(text, inset(line, 2, 0), kThemeViewsFont, teCenter);
        ForeColor(blackColor);
        BackColor(whiteColor);
        OffsetRect(&line, 0, 14);
    }
    const RGBColor dark = {0x6666, 0x6666, 0x6666};
    RGBForeColor(&dark);
    drawText(t.subtitle, inset(line, 2, 0), kThemeViewsFont, teCenter);
    if (!t.note.empty() && noted) {
        OffsetRect(&line, 0, 13);
        drawText(t.note, inset(line, 2, 0), kThemeViewsFont, teCenter);
    }
    ForeColor(blackColor);
}

Grid::Grid(Window &w) : Scroller(w)
{
    lineHeight = 24;
    coversResized().connect(m_life, [this] {
        m_height = coverHeight(m_noted);
        contentChanged();
        scrolled();
        redraw();
    });
    rows.reset.connect(m_life, [this] {
        m_selection.clear();
        m_anchor = -1;
        m_count = rows.count();
        scrolled();
        contentChanged();
        if (selectionChanged)
            selectionChanged();
    });
    rows.changed.connect(m_life, [this](int first, int last) {
        const int n = columns();
        if (last < first && std::exchange(m_count, rows.count()) != rows.count() && !m_selection.empty()) {
            m_selection.clear();   // something came or went: these places hold others now
            m_anchor = -1;
            redraw();
            if (selectionChanged)
                selectionChanged();
        }
        if (last < first)
            contentChanged();   // only whether more is coming, or how many there are
        else
            redrawContent(kTop + first / n * m_height - 3, kTop + (last / n + 1) * m_height);
        scrolled();
    });
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        const int n = columns(), first = std::max(0, (offset() - kTop) / m_height * n), last = std::min(rows.count(), ((offset() + heightOf(frame) - kTop) / m_height + 1) * n);
        for (int i = first; key.second == coverSide() && i < last; ++i)
            if (cell(rows.row(i)).image == key.first)
                repaint(i);
    });
}

void Grid::setNoted(bool on)
{
    m_noted = on;
    if (std::exchange(m_height, coverHeight(on)) == m_height)
        return;
    contentChanged();
    scrolled();
}

Grid::~Grid() { Images::get().forget(this); }

int Grid::columns() const { return std::max(1, (widthOf(inner()) - 8) / coverCell()); }
int Grid::contentHeight() const { return kTop + (rows.count() + columns() - 1) / columns() * m_height; }

Rect Grid::cellBox(int i) const
{
    const int n = columns(), wide = (widthOf(inner()) - 8) / n;
    return box(4 + i % n * wide + (wide - coverCell()) / 2, kTop + i / n * m_height, coverCell(), m_height);
}

int Grid::at(Point p) const
{
    const int n = columns(), wide = (widthOf(inner()) - 8) / n, i = (p.v - kTop) / m_height * n + std::clamp((p.h - 4) / wide, 0, n - 1);
    if (p.v < kTop || i >= rows.count())
        return -1;
    const Rect r = inset(cellBox(i), 8, 2);
    return PtInRect(p, &r) ? i : -1;
}

void Grid::placed()
{
    Scroller::placed();
    scrolled();
}

void Grid::scrolled()
{
    if (!shown() || EmptyRect(&frame)) {
        Images::get().forget(this);
        return;
    }
    const int n = columns(), first = std::max(0, (offset() - kTop) / m_height * n), last = std::min(rows.count(), ((offset() + heightOf(frame) - kTop) / m_height + 1) * n);
    rows.want(first, last - first);
    std::vector<ImageKey> keys;
    for (int i = first; i < last; ++i)
        if (const Json row = rows.row(i); !row.empty())
            keys.emplace_back(cell(row).image, coverSide());
    Images::get().want(this, std::move(keys));
}

void Grid::paintContent(const Rect &r, int top, int bottom)
{
    if (!rows.count()) {
        const Rect all = inner();
        drawMessage(rows.message(empty), box(all.left + 8, all.top + heightOf(all) / 3, widthOf(all) - 16, 16));
        return;
    }
    const int n = columns();
    for (int i = std::max(0, (top + 3 - kTop) / m_height * n), last = std::min(rows.count(), ((bottom - kTop) / m_height + 1) * n); i < last; ++i) {
        Rect c = cellBox(i);
        OffsetRect(&c, r.left, r.top);
        const Json row = rows.row(i);
        if (row.empty())
            continue;
        const CellText t = cell(row);
        paintCover(t, c, icon, m_selection.contains(i), m_noted);
    }
}

void Grid::repaint(int i)
{
    const Port port(window.port());
    const Rect r = inner(), c = cellBox(i);
    Rect seen = c;
    OffsetRect(&seen, r.left, short(r.top - offset() - 3));   // the ring around a chosen cover starts three pixels above its cell
    if (!SectRect(&seen, &r, &seen) || !shown() || !IsWindowVisible(window.ref()) || IsWindowCollapsed(window.ref()))
        return;
    const Clip clip(seen);
    NormalizeThemeDrawingState();
    EraseRect(&seen);
    paintContent(rect(r.left, r.top - offset(), r.right, r.bottom), c.top, c.top + 1);
}

void Grid::setSelection(std::set<int> s)
{
    std::vector<int> differ;
    std::set_symmetric_difference(s.begin(), s.end(), m_selection.begin(), m_selection.end(), std::back_inserter(differ));
    m_selection = std::move(s);
    for (int i : differ)
        repaint(i);
    if (!differ.empty() && selectionChanged)
        selectionChanged();
}

void Grid::select(int i)
{
    if (i < 0 || i >= rows.count())
        return;
    m_anchor = i;
    setSelection({i});
    reveal(i);
}

void Grid::clearSelection() { setSelection({}); }

void Grid::reveal(int i)
{
    const Rect r = cellBox(i);
    Scroller::reveal(r.top, r.bottom);
}

bool Grid::clickContent(const EventRecord &e, Point p)
{
    const int i = at(p);
    const bool twice = i >= 0 && i == m_lastClick && e.when - m_lastTick <= GetDblTime();
    m_lastClick = i;
    m_lastTick = e.when;
    if (twice) {
        m_lastClick = -1;
        if (open)
            open(i, e.modifiers & cmdKey);
        return true;
    }
    if (i < 0) {
        if (!(e.modifiers & (shiftKey | cmdKey)))
            setSelection({});
        drag(p, e);
    } else if (e.modifiers & shiftKey && m_anchor >= 0) {
        std::set<int> s = m_selection;
        for (int k = std::min(i, m_anchor); k <= std::max(i, m_anchor); ++k)
            s.insert(k);
        setSelection(std::move(s));
    } else if (e.modifiers & cmdKey) {
        std::set<int> s = m_selection;
        if (!s.erase(i))
            s.insert(i);
        m_anchor = i;
        setSelection(std::move(s));
    } else {
        m_anchor = i;
        const bool was = m_selection.contains(i);
        if (!was)
            setSelection({i});
        std::vector<Rect> boxes;
        const Rect all = inner();
        for (const int k : m_selection) {
            const Rect c = cellBox(k), r = box(all.left + c.left + (coverCell() - coverSide()) / 2, all.top + c.top - offset(), coverSide(), coverSide());
            if (r.bottom > all.top && r.top < all.bottom)
                boxes.push_back(r);
        }
        if (!dragFrom(*this, e, {window.chosen(), this}, boxes) && was)
            setSelection({i});
    }
    return true;
}

// A rectangle around cells, scrolling at the edges.
void Grid::drag(Point from, const EventRecord &)
{
    const Rect r = inner();
    const std::set<int> before = m_selection;
    Rect shown{};
    const auto frameIt = [&](const Rect &c) {
        Rect f = c;
        OffsetRect(&f, r.left, short(r.top - offset()));
        const Clip clip(r);
        PenMode(patXor);
        Pattern p;
        PenPat(GetQDGlobalsGray(&p));
        FrameRect(&f);
        PenNormal();
    };
    while (StillDown()) {
        Point p;
        GetMouse(&p);
        const int by = p.v < r.top ? -lineHeight : p.v > r.bottom ? lineHeight : 0;
        Point c = {short(std::clamp<int>(p.v, r.top, r.bottom) - r.top + offset()), short(std::clamp<int>(p.h, r.left, r.right) - r.left)};
        Rect now;
        Pt2Rect(from, c, &now);
        if (EqualRect(&now, &shown) && !by)
            continue;
        if (!EmptyRect(&shown))
            frameIt(shown);
        if (by)
            scrollTo(offset() + by);
        std::set<int> s = before;
        for (int i = std::max(0, (now.top - kTop) / m_height * columns()), last = std::min(rows.count(), ((now.bottom - kTop) / m_height + 1) * columns()); i < last; ++i) {
            const Rect cellRect = inset(cellBox(i), 12, 4);
            if (Rect both; SectRect(&cellRect, &now, &both))
                s.insert(i);
        }
        setSelection(std::move(s));
        shown = now;
        frameIt(shown);
        QDFlushPortBuffer(window.port(), nullptr);
    }
    if (!EmptyRect(&shown))
        frameIt(shown);
}

void Grid::contextual(const EventRecord &e, Point p)
{
    const Rect r = inner();
    const int i = at({short(p.v - r.top + offset()), short(p.h - r.left)});
    if (i >= 0 && !m_selection.contains(i))
        select(i);
    if (menu)
        menu(e.where);
}

bool Grid::key(const EventRecord &e, char c)
{
    const int n = columns(), count = rows.count(), from = m_selection.empty() ? -1 : m_anchor;
    int to = -1;
    switch (c) {
    case kLeftArrowCharCode: to = from < 0 ? 0 : from - 1; break;
    case kRightArrowCharCode: to = from + 1; break;
    case kUpArrowCharCode: to = from < 0 ? 0 : from - n; break;
    case kDownArrowCharCode: to = from < 0 ? 0 : from + n; break;
    case kReturnCharCode:
    case kEnterCharCode:
        if (from >= 0 && open)
            open(from, e.modifiers & cmdKey);
        return true;
    default:
        if (static_cast<unsigned char>(c) > ' ' && c != kDeleteCharCode && !(e.modifiers & (cmdKey | controlKey))) {
            // As in the Finder: letters typed quickly belong together.
            if (e.when - m_typedTick > UInt32(2 * LMGetKeyThresh()))
                m_typed.clear();
            m_typedTick = e.when;
            m_typed += c;
            if (jump)
                jump(m_typed);
            return true;
        }
        return Scroller::key(e, c);
    }
    if (to < 0 || to >= count)
        return true;
    if (e.modifiers & shiftKey && from >= 0) {
        std::set<int> s = m_selection;
        for (int k = std::min(from, to); k <= std::max(from, to); ++k)
            s.insert(k);
        m_anchor = to;
        setSelection(std::move(s));
        reveal(to);
    } else {
        select(to);
    }
    return true;
}

bool Grid::can(Command c) const { return (c == Command::SelectAll && rows.count()) || ((c == Command::SelectNone || c == Command::Open || c == Command::OpenNew) && !m_selection.empty()); }

void Grid::run(Command c)
{
    if (c == Command::SelectAll) {
        std::set<int> s;
        for (int i = 0; i < rows.count(); ++i)
            s.insert(s.end(), i);
        setSelection(std::move(s));
    } else if (c == Command::SelectNone) {
        setSelection({});
    } else if (open) {
        open(*m_selection.begin(), c == Command::OpenNew);
    }
}

} // namespace loom::macos9
