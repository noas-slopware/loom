#include "Scroller.h"

#include <algorithm>

namespace loom::macos9 {

Scroller::Scroller(Window &w) : View(w)
{
    const Rect r = box(0, 0, 16, 32);
    static const ControlActionUPP action = NewControlActionUPP(barAction);
    CreateScrollBarControl(w.ref(), &r, 0, 0, 0, 0, true, action, &m_bar);
    SetControlReference(m_bar, SInt32(this));
    HideControl(m_bar);
}

Scroller::~Scroller()
{
    DisposeControl(m_bar);
}

Rect Scroller::inner() const
{
    Rect r = frame;
    if (barWhenNeeded && contentHeight() <= heightOf(frame))
        return r;
    r.right = short(r.right - metric(kThemeMetricScrollBarWidth));
    return r;
}

void Scroller::placed()
{
    if (!shown()) {
        HideControl(m_bar);
        return;
    }
    const int w = metric(kThemeMetricScrollBarWidth);
    const Rect r = box(frame.right - w, frame.top, w, heightOf(frame));
    SetControlBounds(m_bar, &r);
    updateBar();
    if (!dialogGround && !barWhenNeeded)
        ShowControl(m_bar);
}

void Scroller::updateBar()
{
    const int page = heightOf(frame), most = std::max(0, contentHeight() - page);
    m_held = std::max(m_held, m_offset);
    if (const int at = std::min(m_held, most); at != m_offset) {
        m_offset = at;
        scrolled();
    }
    if (m_offset == m_held)
        m_held = 0;
    SetControlViewSize(m_bar, page);
    SetControl32BitMaximum(m_bar, most);
    SetControl32BitValue(m_bar, m_offset);
    // A window has its scroll bar at all times, a dialog only when there is something to scroll.
    if ((dialogGround || barWhenNeeded) && shown() && (most > 0) != bool(IsControlVisible(m_bar)))
        most > 0 ? ShowControl(m_bar) : HideControl(m_bar);
}

void Scroller::contentChanged()
{
    updateBar();
    redraw();
}

void Scroller::scrollTo(int offset)
{
    offset = std::clamp(offset, 0, std::max(0, contentHeight() - heightOf(frame)));
    m_held = 0;
    const int by = offset - m_offset;
    if (!by)
        return;
    m_offset = offset;
    SetControl32BitValue(m_bar, offset);
    scrolled();
    if (!shown() || !IsWindowVisible(window.ref()) || IsWindowCollapsed(window.ref()))
        return;
    const Port port(window.port());
    const Rect r = inner();
    if (std::abs(by) >= heightOf(r)) {
        paintRange(offset, offset + heightOf(r));
        return;
    }
    const RgnHandle rest = NewRgn();
    ground();
    ScrollRect(&r, 0, short(-by), rest);
    // More than the strip when another window lay over the part that moved.
    Rect bare;
    GetRegionBounds(rest, &bare);
    DisposeRgn(rest);
    paintRange(offset + bare.top - r.top, offset + bare.bottom - r.top);
}

void Scroller::reveal(int top, int bottom)
{
    if (top < m_offset)
        scrollTo(top);
    else if (bottom > m_offset + heightOf(frame))
        scrollTo(std::min(top, bottom - heightOf(frame)));
}

void Scroller::ground()
{
    NormalizeThemeDrawingState();   // white and black, not the window's background
    if (dialogGround)
        SetThemeBackground(window.active() ? kThemeBrushDialogBackgroundActive : kThemeBrushDialogBackgroundInactive, 32, true);
}

void Scroller::paintRange(int top, int bottom)
{
    const Rect r = inner(), part = rect(r.left, std::max<int>(r.top, r.top + top - m_offset), r.right, std::min<int>(r.bottom, r.top + bottom - m_offset));
    if (EmptyRect(&part))
        return;
    const Clip clip(part);
    ground();
    EraseRect(&part);
    paintContent(rect(r.left, r.top - m_offset, r.right, r.bottom), part.top - r.top + m_offset, part.bottom - r.top + m_offset);
}

void Scroller::redrawContent(int top, int bottom)
{
    if (!shown() || !IsWindowVisible(window.ref()) || IsWindowCollapsed(window.ref()))
        return;
    const Port port(window.port());
    paintRange(top, bottom);
}

void Scroller::paint() { paintRange(m_offset, m_offset + heightOf(frame)); }

bool Scroller::click(const EventRecord &e, Point p)
{
    Rect bar;
    GetControlBounds(m_bar, &bar);
    if (PtInRect(p, &bar)) {
        const int before = m_offset;
        if (HandleControlClick(m_bar, p, e.modifiers, reinterpret_cast<ControlActionUPP>(-1)) == kControlIndicatorPart && before == m_offset)
            scrollTo(int(GetControl32BitValue(m_bar)));
        return true;
    }
    const Rect r = inner();
    p.v = short(p.v - r.top + m_offset);
    p.h = short(p.h - r.left);
    return clickContent(e, p);
}

pascal void Scroller::barAction(ControlRef bar, ControlPartCode part)
{
    auto *self = reinterpret_cast<Scroller *>(GetControlReference(bar));
    const int page = heightOf(self->frame) - self->lineHeight;
    switch (part) {
    case kControlUpButtonPart: self->scrollTo(self->m_offset - self->lineHeight); break;
    case kControlDownButtonPart: self->scrollTo(self->m_offset + self->lineHeight); break;
    case kControlPageUpPart: self->scrollTo(self->m_offset - page); break;
    case kControlPageDownPart: self->scrollTo(self->m_offset + page); break;
    case kControlIndicatorPart: self->scrollTo(int(GetControl32BitValue(bar))); break;
    default: break;
    }
}

bool Scroller::key(const EventRecord &, char c)
{
    const int page = heightOf(frame) - lineHeight;
    switch (c) {
    case kPageUpCharCode: scrollTo(m_offset - page); return true;
    case kPageDownCharCode: scrollTo(m_offset + page); return true;
    case kHomeCharCode: scrollTo(0); return true;
    case kEndCharCode: scrollTo(contentHeight()); return true;
    default: return false;
    }
}

void Scroller::activated(bool on) { on ? ActivateControl(m_bar) : DeactivateControl(m_bar); }

} // namespace loom::macos9
