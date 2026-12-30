#include "Window.h"

#include "Drag.h"

#include "Text.h"

#include <algorithm>

namespace loom::macos9 {

namespace {

// Help > Show Balloons. CarbonLib asks for help texts whether it is on or not and has no call to tell; InterfaceLib has.
bool balloonsOn()
{
    using Get = Boolean (*)();
    static const Get get = [] {
        CFragConnectionID lib;
        Ptr main, address = nullptr;
        Str255 error;
        if (GetSharedLibrary(reinterpret_cast<ConstStr63Param>("\014InterfaceLib"), kPowerPCCFragArch, kFindCFrag, &lib, &main, error) == noErr)
            FindSymbol(lib, reinterpret_cast<ConstStr255Param>("\015HMGetBalloons"), &address, nullptr);
        return reinterpret_cast<Get>(address);
    }();
    return get && get();
}

// Balloon Help: what is under the pointer.
pascal OSStatus helpFor(WindowRef ref, Point at, HMContentRequest request, HMContentProvidedType *provided, HMHelpContentRec *c)
{
    static CFStringRef text = nullptr;
    if (text)
        CFRelease(std::exchange(text, nullptr));
    if (request != kHMSupplyContent)
        return noErr;
    *provided = kHMContentNotProvided;
    if (!balloonsOn())
        return noErr;
    const Window *w = Window::of(ref);
    if (!w)
        return noErr;
    Rect content;
    GetWindowBounds(ref, kWindowContentRgn, &content);
    const View *v = w->viewAt({short(at.v - content.top), short(at.h - content.left)});
    if (!v || v->help.empty())
        return noErr;
    text = CFStringCreateWithCString(nullptr, v->help.c_str(), kCFStringEncodingUTF8);
    c->version = kMacHelpVersion;
    c->absHotRect = v->frame;
    OffsetRect(&c->absHotRect, content.left, content.top);
    c->tagSide = kHMDefaultSide;
    c->content[0].contentType = kHMCFStringContent;
    c->content[0].u.tagCFString = text;
    c->content[1].contentType = kHMNoContent;
    *provided = kHMContentProvided;
    return noErr;
}

} // namespace

void View::place(const Rect &r)
{
    if (EqualRect(&r, &frame))
        return;
    // Where it was and where it is, with the border a list has around it.
    const auto around = [this] {
        const Rect all = inset(frame, -3, -3);
        if (m_shown && !EmptyRect(&frame))
            InvalWindowRect(window.ref(), &all);
    };
    around();
    frame = r;
    placed();
    around();
}

void View::show(bool on)
{
    if (on == m_shown)
        return;
    m_shown = on;
    placed();
    InvalWindowRect(window.ref(), &frame);
}

void View::redraw()
{
    if (m_shown)
        InvalWindowRect(window.ref(), &frame);
}

void View::draw()
{
    if (!m_shown || window.still() || EmptyRect(&frame) || !IsWindowVisible(window.ref()) || IsWindowCollapsed(window.ref()))
        return;
    const Port port(window.port());
    const Clip clip(frame);
    paint();
}

Window::Window(Kind kind, const std::string &title, Rect where)
{
    WindowAttributes a = kind == Kind::Modal ? kWindowNoAttributes : kWindowCloseBoxAttribute | kWindowCollapseBoxAttribute;
    if (kind == Kind::Document)
        a |= kWindowFullZoomAttribute | kWindowResizableAttribute;
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    Rect room = inset(screen.bounds, 8, 8);
    room.top = short(screen.bounds.top + GetMBarHeight() + 24);
    room.bottom = short(room.bottom - 18);   // the Control Strip
    const int w = std::min(widthOf(where), widthOf(room)), h = std::min(heightOf(where), heightOf(room));
    where = box(std::clamp<int>(where.left, room.left, room.right - w), std::clamp<int>(where.top, room.top, room.bottom - h), w, h);
    CreateNewWindow(kind == Kind::Utility ? kFloatingWindowClass : kind == Kind::Modal ? kMovableModalWindowClass : kDocumentWindowClass, a, &where, &m_ref);
    SetWRefCon(m_ref, long(this));
    SetThemeWindowBackground(m_ref, kThemeBrushDialogBackgroundActive, false);
    ControlRef root;
    CreateRootControl(m_ref, &root);
    setTitle(title);
    if (kind == Kind::Document)
        takeDrops(*this);
    SetAutomaticControlDragTrackingEnabledForWindow(m_ref, true);
    m_drops = kind == Kind::Document;
    m_floats = kind == Kind::Utility;
    static const HMWindowContentUPP help = NewHMWindowContentUPP(helpFor);
    HMInstallWindowContentCallback(m_ref, help);
}

Window::~Window()
{
    if (m_drops)
        stopDrops(*this);
    m_life.reset();
    m_focus = nullptr;
    m_views.clear();
    DisposeWindow(m_ref);
}

Window *Window::of(WindowRef ref) { return ref && GetWindowKind(ref) == kApplicationWindowKind ? reinterpret_cast<Window *>(GetWRefCon(ref)) : nullptr; }
Window *Window::front() { return of(FrontNonFloatingWindow()); }

Rect Window::size() const
{
    Rect r;
    GetWindowPortBounds(m_ref, &r);
    return r;
}

void Window::bring()
{
    if (!IsWindowVisible(m_ref)) {
        layout();
        ShowWindow(m_ref);
    }
    if (IsWindowCollapsed(m_ref))
        CollapseWindow(m_ref, false);
    SelectWindow(m_ref);
}

void Window::setTitle(const std::string &wanted, const std::string &otherwise)
{
    // The system draws titles in its own language's font: a Japanese title on an English system would be garbage.
    const Str s(wanted);
    const CFIndex n = CFStringGetLength(s);
    const auto encoding = static_cast<CFStringEncoding>(GetScriptManagerVariable(smSysScript));
    const bool fits = CFStringGetBytes(s, CFRangeMake(0, n), encoding, 0, false, nullptr, 0, nullptr) == n;
    const std::string &title = fits || otherwise.empty() ? wanted : otherwise;
    if (title == m_title)
        return;
    m_title = title;
    SetWindowTitleWithCFString(m_ref, Str(title));
}

void Window::remove(View *v)
{
    if (m_focus == v)
        focus(nullptr);
    v->show(false);
    base::Loop::instance().invokeLater([this, v] { std::erase_if(m_views, [v](const auto &p) { return p.get() == v; }); }, m_life.guard());
}

void Window::focus(View *v)
{
    if (v == m_focus)
        return;
    if (View *old = std::exchange(m_focus, v)) {
        old->focused(false);
        old->draw();
    }
    if (v) {
        v->focused(true);
        v->draw();
    }
}

void Window::background()
{
    const Rect r = size();
    EraseRect(&r);
}

void Window::updateAll()
{
    for (WindowRef w = FrontWindow(); w; w = GetNextWindow(w))
        if (Window *own = of(w); own && IsWindowVisible(w))
            own->update();
}

void Window::update()
{
    BeginUpdate(m_ref);
    const Port port(this->port());
    const RgnHandle dirty = NewRgn();
    GetPortVisibleRegion(this->port(), dirty);
    if (!EmptyRgn(dirty)) {
        background();
        for (const auto &v : m_views)
            if (v->shown() && !v->drawnByWindow() && RectInRgn(&v->frame, dirty)) {
                const Port own(this->port());   // whatever it leaves behind ends here
                const Clip clip(v->frame);
                v->paint();
            }
        UpdateControls(m_ref, dirty);
        for (const auto &v : m_views)
            if (v->shown() && v->drawnByWindow() && RectInRgn(&v->frame, dirty)) {
                const Port own(this->port());
                const Clip clip(v->frame);
                v->over();
            }
        if (WindowAttributes a; !GetWindowAttributes(m_ref, &a) && (a & kWindowResizableAttribute)) {
            // Only the box: its lines are for windows with scroll bars along both edges.
            const Rect all = size();
            const Clip clip(rect(all.right - 15, all.bottom - 15, all.right, all.bottom));
            DrawGrowIcon(m_ref);
        }
    }
    DisposeRgn(dirty);
    EndUpdate(m_ref);
}

View *Window::viewAt(Point p) const
{
    for (size_t i = m_views.size(); i-- > 0;)
        if (m_views[i]->shown() && PtInRect(p, &m_views[i]->frame))
            return m_views[i].get();
    return nullptr;
}

bool Window::handle(const EventRecord &e)
{
    switch (e.what) {
    case updateEvt:
        update();
        break;
    case activateEvt: {
        m_active = e.modifiers & activeFlag;
        if (m_active)
            opened();
        for (const auto &v : m_views)
            v->activated(m_active);
        if (ControlRef root; !GetRootControl(m_ref, &root))
            m_active ? ActivateControl(root) : DeactivateControl(root);
        const Rect r = size();
        InvalWindowRect(m_ref, &r);
        break;
    }
    case mouseDown: {
        const Port port(this->port());
        Point p = e.where;
        GlobalToLocal(&p);
        // The last view is the topmost.
        for (size_t i = m_views.size(); i-- > 0;) {
            View *v = m_views[i].get();
            if (!v->shown() || !PtInRect(p, &v->frame))
                continue;
            v->pressed(p);
            if (v->takesFocus())
                focus(v);
            if (IsShowContextualMenuClick(&e))
                v->contextual(e, p);
            else if (!v->click(e, p))
                continue;
            return true;
        }
        click(p);
        break;
    }
    case keyDown:
    case autoKey: {
        const char c = char(e.message & charCodeMask);
        const Port port(this->port());
        if (m_focus && m_focus->key(e, c))
            break;
        if (c == kTabCharCode) {
            std::vector<View *> stops;
            for (const auto &v : m_views)
                if (v->shown() && v->takesFocus())
                    stops.push_back(v.get());
            if (stops.empty())
                return otherKey(c);
            const auto at = std::find(stops.begin(), stops.end(), m_focus);
            const size_t n = stops.size(), i = at == stops.end() ? 0 : size_t(at - stops.begin()) + (e.modifiers & shiftKey ? n - 1 : 1);
            focus(stops[i % n]);
            break;
        }
        return otherKey(c);
    }
    default:
        break;
    }
    return true;
}

void Window::drag(Point where)
{
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    DragWindow(m_ref, where, &screen.bounds);
}

void Window::grow(Point where)
{
    const Rect limits = {short(minHeight), short(minWidth), 0x7fff, 0x7fff};
    if (Rect r; ResizeWindow(m_ref, where, &limits, &r))
        resized();
}

void Window::zoom(Point where, short part)
{
    if (!TrackBox(m_ref, where, part))
        return;
    // As large as the screen; more than that overflows where the system adds the window's place to it.
    BitMap screen;
    GetQDGlobalsScreenBits(&screen);
    Point ideal = {short(heightOf(screen.bounds)), short(widthOf(screen.bounds))};
    if (Rect r; IsWindowInStandardState(m_ref, &ideal, &r))
        part = inZoomIn;
    else
        part = inZoomOut;
    ZoomWindowIdeal(m_ref, part, &ideal);
    resized();
}

void Window::resized()
{
    layout();
    const Rect r = size();
    InvalWindowRect(m_ref, &r);
}

bool Window::canRun(Command c) const { return (m_focus && m_focus->can(c)) || can(c); }

void Window::runCommand(Command c)
{
    if (m_focus && m_focus->can(c))
        m_focus->run(c);
    else if (can(c))
        run(c);
}

} // namespace loom::macos9
