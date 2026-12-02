// My Albums' Focus (DMS AlbumFocusPanel / FocusMoreDialog / SmartPlaylistDialog, Roon [N4]): the
// applied values live in the albumsView prop (focus [{column, id, text, exclude, min?, max?}],
// modes {column: "all"|"any"}); the Core recomputes every column's counts for the current view.
#pragma once

#include "pages.h"

#include <vector>

namespace loom::gtk::focus {

// `page` is "albums" (also when empty) (prop albumsView) or a browserViews page: tracks, artists, composers, works (history and
// genres only have the text filter).
std::vector<J> applied(const std::string &page = {});
void setApplied(const std::vector<J> &items, const std::string &page = {});
// The view is sent whole: the change merged into the current map (setProp albumsView, or call browserView {page, view}).
void changeView(const char *key, const Jv &value, const std::string &page = {});
// The page's view map (albumsView / browserViews[page]); nullptr before it exists.
JsonObject *viewOf(const std::string &page);
// "Try turning off favorites..." when the view is narrowed; empty when nothing is.
std::string emptyHint(const std::string &page);
bool canExclude(JsonObject *item);

// The panel: category columns in a scroller with ‹ › at its sides. Rebuilds itself from the
// focusColumns and albumsView props.
GtkWidget *panel(const std::string &page = {}, bool wrapped = false);
// Roon's mini-focus dialog (dialog_albumbrowser_minifocus, ..._artistbrowser_..., _composerbrowser_..., _workfocus, _trackfocus): every
// column in a wrapping panel with "Done"; Albums and Tracks add "Sort by" and "Create Smart Playlist". Phones open it from the Focus button.
void openMiniFocus(const std::string &page = {});
// A value picked (or taken off again); range values open their dialog instead.
void toggleValue(JsonObject *column, JsonObject *value, const std::string &page = {});
// The "applied" chip: ± toggles leaving the albums out, ✕ removes it.
GtkWidget *chip(size_t index, const std::string &page = {});
// View more for one column: every value (with search for remote columns), a date range or sliders.
void openMore(JsonObject *column, const std::string &page = {});
// Create Smart Playlist from the applied values.
void smartPlaylist(const std::string &page = {});
// Roon's "Edit Focus" of a smart playlist (LB-109): the browser shows "Editing the Focus of <name>" with Save / Cancel until done.
void smartPlaylistEditStart(const std::string &oid, const std::string &name);

// The toolbar of a library browser (My Albums, Tracks, Artists, Composers, Compositions, History, Genres): the Play now split,
// the Focus toggle with its panel, the heart filter, the applied Focus chips with Create Smart Playlist, a Filter box, and
// `end` (the sort button) at the right. Which pieces exist follows the page: Roon has no Focus or heart on History and
// Genres, no play call for History. Add the returned widget as the page's top bar.
struct BarSpec {
    std::string page, noun;         // noun: "Filter <noun>"
    bool play = false, focus = false, heart = false;
    std::vector<GtkWidget *> end;
    GtkWidget *empty = nullptr;     // an AdwStatusPage: its description follows the view ("Try turning off favorites.")
    std::string emptyBase;          // the description when nothing narrows the view
};
GtkWidget *browserBar(const Page &p, const BarSpec &spec);

} // namespace loom::gtk::focus
