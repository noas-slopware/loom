#include "SourceList.h"

#include "Text.h"

#include <algorithm>

namespace loom::macos9 {

namespace {
const int kRow = 18;
}

SourceList::SourceList(Window &w) : Scroller(w) 
{
    lineHeight = kRow;
    barWhenNeeded = true;
}

void SourceList::set(std::vector<Source> items)
{
    m_items = std::move(items);
    arrange();
}

void SourceList::arrange()
{
    m_rows.clear();
    bool closed = false;
    for (size_t i = 0; i < m_items.size(); ++i) {
        const Source &s = m_items[i];
        if (!s.level)
            closed = std::find(m_closed.begin(), m_closed.end(), s.title) != m_closed.end();
        if (!s.level || !closed)
            m_rows.push_back(i);
    }
    contentChanged();
}

void SourceList::mark(const std::string &id)
{
    if (id == m_current)
        return;
    const std::string before = std::exchange(m_current, id);
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const std::string &at = m_items[m_rows[i]].id;
        if (at.empty() || (at != before && at != id))
            continue;
        if (at == id)
            reveal(int(i) * kRow, int(i + 1) * kRow);
        redrawContent(int(i) * kRow, int(i + 1) * kRow);
    }
}

int SourceList::contentHeight() const { return int(m_rows.size()) * kRow; }

void SourceList::paintContent(const Rect &r, int top, int bottom)
{
    for (int i = std::max(0, top / kRow); i < int(m_rows.size()) && i * kRow < bottom; ++i) {
        const Source &s = m_items[m_rows[size_t(i)]];
        const Rect row = box(r.left, r.top + i * kRow, widthOf(r), kRow);
        if (!s.id.empty() && s.id == m_current) {
            RGBColor hilite;
            LMGetHiliteRGB(&hilite);
            RGBBackColor(&hilite);
            EraseRect(&row);
        }
        if (!s.level) {
            const bool closed = std::find(m_closed.begin(), m_closed.end(), s.title) != m_closed.end();
            const Rect t = box(row.left + 3, row.top + 3, 12, 12);
            const ThemeButtonDrawInfo info = {ThemeDrawState(window.active() ? kThemeStateActive : kThemeStateInactive), ThemeButtonValue(closed ? kThemeDisclosureRight : kThemeDisclosureDown), kThemeAdornmentNone};
            DrawThemeButton(&t, kThemeDisclosureButton, &info, nullptr, nullptr, nullptr, 0);
            ForeColor(blackColor);
            drawText(s.title, rect(row.left + 18, row.top, row.right - 2, row.bottom), kThemeSmallEmphasizedSystemFont);
        } else {
            const int x = row.left + 4 + 12 * s.level;
            drawIcon(s.icon, x, row.top + 1);
            drawText(s.title, rect(x + 20, row.top, row.right - 2, row.bottom));
        }
        BackColor(whiteColor);
    }
}

int SourceList::dropAt(const Dragged &d, Point p)
{
    const Rect r = inner();
    const int i = (p.v - r.top + offset()) / kRow;
    return p.v >= r.top && i < int(m_rows.size()) && takes && takes(m_items[m_rows[size_t(i)]], d) ? i : -1;
}
Rect SourceList::dropBox(int at) const
{
    const Rect r = inner();
    return box(r.left, r.top + at * kRow - offset(), widthOf(r), kRow);
}
void SourceList::dropped(const Dragged &d, int at)
{
    if (take && at < int(m_rows.size()))
        take(m_items[m_rows[size_t(at)]], d);
}

bool SourceList::clickContent(const EventRecord &e, Point p)
{
    const size_t i = size_t(p.v / kRow);
    if (i >= m_rows.size())
        return true;
    const Source s = m_items[m_rows[i]];
    if (!s.level && (s.id.empty() || p.h < 18)) {
        if (std::erase(m_closed, s.title) == 0)
            m_closed.push_back(s.title);
        arrange();
    } else if (open) {
        open(s, e.modifiers & cmdKey);
    }
    return true;
}

bool SourceList::key(const EventRecord &e, char c)
{
    if (c != kUpArrowCharCode && c != kDownArrowCharCode)
        return Scroller::key(e, c);
    const int by = c == kUpArrowCharCode ? -1 : 1;
    int at = -1;
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (!m_current.empty() && m_items[m_rows[i]].id == m_current)
            at = int(i);
    for (int i = at + by; i >= 0 && i < int(m_rows.size()); i += by)
        if (const Source s = m_items[m_rows[size_t(i)]]; !s.id.empty()) {
            if (open)
                open(s, false);
            break;
        }
    return true;
}

} // namespace loom::macos9
