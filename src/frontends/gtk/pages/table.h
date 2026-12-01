// A GtkColumnView over a Store row model: one cell widget per column, rows that arrive late bind
// again when they are there, a now-playing refresh for every bound cell, optional sort headers
// that report the click instead of sorting (the Core sorts).
#pragma once

#include "pages.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

struct TableCell {
    GtkWidget *root = nullptr;
    std::function<void(JsonObject *row, guint pos)> bind;   // row is nullptr while the row loads
    std::function<void()> refresh;                           // nowPlayingInfo changed
    JsonObject *row = nullptr;
    guint pos = 0;
};

struct TableColumn {
    std::string id, title;
    int width = 0;               // fixed width in px; 0 = fit the content
    bool expand = false;
    bool sortable = false;       // header click reports through onSort
    std::function<TableCell *()> make;
};

struct Table {
    GtkWidget *view = nullptr;       // GtkColumnView
    GtkWidget *scroller = nullptr;   // GtkScrolledWindow around it
};

// onSort(columnId, order) runs for a header click on a sortable column. The Core owns the order:
// answer by calling tableSetSort with what it settled on.
Table tableNew(const std::string &modelId, std::vector<TableColumn> columns, std::function<void(JsonObject *, guint)> activate,
               std::function<void(const std::string &, GtkSortType)> onSort = {});
// Right-click / long-press on any cell of a row runs fn(anchor, row) with the menu pointing at the pointer
// (fn opens the row's item menu, the same one its ⋯ button opens).
// A text filter over the rows the Store has loaded (the Core has no filter for a playlist's tracks): fn(row) true keeps it.
// Pass nullptr to show everything again.
void tableSetFilter(const Table &t, std::function<bool(JsonObject *)> fn);
void tableSetContext(const Table &t, std::function<void(GtkWidget *anchor, JsonObject *row)> fn);
void tableSetVisible(const Table &t, const std::string &columnId, bool visible);
// The column headers (sort arrows, titles): a phone's rows are two-line, so its headers have nothing to head.
// A fixed column width in px (the playlist page widens its first column for the check box of selection mode).
void tableSetWidth(const Table &t, const std::string &columnId, int width);
void tableShowHeader(const Table &t, bool show);
void tableSetSort(const Table &t, const std::string &columnId, GtkSortType order);   // "" = no indicator
// Runs refresh() on every bound cell (a now-playing change).
void tableRefresh(const Table &t);

} // namespace loom::gtk
