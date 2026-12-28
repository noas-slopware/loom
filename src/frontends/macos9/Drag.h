// Dragging albums, tracks and the like: within a list to put them in another order, or to the queue, a playlist or Listen
// Later. What is dragged never leaves Loom.
#pragma once

#include "ItemMenu.h"
#include "Window.h"

#include <vector>

namespace loom::macos9 {

struct Dragged {
    Chosen what;
    const View *from = nullptr;
    std::vector<std::string> rows = {};   // their keys in the list they come from
};

// What is under way now; its kind is empty when something else is dragged.
Dragged &dragged();
// Files from the Finder that were dropped on a window.
extern std::function<void(std::vector<std::string> paths)> filesDropped;

// The mouse went down at `e` on something that can be dragged. False: it was let go without a drag. `boxes`: the things,
// in the window's coordinates.
bool dragFrom(View &from, const EventRecord &e, Dragged what, const std::vector<Rect> &boxes);

void addFlavor(DragRef drag, ItemReference item);

// The views of this window can be dropped on (View::dropAt, View::dropped).
void takeDrops(Window &w);
void stopDrops(Window &w);

} // namespace loom::macos9
