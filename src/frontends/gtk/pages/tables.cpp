// My Tracks, My Compositions and History (DMS TablePage / LibraryListPage, Roon [N5b] [N5c]): a
// GtkColumnView whose header sorts (the Core owns the order: chooseSort), a column chooser with
// Restore defaults, and on a phone two-line rows. History groups its plays under day headings.
#include "home_more.h"
#include "../spacing.h"
#include "lists.h"

#include "focus.h"

#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Cell {
    GtkWidget *root = nullptr;
    std::function<void(JsonObject *, guint)> bind;   // row is nullptr while it loads; pos = its index
    std::function<void()> refresh;            // nowPlayingInfo changed
};

struct ColDef {
    std::string id, title, sort;   // sort: the chooseSort key, "" = the header doesn't sort
    int width = 0;                 // fixed px; 0 = share what's left
    bool expand = false;
    bool defaultOn = true;
    std::function<Cell *()> make;
};

struct TableSpec {
    std::string title, noun, page, modelId, sectionRole, stateKey, placeholder;
    std::vector<ColDef> cols;
    std::function<void(JsonObject *)> activate;
    std::function<void(GtkWidget *, JsonObject *)> more;
    std::function<std::string(JsonObject *)> narrowSub;
    std::string narrowTrail;       // row role shown at the end of a narrow row
    GtkWidget *empty = nullptr;
    std::function<void()> load;
    // Multi-select (Roon's selection bar): selectRole names a row (History's playOid); a header toggle turns it on.
    std::string selectRole, selectTip;
    std::shared_ptr<Selection> sel;
    std::function<void(Selection &)> selectSetup;   // titles and actions of the bar
    // The browser toolbar over the table (Play now split, Focus, heart, Filter): set when the page has any of it.
    std::optional<focus::BarSpec> bar;
};

struct Table {
    TableSpec spec;
    GtkWidget *view = nullptr;
    std::map<std::string, GtkColumnViewColumn *> byId;
    // GtkColumnView measures the cells of an invisible column at width 0 (and warns for every row), so a column the user
    // turned off is taken out of the view, not hidden. `order` keeps every column (a reference each) in definition order.
    std::vector<GtkColumnViewColumn *> order;
    std::set<GtkColumnViewColumn *> shown;
    std::set<Cell *> live;
    bool syncing = false;
    Actions actions;
    ~Table()
    {
        for (GtkColumnViewColumn *c : order)
            g_object_unref(c);
    }
};

Table *tableOf(GtkWidget *view) { return static_cast<Table *>(g_object_get_data(G_OBJECT(view), "lib-table")); }
int sortNothing(gconstpointer, gconstpointer, gpointer) { return 0; }

// --- cells -----------------------------------------------------------------------------------
GtkWidget *cellLabel(float xalign, bool dim)
{
    GtkWidget *l = label("", dim ? std::initializer_list<const char *>{"dim-label"} : std::initializer_list<const char *>{}, xalign);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_margin_start(l, sp::s);
    gtk_widget_set_margin_end(l, sp::s);
    gtk_widget_set_margin_top(l, sp::m);
    gtk_widget_set_margin_bottom(l, sp::m);
    gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
    return l;
}

Cell *textCell(std::string role, bool dim = true, bool numeric = false, float xalign = 0.0f)
{
    auto *c = new Cell;
    c->root = cellLabel(xalign, dim);
    if (numeric)
        gtk_widget_add_css_class(c->root, "numeric");
    GtkWidget *l = c->root;
    c->bind = [l, role](JsonObject *row, guint) {
        std::string v = jstr(row, role.c_str());
        if (role == "length")
            v = jnum(row, "length") > 0 ? fmtTime(jnum(row, "length")) : std::string();
        gtk_label_set_text(GTK_LABEL(l), v.c_str());
    };
    return c;
}

// LB-58: the Path column is a link to the track's folder in the Library folder browser (rows carry `location`, the storage id,
// and `relativePath`); a row without them shows the text.
Cell *pathCell()
{
    auto *c = new Cell;
    c->root = cellLabel(0.0f, true);
    GtkWidget *l = c->root;
    auto target = std::make_shared<std::pair<std::string, std::string>>();
    c->bind = [l, target](JsonObject *row, guint) {
        gtk_label_set_text(GTK_LABEL(l), jstr(row, "path").c_str());
        const std::string rel = jstr(row, "relativePath");
        const size_t cut = rel.find_last_of("/\\");
        *target = {jstr(row, "location"), cut == std::string::npos ? std::string() : rel.substr(0, cut)};
        if (!target->first.empty())
            gtk_widget_add_css_class(l, "link");
        else
            gtk_widget_remove_css_class(l, "link");
        gtk_widget_set_cursor_from_name(l, target->first.empty() ? nullptr : "pointer");
    };
    GtkGesture *click = gtk_gesture_click_new();
    on(click, "released", [target] {
        if (!target->first.empty())
            app().openFolder(target->first, target->second);
    });
    gtk_widget_add_controller(l, GTK_EVENT_CONTROLLER(click));
    return c;
}

// The track's own artists (the row's `artist` text, else its artists array), "A, B": Roon's off-by-default Artist column.
// People as links, " / " between them (track_browser_track_artists / _composers); the joined text when there is no list.
Cell *peopleCell(const char *listRole, const char *textRole)
{
    auto *c = new Cell;
    GtkWidget *l = linkLabel("", {"dim-label"}, 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_margin_start(l, sp::s);
    gtk_widget_set_margin_end(l, sp::s);
    gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
    c->root = l;
    const std::string lr = listRole, tr = textRole;
    c->bind = [l, lr, tr](JsonObject *row, guint) {
        JsonArray *arr = jarr(row, lr.c_str());
        std::string markup;
        for (guint i = 0; i < jlen(arr); ++i) {
            JsonObject *p = jat(arr, i);
            const std::string name = jstr(p, "name"), key = jstr(p, "key");
            markup += (markup.empty() ? "" : " / ") + (key.empty() ? esc(name) : "<a href=\"" + esc(href("artist", key)) + "\">" + esc(name) + "</a>");
        }
        linkLabelSet(l, markup.empty() ? esc(jstr(row, tr.c_str())) : markup);
    };
    return c;
}

Cell *artistsCell() { return peopleCell("artists", "artist"); }

Cell *linkCell(std::string keyRole, std::string textRole, std::string kind)
{
    auto *c = new Cell;
    GtkWidget *l = linkLabel("", {"dim-label"}, 0.0f);
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_margin_start(l, sp::s);
    gtk_widget_set_margin_end(l, sp::s);
    gtk_widget_set_margin_top(l, sp::m);
    gtk_widget_set_margin_bottom(l, sp::m);
    gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
    c->root = l;
    c->bind = [l, keyRole, textRole, kind](JsonObject *row, guint) {
        const std::string t = jstr(row, textRole.c_str()), k = jstr(row, keyRole.c_str());
        linkLabelSet(l, t.empty() ? std::string() : k.empty() ? esc(t) : "<a href=\"" + esc(href(kind, k)) + "\">" + esc(t) + "</a>");
    };
    return c;
}

// Cover (or the bars while it plays) and the title.
// firstOnly: History marks only its newest play of the playing track (the one that is on).
// The per-column filter of a table column (browserViews[page].columns), "" when the column has none.
std::string columnFilterKey(const std::string &page, const std::string &col)
{
    static const std::map<std::string, std::string> tracks{{"title", "title"}, {"album", "album"}, {"artist", "albumArtist"},
                                                           {"artists", "artist"}, {"composer", "composer"}, {"path", "path"}};
    static const std::map<std::string, std::string> works{{"title", "title"}, {"composer", "composer"}, {"period", "period"},
                                                          {"form", "form"}, {"instrumentation", "instrumentation"}};
    const auto &m = page == "tracks" ? tracks : works;
    if (page != "tracks" && page != "works")
        return {};
    auto it = m.find(col);
    return it == m.end() ? std::string() : it->second;
}

// popup_spreadsheet_filter: one input ("Filter"), applied as it is typed; an empty one clears the column's filter.
void columnFilterDialog(const std::string &page, const std::string &key)
{
    JsonObject *view = jobj(S().propObj("browserViews"), page.c_str());
    AdwDialog *d = adw_alert_dialog_new("Filter", nullptr);
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Filter");
    gtk_editable_set_text(GTK_EDITABLE(entry), jstr(jobj(view, "columns"), key.c_str()).c_str());
    gtk_widget_set_name(entry, "column-filter");
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), entry);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "close", "Close");
    auto send = [page, key, entry] {
        JsonObject *v = jobj(S().propObj("browserViews"), page.c_str());
        J cols(jobj(v, "columns") ? jobj(v, "columns") : json_object_new());
        cols.set(key.c_str(), std::string(gtk_editable_get_text(GTK_EDITABLE(entry))));
        J next(v ? v : json_object_new());
        next.set("columns", cols);
        S().call("browserView", J{{"page", page}, {"view", next}});
    };
    on(entry, "search-changed", send);
    on(entry, "activate", [d] { adw_dialog_close(d); });
    app().present(d);
    gtk_widget_grab_focus(entry);
}

// Roon's red marks after a track title: "Unavailable" (not playable), "Corrupt", " Live".
std::string rowTags(JsonObject *row)
{
    std::string out;
    auto tag = [&out](const char *t) { out += std::string("  <span foreground=\"#e01b24\" size=\"small\" weight=\"bold\">") + t + "</span>"; };
    if (jhas(row, "available") && !jbool(row, "available"))
        tag("Unavailable");
    if (jbool(row, "corrupt"))
        tag("Corrupt");
    if (jbool(row, "isLive"))
        tag("Live");
    return out;
}

// History's "Played" cell: Roon's relative time of the play (format_date_time).
Cell *playedCell()
{
    auto *c = new Cell;
    GtkWidget *l = cellLabel(0.0f, true);
    c->root = l;
    c->bind = [l](JsonObject *row, guint) {
        const std::string rel = relativeTime(jstr(row, "playedAt"));
        gtk_label_set_text(GTK_LABEL(l), (rel.empty() ? jstr(row, "trailing") : rel).c_str());
    };
    return c;
}

// My Tracks' heart: favorite or ban per row (set_favorite:common-track-browser).
Cell *heartCell()
{
    auto *c = new Cell;
    auto *oid = new std::string;
    GtkWidget *h = heartButton(false, [oid](bool on) { S().call("trackAction", J{{"oid", *oid}, {"action", on ? "favorite" : "unfavorite"}}); }, true);
    g_object_set_data_full(G_OBJECT(h), "oid", oid, +[](gpointer p) { delete static_cast<std::string *>(p); });
    gtk_widget_set_halign(h, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(h, GTK_ALIGN_CENTER);
    c->root = h;
    c->bind = [h, oid](JsonObject *row, guint) {
        *oid = jstr(row, "oid");
        heartSet(h, jbool(row, "favorite"));
    };
    return c;
}

// My Tracks' source: "Local" or the service the track streams from.
Cell *sourceCell()
{
    auto *c = new Cell;
    GtkWidget *l = cellLabel(0.0f, true);
    c->root = l;
    c->bind = [l](JsonObject *row, guint) {
        const std::string svc = jstr(row, "service");
        gtk_label_set_text(GTK_LABEL(l), svc.empty() ? "Local" : svc.c_str());
        gtk_widget_set_tooltip_text(l, svc.empty() ? "Local" : ("Streaming from " + svc).c_str());
    };
    return c;
}

Cell *titleCell(const char *placeholder, bool firstOnly = false)
{
    auto *c = new Cell;
    GtkWidget *box = hbox(sp::m);
    gtk_widget_set_margin_start(box, sp::s);
    gtk_widget_set_margin_end(box, sp::s);
    gtk_widget_set_margin_top(box, sp::s);
    gtk_widget_set_margin_bottom(box, sp::s);
    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *art = cover("", 40, CoverShape::Square, placeholder);
    gtk_overlay_set_child(GTK_OVERLAY(ov), art);
    GtkWidget *scrim = gtk_center_box_new();
    gtk_widget_add_css_class(scrim, "cover-playing");
    GtkWidget *bars = nowPlayingBars();
    gtk_widget_add_css_class(bars, "on-cover");
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(scrim), bars);
    gtk_widget_set_can_target(scrim, FALSE);
    gtk_widget_set_visible(scrim, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
    gtk_widget_set_valign(ov, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), ov);
    GtkWidget *t = label("");
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_lines(GTK_LABEL(t), 2);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD);
    gtk_widget_set_hexpand(t, TRUE);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), t);
    c->root = box;
    auto *key = new std::string;
    auto *first = new bool(true);
    g_object_set_data_full(G_OBJECT(box), "track-key", key, +[](gpointer p) { delete static_cast<std::string *>(p); });
    g_object_set_data_full(G_OBJECT(box), "first", first, +[](gpointer p) { delete static_cast<bool *>(p); });
    GtkWidget *icons = hbox(sp::toolbar);
    gtk_widget_set_valign(icons, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(box), icons);
    c->bind = [art, scrim, t, key, first, firstOnly, icons](JsonObject *row, guint pos) {
        gtk_label_set_markup(GTK_LABEL(t), (esc(jstr(row, "title")) + rowTags(row)).c_str());
        clearChildren(icons);   // Roon's inline marks: LRC lyrics, lyrics, Listen Later
        auto mark = [icons](const char *icon, const char *tip) {
            GtkWidget *im = gtk_image_new_from_icon_name(icon);
            gtk_widget_add_css_class(im, "dim-label");
            gtk_image_set_pixel_size(GTK_IMAGE(im), 14);
            gtk_widget_set_tooltip_text(im, tip);
            gtk_box_append(GTK_BOX(icons), im);
        };
        if (jbool(row, "hasLrc"))
            mark("loom-lyrics-symbolic", "Synced lyrics");
        else if (jbool(row, "hasLyrics"))
            mark("loom-lyrics-symbolic", "Lyrics");
        if (jbool(row, "listenLater"))
            mark("alarm-symbolic", "Listen Later");
        coverSetKey(art, jstr(row, "image"));
        *key = jstr(row, "trackKey");
        *first = !firstOnly || pos == 0;
        gtk_widget_set_visible(scrim, *first && isNowPlaying(*key));
    };
    c->refresh = [scrim, key, first] { gtk_widget_set_visible(scrim, *first && isNowPlaying(*key)); };
    return c;
}

Cell *moreCell(Table *t)
{
    auto *c = new Cell;
    GtkWidget *b = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
    // Not a Tab stop per row (a table of thousands would take thousands of Tabs to leave): Menu or Shift+F10 on a row opens it.
    gtk_widget_set_focusable(b, FALSE);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    c->root = b;
    auto *row = new J;
    g_object_set_data_full(G_OBJECT(b), "row", row, +[](gpointer p) { delete static_cast<J *>(p); });
    onClick(b, [b, row, t] {
        if (row->obj() && t->spec.more)
            t->spec.more(b, row->obj());
    });
    c->bind = [row, b](JsonObject *r, guint) {
        *row = r ? J(r) : J();
        gtk_widget_set_visible(b, r && !jstr(r, "oid").empty());
    };
    return c;
}

// --- the table -------------------------------------------------------------------------------
std::vector<std::string> visibleIds(const Table &t)
{
    bool found = false;
    std::vector<std::string> v = t.spec.stateKey.empty() ? std::vector<std::string>() : stateList("tables", t.spec.stateKey.c_str(), &found);
    if (found)
        return v;
    v.clear();
    for (const ColDef &c : t.spec.cols)
        if (c.defaultOn)
            v.push_back(c.id);
    return v;
}

void applyVisible(Table *t)
{
    const auto ids = visibleIds(*t);
    for (const ColDef &c : t->spec.cols) {
        const bool on = c.id == "more" || std::find(ids.begin(), ids.end(), c.id) != ids.end();
        GtkColumnViewColumn *col = t->byId[c.id];
        if (on && !t->shown.count(col)) {
            guint pos = 0;
            for (GtkColumnViewColumn *o : t->order) {
                if (o == col)
                    break;
                pos += t->shown.count(o) > 0;
            }
            gtk_column_view_insert_column(GTK_COLUMN_VIEW(t->view), pos, col);
            t->shown.insert(col);
        } else if (!on && t->shown.count(col)) {
            gtk_column_view_remove_column(GTK_COLUMN_VIEW(t->view), col);
            t->shown.erase(col);
        }
        t->actions.setToggle(("c_" + c.id).c_str(), on);
    }
}

// The header arrow follows the Core's sort (sorts[page]); the column that sorts can't be hidden.
void syncSort(Table *t)
{
    JsonObject *cur = jobj(S().propObj("sorts"), t->spec.page.c_str());
    const std::string key = jstr(cur, "key");
    const bool asc = jbool(cur, "asc", true);
    t->syncing = true;
    GtkColumnViewColumn *col = nullptr;
    for (const ColDef &c : t->spec.cols) {
        const bool isSort = !c.sort.empty() && c.sort == key;
        if (isSort)
            col = t->shown.count(t->byId[c.id]) ? t->byId[c.id] : nullptr;
        t->actions.setEnabled(("c_" + c.id).c_str(), !isSort);
    }
    gtk_column_view_sort_by_column(GTK_COLUMN_VIEW(t->view), col, asc ? GTK_SORT_ASCENDING : GTK_SORT_DESCENDING);
    t->syncing = false;
}

GtkWidget *makeTable(const TableSpec &spec, GtkWidget **chooser)
{
    auto *t = new Table;
    t->spec = spec;
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list(spec.modelId, spec.sectionRole)))));
    GtkWidget *view = gtk_column_view_new(nullptr);
    t->view = view;
    addClasses(view, {"lib-table", "data-table"});
    gtk_widget_set_name(view, "lib-table-view");
    gtk_column_view_set_single_click_activate(GTK_COLUMN_VIEW(view), TRUE);
    gtk_column_view_set_show_row_separators(GTK_COLUMN_VIEW(view), TRUE);
    gtk_column_view_set_reorderable(GTK_COLUMN_VIEW(view), FALSE);
    g_object_set_data_full(G_OBJECT(view), "lib-table", t, +[](gpointer p) { delete static_cast<Table *>(p); });

    struct ColCtx {
        Table *t;
        size_t index;
    };
    auto *ctxs = new std::vector<std::unique_ptr<ColCtx>>;
    g_object_set_data_full(G_OBJECT(view), "lib-ctx", ctxs, +[](gpointer p) { delete static_cast<std::vector<std::unique_ptr<ColCtx>> *>(p); });

    for (ColDef &c : t->spec.cols)
        if (c.id == "more")
            c.make = [t] { return moreCell(t); };
    for (size_t i = 0; i < t->spec.cols.size(); ++i) {
        ctxs->push_back(std::make_unique<ColCtx>(ColCtx{t, i}));
        GtkListItemFactory *f = gtk_signal_list_item_factory_new();
        g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
            auto *cc = static_cast<ColCtx *>(ud);
            Cell *c = cc->t->spec.cols[cc->index].make();
            g_object_set_data_full(G_OBJECT(c->root), "lib-cell", c, +[](gpointer p) { delete static_cast<Cell *>(p); });
            g_object_set_data(G_OBJECT(c->root), "lib-owner", cc->t);
            gtk_widget_set_name(c->root, "table-cell");
            if (cc->t->spec.more) {
                // right-click / long-press anywhere on the row: the same menu its ⋯ opens, at the pointer
                GtkWidget *w = c->root;
                const Table *tb = cc->t;
                onContextMenu(w, [w, tb](double x, double y) {
                    auto *lr = static_cast<LoomRow *>(g_object_get_data(G_OBJECT(w), "ctx-loomrow"));
                    JsonObject *o = lr ? loom_row_get(lr) : nullptr;
                    if (o && !jstr(o, "oid").empty())
                        atPointer(w, x, y, [&] { tb->spec.more(w, o); });
                });
            }
            GtkWidget *child = c->root;
            if (cc->index == 0 && cc->t->spec.sel) {
                // the first column leads with the check box of selection mode (hidden until it is on)
                GtkWidget *wrap = hbox(0);
                GtkWidget *check = gtk_check_button_new();
                gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
                gtk_widget_set_margin_start(check, sp::m);
                gtk_widget_set_name(check, "row-check");
                gtk_widget_set_visible(check, cc->t->spec.sel->on());
                g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
                auto *id = new std::string;
                g_object_set_data_full(G_OBJECT(wrap), "sel-id", id, +[](gpointer p) { delete static_cast<std::string *>(p); });
                g_object_set_data(G_OBJECT(wrap), "sel-check", check);
                cc->t->spec.sel->attach(check, [id] { return *id; });
                gtk_widget_set_hexpand(c->root, TRUE);
                gtk_box_append(GTK_BOX(wrap), check);
                gtk_box_append(GTK_BOX(wrap), c->root);
                g_object_set_data(G_OBJECT(wrap), "lib-cell", c);   // owned by c->root
                g_object_set_data(G_OBJECT(wrap), "lib-owner", cc->t);
                child = wrap;
            }
            gtk_list_item_set_child(GTK_LIST_ITEM(obj), child);
        }), ctxs->back().get());
        g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *w = gtk_list_item_get_child(GTK_LIST_ITEM(obj));
            auto *c = static_cast<Cell *>(g_object_get_data(G_OBJECT(w), "lib-cell"));
            auto *owner = static_cast<Table *>(g_object_get_data(G_OBJECT(w), "lib-owner"));
            if (!c)
                return;
            owner->live.insert(c);
            g_object_set_data_full(G_OBJECT(c->root), "ctx-loomrow", g_object_ref(gtk_list_item_get_item(GTK_LIST_ITEM(obj))), g_object_unref);
            if (c->bind)
                c->bind(loom_row_get(LOOM_ROW(gtk_list_item_get_item(GTK_LIST_ITEM(obj)))), gtk_list_item_get_position(GTK_LIST_ITEM(obj)));
            if (auto *id = static_cast<std::string *>(g_object_get_data(G_OBJECT(w), "sel-id"))) {
                // selection mode: the first column carries the row's check box
                *id = jstr(loom_row_get(LOOM_ROW(gtk_list_item_get_item(GTK_LIST_ITEM(obj)))), owner->spec.selectRole.c_str());
                auto *check = GTK_WIDGET(g_object_get_data(G_OBJECT(w), "sel-check"));
                gtk_widget_set_sensitive(check, !id->empty());
                gtk_check_button_set_active(GTK_CHECK_BUTTON(check), owner->spec.sel->selected(*id));
            }
        }), nullptr);
        auto drop = cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *w = gtk_list_item_get_child(GTK_LIST_ITEM(obj));
            if (!w)
                return;
            auto *c = static_cast<Cell *>(g_object_get_data(G_OBJECT(w), "lib-cell"));
            auto *owner = static_cast<Table *>(g_object_get_data(G_OBJECT(w), "lib-owner"));
            if (c && owner)
                owner->live.erase(c);
        });
        g_signal_connect(f, "unbind", drop, nullptr);
        g_signal_connect(f, "teardown", drop, nullptr);
        const ColDef &def = t->spec.cols[i];
        GtkColumnViewColumn *col = gtk_column_view_column_new(def.title.c_str(), f);
        const std::string widthKey = t->spec.stateKey + "." + def.id;
        const int saved = t->spec.stateKey.empty() ? 0 : g_key_file_get_integer(app().state, "tableWidths", widthKey.c_str(), nullptr);
        if (saved > 0)
            gtk_column_view_column_set_fixed_width(col, saved);
        else if (def.width > 0)
            gtk_column_view_column_set_fixed_width(col, def.width);
        if (def.id != "more" && !t->spec.stateKey.empty()) {
            gtk_column_view_column_set_resizable(col, TRUE);
            g_signal_connect_data(col, "notify::fixed-width", cb(+[](GtkColumnViewColumn *c, GParamSpec *, gpointer key) {
                const int w = gtk_column_view_column_get_fixed_width(c);
                if (w > 0) {
                    g_key_file_set_integer(app().state, "tableWidths", static_cast<const char *>(key), w);
                    app().saveState();
                }
            }), g_strdup(widthKey.c_str()), +[](gpointer p, GClosure *) { g_free(p); }, GConnectFlags(0));
        }
        // LB-56 / LB-67: Roon's per-column text filters (popup_spreadsheet_filter), from the header's menu
        if (const std::string fkey = columnFilterKey(t->spec.page, def.id); !fkey.empty()) {
            GMenu *hm = g_menu_new();
            GMenuItem *it = g_menu_item_new("Filter", nullptr);
            g_menu_item_set_action_and_target_value(it, "tbl.filter", g_variant_new_string(fkey.c_str()));
            g_menu_append_item(hm, it);
            g_object_unref(it);
            gtk_column_view_column_set_header_menu(col, G_MENU_MODEL(hm));
            g_object_unref(hm);
        }
        gtk_column_view_column_set_expand(col, def.expand);
        if (!def.sort.empty()) {
            GtkSorter *none = GTK_SORTER(gtk_custom_sorter_new(sortNothing, nullptr, nullptr));
            gtk_column_view_column_set_sorter(col, none);
            g_object_unref(none);
        }
        gtk_column_view_append_column(GTK_COLUMN_VIEW(view), col);
        t->byId[def.id] = col;
        t->order.push_back(col);   // the Table keeps this reference
        t->shown.insert(col);
    }

    if (!spec.sectionRole.empty()) {
        GtkListItemFactory *hf = gtk_signal_list_item_factory_new();
        g_signal_connect(hf, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *l = label("", {"heading"});
            setMargins(l, sp::s, sp::s, sp::s, sp::m);
            gtk_list_header_set_child(GTK_LIST_HEADER(obj), l);
        }), nullptr);
        g_signal_connect(hf, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
            auto *t = static_cast<Table *>(ud);
            auto *h = GTK_LIST_HEADER(obj);
            gtk_label_set_text(GTK_LABEL(gtk_list_header_get_child(h)),
                               jstr(loom_row_get(LOOM_ROW(gtk_list_header_get_item(h))), t->spec.sectionRole.c_str()).c_str());

        }), t);
        gtk_column_view_set_header_factory(GTK_COLUMN_VIEW(view), hf);
        g_object_unref(hf);
    }
    gtk_column_view_set_model(GTK_COLUMN_VIEW(view), sel);
    g_object_unref(sel);
    if (!t->spec.page.empty()) {
        GSimpleActionGroup *group = g_simple_action_group_new();
        GSimpleAction *fa = g_simple_action_new("filter", G_VARIANT_TYPE_STRING);
        g_signal_connect_data(fa, "activate", cb(+[](GSimpleAction *, GVariant *v, gpointer page) {
            columnFilterDialog(static_cast<const char *>(page), g_variant_get_string(v, nullptr));
        }), g_strdup(t->spec.page.c_str()), +[](gpointer p, GClosure *) { g_free(p); }, GConnectFlags(0));
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(fa));
        g_object_unref(fa);
        gtk_widget_insert_action_group(view, "tbl", G_ACTION_GROUP(group));
        g_object_unref(group);
        // the headers say which columns filter now
        S().watch(view, "browserViews", [t] {
            JsonObject *cols = jobj(jobj(S().propObj("browserViews"), t->spec.page.c_str()), "columns");
            for (const ColDef &d : t->spec.cols) {
                const std::string fk = columnFilterKey(t->spec.page, d.id);
                auto it = t->byId.find(d.id);
                if (fk.empty() || it == t->byId.end())
                    continue;
                const std::string val = jstr(cols, fk.c_str());
                gtk_column_view_column_set_title(it->second, (val.empty() ? d.title : d.title + ": " + val).c_str());
            }
        });
    }

    {
        GtkEventController *keys = gtk_event_controller_key_new();
        g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint keyval, guint, GdkModifierType state, gpointer ud) -> gboolean {
            if (keyval != GDK_KEY_Menu && !(keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK)))
                return FALSE;
            auto *view = GTK_WIDGET(ud);
            Table *t = tableOf(view);
            GtkWidget *f = gtk_root_get_focus(gtk_widget_get_root(view));
            GtkWidget *rowW = f ? gtk_widget_get_ancestor(f, g_type_from_name("GtkColumnViewRowWidget")) : nullptr;
            if (!t || !rowW || !t->spec.more)
                return FALSE;
            std::function<J *(GtkWidget *)> find = [&find](GtkWidget *w) -> J * {
                if (auto *j = static_cast<J *>(g_object_get_data(G_OBJECT(w), "row")))
                    return j;
                for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                    if (J *j = find(c))
                        return j;
                return nullptr;
            };
            if (J *row = find(rowW); row && row->obj()) {
                t->spec.more(rowW, row->obj());
                return TRUE;
            }
            return FALSE;
        }), view);
        gtk_widget_add_controller(view, keys);
    }
    gtk_column_view_set_tab_behavior(GTK_COLUMN_VIEW(view), GTK_LIST_TAB_ITEM);   // GTK's list convention: Tab enters and leaves the rows, arrows move between them
    g_signal_connect(view, "activate", cb(+[](GtkColumnView *v, guint pos, gpointer) {
        Table *t = tableOf(GTK_WIDGET(v));
        if (!t || !t->spec.activate)
            return;
        if (JsonObject *row = S().model(t->spec.modelId)->row(int(pos))) {
            if (t->spec.sel && t->spec.sel->ctrlClick(jstr(row, t->spec.selectRole.c_str())))
                return;
            if (t->spec.sel && t->spec.sel->on())
                t->spec.sel->toggle(jstr(row, t->spec.selectRole.c_str()));
            else
                t->spec.activate(row);
        }
    }), nullptr);

    // A header click: the Core decides (it flips the direction of the sorted column).
    if (!spec.page.empty()) {
        GtkSorter *sorter = gtk_column_view_get_sorter(GTK_COLUMN_VIEW(view));
        g_signal_connect(sorter, "changed", cb(+[](GtkSorter *s, GtkSorterChange, gpointer ud) {
            auto *t = static_cast<Table *>(ud);
            if (t->syncing)
                return;
            GtkColumnViewColumn *col = gtk_column_view_sorter_get_primary_sort_column(GTK_COLUMN_VIEW_SORTER(s));
            if (!col)
                return;
            for (const ColDef &c : t->spec.cols)
                if (t->byId[c.id] == col && !c.sort.empty()) {
                    S().call("chooseSort", J{{"page", t->spec.page}, {"key", c.sort}});
                    return;
                }
        }), t);
        S().watch(view, "sorts", [t] { syncSort(t); });
    }
    S().watch(view, "nowPlayingInfo", [t] {
        for (Cell *c : std::set<Cell *>(t->live))
            if (c->refresh)
                c->refresh();
    }, false);

    // The column chooser: toggles for every column, Restore defaults.
    if (!spec.stateKey.empty() && chooser) {
        Actions &a = t->actions;
        GMenu *menu = g_menu_new();
        GMenu *cols = g_menu_new();
        for (const ColDef &c : t->spec.cols) {
            if (c.id == "more" || c.id == "sel")
                continue;
            const std::string name = "c_" + c.id;
            const std::string id = c.id;
            a.toggle(name.c_str(), true, [t, id](bool on) {
                auto ids = visibleIds(*t);
                ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
                if (on) {
                    // keep the table's own order
                    std::vector<std::string> ordered;
                    for (const ColDef &d : t->spec.cols)
                        if (d.id == id || std::find(ids.begin(), ids.end(), d.id) != ids.end())
                            ordered.push_back(d.id);
                    ids = ordered;
                }
                stateSetList("tables", t->spec.stateKey.c_str(), ids);
                applyVisible(t);
            });
            menuItem(cols, c.title, "cols." + name);
        }
        a.add("reset", [t] {
            g_key_file_remove_key(app().state, "tables", t->spec.stateKey.c_str(), nullptr);
            app().saveState();
            applyVisible(t);
        });
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(cols));
        GMenu *reset = g_menu_new();
        menuItem(reset, "Restore defaults", "cols.reset");
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(reset));
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-dual-symbolic");
        gtk_widget_set_tooltip_text(mb, "Choose columns");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
        a.install(mb, "cols");
        g_object_unref(menu);
        g_object_unref(cols);
        g_object_unref(reset);
        *chooser = mb;
        applyVisible(t);
    }
    if (!spec.page.empty())
        syncSort(t);
    return view;
}

// --- the phone list --------------------------------------------------------------------------
struct NCell {
    GtkWidget *scrim, *art, *title, *sub, *trail, *more, *check = nullptr;
    std::string id;
    JsonObject *row = nullptr;
    std::string trackKey;
    bool first = true;
};
struct NarrowCtx {
    const TableSpec *spec;
};

GtkWidget *narrowList(const TableSpec &spec)
{
    auto *ctx = new NarrowCtx{&spec};
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *ctx = static_cast<NarrowCtx *>(ud);
        auto *n = new NCell;
        GtkWidget *box = hbox(sp::m);
        setMargins(box, sp::s, sp::s, sp::s, sp::s);   // with the row's own 6 (style.cpp: narrow-table) the row's content sits on the gutter
        if (ctx->spec->sel) {
            n->check = gtk_check_button_new();
            gtk_widget_set_valign(n->check, GTK_ALIGN_CENTER);
            gtk_widget_set_visible(n->check, ctx->spec->sel->on());
            g_object_set_data(G_OBJECT(n->check), "sel-follows-mode", GINT_TO_POINTER(1));
            gtk_box_append(GTK_BOX(box), n->check);
            ctx->spec->sel->attach(n->check, [n] { return n->id; });
        }
        GtkWidget *ov = gtk_overlay_new();
        n->art = cover("", 48, CoverShape::Square, ctx->spec->placeholder.c_str());
        gtk_overlay_set_child(GTK_OVERLAY(ov), n->art);
        n->scrim = gtk_center_box_new();
        gtk_widget_add_css_class(n->scrim, "cover-playing");
        GtkWidget *bars = nowPlayingBars();
        gtk_widget_add_css_class(bars, "on-cover");
        gtk_center_box_set_center_widget(GTK_CENTER_BOX(n->scrim), bars);
        gtk_widget_set_can_target(n->scrim, FALSE);
        gtk_widget_set_visible(n->scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), n->scrim);
        gtk_widget_set_valign(ov, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(box), ov);
        GtkWidget *col = vbox(sp::xs);
        gtk_widget_set_hexpand(col, TRUE);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        n->title = label("");
        n->sub = label("", {"dim-label", "caption"});
        for (GtkWidget *l : {n->title, n->sub}) {
            gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
            gtk_box_append(GTK_BOX(col), l);
        }
        gtk_box_append(GTK_BOX(box), col);
        n->trail = label("", {"dim-label", "numeric", "caption"}, 1.0f);
        gtk_box_append(GTK_BOX(box), n->trail);
        n->more = nullptr;
        if (ctx->spec->more) {
            n->more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
            gtk_widget_set_valign(n->more, GTK_ALIGN_CENTER);
            onClick(n->more, [n, ctx] {
                if (n->row)
                    ctx->spec->more(n->more, n->row);
            });
            gtk_box_append(GTK_BOX(box), n->more);
        }
        if (ctx->spec->more)
            onContextMenu(box, [box, n, ctx](double x, double y) {
                if (n->row && !jstr(n->row, "oid").empty())
                    atPointer(box, x, y, [&] { ctx->spec->more(box, n->row); });
            });
        S().watch(box, "nowPlayingInfo", [n] { gtk_widget_set_visible(n->scrim, n->first && isNowPlaying(n->trackKey)); }, false);
        g_object_set_data_full(G_OBJECT(box), "ncell", n, +[](gpointer p) { delete static_cast<NCell *>(p); });
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), box);
    }), ctx);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *ctx = static_cast<NarrowCtx *>(ud);
        auto *item = GTK_LIST_ITEM(obj);
        auto *n = static_cast<NCell *>(g_object_get_data(G_OBJECT(gtk_list_item_get_child(item)), "ncell"));
        JsonObject *o = loom_row_get(LOOM_ROW(gtk_list_item_get_item(item)));
        n->row = o;
        n->trackKey = jstr(o, "trackKey");
        if (n->check) {
            n->id = jstr(o, ctx->spec->selectRole.c_str());
            gtk_widget_set_sensitive(n->check, !n->id.empty());
            gtk_widget_set_visible(n->check, ctx->spec->sel->on());
            gtk_check_button_set_active(GTK_CHECK_BUTTON(n->check), ctx->spec->sel->selected(n->id));
        }
        n->first = ctx->spec->sectionRole.empty() || gtk_list_item_get_position(item) == 0;
        gtk_label_set_text(GTK_LABEL(n->title), jstr(o, "title").c_str());
        const std::string sub = ctx->spec->narrowSub ? ctx->spec->narrowSub(o) : std::string();
        gtk_label_set_text(GTK_LABEL(n->sub), sub.c_str());
        gtk_widget_set_visible(n->sub, !sub.empty());
        gtk_label_set_text(GTK_LABEL(n->trail), ctx->spec->narrowTrail.empty() ? "" : jstr(o, ctx->spec->narrowTrail.c_str()).c_str());
        coverSetKey(n->art, jstr(o, "image"));
        gtk_widget_set_visible(n->scrim, n->first && isNowPlaying(n->trackKey));
        if (n->more)
            gtk_widget_set_visible(n->more, o && !jstr(o, "oid").empty());
    }), ctx);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list(spec.modelId, spec.sectionRole)))));
    GtkWidget *lv = gtk_list_view_new(sel, f);
    addClasses(lv, {"navigation-sidebar", "narrow-table"});
    gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(lv), TRUE);
    if (!spec.sectionRole.empty()) {
        GtkListItemFactory *hf = gtk_signal_list_item_factory_new();
        g_signal_connect(hf, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
            GtkWidget *l = label("", {"heading"});
            setMargins(l, sp::l, sp::s, sp::s, sp::m);
            gtk_list_header_set_child(GTK_LIST_HEADER(obj), l);
        }), nullptr);
        g_signal_connect(hf, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
            auto *ctx = static_cast<NarrowCtx *>(ud);
            auto *h = GTK_LIST_HEADER(obj);
            gtk_label_set_text(GTK_LABEL(gtk_list_header_get_child(h)),
                               jstr(loom_row_get(LOOM_ROW(gtk_list_header_get_item(h))), ctx->spec->sectionRole.c_str()).c_str());
        }), ctx);
        gtk_list_view_set_header_factory(GTK_LIST_VIEW(lv), hf);
        g_object_unref(hf);
    }
    g_signal_connect(lv, "activate", cb(+[](GtkListView *, guint pos, gpointer ud) {
        auto *ctx = static_cast<NarrowCtx *>(ud);
        if (JsonObject *o = S().model(ctx->spec->modelId)->row(int(pos))) {
            if (ctx->spec->sel && ctx->spec->sel->ctrlClick(jstr(o, ctx->spec->selectRole.c_str())))
                return;
            if (ctx->spec->sel && ctx->spec->sel->on())
                ctx->spec->sel->toggle(jstr(o, ctx->spec->selectRole.c_str()));
            else if (ctx->spec->activate)
                ctx->spec->activate(o);
        }
    }), ctx);
    g_object_set_data_full(G_OBJECT(lv), "nctx", ctx, +[](gpointer p) { delete static_cast<NarrowCtx *>(p); });
    return lv;
}

// GTK opens a sectioned list scrolled to its first item, which hides the first section's header
// above the viewport. While the list settles (its first two seconds) keep it at the very top.
void showFirstHeader(GtkWidget *sw)
{
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw));
    auto *born = new gint64(g_get_monotonic_time());
    g_object_set_data_full(G_OBJECT(adj), "born", born, +[](gpointer p) { delete static_cast<gint64 *>(p); });
    // The two seconds count from when the list is on screen.
    g_signal_connect(sw, "map", cb(+[](GtkWidget *w, gpointer) {
        GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
        if (auto *t = static_cast<gint64 *>(g_object_get_data(G_OBJECT(a), "born")))
            *t = g_get_monotonic_time();
        // The list may have laid out before it was shown: look again as it settles.
        for (guint ms : {60u, 300u, 800u, 1600u})
            g_timeout_add(ms, +[](gpointer d) -> gboolean {
                auto *adj = GTK_ADJUSTMENT(d);
                if (gtk_adjustment_get_value(adj) > 0 && gtk_adjustment_get_value(adj) < 120)
                    gtk_adjustment_set_value(adj, 0);
                g_object_unref(adj);
                return G_SOURCE_REMOVE;
            }, g_object_ref(a));
    }), nullptr);
    g_signal_connect(adj, "changed", cb(+[](GtkAdjustment *a, gpointer) {
        auto *t = static_cast<gint64 *>(g_object_get_data(G_OBJECT(a), "born"));
        if (t && g_get_monotonic_time() - *t < 3000000 && gtk_adjustment_get_value(a) > 0 && gtk_adjustment_get_value(a) < 120)
            gtk_adjustment_set_value(a, 0);
    }), nullptr);
}

GtkWidget *scrollerFor(GtkWidget *child, int maxSize)
{
    GtkWidget *clamp = adw_clamp_scrollable_new();
    adw_clamp_scrollable_set_maximum_size(ADW_CLAMP_SCROLLABLE(clamp), maxSize);
    adw_clamp_scrollable_set_tightening_threshold(ADW_CLAMP_SCROLLABLE(clamp), maxSize);   // no tightening: the block fills the page column up to its maximum
    adw_clamp_scrollable_set_child(ADW_CLAMP_SCROLLABLE(clamp), child);
    gtk_widget_add_css_class(child, "page-block");   // the page gutter on both sides
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    return sw;
}

// The page: header (count, column chooser, sort on a phone), the table or the phone list, the
// empty state.
AdwNavigationPage *tablePage(const NavArgs &args, TableSpec spec)
{
    listsStyle();
    Page p = makePage(args, spec.title, {false, 0});
    if (!spec.selectRole.empty()) {
        spec.sel = std::make_shared<Selection>();
        if (spec.selectSetup)
            spec.selectSetup(*spec.sel);
    }
    auto *keep = new TableSpec(spec);   // the phone list points at it
    g_object_set_data_full(G_OBJECT(p.page), "spec", keep, +[](gpointer d) { delete static_cast<TableSpec *>(d); });
    if (keep->bar) {
        keep->bar->empty = keep->empty;
        adw_toolbar_view_add_top_bar(p.toolbar, focus::browserBar(p, *keep->bar));
    }
    GtkWidget *chooser = nullptr;
    GtkWidget *view = makeTable(*keep, &chooser);
    if (keep->sel)
        applyVisible(tableOf(view));   // the check column waits for select mode
    GtkWidget *wide = scrollerFor(view, 1400);
    GtkWidget *narrowView = narrowList(*keep);
    GtkWidget *narrowScroll = scrollerFor(narrowView, 900);
    if (!keep->sectionRole.empty()) {
        showFirstHeader(wide);
        showFirstHeader(narrowScroll);
    }
    GtkWidget *views = gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(views), FALSE);   // the hidden layout must not set the page's minimum width
    gtk_stack_set_vhomogeneous(GTK_STACK(views), FALSE);
    gtk_stack_add_named(GTK_STACK(views), wide, "wide");
    gtk_stack_add_named(GTK_STACK(views), narrowScroll, "narrow");
    gtk_widget_set_vexpand(views, TRUE);
    GtkWidget *stack = stateStack(views, keep->empty);
    p.setContent(stack, GTK_SCROLLED_WINDOW(wide));

    GtkWidget *sortBtn = nullptr;
    if (!keep->page.empty()) {
        // On a phone the header is full: the sort menu gets a row of its own under it.
        GtkWidget *row = hbox(sp::s);
        setMargins(row, 0, sp::m, 0, sp::m);
        gtk_box_append(GTK_BOX(row), label("Sort by", {"dim-label"}));
        gtk_box_append(GTK_BOX(row), sortButton(keep->page));
        adw_toolbar_view_add_top_bar(p.toolbar, row);
        sortBtn = row;
    }
    if (chooser)
        adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), chooser);
    if (keep->sel) {
        // Select mode: a toggle in the header, check boxes in the rows and Roon's selection bar at the bottom.
        Selection *sel = keep->sel.get();
        const std::string modelId2 = keep->modelId, role = keep->selectRole;
        sel->allIds = [modelId2, role] {
            std::vector<std::string> v;
            Model *m = S().model(modelId2);
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i))
                    v.push_back(jstr(r, role.c_str()));
            return v;
        };
        if (!sel->page.empty())
            sel->total = [modelId2] { return S().model(modelId2)->total; };
        auto *tbl = tableOf(view);
        sel->modeChanged = [tbl](bool on) {
            if (!tbl)
                return;
            applyVisible(tbl);
            // the first column carries the check box: give it room while selecting
            const ColDef &first = tbl->spec.cols.front();
            if (first.width > 0)
                gtk_column_view_column_set_fixed_width(tbl->byId[first.id], first.width + (on ? 34 : 0));
        };
        attachSelection(p, *sel, keep->selectTip.empty() ? "Select" : keep->selectTip.c_str());
    }
    p.onLayout(stack, [p, views, chooser, sortBtn, wide, narrowScroll](bool narrow) {
        gtk_stack_set_visible_child_name(GTK_STACK(views), narrow ? "narrow" : "wide");
        if (chooser)
            gtk_widget_set_visible(chooser, !narrow);
        if (sortBtn)
            gtk_widget_set_visible(sortBtn, narrow);
        attachScrollTop(p.overlay, GTK_SCROLLED_WINDOW(narrow ? narrowScroll : wide));
    });

    const std::string modelId = keep->modelId, title = keep->title, noun = keep->noun, viewPage = keep->page;
    auto update = [p, stack, modelId, title, noun, viewPage](const ModelChange &) {
        Model *m = S().model(modelId);
        stateSet(stack, m->count() > 0 ? "content" : (m->known && !m->loading) ? "empty" : "loading");
        const int n = std::max(m->total, m->count());
        const std::string word = n == 1 && noun.size() > 1 && noun.back() == 's' ? noun.substr(0, noun.size() - 1) : noun;
        // Roon: "N of M tracks" while a filter, the heart or Focus narrows the list (M: the library's count)
        JsonObject *v = jobj(S().propObj("browserViews"), viewPage.c_str());
        const bool narrowed = v && (!jstr(v, "filter").empty() || jbool(v, "favorites") || jlen(jarr(v, "focus")) > 0);
        const gint64 all = viewPage == "tracks" ? jint(jobj(S().propObj("home"), "stats"), "tracks", 0) : 0;
        const std::string shownTitle = viewPage == "works" && jbool(v, "classical") ? std::string("My Classical Compositions") : title;
        p.setTitle(shownTitle, !m->known ? "" : narrowed && all > n ? fmtThousands(n) + " of " + fmtThousands(all) + " " + noun : fmtThousands(n) + " " + word);
    };
    S().watch(stack, "browserViews", [update] { update({}); }, false);
    S().watchModel(stack, modelId, update);
    update({});
    if (keep->load)
        p.onShowing(keep->load);
    return p.page;
}

void play(JsonObject *r) { S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}}); }

std::string join2(const std::string &a, const std::string &b)
{
    return a.empty() ? b : b.empty() ? a : a + " · " + b;
}

} // namespace

AdwNavigationPage *pageTracks(const NavArgs &args)
{
    TableSpec s;
    s.title = "My Tracks";
    s.noun = "tracks";
    s.page = "tracks";
    s.modelId = "library:tracks";
    s.stateKey = "tracks";
    s.placeholder = "audio-x-generic-symbolic";
    // Roon's default columns (survey N5c); the others it lists need data the Core doesn't send.
    s.cols = {
        {"number", "Track number", "", 124, false, true,   /* the header says "Track number" whole */ [] { return textCell("number", true, true); }},
        {"title", "Track name", "title", 0, true, true, [] { return titleCell("audio-x-generic-symbolic"); }},
        {"length", "Length", "length", 84, false, true, [] { return textCell("length", true, true); }},
        {"artist", "Album artist", "album_artist", 0, true, true, [] { return textCell("subtitle"); }},
        {"album", "Album", "album", 0, true, true, [] { return linkCell("albumKey", "albumTitle", "album"); }},
        {"date", "Release date", "date", 110, false, true, [] { return textCell("date", true, true); }},
        {"artists", "Artist", "artist", 190, false, false, [] { return artistsCell(); }},
        // Roon's gear menu also offers these; off by default
        {"composer", "Composer", "composer", 190, false, false, [] { return peopleCell("composers", "composer"); }},
        {"added", "Date added", "added", 120, false, false, [] { return textCell("dateAdded", true, true); }},
        {"dr", "Dynamic range", "dynamic_range", 130, false, false, [] { return textCell("dynamicRange"); }},
        {"plays", "Plays", "plays", 80, false, false, [] { return textCell("plays", true, true); }},
        {"lastplayed", "Last played", "last_played", 130, false, false, [] { return textCell("lastPlayed", true, true); }},
        {"path", "Path", "path", 280, false, false, [] { return pathCell(); }},
        {"source", "Source", "", 90, false, true, [] { return sourceCell(); }},
        {"heart", "", "", 44, false, true, [] { return heartCell(); }},
    };
    s.cols.push_back({"more", "", "", 52, false, true, nullptr});
    s.activate = play;
    s.more = [](GtkWidget *a, JsonObject *r) { trackMenuFor(a, r, "tracks"); };
    s.narrowSub = [](JsonObject *r) { return join2(jstr(r, "subtitle"), jstr(r, "albumTitle")); };
    s.narrowTrail = "trailing";
    s.empty = statusPage("audio-x-generic-symbolic", "No tracks", "Tracks in your library show up here.");
    s.bar = focus::BarSpec{"tracks", "tracks", true, true, true, {}, nullptr, "Tracks in your library show up here."};
    s.load = [] { S().fetchRows("library:tracks", 0, 125); };
    // Roon's selection bar on My Tracks: count, Play, ⋯ (Select all = the whole query).
    s.selectRole = "oid";
    s.selectTip = "Select tracks";
    s.selectSetup = [](Selection &sel) {
        sel.surface = "tracks";
        sel.kind = "track";
        sel.page = "tracks";
        sel.context = "tracks";
        sel.singleHint = [](const std::string &id) {
            J h{{"context", "tracks"}};
            Model *m = S().model("library:tracks");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "oid") == id) {
                    h.set("title", jstr(r, "title")).set("subtitle", jstr(r, "subtitle")).set("image", jstr(r, "image"));
                    if (!jstr(r, "albumKey").empty())
                        h.set("albumKey", jstr(r, "albumKey"));
                }
            return h;
        };
    };
    return tablePage(args, std::move(s));
}

AdwNavigationPage *pageCompositions(const NavArgs &args)
{
    TableSpec s;
    s.title = "My Compositions";
    s.noun = "compositions";
    s.page = "works";
    s.modelId = "library:works";
    s.stateKey = "works";
    s.placeholder = "loom-composition-symbolic";
    s.cols = {
        {"title", "Composition", "title", 0, true, true, [] { return titleCell("loom-composition-symbolic"); }},
        {"composer", "Composer", "composer", 220, false, true, [] { return textCell("subtitle"); }},
        {"date", "Date", "date", 120, false, true, [] { return textCell("date", true, true); }},
        {"period", "Period", "period", 120, false, true, [] { return textCell("period"); }},
        {"form", "Form", "form", 150, false, true, [] { return textCell("form"); }},
        {"instrumentation", "Instrumentation", "instrumentation", 190, false, true, [] { return textCell("instrumentation"); }},
        {"recordings", "Recordings", "", 130, false, false, [] { return textCell("trailing"); }},
    };
    s.cols.push_back({"more", "", "", 52, false, true, nullptr});
    s.activate = [](JsonObject *r) { app().openWork(jstr(r, "key")); };
    s.more = [](GtkWidget *a, JsonObject *r) {
        openItemMenu(a, "work", jstr(r, "oid"), J{{"title", jstr(r, "title")}, {"subtitle", jstr(r, "subtitle")}, {"image", jstr(r, "image")}, {"context", "grid"}});
    };
    s.narrowSub = [](JsonObject *r) { return join2(jstr(r, "subtitle"), join2(jstr(r, "date"), join2(jstr(r, "period"), jstr(r, "form")))); };
    s.narrowTrail = "";
    s.empty = statusPage("loom-composition-symbolic", "No compositions", "Compositions in your library show up here.");
    // workbrowser_classical_toggle: "Show all compositions" / "Show Only classical compositions" (sic)
    GtkWidget *classical = gtk_button_new_with_label("Show Only classical compositions");
    addClasses(classical, {"flat"});
    gtk_widget_set_valign(classical, GTK_ALIGN_CENTER);
    gtk_widget_set_name(classical, "works-classical");
    onClick(classical, [] {
        JsonObject *v = jobj(S().propObj("browserViews"), "works");
        J next(v ? v : json_object_new());
        next.set("classical", !jbool(v, "classical"));
        S().call("browserView", J{{"page", "works"}, {"view", next}});
    });
    S().watch(classical, "browserViews", [classical] {
        gtk_button_set_label(GTK_BUTTON(classical), jbool(jobj(S().propObj("browserViews"), "works"), "classical") ? "Show all compositions" : "Show Only classical compositions");
    });
    s.bar = focus::BarSpec{"works", "compositions", true, true, true, {classical}, nullptr, "Compositions in your library show up here."};
    s.load = [] { S().fetchRows("library:works", 0, 125); };
    s.selectRole = "oid";
    s.selectTip = "Select compositions";
    s.selectSetup = [](Selection &sel) {
        sel.surface = "works";
        sel.kind = "work";
        sel.page = "works";
        sel.context = "grid";
        sel.singleHint = [](const std::string &id) {
            J h{{"context", "grid"}};
            Model *m = S().model("library:works");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "oid") == id)
                    h.set("title", jstr(r, "title")).set("subtitle", jstr(r, "subtitle")).set("image", jstr(r, "image"));
            return h;
        };
    };
    return tablePage(args, std::move(s));
}

AdwNavigationPage *pageHistory(const NavArgs &args)
{
    TableSpec s;
    s.title = "My History";
    s.noun = "plays";
    s.modelId = "library:history";
    s.placeholder = "audio-x-generic-symbolic";
    s.cols = {
        {"played", "Played", "", 130, false, true, [] { return playedCell(); }},
        {"title", "Track name", "", 0, true, true, [] { return titleCell("audio-x-generic-symbolic", true); }},
        {"pct", "", "", 120, false, true, [] { return textCell("playedText", true, true); }},
        {"artist", "Artist", "", 0, true, true, [] { return textCell("subtitle"); }},
        {"album", "Album/Show", "", 0, true, true, [] { return linkCell("albumKey", "albumTitle", "album"); }},
        {"source", "Source", "", 90, false, true, [] { return sourceCell(); }},
        {"heart", "", "", 44, false, true, [] { return heartCell(); }},
    };
    s.cols.push_back({"more", "", "", 52, false, true, nullptr});
    s.activate = play;
    s.more = [](GtkWidget *a, JsonObject *r) { trackMenuFor(a, r, "history"); };
    s.narrowSub = [](JsonObject *r) { return join2(jstr(r, "subtitle"), jstr(r, "albumTitle")); };
    s.narrowTrail = "trailing";
    s.empty = statusPage("document-open-recent-symbolic", "No plays yet", "What you listen to shows up here.");
    s.bar = focus::BarSpec{"history", "plays", false, false, false, {}, nullptr, "What you listen to shows up here."};
    s.load = [] { S().fetchRows("library:history", 0, 125); };
    // Roon's selection bar on History: count, Play, ⋯, Edit (the history editor). The selection is the plays (playOid); Play and ⋯ take their tracks.
    s.selectRole = "playOid";
    s.selectTip = "Select plays";
    s.selectSetup = [](Selection &sel) {
        sel.surface = "history";
        sel.kind = "track";
        sel.page = "history";
        sel.context = "tracks";
        sel.itemOid = [](const std::string &play) {
            Model *m = S().model("library:history");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "playOid") == play)
                    return jstr(r, "oid");
            return std::string();
        };
        sel.singleHint = [](const std::string &play) {
            J h{{"context", "tracks"}};
            Model *m = S().model("library:history");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "playOid") == play) {
                    h.set("title", jstr(r, "title")).set("subtitle", jstr(r, "subtitle")).set("image", jstr(r, "image"));
                    if (!jstr(r, "albumKey").empty())
                        h.set("albumKey", jstr(r, "albumKey"));
                }
            return h;
        };
        sel.onEdit = [](Selection &self) { openHistoryEditor(self); };
    };
    return tablePage(args, std::move(s));
}

} // namespace loom::gtk
