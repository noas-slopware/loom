// Shared by the library browsers (Tracks, Compositions, History, Listen Later, Live Radio, Tags,
// Search, My Albums): their CSS, GAction groups for GMenu popovers, result rows and a debounced
// filter entry.
#pragma once

#include "pages.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

void listsStyle();   // installs the CSS once

// --- actions ---------------------------------------------------------------------------------
// A GSimpleActionGroup tied to a widget's lifetime, for GMenu items. add: a plain action; radio:
// a string-state action (menu items carry a "target"); toggle: a boolean-state action.
class Actions {   // copies share the group
public:
    Actions();
    Actions(const Actions &o);
    Actions &operator=(const Actions &o);
    ~Actions();
    void add(const char *name, std::function<void()> fn);
    void radio(const char *name, const std::string &initial, std::function<void(const std::string &)> fn);
    void toggle(const char *name, bool initial, std::function<void(bool)> fn);
    void setRadio(const char *name, const std::string &value);
    void setToggle(const char *name, bool on);
    void setEnabled(const char *name, bool on);
    // Hands the group to w under `prefix` (menu items then say "prefix.name"). Call once.
    void install(GtkWidget *w, const char *prefix);

private:
    GSimpleActionGroup *m_group;
};
// A menu item: label, "prefix.action" and an optional string target (radio items).
void menuItem(GMenu *menu, const std::string &label, const std::string &action, const char *target = nullptr);

// --- rows ------------------------------------------------------------------------------------
struct ResultOpts {
    int art = 48;                   // cover size
    bool round = false;             // artists: initials avatar
    const char *placeholder = "audio-x-generic-symbolic";
    bool menu = false;              // a ⋯ button
    bool play = false;              // a Play button (albums, tracks, stations)
    bool playSlot = false;          // without one, keep its room (a list that mixes playable rows with others)
    std::string trackKey;           // now-playing bars over the cover while it plays
    bool radius = true;
};
struct ResultRow {
    GtkWidget *root = nullptr;      // the row
    GtkWidget *title = nullptr;
    GtkWidget *lines = nullptr;     // vbox under the title: add more lines
    GtkWidget *trail = nullptr;     // hbox at the end, before the buttons
    GtkWidget *more = nullptr;      // the ⋯ button
    GtkWidget *playButton = nullptr;
};
// image/title/line2 are what the row shows (line2 plain text, may be empty).
ResultRow resultRow(const std::string &image, const std::string &title, const std::string &line2, const ResultOpts &opts);
// A GtkFlowBox of rows: selection off, activation by click or Enter; each child's "loom-activate"
// function (setRowActivate on its parent) runs.
GtkWidget *resultFlow(int maxPerLine, int minChildWidth);
// Appends row to flow and makes a click run fn.
void flowAdd(GtkWidget *flow, GtkWidget *row, std::function<void()> fn);
// A wrapping grid of AlbumCells (covers, portraits): add cells with gtk_flow_box_append.
GtkWidget *cellsFlow();
// "TIDAL" / the library icon: where a result comes from.
GtkWidget *sourceBadges(JsonArray *sources);

// Roon's "Edit station" dialog for a station row's key (liveRadioStationEdit / Save / Close).
void openStationEditor(const std::string &key);   // "" = the editor loomd opened in create mode (Add station)
// Roon's Add station: "Live Radio browser" / "Manually add station", then "Enter station URL".
void openAddStation();
void openAddStationUrl();

// Roon's playlist folder dialogs (playlist_folders.cpp).
void folderNameDialog(const std::string &folderId, const std::string &parentId, const std::string &current);   // rename, or new under parentId
void deleteFolderDialog(const std::string &folderId, const std::string &name);
void moveFolderDialog(const std::string &folderId);
void playlistFolderBrowser(const std::string &oid, bool copy);   // Move playlist / Copy playlist

// --- misc ------------------------------------------------------------------------------------
// A search entry that reports its text after `delayMs` of quiet. setText never reports.
GtkWidget *delayedEntry(const std::string &placeholder, int delayMs, std::function<void(const std::string &)> changed);
void delayedEntrySet(GtkWidget *entry, const std::string &text);
// Local UI state (state.ini) helpers: a string list under group/key.
std::vector<std::string> stateList(const char *group, const char *key, bool *found = nullptr);
void stateSetList(const char *group, const char *key, const std::vector<std::string> &v);
bool stateBool(const char *group, const char *key, bool def);
void stateSetBool(const char *group, const char *key, bool v);
// A heading label above a block (Roon's section title).
GtkWidget *blockHeading(const std::string &text);
// An AdwAlertDialog with one entry; ok(text) runs for the confirm response when text is not empty.
void promptDialog(const std::string &heading, const std::string &body, const std::string &placeholder, const std::string &initial,
                  const std::string &confirm, std::function<void(const std::string &)> ok);

} // namespace loom::gtk
