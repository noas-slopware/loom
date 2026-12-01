// What the streaming service pages (TIDAL tabs, a shelf's More page, a genre or mood page) share:
// the shelf specs, one cell per kind of item (cover cells, wide playlist cards, mix cards, genre
// tiles, three-column track cells) and the shelf widget that fills itself from a Store shelf model.
#pragma once

#include "pages.h"

#include <string>

namespace loom::gtk::svc {

// A shelf as Roon's service pages list it: its title, the Tidal::Get<X> call behind it and what it
// holds ("albums", "playlists", "mixes", "tracks", "artists", "genres", "moods").
struct Section {
    const char *title, *method, *kind;
    bool hideEmpty = false;     // Roon leaves the shelf out when the service has nothing
    bool grid = false;          // My TIDAL collection: every item in a grid, no MORE
    const char *empty = "";     // the sentence for an empty shelf
    bool filtered = false;      // Qobuz: the page's genre filter applies (the shelf's path = the genre ids)
    const char *loading = "";   // Roon's line while the shelf loads (Qobuz favorites)
};

struct Spec {
    std::string service = "tidal", method, title, kind;
    std::string argKind, argName, argPath;   // genre / mood shelves: kind "genre" | "mood", the tile's name and path
    std::string key() const;                  // service/method[/path]: the shelf's id in the daemon
    std::string modelId() const { return "shelf:" + key(); }
    J call(bool more = false) const;          // the `shelf` call (more = the next page)
    std::string json() const;                 // NavArgs "spec" of the More page
    static Spec parse(const std::string &text);
};

void css();                                      // installs the CSS below once
GtkWidget *tidalMark(int pixelSize);
std::string serviceName(const std::string &id);   // the name the `services` prop gives it
// The title in the header bar with the service mark in front of it.
void markTitle(const Page &p, const std::string &service);
GtkWidget *explicitBadge();                       // Roon's "E"
// TIDAL / in-library marks of a row, or nullptr when it has neither.
GtkWidget *sourceMarks(JsonObject *row);

// --- cells -----------------------------------------------------------------------------------
// width: 0 = natural size / fill the slot. Kinds as Section::kind.
GtkWidget *cellMake(const std::string &kind, const std::string &service, int width = 0);
void cellSet(GtkWidget *cell, JsonObject *row);
// A track cell: cover, title (+ E), "on <album>", "by <artist>", length, marks, ⋯.
GtkWidget *trackCellMake();

// Phone windows: the shelves drop their arrows (touch scrolls) so the title has the room.
void shelvesCompact(bool compact);

void openMore(const Spec &spec);
void openGenreTile(const std::string &service, const std::string &shelfKind, JsonObject *row);
void playPlaylist(JsonObject *row);
void playTrack(JsonObject *row);
void trackMenu(GtkWidget *anchor, JsonObject *row);

// The shelf with arrows and MORE, three track columns or a grid, empty sentences, a spinner while
// it loads; it asks the Core for its rows when it is made.
GtkWidget *shelfFor(const Spec &spec, const Section &sec);

} // namespace loom::gtk::svc
