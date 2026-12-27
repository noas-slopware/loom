#include "Drag.h"

#include "Text.h"

#include "base/os9/Loop.h"

namespace loom::macos9 {

namespace {

const FlavorType kItems = 'LmIt';

View *g_over = nullptr;
int g_at = -1;

void mark(Window &w, View *v, int at, DragRef drag)
{
    if (v == g_over && at == g_at)
        return;
    const Port port(w.port());
    if (g_over)
        HideDragHilite(drag);
    g_over = v;
    g_at = at;
    if (!v)
        return;
    const Rect r = v->dropBox(at);
    const RgnHandle rgn = NewRgn();
    RectRgn(rgn, &r);
    ShowDragHilite(drag, rgn, true);
    DisposeRgn(rgn);
}

void look(Window &w, DragRef drag)
{
    Point p;
    GetDragMouse(drag, &p, nullptr);
    {
        const Port port(w.port());
        GlobalToLocal(&p);
    }
    View *v = dragged().what.kind.empty() ? nullptr : w.viewAt(p);
    const int at = v ? v->dropAt(dragged(), p) : -1;
    mark(w, at < 0 ? nullptr : v, at, drag);
}

pascal OSErr over(DragTrackingMessage message, WindowRef ref, void *, DragRef drag)
{
    Window *w = Window::of(ref);
    if (!w)
        return noErr;
    if (message == kDragTrackingInWindow)
        look(*w, drag);
    else if (message == kDragTrackingLeaveWindow)
        mark(*w, nullptr, -1, drag);
    return noErr;
}

pascal OSErr receive(WindowRef ref, void *, DragRef drag)
{
    Window *w = Window::of(ref);
    if (!w)
        return dragNotAcceptedErr;
    look(*w, drag);
    View *v = g_over;
    const int at = g_at;
    mark(*w, nullptr, -1, drag);
    if (!v)
        return dragNotAcceptedErr;
    v->dropped(dragged(), at);
    return noErr;
}

DragTrackingHandlerUPP overUPP()
{
    static const auto upp = NewDragTrackingHandlerUPP(over);
    return upp;
}
DragReceiveHandlerUPP receiveUPP()
{
    static const auto upp = NewDragReceiveHandlerUPP(receive);
    return upp;
}

} // namespace

Dragged &dragged()
{
    static Dragged d;
    return d;
}

void addFlavor(DragRef drag, ItemReference item) { AddDragItemFlavor(drag, item, kItems, "", 0, flavorSenderOnly); }

bool dragFrom(View &from, const EventRecord &e, Dragged what, const std::vector<Rect> &boxes)
{
    if (what.what.kind.empty() || boxes.empty() || !WaitMouseMoved(e.where))
        return false;
    DragRef drag;
    if (NewDrag(&drag) != noErr)
        return false;
    // The outlines of the things, as the Finder drags several icons.
    const RgnHandle all = NewRgn(), one = NewRgn(), hole = NewRgn();
    const Port port(from.window.port());
    ItemReference n = 0;
    for (Rect r : boxes) {
        LocalToGlobal(reinterpret_cast<Point *>(&r.top));
        LocalToGlobal(reinterpret_cast<Point *>(&r.bottom));
        addFlavor(drag, ++n);
        SetDragItemBounds(drag, n, &r);
        RectRgn(one, &r);
        CopyRgn(one, hole);
        InsetRgn(hole, 1, 1);
        DiffRgn(one, hole, one);
        UnionRgn(all, one, all);
    }
    dragged() = std::move(what);
    TrackDrag(drag, &e, all);
    dragged() = {};
    DisposeDrag(drag);
    DisposeRgn(all);
    DisposeRgn(one);
    DisposeRgn(hole);
    return true;
}

void takeDrops(Window &w)
{
    InstallTrackingHandler(overUPP(), w.ref(), nullptr);
    InstallReceiveHandler(receiveUPP(), w.ref(), nullptr);
}

void stopDrops(Window &w)
{
    RemoveTrackingHandler(overUPP(), w.ref());
    RemoveReceiveHandler(receiveUPP(), w.ref());
}

} // namespace loom::macos9
