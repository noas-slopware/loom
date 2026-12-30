#include "Form.h"

#include "Dialog.h"

#include "Text.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <utility>

namespace loom::macos9 {

using Kind = FormRow::Kind;

namespace {

const int kEdge = 14, kGap = 6, kLabelLine = 15;
const RGBColor kGrey = {0x7777, 0x7777, 0x7777}, kHelp = {0x5555, 0x5555, 0x5555};

void themeButton(const Rect &r, ThemeButtonKind kind, bool enabled, bool active, ThemeButtonValue value, bool pressed = false)
{
    const ThemeButtonDrawInfo info = {ThemeDrawState(pressed ? kThemeStatePressed : enabled && active ? kThemeStateActive : kThemeStateInactive), value, kThemeAdornmentNone};
    DrawThemeButton(&r, kind, &info, nullptr, nullptr, nullptr, 0);
}

bool wideHelp(const FormRow &row) { return row.kind == Kind::Head || row.kind == Kind::Note || (row.kind == Kind::Buttons && row.label.empty()); }

// Where a label too long for its column goes on to a second line, 0 when it fits.
size_t labelBreak(const std::string &label, int room)
{
    if (textWidth(label, kThemeSystemFont) <= room)
        return 0;
    size_t at = 0;
    for (size_t i = label.find(' '); i != std::string::npos && textWidth(label.substr(0, i), kThemeSystemFont) <= room; i = label.find(' ', i + 1))
        at = i;
    return at;
}

int buttonWidth(const std::string &title) { return std::max(58, textWidth(title, kThemeSystemFont) + 20); }

void drawPieces(const std::vector<Piece> &pieces, int script, int left, int top)
{
    for (const Piece &p : pieces)
        drawText(p.text, box(left + p.x, top + p.line * kTextLine, p.width + 4, kTextLine), kThemeViewsFont, teFlushLeft, ScriptCode(script));
}

// What stays the same about a row when the rows are made anew: its section, its kind and its name, and which one of those it is.
std::string rowKey(const std::vector<FormRow> &rows, size_t at)
{
    std::string head;
    int nth = 0;
    const auto name = [](const FormRow &r) { return std::to_string(int(r.kind)) + "|" + (!r.id.empty() ? "i" + r.id : !r.label.empty() || r.actions.empty() ? "l" + r.label : "b" + r.actions[0].title); };
    const std::string mine = name(rows[at]);
    for (size_t i = 0; i < at; ++i) {
        if (rows[i].kind == FormRow::Kind::Head)
            head = rows[i].label, nth = 0;
        else if (name(rows[i]) == mine)
            ++nth;
    }
    return head + "|" + mine + "|" + std::to_string(nth);
}

} // namespace

Form::Form(Window &w) : Scroller(w), m_field(w.add<TextField>())
{
    dialogGround = true;
    lineHeight = 26;
    m_field->show(false);
    m_field->entered = [this] {
        stopEditing(true);
        window.focus(this);
    };
    m_field->passesReturn = dynamic_cast<Dialog *>(&w);
    m_field->tabbed = [this](bool back) { return editNext(back); };
    m_field->left = [this] { stopEditing(true); };
    m_field->changed = [this] { typed(); };
}

void Form::typed()
{
    if (m_editing < 0)
        return;
    if (const auto typing = m_rows[size_t(m_editing)].typing)
        typing(m_field->text());
}

bool Form::editNext(bool back)
{
    const int n = int(m_rows.size()), by = back ? n - 1 : 1;
    for (int k = 1, i = m_editing >= 0 ? m_editing : m_at >= 0 ? m_at : back ? 0 : n - 1; k <= n; ++k) {
        i = (i + by) % n;
        if (!m_rows[size_t(i)].enabled || (m_rows[size_t(i)].kind != Kind::Text && m_rows[size_t(i)].kind != Kind::Number))
            continue;
        const std::string id = m_rows[size_t(i)].id;
        stopEditing(true);   // may make the rows anew
        for (size_t to = 0; to < m_rows.size(); ++to)
            if (m_rows[to].id == id && m_rows[to].enabled && (m_rows[to].kind == Kind::Text || m_rows[to].kind == Kind::Number)) {
                edit(int(to));
                break;
            }
        return true;
    }
    return false;
}

std::string Form::valueText(const FormRow &row) const
{
    if (row.kind == Kind::Text)
        return row.text;
    std::string s = std::format("{:.2f}", row.value);
    while (s.ends_with('0'))
        s.pop_back();
    if (s.ends_with('.'))
        s.pop_back();
    return s == "-0" ? "0" : s;
}

void Form::set(std::vector<FormRow> rows)
{
    const std::string open = m_editing >= 0 ? m_rows[size_t(m_editing)].id : std::string();
    const std::string at = m_at >= 0 && m_at < int(m_rows.size()) ? rowKey(m_rows, size_t(m_at)) : std::string();
    m_rows = std::move(rows);
    ++m_made;
    m_at = -1;   // Space must not press another row's button
    for (size_t i = 0; i < m_rows.size() && !at.empty() && m_at < 0; ++i)
        if (rowKey(m_rows, i) == at)
            m_at = int(i);
    m_down = -1;
    m_editing = -1;
    if (m_width)
        lay();
    if (!open.empty()) {   // what is being typed stays
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].id == open && m_rows[i].enabled && (m_rows[i].kind == Kind::Text || m_rows[i].kind == Kind::Number))
                m_editing = int(i);
        if (m_editing < 0)
            m_field->show(false);
        else
            scrolled();
        typed();
    }
    contentChanged();
}

void Form::act(const std::function<void()> &run)
{
    const unsigned made = m_made;
    run();
    if (made == m_made && changed)
        changed();
}

void Form::restart()
{
    stopEditing(false);
    m_at = -1;
    scrollTo(0);
}

void Form::commit() { stopEditing(true); }

bool Form::start()
{
    if (m_laid.empty() || !shown())
        return false;
    for (size_t i = 0; i < m_rows.size() && m_at < 0; ++i) {
        const FormRow &row = m_rows[i];
        if (!row.enabled || row.kind == Kind::Head || row.kind == Kind::Note || row.kind == Kind::Fact || row.kind == Kind::Picture)
            continue;
        if (row.kind == Kind::Text || row.kind == Kind::Number)
            edit(int(i));
        return true;
    }
    return m_at >= 0;
}

void Form::placed()
{
    const Rect r = inner();
    if (shown() && !EmptyRect(&r) && widthOf(r) != m_width) {
        m_width = widthOf(r);
        lay();
    }
    Scroller::placed();
    scrolled();
}

void Form::lay()
{
    const Port port(window.port());
    m_laid.clear();
    int y = kEdge;
    bool cut;
    // As wide as the longest label, up to half of the form.
    m_left = 90;
    for (const FormRow &row : m_rows)
        if (row.kind != Kind::Head && row.kind != Kind::Check && !row.label.empty())
            m_left = std::max(m_left, textWidth(row.label + ":", kThemeSystemFont) + kEdge + kGap);
    m_left = std::clamp(m_left, m_width * 3 / 10, std::max(90, m_width / 2));
    const int left = controlLeft();
    for (const FormRow &row : m_rows) {
        const int room = controlRight() - left - (row.more ? 26 : 0);
        Laid l{};
        l.top = y;
        switch (row.kind) {
        case Kind::Head:
            if (y > kEdge)
                l.top = y += 8;
            l.control = 18;
            break;
        case Kind::Note:
            l.control = wrapText({{row.text}}, m_width - 2 * kEdge, 0, l.label, l.labelScript, cut) * kTextLine;
            break;
        case Kind::Fact:
            l.control = std::max(18, wrapText({{row.text}}, room, 0, l.label, l.labelScript, cut) * kTextLine + 2);
            break;
        case Kind::Check:
            l.control = std::max(18, wrapText({{row.label}}, room - 20, 0, l.label, l.labelScript, cut) * kTextLine + 2);
            break;
        case Kind::Buttons: l.control = 20; break;
        case Kind::Picture: l.control = row.height; break;
        default: l.control = 22; break;
        }
        l.height = l.control;
        if (row.kind == Kind::Buttons) {
            m_laid.push_back(l);
            const auto boxes = buttonBoxes(m_laid.size() - 1);
            m_laid.pop_back();
            if (!boxes.empty())
                l.height = l.control = boxes.back().bottom - l.top;
        }
        if (!row.help.empty()) {
            const bool wide = wideHelp(row);
            l.helpTop = y + l.height + 2;
            l.height += 2 + wrapText({{row.help}}, wide ? m_width - 2 * kEdge : room, 0, l.help, l.helpScript, cut) * kTextLine;
        }
        if (row.kind != Kind::Head && row.kind != Kind::Check && labelBreak(row.label + ":", left - kEdge - kGap))
            l.height = std::max(l.height, 2 * kLabelLine + 4);
        y += l.height + (row.kind == Kind::Check ? 4 : kGap);
        m_laid.push_back(std::move(l));
    }
    m_height = y + kEdge;
}

Rect Form::controlBox(size_t i) const
{
    const FormRow &row = m_rows[i];
    const Laid &l = m_laid[i];
    const int left = controlLeft(), right = controlRight() - (row.more ? 26 : 0);
    if (row.kind == Kind::Picture)
        return rect(row.label.empty() ? kEdge : left, l.top, right, l.top + l.control);
    if (row.kind == Kind::Number)
        return box(left, l.top, 74, 22);
    if (row.kind == Kind::Choice) {
        int w = 0;
        for (const std::string &o : row.options)
            w = std::max(w, textWidth(o, kThemeSystemFont));
        return box(left, l.top + 1, std::clamp(w + 40, 60, right - left), 20);
    }
    if (row.kind == Kind::Slide)
        return rect(left, l.top + 3, right - 70, l.top + 19);
    return rect(left, l.top, right, l.top + l.control);
}

Rect Form::moreBox(size_t i) const { return box(controlRight() - 20, m_laid[i].top + 1, 20, 20); }

// Side by side, and below when there is no more room.
std::vector<Rect> Form::buttonBoxes(size_t i) const
{
    std::vector<Rect> out;
    const int left = m_rows[i].label.empty() ? kEdge : controlLeft();
    int x = left, y = m_laid[i].top;
    for (const Action &a : m_rows[i].actions) {
        const int w = std::min(buttonWidth(a.title + (a.menu ? "   " : "")), controlRight() - left);
        if (x > left && x + w > controlRight()) {
            x = left;
            y += 28;
        }
        out.push_back(box(x, y, w, 20));
        x += w + 12;
    }
    return out;
}

void Form::paintContent(const Rect &r, int top, int bottom)
{
    for (size_t i = 0; i < m_laid.size(); ++i)
        if (m_laid[i].top + m_laid[i].height + 4 >= top && m_laid[i].top - 4 < bottom)
            drawRow(i, r);
    if (m_editing >= 0)   // it lies on the form, which has just painted over it
        m_field->draw();
}

void Form::drawRow(size_t i, const Rect &r)
{
    const FormRow &row = m_rows[i];
    const Laid &l = m_laid[i];
    const bool active = window.active();
    const auto on = [&](Rect b) {
        OffsetRect(&b, r.left, r.top);
        return b;
    };
    const int y = r.top + l.top;
    if (!row.enabled || !active)
        RGBForeColor(&kGrey);
    const Rect c = on(controlBox(i));
    switch (row.kind) {
    case Kind::Head: {
        drawText(row.label, rect(r.left + kEdge, y, r.left + controlRight(), y + 16), kThemeEmphasizedSystemFont);
        const Rect rule = rect(r.left + kEdge, y + 17, r.left + controlRight(), y + 19);
        DrawThemeSeparator(&rule, active ? kThemeStateActive : kThemeStateInactive);
        break;
    }
    case Kind::Picture:
        if (row.paint)
            row.paint(c);
        ground();
        break;
    case Kind::Note: drawPieces(l.label, l.labelScript, r.left + kEdge, y); break;
    case Kind::Fact: drawPieces(l.label, l.labelScript, c.left, y + 3); break;
    case Kind::Check: {
        themeButton(box(c.left, y + 2, 14, 14), row.radio ? kThemeRadioButton : kThemeCheckBox, row.enabled, active, row.on ? kThemeButtonOn : kThemeButtonOff);
        if (!row.enabled || !active)
            RGBForeColor(&kGrey);
        else
            ForeColor(blackColor);
        drawPieces(l.label, l.labelScript, c.left + 20, y + 2);
        break;
    }
    case Kind::Buttons: {
        const auto boxes = buttonBoxes(i);
        for (size_t k = 0; k < boxes.size(); ++k) {
            const Action &a = row.actions[k];
            const Rect b = on(boxes[k]);
            const bool enabled = row.enabled && a.enabled, down = m_down == int(k) && m_at == int(i);
            themeButton(b, kThemePushButton, enabled, active, kThemeButtonOff, down);
            if (!enabled || !active)
                RGBForeColor(&kGrey);
            else
                ForeColor(down ? whiteColor : blackColor);
            drawText(a.title, rect(b.left + 8, b.top, b.right - (a.menu ? 18 : 8), b.bottom), kThemeSystemFont, teCenter);
            if (a.menu) {
                const Rect arrow = box(b.right - 16, b.top + 8, 7, 4);
                DrawThemePopupArrow(&arrow, kThemeArrowDown, kThemeArrow7pt, enabled && active ? kThemeStateActive : kThemeStateInactive, nullptr, 0);
            }
            ForeColor(blackColor);
        }
        break;
    }
    case Kind::Choice:
        themeButton(c, kThemePopupButton, row.enabled, active, kThemeButtonOff);
        if (!row.enabled || !active)
            RGBForeColor(&kGrey);
        else
            ForeColor(blackColor);
        if (row.current >= 0 && row.current < int(row.options.size()))
            drawText(row.options[size_t(row.current)], rect(c.left + 9, c.top, c.right - 24, c.bottom), kThemeSystemFont);
        break;
    case Kind::Text:
    case Kind::Number:
        if (int(i) != m_editing) {
            const Rect in = inset(c, 2, 2);
            NormalizeThemeDrawingState();
            EraseRect(&in);
            DrawThemeEditTextFrame(&in, row.enabled && active ? kThemeStateActive : kThemeStateInactive);
            if (!row.enabled || !active)
                RGBForeColor(&kGrey);
            const std::string text = row.secret ? std::string(row.text.empty() ? "" : "••••••••") : valueText(row);
            drawText(text, rect(c.left + 5, c.top + 2, c.right - 5, c.bottom - 2), kThemeViewsFont);
            ground();
        }
        if (!row.unit.empty())
            drawText(row.unit, rect(c.right + 6, c.top + 2, r.left + controlRight(), c.bottom - 2), kThemeViewsFont);
        break;
    case Kind::Slide: {
        ThemeTrackDrawInfo t{};
        t.kind = kThemeSlider;
        t.bounds = c;
        t.max = 1000;
        t.value = SInt32(1000 * (row.value - row.least) / std::max(1e-9, row.most - row.least));
        t.attributes = kThemeTrackHorizontal | kThemeTrackShowThumb;
        t.enableState = row.enabled && active ? kThemeTrackActive : kThemeTrackInactive;
        t.trackInfo.slider.thumbDir = kThemeThumbPlain;
        DrawThemeTrack(&t, nullptr, nullptr, 0);
        ForeColor(blackColor);
        drawText(valueText(row) + (row.unit.empty() ? "" : (row.unit == "%" ? "" : " ") + row.unit), rect(c.right + 8, c.top - 1, r.left + controlRight(), c.bottom + 1), kThemeViewsFont);
        break;
    }
    }
    if (row.kind != Kind::Head && row.kind != Kind::Note && row.kind != Kind::Check && !row.label.empty()) {
        if (!row.enabled || !active)
            RGBForeColor(&kGrey);
        else
            ForeColor(blackColor);
        const std::string label = row.label + ":";
        const size_t cut = labelBreak(label, controlLeft() - kEdge - kGap);
        const auto line = [&](const std::string &text, int top) { drawText(text, rect(r.left + 4, top, r.left + controlLeft() - kGap, top + 18), kThemeSystemFont, teFlushRight); };
        line(cut ? label.substr(0, cut) : label, y + 2);
        if (cut)
            line(label.substr(cut + 1), y + 2 + kLabelLine);
    }
    if (row.more) {
        const Rect m = on(moreBox(i)), arrow = box(m.left + 7, m.top + 8, 7, 4);
        themeButton(m, kThemeSmallBevelButton, row.enabled, active, kThemeButtonOff);
        DrawThemePopupArrow(&arrow, kThemeArrowDown, kThemeArrow7pt, row.enabled && active ? kThemeStateActive : kThemeStateInactive, nullptr, 0);
    }
    if (!l.help.empty()) {
        RGBForeColor(&kHelp);
        drawPieces(l.help, l.helpScript, r.left + (wideHelp(row) ? kEdge : controlLeft()), r.top + l.helpTop);
    }
    ForeColor(blackColor);
    if (int(i) == m_at && window.focus() == this && active && (row.kind == Kind::Check || row.kind == Kind::Choice || row.kind == Kind::Slide || row.kind == Kind::Buttons)) {
        Rect at = rect(c.left, y, c.right, y + l.control);
        if (row.kind == Kind::Buttons)   // the one Space presses
            if (const auto boxes = buttonBoxes(i); !boxes.empty())
                at = on(boxes[0]);
        const Rect f = inset(at, -2, -1);
        Pattern grey;
        PenPat(GetQDGlobalsGray(&grey));
        FrameRect(&f);
        PenNormal();
    }
}

// ---- the mouse

// Taking the text that was being typed can make the rows anew, with a line more or less: the click is still for what was
// under the mouse.
void Form::pressed(Point p)
{
    m_moved = 0;
    m_gone = false;
    const int v = p.v - inner().top + offset();
    size_t at = 0;
    while (at < m_laid.size() && (v < m_laid[at].top || v >= m_laid[at].top + m_laid[at].height))
        ++at;
    if (m_editing < 0 || at >= m_laid.size())
        return;
    const std::string key = rowKey(m_rows, at);
    const int top = m_laid[at].top - offset();
    stopEditing(true);
    for (size_t i = 0; i < m_rows.size() && i < m_laid.size(); ++i)
        if (rowKey(m_rows, i) == key) {
            m_moved = m_laid[i].top - offset() - top;
            return;
        }
    m_gone = true;
}

bool Form::clickContent(const EventRecord &e, Point p)
{
    if (std::exchange(m_gone, false))
        return true;
    p.v = short(p.v + m_moved);
    for (size_t i = 0; i < m_laid.size(); ++i) {
        const FormRow &row = m_rows[i];
        if (p.v < m_laid[i].top || p.v >= m_laid[i].top + m_laid[i].control || !row.enabled)
            continue;
        if (const Rect m = moreBox(i); row.more && PtInRect(p, &m)) {
            const Entries entries = row.more();
            Point at = {short(inner().top + m.bottom - offset()), short(inner().left + m.left)};
            const Port port(window.port());
            LocalToGlobal(&at);
            popUpMenu(at, entries);
            return true;
        }
        Rect c = controlBox(i);
        if (row.kind == Kind::Buttons) {
            const auto boxes = buttonBoxes(i);
            for (size_t k = 0; k < boxes.size(); ++k)
                if (PtInRect(p, &boxes[k]) && row.actions[k].enabled) {
                    if (std::exchange(m_at, int(i)) != int(i))
                        redraw();   // the frame around the last one goes
                    press(i, k);
                    return true;
                }
            return true;
        }
        if (row.kind == Kind::Slide)
            c = inset(c, -4, -3);
        if (!PtInRect(p, &c))
            return true;
        m_at = int(i);
        redraw();
        switch (row.kind) {
        case Kind::Check:
            if (const auto run = row.toggled)
                act([&run, on = !row.on] { run(on); });
            break;
        case Kind::Choice: {
            const auto run = row.chosen;
            Entries entries;
            for (size_t k = 0; k < row.options.size(); ++k)
                entries.push_back({.text = row.options[k].starts_with('\t') ? row.options[k].substr(1) : row.options[k], .run = [this, run, k] {
                                       if (run)
                                           act([&] { run(int(k)); });
                                   }, .enabled = !row.options[k].starts_with('\t'), .checked = int(k) == row.current});
            Point at = {short(inner().top + c.top - offset()), short(inner().left + c.left)};
            const Port port(window.port());
            LocalToGlobal(&at);
            popUpMenu(at, entries, row.current);
            break;
        }
        case Kind::Text:
        case Kind::Number: edit(int(i)); break;
        case Kind::Slide: slide(i, e); break;
        case Kind::Picture:
            if (const auto press = row.press) {
                const Port port(window.port());
                OffsetRect(&c, inner().left, short(inner().top - offset()));
                press(c, {short(p.v + inner().top - offset()), short(p.h + inner().left)}, [this, i] { redrawContent(m_laid[i].top, m_laid[i].top + m_laid[i].control); });
            }
            break;
        default: break;
        }
        return true;
    }
    return true;
}

void Form::press(size_t i, size_t button)
{
    const Port port(window.port());
    Rect b = buttonBoxes(i)[button];
    OffsetRect(&b, inner().left, short(inner().top - offset()));
    Rect under = b;   // the mouse
    OffsetRect(&under, 0, short(-m_moved));
    const Action a = m_rows[i].actions[button];
    if (a.menu) {
        Point at = {b.bottom, b.left};
        LocalToGlobal(&at);
        popUpMenu(at, a.menu());
        return;
    }
    bool in = true;
    while (StillDown()) {
        Point p;
        GetMouse(&p);
        const bool now = PtInRect(p, &under);
        if (const int down = now ? int(button) : -1; down != m_down) {
            m_down = down;
            redrawContent(m_laid[i].top - 2, m_laid[i].top + m_laid[i].height + 2);
        }
        in = now;
    }
    m_down = -1;
    redrawContent(m_laid[i].top - 2, m_laid[i].top + m_laid[i].height + 2);
    if (in && a.run)
        a.run();   // may take this view away
}

void Form::slide(size_t i, const EventRecord &)
{
    const Port port(window.port());
    const Rect c = controlBox(i);
    const auto set = m_rows[i].set;
    const double before = m_rows[i].value;
    do {
        Point p;
        GetMouse(&p);
        FormRow &row = m_rows[i];
        const double part = std::clamp(double(p.h - inner().left - c.left - 7) / std::max(1, widthOf(c) - 14), 0.0, 1.0);
        double v = row.least + part * (row.most - row.least);
        if (row.step > 0)
            v = std::clamp(row.least + std::round((v - row.least) / row.step) * row.step, row.least, row.most);
        if (v != row.value) {
            row.value = v;
            redrawContent(m_laid[i].top, m_laid[i].top + m_laid[i].control);
        }
    } while (StillDown());
    if (const double now = m_rows[i].value; set && now != before)
        set(now);
}

// ---- typing

void Form::scrolled()
{
    if (m_editing < 0 || size_t(m_editing) >= m_laid.size())
        return;
    Rect c = controlBox(size_t(m_editing));
    const Rect in = inner();
    OffsetRect(&c, in.left, short(in.top - offset()));
    // The real field can't be cut off, so it is there only while it is in sight as a whole.
    if (c.top < in.top || c.bottom > in.bottom) {
        stopEditing(true);
        return;
    }
    m_field->place(c);
}

void Form::edit(int i)
{
    const FormRow &row = m_rows[size_t(i)];
    reveal(m_laid[size_t(i)].top - 4, m_laid[size_t(i)].top + m_laid[size_t(i)].height + 4);
    m_at = m_editing = i;
    m_field->secret(row.secret);
    m_field->set(valueText(row));
    m_field->show(true);
    scrolled();
    window.focus(m_field);
    m_field->selectAll();
}

void Form::stopEditing(bool keep)
{
    if (m_editing < 0)
        return;
    const FormRow row = m_rows[size_t(std::exchange(m_editing, -1))];
    const std::string typed = m_field->text();
    m_field->show(false);
    if (window.focus() == m_field)
        window.focus(this);
    redraw();
    if (!keep || typed == valueText(row))
        return;
    if (row.kind == Kind::Text) {
        for (FormRow &r : m_rows)
            if (r.id == row.id)
                r.text = typed;
        if (row.entered)
            row.entered(typed);
        return;
    }
    char *end = nullptr;
    const std::string number = base::trimmed(typed);
    double v = std::strtod(number.c_str(), &end);
    if (number.empty() || !end || *end) {
        SysBeep(1);
        return;
    }
    if (row.most > row.least)
        v = std::clamp(v, row.least, row.most);
    for (FormRow &r : m_rows)
        if (r.id == row.id)
            r.value = v;
    if (row.set)
        row.set(v);
}

bool Form::key(const EventRecord &e, char c)
{
    if (c == kTabCharCode)
        return editNext(e.modifiers & shiftKey);
    const auto usable = [&](int i) { return m_rows[size_t(i)].enabled && m_rows[size_t(i)].kind != Kind::Head && m_rows[size_t(i)].kind != Kind::Note && m_rows[size_t(i)].kind != Kind::Fact && m_rows[size_t(i)].kind != Kind::Picture; };
    if (c == kUpArrowCharCode || c == kDownArrowCharCode) {
        const int by = c == kUpArrowCharCode ? -1 : 1;
        for (int i = m_at < 0 && by < 0 ? 0 : m_at + by; i >= 0 && i < int(m_rows.size()); i += by)
            if (usable(i)) {
                m_at = i;
                reveal(m_laid[size_t(i)].top - 8, m_laid[size_t(i)].top + m_laid[size_t(i)].height + 8);
                redraw();
                return true;
            }
        return true;
    }
    if (m_at < 0 || m_at >= int(m_rows.size()) || !usable(m_at))
        return Scroller::key(e, c);
    const FormRow row = m_rows[size_t(m_at)];
    if (c == ' ') {
        if (row.kind == Kind::Check && row.toggled)
            act([&row] { row.toggled(!row.on); });
        else if (row.kind == Kind::Buttons && row.actions.size() && row.actions[0].enabled && row.actions[0].run)
            row.actions[0].run();
        else if (row.kind == Kind::Text || row.kind == Kind::Number)
            edit(m_at);
        return true;
    }
    if (c == kLeftArrowCharCode || c == kRightArrowCharCode) {
        const int by = c == kLeftArrowCharCode ? -1 : 1;
        if (row.kind == Kind::Choice) {
            int to = row.current + by;
            while (to >= 0 && to < int(row.options.size()) && row.options[size_t(to)].starts_with('\t'))
                to += by;
            if (row.chosen && to >= 0 && to < int(row.options.size()))
                act([&row, to] { row.chosen(to); });
        }
        else if (row.kind == Kind::Slide && row.set) {
            const double v = std::clamp(row.value + by * row.step, row.least, row.most);
            m_rows[size_t(m_at)].value = v;
            redraw();
            row.set(v);
        }
        return true;
    }
    return Scroller::key(e, c);
}

} // namespace loom::macos9
