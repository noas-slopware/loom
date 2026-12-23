#include "pages.h"
#include "../spacing.h"

#include "../shell.h"
#include "home_more.h"

#include <ctime>
#include <list>

namespace loom::gtk {

void Page::setTitle(const std::string &t, const std::string &subtitle) const
{
    adw_window_title_set_title(title, t.c_str());
    adw_window_title_set_subtitle(title, subtitle.c_str());
    adw_navigation_page_set_title(page, t.empty() ? "Loom" : t.c_str());
}

void Page::setContent(GtkWidget *content, GtkScrolledWindow *scrolledForTop) const
{
    gtk_overlay_set_child(GTK_OVERLAY(overlay), content);
    if (scrolledForTop)
        attachScrollTop(overlay, scrolledForTop);
}

void Page::onShowing(std::function<void()> fn) const { on(page, "showing", std::move(fn)); }

namespace {
struct LayoutListeners {
    ~LayoutListeners()
    {
        for (auto &e : fns)
            if (e.first)
                g_object_remove_weak_pointer(e.first, reinterpret_cast<gpointer *>(&e.first));
    }
    bool narrow = false;
    std::list<std::pair<GObject *, std::function<void(bool)>>> fns;   // stable addresses for the weak pointers
};
void layoutChanged(GtkWidget *bin, bool narrow)
{
    auto *l = static_cast<LayoutListeners *>(g_object_get_data(G_OBJECT(bin), "layout"));
    if (!l || l->narrow == narrow)
        return;
    l->narrow = narrow;
    // A listener may rebuild widgets (adding listeners) while running: call only the ones there now.
    std::vector<std::pair<GObject *, std::function<void(bool)>> *> now;
    for (auto &e : l->fns)
        now.push_back(&e);
    for (auto *e : now)
        if (e->first) {
            auto fn = e->second;
            fn(narrow);
        }
}
} // namespace

bool Page::narrow() const
{
    auto *l = static_cast<LayoutListeners *>(g_object_get_data(G_OBJECT(bin), "layout"));
    return l && l->narrow;
}

void Page::onLayout(gpointer owner, std::function<void(bool)> fn) const
{
    auto *l = static_cast<LayoutListeners *>(g_object_get_data(G_OBJECT(bin), "layout"));
    l->fns.emplace_back(G_OBJECT(owner), fn);
    g_object_add_weak_pointer(G_OBJECT(owner), reinterpret_cast<gpointer *>(&l->fns.back().first));
    fn(l->narrow);
}

void attachScrollTop(GtkWidget *overlay, GtkScrolledWindow *sw)
{
    if (GtkWidget *old = GTK_WIDGET(g_object_get_data(G_OBJECT(overlay), "top-button")))
        gtk_overlay_remove_overlay(GTK_OVERLAY(overlay), old);
    GtkWidget *btn = gtk_button_new_from_icon_name("go-top-symbolic");
    addClasses(btn, {"circular", "osd", "scroll-top"});
    gtk_widget_set_tooltip_text(btn, "Back to top");
    gtk_widget_set_halign(btn, GTK_ALIGN_END);
    gtk_widget_set_valign(btn, GTK_ALIGN_END);
    setMargins(btn, sp::l);
    gtk_widget_set_visible(btn, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), btn);
    g_object_set_data(G_OBJECT(overlay), "top-button", btn);
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
    auto update = [btn, adj] {
        const bool want = app().store.pref("showScrollToTop", true) && gtk_adjustment_get_value(adj) > 360;
        gtk_widget_set_visible(btn, want);
    };
    on(adj, "value-changed", update);
    app().store.watch(btn, "prefs", update);
    onClick(btn, [adj, sw] { scrollTo(adj, GTK_WIDGET(sw), gtk_adjustment_get_lower(adj), 350); });
}

Page makePage(const NavArgs &args, const std::string &title, const PageOptions &opts)
{
    Page p;
    p.args = args;
    p.toolbar = ADW_TOOLBAR_VIEW(adw_toolbar_view_new());
    p.header = adw_header_bar_new();
    p.title = ADW_WINDOW_TITLE(adw_window_title_new(title.c_str(), ""));
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(p.header), GTK_WIDGET(p.title));
    titleScrollsToTop(GTK_WIDGET(p.title), GTK_WIDGET(p.toolbar));   // Roon: a click on the title scrolls to the top
    const PageDef *def = findPage(args.page);
    addHeaderActions(p.header, args, def && def->root);
    adw_toolbar_view_add_top_bar(p.toolbar, p.header);
    p.overlay = gtk_overlay_new();
    p.bin = adw_breakpoint_bin_new();
    gtk_widget_set_size_request(p.bin, 300, 200);
    adw_breakpoint_bin_set_child(ADW_BREAKPOINT_BIN(p.bin), p.overlay);
    adw_toolbar_view_set_content(p.toolbar, p.bin);
    auto *layout = new LayoutListeners;
    // A page made while the window is on screen starts with the layout it will be given: building it wide first and
    // then rebuilding it narrow (what the breakpoint would otherwise cause) costs a whole page of widgets on a phone.
    if (app().nav && gtk_widget_get_width(GTK_WIDGET(app().nav)) > 0)
        layout->narrow = gtk_widget_get_width(GTK_WIDGET(app().nav)) <= 600;
    g_object_set_data_full(G_OBJECT(p.bin), "layout", layout, +[](gpointer d) { delete static_cast<LayoutListeners *>(d); });
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 600sp"));
    GtkWidget *bin = p.bin;
    on(bp, "apply", [bin] { layoutChanged(bin, true); });
    on(bp, "unapply", [bin] { layoutChanged(bin, false); });
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(p.bin), bp);
    if (opts.scroll) {
        p.scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(p.scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_widget_set_vexpand(p.scroll, TRUE);
        p.body = vbox(sp::xl);
        gtk_widget_add_css_class(p.body, "page-body");
        if (opts.clamp > 0) {
            GtkWidget *clamp = adw_clamp_new();
            adw_clamp_set_maximum_size(ADW_CLAMP(clamp), opts.clamp);
            adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), opts.clamp);   // no tightening: the column is the clamp or the window, so every block of a page shares its edges
            adw_clamp_set_child(ADW_CLAMP(clamp), p.body);
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(p.scroll), clamp);
        } else {
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(p.scroll), p.body);
        }
        gtk_overlay_set_child(GTK_OVERLAY(p.overlay), p.scroll);
        attachScrollTop(p.overlay, GTK_SCROLLED_WINDOW(p.scroll));
    }
    p.page = adw_navigation_page_new(GTK_WIDGET(p.toolbar), title.empty() ? "Loom" : title.c_str());
    // A tag names one page of the stack: AdwNavigationView refuses to push a page whose tag is already there ("Duplicate page
    // tag"), so album -> composition -> album did nothing (#19). Each page gets its own.
    static unsigned pageSeq = 0;
    adw_navigation_page_set_tag(p.page, (args.page + "-" + std::to_string(++pageSeq)).c_str());
    g_object_set_data_full(G_OBJECT(p.page), "nav-args", new NavArgs(args), +[](gpointer d) { delete static_cast<NavArgs *>(d); });
    return p;
}

void setRowActivate(GtkWidget *row, std::function<void()> fn)
{
    auto *f = new std::function<void()>(std::move(fn));
    g_object_set_data_full(G_OBJECT(row), "loom-activate", f, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
}

GtkWidget *boxedList()
{
    GtkWidget *lb = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(lb), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(lb, "boxed-list");
    gtk_widget_set_valign(lb, GTK_ALIGN_START);
    g_signal_connect(lb, "row-activated", cb(+[](GtkListBox *, GtkListBoxRow *row, gpointer) {
        if (auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(row), "loom-activate"))) {
            auto f = *fn;
            f();
        }
    }), nullptr);
    return lb;
}

namespace {
struct GridData {
    CellOptions opts;
    std::function<void(JsonObject *)> open;
};
} // namespace

GtkWidget *cellGrid(const std::string &modelId, const CellOptions &opts, std::function<void(JsonObject *)> open)
{
    auto *gd = new GridData{opts, std::move(open)};
    GtkListItemFactory *f = gtk_signal_list_item_factory_new();
    g_signal_connect(f, "setup", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer ud) {
        auto *d = static_cast<GridData *>(ud);
        auto *cell = new AlbumCell(d->opts);
        cell->keepTitleRoom(true);   // every row of the grid view one pitch, as Roon's fixed cell height
        if (d->open)
            cell->onOpen = d->open;
        gtk_list_item_set_child(GTK_LIST_ITEM(obj), cell->widget());
        // The cell is the stop (Tab enters the grid on it, arrows move between cells, Enter opens): GtkGridView's own items never
        // took Tab, so they are not a second stop.
        gtk_list_item_set_focusable(GTK_LIST_ITEM(obj), FALSE);
    }), gd);
    g_signal_connect(f, "bind", cb(+[](GtkSignalListItemFactory *, GObject *obj, gpointer) {
        auto *item = GTK_LIST_ITEM(obj);
        if (AlbumCell *cell = AlbumCell::from(gtk_list_item_get_child(item)))
            cell->set(loom_row_get(LOOM_ROW(gtk_list_item_get_item(item))));
    }), nullptr);
    GtkSelectionModel *sel = GTK_SELECTION_MODEL(gtk_no_selection_new(G_LIST_MODEL(g_object_ref(app().store.list(modelId)))));
    GtkWidget *grid = gtk_grid_view_new(sel, f);
    g_signal_connect(grid, "activate", cb(+[](GtkGridView *gv, guint pos, gpointer ud) {
        auto *d = static_cast<GridData *>(ud);
        gpointer item = g_list_model_get_item(gtk_grid_view_get_model(gv) ? G_LIST_MODEL(gtk_grid_view_get_model(gv)) : nullptr, pos);
        if (!item)
            return;
        if (JsonObject *row = loom_row_get(LOOM_ROW(item))) {
            if (d->open)
                d->open(row);
            else
                openRowDefault(row, d->opts.kind);
        }
        g_object_unref(item);
    }), gd);
    gtk_grid_view_set_max_columns(GTK_GRID_VIEW(grid), 14);   // the most: gridScroller() keeps it at what the width holds
    gtk_grid_view_set_min_columns(GTK_GRID_VIEW(grid), 2);
    gtk_widget_add_css_class(grid, "cell-grid");
    g_object_set_data_full(G_OBJECT(grid), "grid-data", gd, +[](gpointer p) { delete static_cast<GridData *>(p); });
    return grid;
}


const PageDef *findPage(const std::string &id)
{
    static const std::vector<PageDef> table = {
        {"home", pageHome, true},
        {"homemore", pageHomeMore, false},
        {"homestats", pageHomeStats, false},
        {"dailypicks", pageDailyPicksAll, false},
        {"discover", pageDiscover, false},
        {"albums", pageAlbums, true},
        {"album", pageAlbum, false},
        {"artists", pageArtists, true},
        {"composers", pageComposers, true},
        {"artist", pageArtist, false},
        {"work", pageWork, false},
        {"tracks", pageTracks, true},
        {"compositions", pageCompositions, true},
        {"history", pageHistory, true},
        {"listenlater", pageListenLater, true},
        {"myliveradio", pageMyLiveRadio, true},
        {"liveradio", pageLiveRadioBrowser, true},
        {"radioall", pageRadioAll, false},
        {"radiocategory", pageRadioCategory, false},
        {"radiostation", pageRadioStation, false},
        {"nugsyear", pageNugsYear, false},
        {"nugssong", pageNugsSong, false},
        {"nugsvenue", pageNugsVenue, false},
        {"nugssearch", pageNugsSearchAll, false},
        {"nugstracks", pageNugsTracks, false},
        {"exploregenre", pageExploreGenre, false},
        {"tags", pageTags, true},
        {"tag", pageTag, false},
        {"genres", pageGenres, true},
        {"genre", pageGenre, false},
        {"genrealbums", pageGenreAlbums, false},
        {"genreartists", pageGenreArtists, false},
        {"genreworks", pageGenreWorks, false},
        {"playlists", pagePlaylists, true},
        {"playlist", pagePlaylist, false},
        {"folders", pageFolders, true},
        {"folder", pageFolder, false},
        {"search", pageSearch, false},
        {"servicemore", pageServiceMore, false},
        {"servicegenre", pageServiceGenre, false},
        {"viewall", pageViewAll, false},   // group B: pages/viewall.cpp
        {"mix", pageMix, false},
    };
    static const std::vector<PageDef> arcTable = {
        {"downloads", pageArcDownloads, true},
        {"smartdownloads", pageArcSmartDownloads, false},
        {"muse", pageArcMuse, false},
        {"musedetail", pageArcMuseDetail, false},
        {"musepresets", pageArcMusePresets, false},
    };
    static const PageDef service{"service", pageService, true};
    if (hasPrefix(id, "service:"))
        return &service;
    if (app().store.arcMode())
        for (const auto &d : arcTable)
            if (id == d.id)
                return &d;
    for (const auto &d : table)
        if (id == d.id)
            return &d;
    return nullptr;
}

} // namespace loom::gtk
