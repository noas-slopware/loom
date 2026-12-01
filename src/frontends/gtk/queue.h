// The queue pane of Now Playing: header (remaining text, Clear upcoming / Clear all), rows by kind
// with the skipped ones folded, selection bar, empty state and the Roon Radio panel.
#pragma once

#include <gtk/gtk.h>

#include <functional>

namespace loom::gtk {

GtkWidget *queuePage();

// Roon Radio's switches for a ⋮ menu: "Filter explicit content in Roon Radio", "Limit Roon Radio
// to library" (each only when the Core supports it) and "Copy Roon Radio Debug ID". Appends to
// `box`; afterClick runs after any of them is used (close the menu). Returns how many it added.
int appendRadioMenuItems(GtkWidget *box, std::function<void()> afterClick);

} // namespace loom::gtk
