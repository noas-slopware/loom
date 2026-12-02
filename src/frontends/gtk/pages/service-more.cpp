// A shelf's MORE page (Roon's component_tidal_view_<albums|playlists|mixes|tracks|artists>): the
// TIDAL mark before the title and the whole list, fetched a page at a time as it scrolls. Albums,
// mixes and artists are a cover grid, playlists the wide cards three to a row, tracks a table with
// Play now.
#include "service-common.h"
#include "../spacing.h"

#include "table.h"
#include "../selection.h"

#include <memory>

namespace loom::gtk {

namespace {

using svc::Spec;

Store &S() { return app().store; }

struct GridCtx {
    std::string service, kind;
    Selection *sel = nullptr;   // SV-18: Roon's selection bar on a view-all page
};

GtkWidget *serviceGrid(const std::string &id, const std::string &service, const std::string &kind, Selection *sel)
{
    auto *gc = new GridCtx{service, kind, sel};
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *g = static_cast<GridCtx *>(ud);
        GtkWidget *cell = svc::cellMake(g->kind, g->service, g->kind == "playlists" ? 320 : 0);
        if (AlbumCell *ac = AlbumCell::from(cell))
            ac->keepTitleRoom(true);   // every row of the grid view one pitch, as Roon's fixed cell height
        gtk_widget_set_halign(cell, GTK_ALIGN_CENTER);
        if (g->sel)
            cell = selectableWrap(*g->sel, cell);
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), cell);
        gtk_list_item_set_activatable(GTK_LIST_ITEM(obj), FALSE);
    }), gc);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *item = GTK_LIST_ITEM(obj);
        auto *g = static_cast<GridCtx *>(ud);
        GtkWidget *child = gtk_list_item_get_child(item);
        JsonObject *row = loom_row_get(LOOM_ROW(gtk_list_item_get_item(item)));
        if (g->sel && GTK_IS_OVERLAY(child)) {
            selectableSetId(child, jstr(row, "oid"));
            child = gtk_overlay_get_child(GTK_OVERLAY(child));
        }
        svc::cellSet(child, row);
    }), gc);
    GtkSelectionModel *model = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(S().list(id)))));
    GtkWidget *grid = gtk_grid_view_new(model, f);
    gtk_grid_view_set_max_columns(GTK_GRID_VIEW(grid), 14);
    gtk_grid_view_set_min_columns(GTK_GRID_VIEW(grid), kind == "playlists" ? 1 : 2);
    gtk_widget_add_css_class(grid, "cell-grid");
    g_object_set_data_full(G_OBJECT(grid), "grid-ctx", gc, +[](gpointer p) { delete static_cast<GridCtx *>(p); });
    return grid;
}

// --- the track table -------------------------------------------------------------------------
struct TrackW {
    GtkWidget *art, *title, *badge, *marks, *sub, *artist, *album, *length, *more;
};

void linkInto(GtkWidget *l, const std::string &kind, const std::string &name, const std::string &key)
{
    gtk_widget_set_visible(l, !name.empty());
    linkLabelSet(l, key.empty() ? esc(name) : "<a href=\"" + esc(href(kind, key)) + "\">" + esc(name) + "</a>");
}

GtkWidget *clipped(GtkWidget *l)
{
    gtk_label_set_wrap(GTK_LABEL(l), FALSE);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    return l;
}

std::vector<TableColumn> trackColumns(const std::shared_ptr<bool> &narrow, Selection *sel)
{
    std::vector<TableColumn> cols;
    cols.push_back({"title", "Track", 0, true, false, [narrow, sel]() {
        auto *c = new TableCell;
        GtkWidget *row = hbox(sp::m);
        setMargins(row, sp::s, sp::s, sp::s, sp::s);
        GtkWidget *check = nullptr;
        if (sel) {
            check = gtk_check_button_new();
            addClasses(check, {"selection-mode"});
            gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
            gtk_widget_set_name(check, "row-check");
            gtk_widget_set_visible(check, sel->on());
            g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
            gtk_box_append(GTK_BOX(row), check);
        }
        GtkWidget *art = cover("", 40, CoverShape::Square, "audio-x-generic-symbolic");
        gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(row), art);
        GtkWidget *texts = vbox(sp::xs);
        gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(texts, TRUE);
        GtkWidget *line = hbox(sp::s);
        GtkWidget *title = clipped(label(""));
        gtk_label_set_max_width_chars(GTK_LABEL(title), 60);
        gtk_widget_set_hexpand(title, FALSE);
        GtkWidget *badge = svc::explicitBadge();
        GtkWidget *marks = hbox(0);
        gtk_box_append(GTK_BOX(line), title);
        gtk_box_append(GTK_BOX(line), badge);
        gtk_box_append(GTK_BOX(line), marks);
        gtk_box_append(GTK_BOX(texts), line);
        GtkWidget *sub = clipped(label("", {"dim-label", "caption"}));
        gtk_box_append(GTK_BOX(texts), sub);
        gtk_box_append(GTK_BOX(row), texts);
        c->root = row;
        auto update = [c, sub, narrow] {
            JsonObject *r = c->row;
            const std::string a = jstr(r, "artist"), b = jstr(r, "album");
            const std::string s = a.empty() ? b : b.empty() ? a : a + " · " + b;
            gtk_label_set_text(GTK_LABEL(sub), s.c_str());
            gtk_widget_set_visible(sub, *narrow && !s.empty());
        };
        if (check)
            sel->attach(check, [c] { return c->row ? jstr(c->row, "oid") : std::string(); });
        c->bind = [=](JsonObject *r, guint) {
            if (check)
                sel->syncCheck(check);
            coverSetKey(art, jstr(r, "image"));
            gtk_label_set_text(GTK_LABEL(title), jstr(r, "title").c_str());
            gtk_widget_set_visible(badge, jbool(r, "explicit"));
            clearChildren(marks);
            if (GtkWidget *m = svc::sourceMarks(r))
                gtk_box_append(GTK_BOX(marks), m);
            update();
        };
        c->refresh = update;
        return c;
    }});
    cols.push_back({"artist", "Artist", 240, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = clipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { linkInto(l, "artist", jstr(r, "artist"), jstr(r, "artistKey")); };
        return c;
    }});
    cols.push_back({"album", "Album", 240, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = clipped(linkLabel("", {"dim-label"}));
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { linkInto(l, "album", jstr(r, "album"), jstr(r, "albumKey")); };
        return c;
    }});
    cols.push_back({"length", "Length", 72, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *l = label("", {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_margin_end(l, sp::s);
        c->root = l;
        c->bind = [l](JsonObject *r, guint) { gtk_label_set_text(GTK_LABEL(l), jstr(r, "length").c_str()); };
        return c;
    }});
    cols.push_back({"more", "", 56, false, false, []() {
        auto *c = new TableCell;
        GtkWidget *b = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        c->root = b;
        onClick(b, [c, b] { svc::trackMenu(b, c->row); });
        return c;
    }});
    return cols;
}

} // namespace

AdwNavigationPage *pageServiceMore(const NavArgs &args)
{
    svc::css();
    const Spec spec = Spec::parse(args.get("spec"));
    const std::string id = spec.modelId();
    const std::string kind = spec.kind.empty() ? "albums" : spec.kind;
    const bool tracks = kind == "tracks";
    const std::string noun = tracks ? "tracks" : kind == "artists" ? "artists" : kind == "albums" ? "albums" : "playlists";
    Page p = makePage(args, spec.title, {false, 0});
    svc::markTitle(p, spec.service);

    GtkWidget *scroller = nullptr;
    GtkWidget *view = nullptr;
    auto narrow = std::make_shared<bool>(false);
    // SV-18: Select (header toggle), Ctrl+click, Ctrl+A / Ctrl+D; genres, moods and mixes have nothing to select.
    const bool selectable = tracks || kind == "albums" || kind == "artists" || kind == "playlists";
    Selection *sel = nullptr;
    if (selectable) {
        sel = new Selection;
        sel->surface = kind;
        sel->kind = tracks ? "track" : kind == "albums" ? "album" : kind == "artists" ? "artist" : "playlist";
        sel->context = tracks ? "tracks" : "grid";
        sel->allIds = [id] {
            std::vector<std::string> v;
            Model *m = S().model(id);
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && !jstr(r, "oid").empty())
                    v.push_back(jstr(r, "oid"));
            return v;
        };
        sel->singleHint = [id, tracks](const std::string &oid) {
            J hint{{"context", tracks ? "tracks" : "grid"}};
            Model *m = S().model(id);
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "oid") == oid)
                    hint.set("title", jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title")).set("image", jstr(r, "image"));
            return hint;
        };
    }
    Table table;
    if (tracks) {
        // Roon's tracks_from_here: the clicked track and every one after it
        table = tableNew(id, trackColumns(narrow, sel), [id, sel](JsonObject *r, guint pos) {
            if (sel && !jstr(r, "oid").empty() && (sel->ctrlClick(jstr(r, "oid")) || (sel->on() && (sel->toggle(jstr(r, "oid")), true))))
                return;
            Model *m = S().model(id);
            std::string oids;
            for (int i = int(pos); i < m->count(); ++i)
                if (JsonObject *x = m->row(i); x && !jstr(x, "oid").empty())
                    oids += (oids.empty() ? "" : ",") + jstr(x, "oid");
            if (oids.empty())
                svc::playTrack(r);
            else
                S().call("playHome", J{{"kind", "tracks"}, {"oid", oids}, {"how", "now"}});
        });
        tableSetContext(table, [](GtkWidget *a, JsonObject *r) { svc::trackMenu(a, r); });
        scroller = table.scroller;
        view = table.view;
    } else {
        view = serviceGrid(id, spec.service, kind, sel);
        scroller = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_widget_set_vexpand(scroller, TRUE);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), view);
    }
    GtkWidget *stack = stateStack(scroller, statusPage("loom-stream-symbolic", "Nothing here"));
    GtkWidget *root = vbox(0);
    if (tracks) {
        GtkWidget *bar = hbox(sp::s);
        gutterMargins(bar, sp::m, sp::s);
        gtk_box_append(GTK_BOX(bar), playSplit("playlist", [id](const std::string &how) {
            Model *m = S().model(id);
            S().ensureAll(id);
            std::string oids;
            for (int i = 0; i < m->count(); ++i) {
                const std::string oid = jstr(m->row(i), "oid");
                if (!oid.empty())
                    oids += (oids.empty() ? "" : ",") + oid;
            }
            if (!oids.empty())
                S().call("playHome", J{{"kind", "tracks"}, {"oid", oids}, {"how", how}});
        }));
        gtk_box_append(GTK_BOX(root), bar);
    }
    gtk_box_append(GTK_BOX(root), stack);
    p.setContent(root, GTK_SCROLLED_WINDOW(scroller));
    if (sel) {
        g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
        attachSelection(p, *sel, tracks ? "Select tracks" : ("Select " + noun).c_str());
    }

    auto update = [p, stack, id, noun](const ModelChange &) {
        Model *m = S().model(id);
        stateSet(stack, m->count() > 0 ? "content" : (m->known && !m->loading) ? "empty" : "loading");
        const int total = std::max(m->total, m->count());
        p.setTitle(adw_window_title_get_title(p.title), m->known && total > 0 ? fmtThousands(total) + " " + noun : "");
    };
    S().watchModel(stack, id, update);
    update({});
    p.onLayout(view, [view, table, tracks, narrow, kind](bool n) {
        *narrow = n;
        if (tracks) {
            tableSetVisible(table, "artist", !n);
            tableSetVisible(table, "album", !n);
            tableRefresh(table);
        }
    });

    // The next page when the end is near (or the first one doesn't fill the window).
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));
    auto more = [adj, id, spec] {
        Model *m = S().model(id);
        if (m->count() >= m->total || m->loading || m->count() == 0)
            return;
        const double upper = gtk_adjustment_get_upper(adj), page = gtk_adjustment_get_page_size(adj);
        if (upper <= page + 1 || gtk_adjustment_get_value(adj) + page >= upper - 700)
            S().call("shelf", spec.call(true));
    };
    on(adj, "value-changed", more);
    on(adj, "changed", more);
    S().watchModel(stack, id, [more](const ModelChange &) { more(); });

    S().call("shelf", spec.call(false));
    return p.page;
}

} // namespace loom::gtk
