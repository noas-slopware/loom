// My Albums' Focus (DMS AlbumFocusPanel / FocusMoreDialog / SmartPlaylistDialog, Roon [N4]): the
// applied values live in the albumsView prop (focus [{column, id, text, exclude, min?, max?}],
// modes {column: "all"|"any"}); the Core recomputes every column's counts for the current view.
#pragma once

#include "pages.h"

#include <vector>

namespace loom::gtk::focus {

std::vector<J> applied();
void setApplied(const std::vector<J> &items);
// albumsView is sent whole: the change merged into the current map.
void changeView(const char *key, const Jv &value);
bool canExclude(JsonObject *item);

// The panel: category columns in a scroller with ‹ › at its sides. Rebuilds itself from the
// focusColumns and albumsView props.
GtkWidget *panel();
// A value picked (or taken off again); range values open their dialog instead.
void toggleValue(JsonObject *column, JsonObject *value);
// The "applied" chip: ± toggles leaving the albums out, ✕ removes it.
GtkWidget *chip(size_t index);
// View more for one column: every value (with search for remote columns), a date range or sliders.
void openMore(JsonObject *column);
// Create Smart Playlist from the applied values.
void smartPlaylist();

} // namespace loom::gtk::focus
