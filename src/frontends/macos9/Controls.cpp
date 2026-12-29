#include "Controls.h"

#include "Text.h"

#include <algorithm>

namespace loom::macos9 {

ControlView::~ControlView() { dispose(); }

void ControlView::dispose()
{
    if (m_ref)
        DisposeControl(std::exchange(m_ref, nullptr));
}

void ControlView::made(ControlRef c)
{
    m_ref = c;
    HideControl(c);
    SetControlReference(c, SInt32(this));
}

void ControlView::placed()
{
    const bool on = shown() && !EmptyRect(&frame);
    if (on)
        SetControlBounds(m_ref, &frame);
    if (window.still())
        SetControlVisibility(m_ref, on, false);
    else
        on ? ShowControl(m_ref) : HideControl(m_ref);
}

void ControlView::enable(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    on ? ActivateControl(m_ref) : DeactivateControl(m_ref);   // the root control remembers it while the window is behind
}

bool ControlView::click(const EventRecord &e, Point p)
{
    if (!m_enabled)
        return true;
    if (const ControlPartCode part = HandleControlClick(m_ref, p, e.modifiers, reinterpret_cast<ControlActionUPP>(-1)))
        pressed(part);
    return true;
}

// ---- push button

Button::Button(Window &w, const std::string &title, std::function<void()> run) : ControlView(w), m_title(title), m_run(std::move(run))
{
    const Rect r = box(0, 0, 58, 20);
    ControlRef c;
    CreatePushButtonControl(w.ref(), &r, Str(title), &c);
    made(c);
}

void Button::setTitle(const std::string &title)
{
    if (title == m_title)
        return;
    m_title = title;
    SetControlTitleWithCFString(m_ref, Str(title));
}

void Button::setDefault(bool on)
{
    const Boolean v = on;
    SetControlData(m_ref, kControlEntireControl, kControlPushButtonDefaultTag, sizeof v, &v);
}

int Button::width() const { return std::max(58, textWidth(m_title, kThemeSystemFont) + (m_menu ? 38 : 20)); }

void Button::setMenu(std::function<Entries()> menu)
{
    const bool was = bool(m_menu);
    m_menu = std::move(menu);
    if (was == bool(m_menu))
        return;
    // The arrow has its place at the right, the title stays in the middle of the rest.
    ControlFontStyleRec style{};
    style.flags = kControlUseJustMask;
    style.just = m_menu ? teFlushLeft : teCenter;
    SetControlFontStyle(m_ref, &style);
    redraw();
}

bool Button::click(const EventRecord &e, Point p)
{
    if (!m_menu)
        return ControlView::click(e, p);
    if (!enabled())
        return true;
    HiliteControl(m_ref, kControlButtonPart);
    over();
    Point at = {frame.bottom, frame.left};
    LocalToGlobal(&at);
    const auto alive = window.life();
    popUpMenu(at, m_menu());
    if (alive) {
        HiliteControl(m_ref, kControlNoPart);
        draw();
    }
    return true;
}

void Button::over()
{
    if (!m_menu)
        return;
    const Rect arrow = box(frame.right - 16, frame.top + (heightOf(frame) - 7) / 2, 9, 7);
    DrawThemePopupArrow(&arrow, kThemeArrowDown, kThemeArrow7pt, !enabled() || !window.active() ? kThemeStateInactive : GetControlHilite(m_ref) == kControlButtonPart ? kThemeStatePressed : kThemeStateActive, nullptr, 0);
}

void Button::pressed(ControlPartCode)
{
    if (const auto run = m_run)
        run();
}

// ---- bevel button

namespace {

void drawGlyph(Glyph g, int x, int y, int size)   // `size` by `size`, 12 or 18
{
    const int rows = size * 10 / 12, half = (rows + 1) / 2;
    const auto scaled = [size](int v) { return v * size / 12; };
    const auto bar = [&](int left, int width) {
        const Rect b = box(x + scaled(left), y + scaled(1), scaled(width), rows);
        PaintRect(&b);
    };
    const auto triangle = [&](int left, int width, bool right) {
        // Line by line: a polygon of this size comes out uneven.
        for (int i = 0; i < rows; ++i) {
            const int n = std::max(1, (i < half ? i + 1 : rows - i) * scaled(width) / half);
            MoveTo(short(x + scaled(left) + (right ? 0 : scaled(width) - n)), short(y + i + scaled(1)));
            Line(short(n - 1), 0);
        }
    };
    switch (g) {
    case Glyph::Back: triangle(3, 6, false); break;
    case Glyph::Forward: triangle(3, 6, true); break;
    case Glyph::Play: triangle(2, 8, true); break;
    case Glyph::Pause: bar(2, 3); bar(7, 3); break;
    case Glyph::Stop: bar(1, 10); break;
    case Glyph::Previous: bar(1, 2); triangle(4, 7, false); break;
    case Glyph::Next: triangle(1, 7, true); bar(9, 2); break;
    }
}

} // namespace

void BevelButton::setGlyph(Glyph g)
{
    if (std::exchange(m_glyph, g) != g)
        draw();
}

void BevelButton::setTitle(const std::string &title)
{
    if (title == m_title)
        return;
    m_title = title;
    draw();
}

void BevelButton::setOn(bool on)
{
    if (std::exchange(m_on, on) != on)
        draw();
}

void BevelButton::enable(bool on)
{
    if (std::exchange(m_enabled, on) != on)
        draw();
}

int BevelButton::width() const { return textWidth(m_title, kThemeSmallSystemFont) + 16; }

void BevelButton::paint()
{
    const bool live = m_enabled && window.active();
    const ThemeDrawState state = !live ? kThemeStateInactive : m_down ? kThemeStatePressed : kThemeStateActive;
    const ThemeButtonDrawInfo info = {state, ThemeButtonValue(m_on ? kThemeButtonOn : kThemeButtonOff), kThemeAdornmentNone};
    const bool large = heightOf(frame) >= 28;
    DrawThemeButton(&frame, large ? kThemeMediumBevelButton : kThemeSmallBevelButton, &info, nullptr, nullptr, nullptr, 0);
    SetThemeTextColor(!live ? kThemeTextColorBevelButtonInactive : m_down ? kThemeTextColorBevelButtonPressed : kThemeTextColorBevelButtonActive, 32, true);
    if (m_title.empty())
        drawGlyph(m_glyph, frame.left + (widthOf(frame) - (large ? 18 : 12)) / 2, frame.top + (heightOf(frame) - (large ? 18 : 12)) / 2, large ? 18 : 12);
    else
        drawText(m_title, inset(frame, 4, 2), kThemeSmallSystemFont, teCenter);
}

bool BevelButton::click(const EventRecord &, Point p)
{
    if (!m_enabled)
        return true;
    // As long as the button is held it follows the pointer in and out.
    m_down = true;
    draw();
    while (StillDown()) {
        GetMouse(&p);
        if (const bool in = PtInRect(p, &frame); in != m_down) {
            m_down = in;
            draw();
        }
    }
    const bool hit = std::exchange(m_down, false);
    draw();
    if (const auto run = m_run; hit && run)
        run();
    return true;
}

// ---- checkbox

CheckBox::CheckBox(Window &w, const std::string &title, std::function<void(bool)> run) : ControlView(w), m_title(title), m_run(std::move(run))
{
    const Rect r = box(0, 0, 100, 18);
    ControlRef c;
    CreateCheckBoxControl(w.ref(), &r, Str(title), 0, false, &c);
    made(c);
}

void CheckBox::set(bool on)
{
    if (on == m_on)
        return;
    m_on = on;
    SetControl32BitValue(m_ref, on);
}

int CheckBox::width() const { return textWidth(m_title, kThemeSystemFont) + 24; }

void CheckBox::pressed(ControlPartCode)
{
    set(!m_on);
    if (const auto run = m_run)
        run(m_on);
}

// ---- pop-up button

PopUp::PopUp(Window &w, std::function<void(int)> chosen) : ControlView(w), m_chosen(std::move(chosen))
{
    static MenuID next = 1000;
    CreateNewMenu(next++, 0, &m_menu);
    const Rect r = box(0, 0, 120, 20);
    ControlRef c;
    // -12345: the menu comes from SetControlPopupMenuHandle.
    CreatePopupButtonControl(w.ref(), &r, CFSTR(""), -12345, false, 0, teFlushLeft, normal, &c);
    made(c);
    SetControlPopupMenuHandle(c, m_menu);
}

PopUp::~PopUp()
{
    DisposeControl(std::exchange(m_ref, nullptr));   // it uses the menu
    DeleteMenu(GetMenuID(m_menu));                   // where opening it put it, and the control leaves it there
    DisposeMenu(m_menu);
}

void PopUp::set(const std::vector<std::string> &items, int current)
{
    if (items == m_items && current == m_current)
        return;
    if (items != m_items) {
        m_items = items;
        DeleteMenuItems(m_menu, 1, CountMenuItems(m_menu));
        for (const std::string &s : items)
            appendItem(m_menu, s, s == "-" ? kMenuItemAttrSeparator : 0);
        SetControl32BitMinimum(m_ref, items.empty() ? 0 : 1);
        SetControl32BitMaximum(m_ref, SInt32(items.size()));
    }
    m_current = current;
    SetControl32BitValue(m_ref, current + 1);
    face();
    draw();
}

// The closed menu shows the chosen one in the control's font, not in the item's.
void PopUp::face()
{
    const ScriptCode script = m_current >= 0 && m_current < int(m_items.size()) ? textScript(m_items[size_t(m_current)]) : ScriptCode(smRoman);
    if (script == std::exchange(m_script, script))
        return;
    Str255 name;
    ControlFontStyleRec style{};
    style.flags = kControlUseFontMask | kControlUseSizeMask | kControlUseFaceMask;
    Style bold;
    GetThemeFont(kThemeSystemFont, script, name, &style.size, &bold);
    style.style = bold;
    GetFNum(name, &style.font);
    SetControlFontStyle(m_ref, &style);
}

int PopUp::width() const
{
    int w = 0;
    for (const std::string &s : m_items)
        w = std::max(w, textWidth(s, kThemeSystemFont));
    return std::max(80, w + 42);
}

void PopUp::pressed(ControlPartCode)
{
    const int now = int(GetControl32BitValue(m_ref)) - 1;
    if (now == m_current || now < 0)
        return;
    m_current = now;
    face();
    draw();
    if (const auto chosen = m_chosen)
        chosen(now);
}

// ---- slider

Slider::Slider(Window &w, std::function<void(int)> set, std::function<void(int)> moved) : ControlView(w), m_set(std::move(set)), m_moved(std::move(moved))
{
    static const ControlActionUPP live = NewControlActionUPP(action);
    const Rect r = box(0, 0, 100, 16);
    ControlRef c;
    CreateSliderControl(w.ref(), &r, 0, 0, 100, kControlSliderDoesNotPoint, 0, true, live, &c);
    made(c);
}

void Slider::range(int least, int most)
{
    if (least == m_least && most == m_most)
        return;
    m_least = least;
    m_most = most;
    SetControl32BitMinimum(m_ref, least);
    SetControl32BitMaximum(m_ref, std::max(least, most));
}

void Slider::setValue(int v)
{
    if (!m_dragging && v != GetControl32BitValue(m_ref))
        SetControl32BitValue(m_ref, v);
}

bool Slider::click(const EventRecord &e, Point p)
{
    m_dragging = true;
    m_cap = GetControl32BitValue(m_ref) < m_soft ? m_soft : INT_MAX;
    const bool taken = ControlView::click(e, p);
    m_dragging = false;
    return taken;
}

void Slider::hold()
{
    if (GetControl32BitValue(m_ref) > m_cap)
        SetControl32BitValue(m_ref, m_cap);
}

void Slider::pressed(ControlPartCode)
{
    hold();
    if (const auto set = m_set)
        set(int(GetControl32BitValue(m_ref)));
}

pascal void Slider::action(ControlRef c, ControlPartCode)
{
    auto *self = reinterpret_cast<Slider *>(GetControlReference(c));
    self->hold();
    if (self->m_moved)
        self->m_moved(int(GetControl32BitValue(c)));
}

// ---- progress bar

ProgressBar::ProgressBar(Window &w) : ControlView(w)
{
    const Rect r = box(0, 0, 100, 12);
    ControlRef c;
    CreateProgressBarControl(w.ref(), &r, 0, 0, 1000, false, &c);
    made(c);
}

void ProgressBar::setValue(double part)
{
    if (const SInt32 v = SInt32(std::clamp(part, 0.0, 1.0) * 1000); v != GetControl32BitValue(m_ref))
        SetControl32BitValue(m_ref, v);
}

// ---- label

void Label::set(const std::string &text)
{
    if (text == m_text)
        return;
    m_text = text;
    if (!shown() || !IsWindowVisible(window.ref()) || EmptyRect(&frame))
        return;
    const Port port(window.port());
    const Clip clip(frame);
    window.background();   // what is behind it: not every window has the same all over
    paint();
}

void Label::paint()
{
    SetThemeTextColor(window.active() ? kThemeTextColorDialogActive : kThemeTextColorDialogInactive, 32, true);
    drawText(m_text, frame, m_font, m_just);
}

} // namespace loom::macos9
