#include "table.h"

#include "../menus.h"

#include <map>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

struct State {
    std::string modelId;
    std::vector<TableColumn> cols;
    std::map<std::string, GtkColumnViewColumn *> byId;
    // A column the page turns off leaves the view (GtkColumnView measures the cells of an invisible column at width 0 and
    // warns for every row); `order` keeps every column, a reference each, in definition order.
    std::vector<GtkColumnViewColumn *> order;
    std::set<GtkColumnViewColumn *> shown;
    std::set<TableCell *> live;
    std::function<void(JsonObject *, guint)> activate;
    std::function<void(GtkWidget *, JsonObject *)> context;
    std::function<void(const std::string &, GtkSortType)> onSort;
    bool syncing = false;
    GtkFilter *filter = nullptr;                     // client-side text filter over the loaded rows (tableSetFilter)
    std::function<bool(JsonObject *)> match;
};

struct ColCtx {
    State *st;
    size_t index;
};

State *stateOf(GtkWidget *view) { return static_cast<State *>(g_object_get_data(G_OBJECT(view), "table-state")); }

int sortNothing(gconstpointer, gconstpointer, gpointer) { return 0; }

} // namespace

Table tableNew(const std::string &modelId, std::vector<TableColumn> columns, std::function<void(JsonObject *, guint)> activate,
               std::function<void(const std::string &, GtkSortType)> onSort)
{
    auto *st = new State;
    st->modelId = modelId;
    st->cols = std::move(columns);
    st->activate = std::move(activate);
    st->onSort = std::move(onSort);
    auto *ctxs = new std::vector<std::unique_ptr<ColCtx>>;

    // every row passes until tableSetFilter says otherwise (rows that are still loading always pass)
    st->filter = GTK_FILTER(gtk_custom_filter_new(+[](gpointer item, gpointer ud) -> gboolean {
        auto *s = static_cast<State *>(ud);
        if (!s->match)
            return TRUE;
        JsonObject *o = loom_row_get(LOOM_ROW(item));
        return !o || s->match(o);
    }, st, nullptr));
    GtkFilterListModel *filtered = gtk_filter_list_model_new(G_LIST_MODEL(g_object_ref(app().store.list(modelId))), st->filter);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(filtered)));
    GtkWidget *view = gtk_column_view_new(sel);
    gtk_widget_add_css_class(view, "data-table");
    gtk_column_view_set_single_click_activate(GTK_COLUMN_VIEW(view), TRUE);
    gtk_column_view_set_show_row_separators(GTK_COLUMN_VIEW(view), TRUE);
    gtk_column_view_set_reorderable(GTK_COLUMN_VIEW(view), FALSE);
    g_object_set_data_full(G_OBJECT(view), "table-state", st, +[](gpointer p) {
        auto *s = static_cast<State *>(p);
        g_clear_object(&s->filter);
        for (GtkColumnViewColumn *c : s->order)
            g_object_unref(c);
        delete s;
    });
    g_object_set_data_full(G_OBJECT(view), "table-ctx", ctxs, +[](gpointer p) { delete static_cast<std::vector<std::unique_ptr<ColCtx>> *>(p); });

    for (size_t i = 0; i < st->cols.size(); ++i) {
        ctxs->push_back(std::make_unique<ColCtx>(ColCtx{st, i}));
        GtkListItemFactory *f = gtk_signal_list_item_factory_new();
        g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
            auto *cc = static_cast<ColCtx *>(ud);
            TableCell *c = cc->st->cols[cc->index].make();
            g_object_set_data_full(G_OBJECT(c->root), "table-cell", c, +[](gpointer p) { delete static_cast<TableCell *>(p); });
            g_object_set_data(G_OBJECT(c->root), "table-state", cc->st);
            gtk_widget_set_name(c->root, "table-cell");
            {
                GtkWidget *w = c->root;
                State *stp = cc->st;
                onContextMenu(w, [w, c, stp](double x, double y) {
                    if (stp->context && c->row && !jstr(c->row, "oid").empty())
                        atPointer(w, x, y, [&] { stp->context(w, c->row); });
                });
            }
            gtk_list_item_set_child(GTK_LIST_ITEM(obj), c->root);
        }), ctxs->back().get());
        g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            auto *item = GTK_LIST_ITEM(obj);
            GtkWidget *w = gtk_list_item_get_child(item);
            auto *c = static_cast<TableCell *>(g_object_get_data(G_OBJECT(w), "table-cell"));
            auto *st = static_cast<State *>(g_object_get_data(G_OBJECT(w), "table-state"));
            if (!c)
                return;
            c->row = loom_row_get(LOOM_ROW(gtk_list_item_get_item(item)));
            c->pos = gtk_list_item_get_position(item);
            if (st)
                st->live.insert(c);
            if (c->bind)
                c->bind(c->row, c->pos);
        }), nullptr);
        g_signal_connect(f, "unbind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *w = gtk_list_item_get_child(GTK_LIST_ITEM(obj));
            auto *c = static_cast<TableCell *>(g_object_get_data(G_OBJECT(w), "table-cell"));
            auto *st = static_cast<State *>(g_object_get_data(G_OBJECT(w), "table-state"));
            if (c && st)
                st->live.erase(c);
            if (c)
                c->row = nullptr;
        }), nullptr);
        g_signal_connect(f, "teardown", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *w = gtk_list_item_get_child(GTK_LIST_ITEM(obj));
            if (!w)
                return;
            auto *c = static_cast<TableCell *>(g_object_get_data(G_OBJECT(w), "table-cell"));
            auto *st = static_cast<State *>(g_object_get_data(G_OBJECT(w), "table-state"));
            if (c && st)
                st->live.erase(c);
        }), nullptr);
        const TableColumn &def = st->cols[i];
        GtkColumnViewColumn *col = gtk_column_view_column_new(def.title.c_str(), f);
        if (def.width > 0)
            gtk_column_view_column_set_fixed_width(col, def.width);
        gtk_column_view_column_set_expand(col, def.expand);
        if (def.sortable) {
            GtkSorter *none = GTK_SORTER(gtk_custom_sorter_new(sortNothing, nullptr, nullptr));
            gtk_column_view_column_set_sorter(col, none);
            g_object_unref(none);
        }
        gtk_column_view_append_column(GTK_COLUMN_VIEW(view), col);
        st->byId[def.id] = col;
        st->order.push_back(col);
        st->shown.insert(col);
    }

    gtk_column_view_set_tab_behavior(GTK_COLUMN_VIEW(view), GTK_LIST_TAB_ITEM);   // GTK's list convention: Tab enters and leaves the rows, arrows move between them
    g_signal_connect(view, "activate", cb(+[](GtkColumnView *v, guint pos, gpointer) {
        State *st = stateOf(GTK_WIDGET(v));
        if (!st || !st->activate)
            return;
        // the position is in the filtered list: take the row from the item itself
        gpointer item = g_list_model_get_item(G_LIST_MODEL(gtk_column_view_get_model(v)), pos);
        if (!item)
            return;
        if (JsonObject *row = loom_row_get(LOOM_ROW(item)))
            st->activate(row, pos);
        g_object_unref(item);
    }), nullptr);

    if (st->onSort) {
        GtkSorter *sorter = gtk_column_view_get_sorter(GTK_COLUMN_VIEW(view));
        g_signal_connect(sorter, "changed", cb(+[](GtkSorter *s, GtkSorterChange, gpointer ud) {
            auto *st = static_cast<State *>(ud);
            if (st->syncing)
                return;
            GtkColumnViewColumn *col = gtk_column_view_sorter_get_primary_sort_column(GTK_COLUMN_VIEW_SORTER(s));
            if (!col)
                return;
            for (const auto &[id, c] : st->byId)
                if (c == col) {
                    st->onSort(id, gtk_column_view_sorter_get_primary_sort_order(GTK_COLUMN_VIEW_SORTER(s)));
                    return;
                }
        }), st);
    }

    app().store.watch(view, "nowPlayingInfo", [view] {
        if (State *s = stateOf(view))
            for (TableCell *c : std::set<TableCell *>(s->live))
                if (c->refresh)
                    c->refresh();
    }, false);

    Table t;
    t.view = view;
    GtkWidget *clamp = adw_clamp_scrollable_new();
    adw_clamp_scrollable_set_maximum_size(ADW_CLAMP_SCROLLABLE(clamp), 1200);
    adw_clamp_scrollable_set_tightening_threshold(ADW_CLAMP_SCROLLABLE(clamp), 1200);
    adw_clamp_scrollable_set_child(ADW_CLAMP_SCROLLABLE(clamp), view);
    gtk_widget_add_css_class(view, "page-block");
    t.scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(t.scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(t.scroller, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(t.scroller), clamp);
    return t;
}

void tableSetFilter(const Table &t, std::function<bool(JsonObject *)> fn)
{
    State *st = stateOf(t.view);
    if (!st)
        return;
    st->match = std::move(fn);
    gtk_filter_changed(st->filter, GTK_FILTER_CHANGE_DIFFERENT);
}

void tableSetContext(const Table &t, std::function<void(GtkWidget *, JsonObject *)> fn)
{
    if (State *st = stateOf(t.view))
        st->context = std::move(fn);
}

void tableSetVisible(const Table &t, const std::string &columnId, bool visible)
{
    State *st = stateOf(t.view);
    if (!st)
        return;
    auto it = st->byId.find(columnId);
    if (it == st->byId.end() || (st->shown.count(it->second) > 0) == visible)
        return;
    GtkColumnView *cv = GTK_COLUMN_VIEW(t.view);
    if (!visible) {
        gtk_column_view_remove_column(cv, it->second);
        st->shown.erase(it->second);
        return;
    }
    guint pos = 0;
    for (GtkColumnViewColumn *c : st->order) {
        if (c == it->second)
            break;
        pos += st->shown.count(c) > 0;
    }
    gtk_column_view_insert_column(cv, pos, it->second);
    st->shown.insert(it->second);
}

void tableSetWidth(const Table &t, const std::string &columnId, int width)
{
    State *st = stateOf(t.view);
    if (!st)
        return;
    auto it = st->byId.find(columnId);
    if (it != st->byId.end())
        gtk_column_view_column_set_fixed_width(it->second, width);
}

void tableShowHeader(const Table &t, bool show)
{
    for (GtkWidget *c = gtk_widget_get_first_child(t.view); c; c = gtk_widget_get_next_sibling(c))
        if (std::string(gtk_widget_get_css_name(c)) == "header")
            gtk_widget_set_visible(c, show);
}

void tableSetSort(const Table &t, const std::string &columnId, GtkSortType order)
{
    State *st = stateOf(t.view);
    if (!st)
        return;
    auto it = st->byId.find(columnId);
    st->syncing = true;
    if (it != st->byId.end() && st->shown.count(it->second))
        gtk_column_view_sort_by_column(GTK_COLUMN_VIEW(t.view), it->second, order);
    else
        gtk_column_view_sort_by_column(GTK_COLUMN_VIEW(t.view), nullptr, order);
    st->syncing = false;
}

void tableRefresh(const Table &t)
{
    if (State *s = stateOf(t.view))
        for (TableCell *c : std::set<TableCell *>(s->live))
            if (c->refresh)
                c->refresh();
}

} // namespace loom::gtk
