// Roon's selection bar, as loomd serves it (docs/ipc-protocol.md "Selection bar"): rows get check boxes, the bar says how many are
// selected and draws exactly the buttons the `selectionBar` prop lists (Play split, the ⋯ menu, Edit, Merge, Remove, Delete). One
// Selection per list; the page makes it and fills the fields below, the list's rows register their check buttons with it.
//
// A selection is either a list of ids (`ids`, in view order when sent) or, after "Select all" on a paged browser, "everything the query
// holds except `except`" ({page, all: true, except}); target() builds whichever it is for every call.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

struct Page;

class Selection {
public:
    Selection();
    ~Selection();
    Selection(const Selection &) = delete;
    Selection &operator=(const Selection &) = delete;

    // --- what the page says about its list ---
    std::string surface, kind;                  // selectionBar's `surface` and `kind` (the rows' own kind)
    std::string itemKind;                       // the kind play and ⋯ take (default: kind); History / playlist rows are tracks
    std::string page;                           // a paged browser: Select all is {page, all: true, except}
    std::string context = "grid";               // the ⋯ menu's hint.context
    std::function<int()> total;                 // paged browsers: the query's row count
    std::function<std::vector<std::string>()> allIds;                    // every selectable id that is loaded now, in view order
    std::function<std::string(const std::string &id)> itemOid;          // selection id -> the oid of the item (play, ⋯); default: the id
    std::function<J(const std::string &id)> singleHint;                  // one selected item: the hint of its own menu
    std::function<void(Selection &)> onEdit;                              // the bar's Edit (History's editor)
    std::function<void(bool on)> modeChanged;                             // the page shows or hides its check boxes
    std::function<void(const std::string &id)> beforeSelect;              // mixed lists: picking another kind starts over with it
    std::map<std::string, std::string> kinds;                             // mixed lists: id -> its kind (noteKind)

    // --- state ---
    bool on() const { return m_on; }
    bool all() const { return m_all; }
    void setOn(bool on);
    void set(const std::string &id, bool selected);
    void toggle(const std::string &id) { set(id, !selected(id)); }
    bool selected(const std::string &id) const { return m_all ? !except.count(id) : ids.count(id) > 0; }
    void selectAll();   // a paged browser: the whole query; otherwise every loaded row
    void selectNone();
    size_t count() const;
    // The selected ids in the list's own order (allIds order, then the ones not loaded); empty while `all`.
    std::vector<std::string> ordered() const;
    // {oids: [...]} or {page, all: true, except: [...]}; item = the oids play and ⋯ take (itemOid applied).
    J target(bool item = false) const;

    // A list's check button: its id is whatever `id()` says when asked; the selection keeps it in step.
    void attach(GtkWidget *check, std::function<std::string()> id);
    // Puts one check button back in step with the selection (a recycled grid cell was bound to another item).
    void syncCheck(GtkWidget *check);

    // Makes the bar (a GtkActionBar for AdwToolbarView's bottom bar); once per selection, attachSelection does. It draws the
    // `selectionBar` prop.
    GtkWidget *bar();
    // The bar's widget named `name` (sel-play, sel-more, ...), or nullptr.
    GtkWidget *button(const std::string &name) const;

    // The selection Ctrl+A / Ctrl+D / Escape act on (the one in select mode, on screen), or nullptr.
    static Selection *active();
    // Ctrl+click on a row or cell: starts selecting (if it isn't) and toggles that item. True when it was a Ctrl+click.
    bool ctrlClick(const std::string &id);

    std::set<std::string> ids, except;

private:
    friend struct SelectionBarCtx;
    void changed();
    void sendBar();
    void redraw(bool force);
    void sendClear();
    bool m_on = false, m_syncing = false, m_all = false, m_sent = false;
    struct Check {
        GtkWidget *w;
        std::function<std::string()> id;
    };
    std::vector<Check> m_checks;
    GtkWidget *m_bar = nullptr, *m_start = nullptr, *m_end = nullptr, *m_count = nullptr;
    std::string m_sig;   // what the bar shows now (without the count), to rebuild only when the buttons change
    guint m_sendTimer = 0;
    int m_pendingSend = 0;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

// Ctrl+A / Ctrl+D on a page whose selection mode is off (Roon: GMS_select_all / GMS_select_none start selecting). A page registers the
// two handlers against a widget of its own; they stay until that widget is destroyed, and only the newest one that is on screen runs.
void registerSelectKeys(GtkWidget *anchor, std::function<void()> all, std::function<void()> none);
bool runSelectKeys(bool all);

// Screenshot runs: act as if Ctrl were held on the next clicks.
void selectionTestCtrl(bool on);

// The page's header toggle ("Select …"), the bottom bar and the wiring of modeChanged; the selection must outlive the page widgets
// (own it with g_object_set_data_full on the page). `tip`: the toggle's tooltip.
GtkWidget *attachSelection(const Page &p, Selection &sel, const char *tip);

// Makes any cell or row pickable: `w` in an overlay with a check in its corner (shown in select mode) and a capture-phase click that
// toggles it instead of opening it while selecting (or on Ctrl+click). The id comes from selectableSetId (the cell may be recycled).
GtkWidget *selectableWrap(Selection &sel, GtkWidget *w, const std::string &label = {});
void selectableSetId(GtkWidget *wrap, const std::string &id);

// Confirms and dialogs of the bar's buttons (selectionbars.cpp).
void selectionRemove(Selection &sel, JsonObject *button);    // Roon's confirm, then playlistRemoveItems
void selectionDelete(Selection &sel, JsonObject *button);    // Roon's confirm, then the button's own call
void selectionMerge(Selection &sel, JsonObject *button);     // mergeLoad + Roon's merge dialog
void selectionMore(Selection &sel, GtkWidget *anchor);       // the ⋯: the item menu of the selection
void selectionPlay(Selection &sel, const std::string &how);
// Roon's confirm for the list menu's "Delete tag" / "Delete playlist" (same texts as the bar's Delete).
void confirmDeleteMany(const std::string &kind, int count, const J &call);
// The ⋯ menu of two or more items (kind, the selection's own args, hint, count).
void openSelectionMenu(GtkWidget *anchor, const std::string &kind, const J &target, const J &hint, int count);
// History's editor: delete or move the selected plays.
void openHistoryEditor(Selection &sel);

} // namespace loom::gtk
