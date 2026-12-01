// The queue pane of Now Playing: header (remaining text, Clear upcoming / Clear all), rows by kind
// with the skipped ones folded, selection bar, empty state and the Roon Radio panel.
#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>

namespace loom::gtk {

GtkWidget *queuePage();

// Roon Radio's switches for a ⋮ menu: "Filter explicit content in Roon Radio", "Limit Roon Radio
// to library" (each only when the Core supports it) and "Copy Roon Radio Debug ID". Appends to
// `box`; afterClick runs after any of them is used (close the menu). Returns how many it added.
int appendRadioMenuItems(GtkWidget *box, std::function<void()> afterClick);

// Roon Radio's thumbs down: a menu button with "I don't like this track", "I don't want to hear this right now" and, under
// "This doesn't fit", Not related / Bad for radio / Holiday music. rowId() names the queue row it acts on (radioFeedback).
// follow: it shows only while radioInfo.supportsFeedback and rowId() is not empty (else the caller shows and hides it).
GtkWidget *radioFeedbackButton(std::function<std::string()> rowId, bool follow = true);
// The queue row of the playing track when Roon Radio put it there, else "".
std::string currentRadioRowId();

} // namespace loom::gtk
