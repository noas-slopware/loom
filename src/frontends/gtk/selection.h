// Multi-select the way Roon does it: rows get check boxes, a bar says how many are selected and offers
// what the selection can do; Ctrl+A selects everything that is loaded, Ctrl+D selects nothing. One
// Selection per list; the page makes it, the list's rows register their check buttons with it.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::gtk {

// One button of the bar. With `choices` the button opens a menu of them and run gets the value picked.
struct SelAction {
    std::string label, icon, tip, name;
    bool destructive = false;
    std::function<std::vector<std::pair<std::string, std::string>>()> choices;   // (label, value)
    std::function<void(const std::vector<std::string> &ids, const std::string &choice)> run;
    std::function<bool(size_t count)> enabled;   // default: needs at least one selected
};

class Selection {
public:
    Selection();
    ~Selection();
    Selection(const Selection &) = delete;
    Selection &operator=(const Selection &) = delete;

    std::set<std::string> ids;
    std::function<std::vector<std::string>()> allIds;        // every selectable id that is loaded now
    std::function<void(bool on)> modeChanged;                // the page shows or hides its check boxes
    std::function<std::string(size_t)> title;                // "Editing 3 plays"; default "3 selected"
    std::vector<SelAction> actions;

    bool on() const { return m_on; }
    void setOn(bool on);
    void set(const std::string &id, bool selected);
    void toggle(const std::string &id) { set(id, !ids.count(id)); }
    void selectAll();
    void selectNone();

    // A list's check button: its id is whatever `id()` says when asked; the selection keeps it in step.
    void attach(GtkWidget *check, std::function<std::string()> id);
    // Roon's selection bar: count, Select all / Deselect all, the actions, close.
    GtkWidget *bar();
    std::vector<std::string> list() const { return std::vector<std::string>(ids.begin(), ids.end()); }
    // The selected ids in the list's own order (allIds order), for actions that play them; falls back to list().
    std::vector<std::string> ordered() const;
    // The bar's button named `name` (SelAction::name), or nullptr: where a menu from the bar anchors.
    GtkWidget *button(const std::string &name) const;
    // Puts one check button back in step with `ids` (a recycled grid cell was bound to another item).
    void syncCheck(GtkWidget *check);

    // The selection Ctrl+A / Ctrl+D act on (the one in select mode), or nullptr.
    static Selection *active();

private:
    void changed();
    bool m_on = false, m_syncing = false;
    struct Check {
        GtkWidget *w;
        std::function<std::string()> id;
    };
    std::vector<Check> m_checks;
    GtkWidget *m_title = nullptr, *m_bar = nullptr, *m_actions = nullptr, *m_toggleAll = nullptr;
    std::vector<GtkWidget *> m_buttons;
    friend struct SelectionBarCtx;
};

// What a library list's selection bar offers (Roon's: count, Select all / Deselect all, Play, Edit, the ⋯ menu, Delete). Items are tracks or
// albums, named by their object ids. Hide / Unhide, Rescan, Re-identify, Re-analyze and "Group alternate versions" take every selected item;
// the calls for Edit, ⋯ and Delete take one object, so those buttons wait for exactly one.
struct SelectionTarget {
    std::string kind;   // "track" | "album"
    std::function<JsonObject *(const std::string &id)> row;                // the item's row, when it is loaded
    std::function<void(GtkWidget *anchor, const std::string &id)> menu;    // the item's ⋯ menu
};
void librarySelectionActions(Selection &sel, const SelectionTarget &target);

} // namespace loom::gtk
