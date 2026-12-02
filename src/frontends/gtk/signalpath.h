// Roon's signal path: the quality dot beside Previous, the popover (a bottom sheet on narrow
// windows) with the stages of every endpoint, and the same card inside MUSE.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>

namespace loom::gtk {

// The dot as a button: drawn per `signalPath.tone`, tooltip from `tooltip`, click opens the
// signal path unless `clickable` is false.
GtkWidget *signalDot(bool withLabel = false);
// Opens the popover over `anchor` (wide windows) or a bottom sheet (narrow windows).
void openSignalPath(GtkWidget *anchor);
// The card (title, hint, endpoints with their stage chains) bound to the `signalPath` prop.
// inScroller: wrap it in a scroller capped at 70% of the window height (the popover).
GtkWidget *signalPathCard(bool inScroller);
// The popover openSignalPath made last (screenshots), or nullptr.
GtkWidget *lastSignalPopover();

} // namespace loom::gtk
