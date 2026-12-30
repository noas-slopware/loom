#include "Page.h"

#include "Drag.h"
#include "Text.h"

#include <algorithm>

namespace loom::macos9 {

using base::jstr;

namespace {

const int kMargin = 12, kHeading = 22, kLine = kTextLine, kRow = 18;
const int kLabels = 120;
const RGBColor kBlue = {0x0000, 0x0000, 0xCCCC}, kGrey = {0x6666, 0x6666, 0x6666}, kPale = {0xDDDD, 0xDDDD, 0xDDDD};

ThemeFontID fontOf(const Block &b) { return b.large ? kThemeSystemFont : kThemeViewsFont; }
int lineOf(const Block &b) { return b.large ? 20 : kLine; }

size_t characterLength(unsigned char c) { return c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4; }

// Where a line may end after it: every Chinese and Japanese character, and Hangul's words are spaced like others.
bool standsAlone(std::string_view c)
{
    if (c.size() != 3)
        return false;
    const unsigned u = (static_cast<unsigned char>(c[0]) & 15u) << 12 | (static_cast<unsigned char>(c[1]) & 63u) << 6 | (static_cast<unsigned char>(c[2]) & 63u);
    return (u >= 0x3000 && u <= 0x9fff) || (u >= 0xff00 && u <= 0xffef);
}

// What never starts a line in Japanese.
bool clings(std::string_view c)
{
    static const std::set<std::string_view> all = {"、", "。", "」", "』", "）", "】", "〉", "》", "ー", "っ", "ッ", "ゃ", "ゅ", "ょ", "ャ", "ュ", "ョ", "！", "？", "，", "．", "・", "々"};
    return all.contains(c);
}

} // namespace

// The words of `text` on lines of `width`: how many lines. After `most` it stops (0: never).
int wrapText(const Rich &text, int width, int most, std::vector<Piece> &out, int &script, bool &cut, ThemeFontID font)
{
    std::string all;
    for (const Span &s : text)
        all += s.text;
    script = textScript(all);
    const int space = textWidth(" ", font, ScriptCode(script));
    int x = 0, line = 0;
    cut = false;
    const auto newLine = [&] {
        x = 0;
        ++line;
        return !most || line < most;
    };
    for (size_t s = 0; s < text.size(); ++s) {
        const std::string &t = text[s].text;
        for (size_t at = 0; at < t.size();) {
            if (t[at] == '\n') {
                ++at;
                if (!newLine()) {
                    cut = true;
                    return line;
                }
                continue;
            }
            if (t[at] == ' ') {
                ++at;
                if (x) {
                    x += space;
                    if (!out.empty() && out.back().line == line && out.back().span == int(s)) {
                        out.back().text += ' ';
                        out.back().width += space;
                    }
                }
                continue;
            }
            size_t end = at;
            while (end < t.size() && t[end] != ' ' && t[end] != '\n') {
                const std::string_view c(t.data() + end, std::min(characterLength(static_cast<unsigned char>(t[end])), t.size() - end));
                const bool alone = standsAlone(c);
                if (alone && end > at)
                    break;
                end += c.size();
                if (alone) {
                    if (end < t.size() && clings(std::string_view(t.data() + end, std::min(characterLength(static_cast<unsigned char>(t[end])), t.size() - end))))
                        end += std::min(characterLength(static_cast<unsigned char>(t[end])), t.size() - end);
                    break;
                }
            }
            const std::string word = t.substr(at, end - at);
            const int w = textWidth(word, font, ScriptCode(script));
            // A comma after a link belongs to it and may hang into the margin.
            const bool hangs = word.size() == 1 && std::string_view(",.;:)").contains(word[0]);
            if (x && x + w > width && !hangs && !newLine()) {
                cut = true;
                return line;
            }
            if (x && !out.empty() && out.back().line == line && out.back().span == int(s)) {
                out.back().text += word;
                out.back().width += w;
            } else {
                out.push_back({x, line, w, word, int(s)});
            }
            x += w;
            at = end;
        }
    }
    return line + (x || out.empty() ? 1 : 0);
}

void drawMessage(const std::string &text, const Rect &first)
{
    std::vector<Piece> pieces;
    int script = 0;
    bool cut = false;
    const int room = std::min(widthOf(first), 420);   // easier to read than one long line
    const int lines = wrapText({{text}}, room, 0, pieces, script, cut);
    for (int i = 0; i < lines; ++i) {
        std::string line;
        for (const Piece &p : pieces)
            if (p.line == i)
                line += p.text;
        drawText(line, box(first.left, first.top + i * kTextLine, widthOf(first), kTextLine), kThemeViewsFont, teCenter, ScriptCode(script));
    }
}

int Paragraph::fit(int width)
{
    const Port port(window.port());
    bool cut;
    m_pieces.clear();
    return wrapText(m_text, width, 0, m_pieces, m_script, cut) * kTextLine;
}

void Paragraph::paint()
{
    for (const Piece &p : m_pieces)
        drawText(p.text, box(frame.left + p.x, frame.top + p.line * kTextLine, std::min(p.width + 4, widthOf(frame) + 4 - p.x), kTextLine), kThemeViewsFont, teFlushLeft, ScriptCode(m_script));
}

Page::Page(Window &w) : Scroller(w)
{
    lineHeight = 24;
    coversResized().connect(m_life, [this] {
        Images::get().forget(this);   // the other size is wanted now
        arrange();
    });
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        for (size_t i = 0; i < m_blocks.size(); ++i) {
            const Block &b = m_blocks[i];
            const Laid &l = m_laid[i];
            if (l.top + l.height < offset() || l.top > offset() + heightOf(frame) || !isOpen(b))
                continue;
            if (b.kind == Block::Kind::Head && key == ImageKey{b.image, b.side})
                redrawContent(l.top + l.body - 1, l.top + l.body + b.side + 3);   // and the frame around it
            if (b.kind == Block::Kind::Covers && key.second == coverSide())
                for (int k = 0; k < l.shown; ++k)
                    if (b.cell(b.rows[size_t(k)]).image == key.first) {
                        const Rect c = itemBox({int(i), k});
                        redrawContent(c.top - 1, c.top + coverSide() + 3);
                    }
        }
    });
}

Page::~Page() { Images::get().forget(this); }

void Page::restart()
{
    m_blocks.clear();
    m_toggled.clear();
    m_selection.clear();
    m_anchor = m_last = {-1, -1};
    scrollTo(0);
    arrange();
}

void Page::set(std::vector<Block> blocks)
{
    // What is selected stays, by block and row.
    std::set<std::pair<std::string, std::string>> chosen;
    for (const Item &i : m_selection)
        chosen.emplace(m_blocks[size_t(i.first)].id, jstr(m_blocks[size_t(i.first)].rows[size_t(i.second)], "oid"));
    m_blocks = std::move(blocks);
    m_selection.clear();
    if (!chosen.empty())
        for (size_t b = 0; b < m_blocks.size(); ++b)
            for (size_t r = 0; r < m_blocks[b].rows.size(); ++r)
                if (chosen.contains({m_blocks[b].id, jstr(m_blocks[b].rows[r], "oid")}))
                    m_selection.emplace(int(b), int(r));
    arrange();
}

void Page::placed()
{
    if (shown() && widthOf(inner()) != m_width)
        arrange();
    Scroller::placed();
    scrolled();
}

// ---- layout

int Page::perRow() const { return std::max(1, (m_width - 2 * kMargin + coverCell() - coverSide()) / coverCell()); }

void Page::arrange()
{
    // Where the scroll bar comes and goes with the content, the new height can change the width.
    for (int pass = 0; pass < 3 && (!pass || widthOf(inner()) != m_width); ++pass) {
        m_width = widthOf(inner());
        m_laid.assign(m_blocks.size(), {});
        int y = 10;
        if (m_width > 2 * kMargin) {
            const Port port(window.port());
            for (size_t i = 0; i < m_blocks.size(); ++i) {
                const Block &b = m_blocks[i];
                Laid &l = m_laid[i];
                l.top = y;
                l.body = b.title.empty() ? 0 : kHeading;
                if (isOpen(b))
                    lay(b, l, m_width - 2 * kMargin);
                l.height += l.body;
                y += l.height + (l.height ? 12 : 0);
            }
        }
        m_height = y;
    }
    contentChanged();
    scrolled();
}

void Page::lay(const Block &b, Laid &l, int width) const
{
    const auto addText = [&](const Rich &text, int w, int most, int top) {
        l.texts.emplace_back();
        l.scripts.push_back(smRoman);
        bool cut = false;
        const int n = wrapText(text, w, most, l.texts.back(), l.scripts.back(), cut, fontOf(b));
        l.cut |= cut;
        l.tops.push_back(top);
        l.lines.push_back(n);
        return n * lineOf(b);
    };
    const auto addButtons = [&](int left, int top, int right) {
        int x = left;
        for (const Action &a : b.actions) {
            const int w = std::max(58, textWidth(a.title, kThemeSystemFont) + (a.menu ? 34 : 20));
            if (x > left && x + w > right) {
                x = left;
                top += 28;
            }
            l.buttons.push_back(box(x, top, w, 20));
            x += w + 12;
        }
        return b.actions.empty() ? top : top + 22;
    };
    switch (b.kind) {
    case Block::Kind::Head: {
        const int left = b.side + 16;
        int y = 20;
        for (const Rich &r : b.lines)
            y += addText(r, width - left, 0, y) + 2;
        l.height = std::max(b.side + 2, addButtons(left, y + 6, width));
        break;
    }
    case Block::Kind::Buttons:
        l.height = addButtons(0, 1, width);
        break;
    case Block::Kind::Text:
        l.height = addText(b.text, width, b.show && !m_toggled.contains(b.id + "+") ? b.show : 0, 0);
        if (l.cut || m_toggled.contains(b.id + "+")) {
            l.more = box(0, l.height + 1, 90, kLine);
            l.height += kLine + 2;
        }
        break;
    case Block::Kind::Covers: {
        const int n = int(total(b)), per = perRow(), most = b.show && !m_toggled.contains(b.id + "+") ? per * b.show : n;
        l.shown = std::min(int(b.rows.size()), most);
        l.cut = n > per * std::max(1, b.show) && b.show;
        l.cell = coverSide() + 32;
        for (int k = 0; k < l.shown; ++k)
            l.cell = std::max(l.cell, coverHeight(b.cell(b.rows[size_t(k)])));
        l.height = (l.shown + per - 1) / per * l.cell;
        break;
    }
    case Block::Kind::Tracks: {
        l.shown = int(b.rows.size());
        int fixed = 0, share = 0;
        for (const Column &c : b.columns)
            (c.width <= 64 ? fixed : share) += c.width;
        for (const Column &c : b.columns)
            l.widths.push_back(c.width <= 64 ? c.width : std::max(24, (width - fixed) * c.width / std::max(1, share)));
        l.height = l.shown * kRow + 2;
        break;
    }
    case Block::Kind::Facts: {
        int y = 0;
        for (const auto &[label, value] : b.facts)
            y += std::max(kLine, addText(value, width - kLabels - 8, 0, y)) + 2;
        l.height = y;
        break;
    }
    }
    if (b.kind != Block::Kind::Head && b.kind != Block::Kind::Buttons && !b.actions.empty()) {
        const int row = addButtons(0, 1, width) + 7;
        l.body += row;
        for (Rect &r : l.buttons)   // everything is placed from the body
            OffsetRect(&r, 0, short(-row));
    }
}

Rect Page::itemBox(Item i) const
{
    const Laid &l = m_laid[size_t(i.first)];
    if (m_blocks[size_t(i.first)].kind == Block::Kind::Tracks)
        return box(kMargin, l.top + l.body + i.second * kRow, m_width - 2 * kMargin, kRow);
    const int per = perRow();
    // The last one ends where the lines above the shelves do.
    const int step = per > 1 ? std::min(coverCell() * 5 / 4, (m_width - 2 * kMargin - coverSide()) / (per - 1)) : coverCell();
    return box(kMargin - 12 + i.second % per * step, l.top + l.body + i.second / per * l.cell, coverCell(), l.cell);
}

// ---- drawing

void Page::scrolled()
{
    std::vector<ImageKey> keys;
    if (shown() && !EmptyRect(&frame))
        for (size_t i = 0; i < m_blocks.size(); ++i) {
            const Block &b = m_blocks[i];
            const Laid &l = m_laid[i];
            if (l.top + l.height < offset() || l.top > offset() + heightOf(frame) || !isOpen(b))
                continue;
            if (b.kind == Block::Kind::Head)
                keys.emplace_back(b.image, b.side);
            else if (b.kind == Block::Kind::Covers)
                for (int k = 0; k < l.shown; ++k)
                    if (const Rect c = itemBox({int(i), k}); c.bottom > offset() && c.top < offset() + heightOf(frame))
                        keys.emplace_back(b.cell(b.rows[size_t(k)]).image, coverSide());
        }
    Images::get().want(this, std::move(keys));
}

void Page::paintContent(const Rect &r, int top, int bottom)
{
    if (m_blocks.empty()) {
        const Rect all = inner();
        drawMessage(empty, box(all.left + 8, all.top + heightOf(all) / 3, widthOf(all) - 16, 16));
        return;
    }
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (const Laid &l = m_laid[i]; l.height && l.top < bottom && l.top + l.height > top)
            paintBlock(i, r, top, bottom);
}

void Page::paintRich(const Block &b, const std::vector<Piece> &pieces, const Rich &text, int script, int left, int top, int from, int to) const
{
    const int high = lineOf(b);
    for (const Piece &p : pieces) {
        const int y = top + p.line * high;
        if (y + high <= from || y >= to)
            continue;
        const bool link = bool(text[size_t(p.span)].run);
        if (link)
            RGBForeColor(&kBlue);
        drawText(p.text, box(left + p.x, y, p.width + 4, high), fontOf(b), teFlushLeft, ScriptCode(script));
        if (link) {
            MoveTo(short(left + p.x), short(y + high - 2));
            Line(short(p.width - 1), 0);
            ForeColor(blackColor);
        }
    }
}

void Page::paintBlock(size_t i, const Rect &r, int from, int to)
{
    const Block &b = m_blocks[i];
    const Laid &l = m_laid[i];
    const int left = r.left + kMargin, top = r.top + l.top, right = r.right - kMargin, body = top + l.body;
    const bool open = isOpen(b);
    const ThemeDrawState state = window.active() ? kThemeStateActive : kThemeStateInactive;
    from += r.top;   // on the screen from here
    to += r.top;
    if (!b.title.empty() && body > from) {
        const Rect t = box(left - 2, top + 2, 12, 12);
        const ThemeButtonDrawInfo info = {state, ThemeButtonValue(open ? kThemeDisclosureDown : kThemeDisclosureRight), kThemeAdornmentNone};
        DrawThemeButton(&t, kThemeDisclosureButton, &info, nullptr, nullptr, nullptr, 0);
        ForeColor(blackColor);
        drawText(b.title, rect(left + 14, top, right - 110, top + 17), kThemeSmallEmphasizedSystemFont);
        const std::string more = l.cut && b.kind == Block::Kind::Covers && !b.wholePage ? (m_toggled.contains(b.id + "+") ? "Show less" : "Show all " + std::to_string(total(b))) : b.link.text;
        if (open && !more.empty()) {
            RGBForeColor(&kBlue);
            drawText(more, rect(right - 105, top, right, top + 17), kThemeSmallSystemFont, teFlushRight);
        }
        RGBForeColor(&kPale);
        MoveTo(short(left), short(top + 18));
        LineTo(short(right), short(top + 18));
        ForeColor(blackColor);
    }
    if (!open)
        return;
    switch (b.kind) {
    case Block::Kind::Head: {
        const Rect art = box(left, body, b.side, b.side);
        drawCover({b.image, b.side}, art, b.icon);
        drawText(b.name, rect(left + b.side + 16, body, right, body + 18), kThemeEmphasizedSystemFont);
        break;
    }
    case Block::Kind::Text:
        break;
    case Block::Kind::Facts:
        RGBForeColor(&kGrey);
        for (size_t k = 0; k < b.facts.size(); ++k)
            drawText(b.facts[k].first, box(left, body + l.tops[k], kLabels, kLine), kThemeViewsFont, teFlushRight);
        ForeColor(blackColor);
        break;
    case Block::Kind::Covers: {
        for (int k = 0; k < l.shown; ++k) {
            Rect c = itemBox({int(i), k});
            OffsetRect(&c, r.left, r.top);
            if (c.bottom <= from || c.top - 3 >= to)
                continue;
            const CellText t = b.cell(b.rows[size_t(k)]);
            paintCover(t, c, b.icon, m_selection.contains({int(i), k}));
        }
        break;
    }
    case Block::Kind::Tracks:
        for (int k = std::max(0, (from - body) / kRow); k < l.shown && body + k * kRow < to; ++k) {
            const Json &row = b.rows[size_t(k)];
            const Rect line = box(left, body + k * kRow, right - left, kRow);
            if (const std::string head = jstr(row, "_head"); !head.empty() && base::jbool(row, "_sub")) {
                RGBForeColor(&kGrey);
                drawText(head, rect(left + (b.columns.empty() || b.columns[0].width > 64 ? 0 : l.widths[0]) + 11, line.top - 1, right, line.bottom - 1), kThemeViewsFont);
                ForeColor(blackColor);
                continue;
            } else if (!head.empty()) {
                const int link = row.contains("_link") ? base::jint(row, "_link") : -1;
                drawText(head, rect(left, line.top + 1, right - (link >= 0 ? 110 : 0), line.bottom), kThemeSmallEmphasizedSystemFont);
                if (link >= 0) {
                    RGBForeColor(&kBlue);
                    drawText(b.links[size_t(link)].text, rect(right - 105, line.top + 1, right, line.bottom), kThemeSmallSystemFont, teFlushRight);
                    ForeColor(blackColor);
                }
                continue;
            }
            if (m_selection.contains({int(i), k})) {
                RGBColor hilite;
                LMGetHiliteRGB(&hilite);
                RGBBackColor(&hilite);
                EraseRect(&line);
            }
            if (b.dimmed && b.dimmed(row))
                RGBForeColor(&kGrey);
            const bool strong = b.bold && b.bold(row);
            int x = left;
            for (size_t c = 0; c < b.columns.size(); ++c) {
                drawText(b.columns[c].text(row), rect(x + 3, line.top, x + l.widths[c] - (b.columns[c].just == teFlushRight ? 3 : 9), line.bottom), strong ? kThemeSmallEmphasizedSystemFont : kThemeViewsFont, b.columns[c].just);
                x += l.widths[c];
            }
            ForeColor(blackColor);
            BackColor(whiteColor);
        }
        break;
    case Block::Kind::Buttons:
        break;
    }
    for (size_t k = 0; k < l.texts.size(); ++k) {
        const Rich &text = b.kind == Block::Kind::Head ? b.lines[k] : b.kind == Block::Kind::Facts ? b.facts[k].second : b.text;
        const int x = b.kind == Block::Kind::Head ? b.side + 16 : b.kind == Block::Kind::Facts ? kLabels + 8 : 0;
        paintRich(b, l.texts[k], text, l.scripts[k], left + x, body + l.tops[k], from, to);
    }
    if (!EmptyRect(&l.more)) {
        Rect m = l.more;
        OffsetRect(&m, short(left), short(body));
        RGBForeColor(&kBlue);
        drawText(m_toggled.contains(b.id + "+") ? "Show less" : "Show more", m, kThemeSmallSystemFont);
        ForeColor(blackColor);
    }
    for (size_t k = 0; k < l.buttons.size(); ++k) {
        Rect f = l.buttons[k];
        OffsetRect(&f, short(left), short(body));
        const Action &a = b.actions[k];
        const bool down = m_pressed == int(i << 8 | k);
        const ThemeDrawState s = !a.enabled ? ThemeDrawState(kThemeStateInactive) : down ? ThemeDrawState(kThemeStatePressed) : state;
        const ThemeButtonDrawInfo info = {s, kThemeButtonOff, kThemeAdornmentNone};
        const ThemeTextColor ink = s == kThemeStateInactive ? kThemeTextColorPushButtonInactive : s == kThemeStatePressed ? kThemeTextColorPushButtonPressed : kThemeTextColorPushButtonActive;
        DrawThemeButton(&f, kThemePushButton, &info, nullptr, nullptr, nullptr, 0);
        SetThemeTextColor(ink, 32, true);
        drawText(a.title, rect(f.left + 6, f.top, f.right - (a.menu ? 18 : 6), f.bottom), kThemeSystemFont, teCenter);
        if (a.menu)
        {
            const Rect arrow = box(f.right - 16, (f.top + f.bottom) / 2 - 2, 7, 4);
            DrawThemePopupArrow(&arrow, kThemeArrowDown, kThemeArrow7pt, s, nullptr, 0);
        }
        NormalizeThemeDrawingState();
    }
}

// ---- mouse and keys

const Span *Page::linkAt(size_t i, Point p) const
{
    const Block &b = m_blocks[i];
    const Laid &l = m_laid[i];
    const int x0 = kMargin + (b.kind == Block::Kind::Head ? b.side + 16 : b.kind == Block::Kind::Facts ? kLabels + 8 : 0);
    for (size_t k = 0; k < l.texts.size(); ++k) {
        const Rich &text = b.kind == Block::Kind::Head ? b.lines[k] : b.kind == Block::Kind::Facts ? b.facts[k].second : b.text;
        for (const Piece &piece : l.texts[k]) {
            const Rect r = box(x0 + piece.x, l.top + l.body + l.tops[k] + piece.line * lineOf(b), piece.width, lineOf(b));
            if (text[size_t(piece.span)].run && PtInRect(p, &r))
                return &text[size_t(piece.span)];
        }
    }
    return nullptr;
}

Page::Item Page::itemAt(size_t i, Point p) const
{
    const Block &b = m_blocks[i];
    if (b.kind != Block::Kind::Covers && b.kind != Block::Kind::Tracks)
        return {-1, -1};
    for (int k = 0; k < m_laid[i].shown; ++k) {
        const Rect c = itemBox({int(i), k});
        const Rect hit = b.kind == Block::Kind::Tracks ? c : inset(c, 8, 2);
        if (PtInRect(p, &hit))
            return base::jbool(b.rows[size_t(k)], "_sub") ? Item{int(i), k - 1} : b.rows[size_t(k)].contains("_head") ? Item{-1, -1} : Item{int(i), k};
    }
    return {-1, -1};
}

void Page::toggle(const std::string &what)
{
    if (!m_toggled.erase(what))
        m_toggled.insert(what);
    m_selection.clear();
    if (needsRows && what.ends_with('+') && std::any_of(m_blocks.begin(), m_blocks.end(), [&](const Block &b) { return b.id + "+" == what && b.rows.size() < b.total; }))
        needsRows();
    else
        arrange();
    if (selectionChanged)
        selectionChanged();
}

bool Page::clickContent(const EventRecord &e, Point p)
{
    const bool apart = e.modifiers & cmdKey;
    for (size_t i = 0; i < m_blocks.size(); ++i) {
        const Block &b = m_blocks[i];
        const Laid &l = m_laid[i];
        if (!l.height || p.v < l.top || p.v >= l.top + l.height)
            continue;
        const int y = p.v - l.top, right = m_width - kMargin;
        if (y < (b.title.empty() ? 0 : kHeading)) {
            if (p.h > right - 110 && isOpen(b) && (l.cut || b.link.run)) {
                if (l.cut && b.kind == Block::Kind::Covers && !b.wholePage)
                    toggle(b.id + "+");
                else if (const auto run = b.link.run)
                    run(apart);
            } else {
                toggle(b.id);
            }
            return true;
        }
        const Point in = {short(y - l.body), short(p.h - kMargin)};
        if (b.kind == Block::Kind::Head && b.press && in.h < b.side && in.v < b.side) {
            const auto run = b.press;
            run();
            return true;
        }
        for (size_t k = 0; k < l.buttons.size(); ++k) {
            if (!PtInRect(in, &l.buttons[k]) || !b.actions[k].enabled)
                continue;
            const int me = int(i << 8 | k), top = l.top + l.body + l.buttons[k].top;
            const auto press = [&](bool down) {
                m_pressed = down ? me : -1;
                redrawContent(top, top + 20);
            };
            press(true);
            const Action a = b.actions[k];   // the page may be made anew by what it does
            if (a.menu) {
                const Rect r = inner();
                Point at = {short(r.top - offset() + top + 20), short(r.left + kMargin + l.buttons[k].left)};
                const Port port(window.port());
                LocalToGlobal(&at);
                popUpMenu(at, a.menu());
                press(false);
                return true;
            }
            bool in2 = true;
            while (StillDown()) {
                Point q;
                GetMouse(&q);
                const Rect r = inner();
                q.v = short(q.v - r.top + offset() - l.top - l.body);
                q.h = short(q.h - r.left - kMargin);
                if (const bool now = PtInRect(q, &l.buttons[k]); now != in2)
                    press(in2 = now);
            }
            press(false);
            if (in2 && a.run)
                a.run();
            return true;
        }
        if (y < l.body)
            return true;
        if (!EmptyRect(&l.more) && PtInRect(in, &l.more)) {
            toggle(b.id + "+");
            return true;
        }
        if (const Span *s = linkAt(i, p)) {
            const auto run = s->run;
            run(apart);
            return true;
        }
        if (b.kind == Block::Kind::Tracks) {
            const int k = (y - l.body) / kRow;
            if (k >= 0 && k < l.shown && b.rows[size_t(k)].contains("_link") && p.h > right - 110) {
                const auto run = b.links[size_t(base::jint(b.rows[size_t(k)], "_link"))].run;
                run(apart);
                return true;
            }
        }
        const Item item = itemAt(i, p);
        if (item.first < 0)
            break;
        const bool twice = item == m_last && e.when - m_lastTick <= GetDblTime();
        m_last = item;
        m_lastTick = e.when;
        if (twice) {
            m_last = {-1, -1};
            const Json row = b.rows[size_t(item.second)];
            if (const auto open = b.open)
                open(row, apart);
            return true;
        }
        std::set<Item> s = m_selection;
        if (e.modifiers & shiftKey && m_anchor.first == item.first) {
            for (int k = std::min(m_anchor.second, item.second); k <= std::max(m_anchor.second, item.second); ++k)
                if (!b.rows[size_t(k)].contains("_head"))
                    s.emplace(item.first, k);
        } else if (apart) {
            if (!s.erase(item))
                s.insert(item);
            m_anchor = item;
        } else {
            m_anchor = item;
            const bool was = s.contains(item);
            if (!was)
                setSelection({item});
            std::vector<Rect> boxes;
            const Rect all = inner();
            for (const Item &k : m_selection) {
                Rect r = itemBox(k);
                OffsetRect(&r, all.left, short(all.top - offset()));
                if (r.bottom > all.top && r.top < all.bottom)
                    boxes.push_back(r);
            }
            if (!dragFrom(*this, e, {window.chosen(), this}, boxes) && was)
                setSelection({item});
            return true;
        }
        setSelection(std::move(s));
        return true;
    }
    if (!(e.modifiers & (shiftKey | cmdKey)))
        setSelection({});
    return true;
}

void Page::setSelection(std::set<Item> s)
{
    std::vector<Item> differ;
    std::set_symmetric_difference(s.begin(), s.end(), m_selection.begin(), m_selection.end(), std::back_inserter(differ));
    m_selection = std::move(s);
    int from = 0, to = -1;   // one stretch when they lie together
    for (const Item &i : differ) {
        Rect c = itemBox(i);
        if (m_blocks[size_t(i.first)].kind == Block::Kind::Covers)
            c.top -= 3;   // the ring around its picture
        if (to >= 0 && c.top <= to) {
            to = std::max<int>(to, c.bottom);
            continue;
        }
        if (to >= 0)
            redrawContent(from, to);
        from = c.top;
        to = c.bottom;
    }
    if (to >= 0)
        redrawContent(from, to);
    if (!differ.empty() && selectionChanged)
        selectionChanged();
}

std::vector<Json> Page::selection() const
{
    std::vector<Json> out;
    for (const Item &i : m_selection) {
        const Block &b = m_blocks[size_t(i.first)];
        out.push_back(b.rows[size_t(i.second)]);
        if (!b.rowKind.empty())
            out.back()["kind"] = b.rowKind;
    }
    return out;
}

void Page::clearSelection() { setSelection({}); }

int Page::topOf(const std::string &block) const
{
    for (size_t b = 0; b < m_blocks.size() && b < m_laid.size(); ++b)
        if (m_blocks[b].id == block)
            return m_laid[b].top;
    return -1;
}

bool Page::revealRow(const std::string &block, const std::string &oid, bool select)
{
    for (size_t b = 0; b < m_blocks.size(); ++b)
        if (m_blocks[b].id == block)
            for (int r = 0; r < m_laid[b].shown; ++r)
                if (jstr(m_blocks[b].rows[size_t(r)], "oid") == oid) {
                    const Item at = {int(b), r};
                    if (select) {
                        m_anchor = at;
                        setSelection({at});
                    }
                    const Rect c = itemBox(at);
                    reveal(c.top - 40, c.bottom + 40);
                    return true;
                }
    return false;
}

void Page::contextual(const EventRecord &e, Point p)
{
    const Rect r = inner();
    const Point in = {short(p.v - r.top + offset()), short(p.h - r.left)};
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (const Item item = isOpen(m_blocks[i]) ? itemAt(i, in) : Item{-1, -1}; item.first >= 0) {
            if (!m_selection.contains(item)) {
                m_anchor = item;
                setSelection({item});
            }
            if (menu)
                menu(e.where);
            return;
        }
    setSelection({});
    if (menu)
        menu(e.where);
}

bool Page::start()
{
    for (size_t b = 0; b < m_blocks.size(); ++b)
        if (m_blocks[b].kind == Block::Kind::Tracks && !m_blocks[b].rows.empty()) {
            m_anchor = {int(b), 0};
            setSelection({m_anchor});
            return true;
        }
    return false;
}

bool Page::key(const EventRecord &e, char c)
{
    if ((c == kReturnCharCode || c == kEnterCharCode) && !m_selection.empty()) {
        run(e.modifiers & cmdKey ? Command::OpenNew : Command::Open);
        return true;
    }
    if (c != kUpArrowCharCode && c != kDownArrowCharCode && c != kLeftArrowCharCode && c != kRightArrowCharCode)
        return Scroller::key(e, c);
    if (m_selection.empty()) {   // nothing to move: the page itself
        if (c == kUpArrowCharCode || c == kDownArrowCharCode)
            scrollTo(offset() + (c == kDownArrowCharCode ? lineHeight : -lineHeight));
        return c == kUpArrowCharCode || c == kDownArrowCharCode;   // sideways: the window's
    }
    Item at = m_anchor;
    if (at.first < 0 || !m_selection.contains(at))
        at = *m_selection.begin();
    const Block &b = m_blocks[size_t(at.first)];
    const bool sideways = c == kLeftArrowCharCode || c == kRightArrowCharCode;
    if (sideways && b.kind == Block::Kind::Tracks)
        return true;
    const int step = (c == kUpArrowCharCode || c == kLeftArrowCharCode ? -1 : 1) * (sideways || b.kind == Block::Kind::Tracks ? 1 : perRow());
    int to = at.second + step;
    while (to >= 0 && to < m_laid[size_t(at.first)].shown && b.rows[size_t(to)].contains("_head"))
        to += step;
    if (to < 0 || to >= m_laid[size_t(at.first)].shown)
        return true;
    at.second = to;
    std::set<Item> s = e.modifiers & shiftKey ? m_selection : std::set<Item>();
    s.insert(at);
    m_anchor = at;
    setSelection(std::move(s));
    const Rect r = itemBox(at);
    reveal(r.top, r.bottom);
    return true;
}

void Page::activated(bool on)
{
    Scroller::activated(on);
    if (!on)
        m_pressed = -1;
}

// The list Select All is about: the one with the selection, or the first one.
int Page::listed() const
{
    if (!m_selection.empty())
        return m_selection.begin()->first;
    for (size_t i = 0; i < m_blocks.size(); ++i)
        if (m_blocks[i].kind == Block::Kind::Tracks && isOpen(m_blocks[i]) && !m_blocks[i].rowKind.empty())
            return int(i);
    return -1;
}

bool Page::can(Command c) const { return (c == Command::SelectAll && listed() >= 0) || (c == Command::Open || c == Command::OpenNew || c == Command::SelectNone) && !m_selection.empty(); }

void Page::run(Command c)
{
    if (c == Command::SelectNone) {
        setSelection({});
        return;
    }
    if (c == Command::SelectAll) {
        if (const int at = listed(); at >= 0) {
            std::set<Item> all;
            const Block &b = m_blocks[size_t(at)];
            for (int k = 0; k < m_laid[size_t(at)].shown; ++k)
                if (!b.rows[size_t(k)].contains("_head"))
                    all.insert({at, k});
            setSelection(std::move(all));
        }
        return;
    }
    if (m_selection.empty())
        return;
    const Item i = *m_selection.begin();
    const Json row = m_blocks[size_t(i.first)].rows[size_t(i.second)];
    if (const auto open = m_blocks[size_t(i.first)].open)
        open(row, c == Command::OpenNew);
}

} // namespace loom::macos9
