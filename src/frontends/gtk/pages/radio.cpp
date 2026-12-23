// Listen Later, Live Radio and My Live Radio (DMS LibraryListPage / LiveRadioPage, Roon's
// Listen Later and radio pages): rows play or open on a click, ⋯ opens Roon's menu.
#include "lists.h"
#include "../spacing.h"
#include "browse.h"

#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::vector<JsonObject *> modelRows(const std::string &id)
{
    S().ensureAll(id);
    Model *m = S().model(id);
    std::vector<JsonObject *> out;
    for (int i = 0; i < m->count(); ++i)
        if (JsonObject *r = m->row(i))
            out.push_back(r);
    return out;
}

std::string join2(const std::string &a, const std::string &b)
{
    return a.empty() ? b : b.empty() ? a : a + " · " + b;
}

bool matches(JsonObject *r, const std::string &needle)
{
    if (needle.empty())
        return true;
    const std::string n = lower(needle);
    for (const char *f : {"title", "subtitle", "detail"})
        if (lower(jstr(r, f)).find(n) != std::string::npos)
            return true;
    return false;
}

void loadList(const std::string &name, const std::string &category = {})
{
    J args{{"name", name}};
    if (!category.empty())
        args.set("category", category);
    S().call("loadList", args);
}

GtkWidget *stationRow(JsonObject *r, GtkWidget *flow)
{
    ResultOpts o;
    o.art = 56;
    o.play = true;
    o.menu = !jstr(r, "oid").empty();
    o.placeholder = "loom-radio-symbolic";
    ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), join2(jstr(r, "subtitle"), jstr(r, "detail")), o);
    J copy(r);
    copy.set("kind", "station");
    if (row.more) {
        // the station's menu: Roon's item menu (Add to / Remove from library, Edit...)
        GtkWidget *more = row.more;
        gtk_widget_set_name(more, "station-more");
        onClick(more, [more, copy] { trackMenuFor(more, copy.obj(), "stationPage"); });
    }
    onContextMenu(row.root, [root = row.root, copy](double x, double y) {
        if (!jstr(copy.obj(), "oid").empty())
            atPointer(root, x, y, [&] { trackMenuFor(root, copy.obj(), "stationPage"); });
    });
    onClick(row.playButton, [copy] { activateRow(copy.obj()); });
    flowAdd(flow, row.root, [copy] { activateRow(copy.obj()); });
    return row.root;
}

GtkWidget *stationFlow(const std::vector<JsonObject *> &rows)
{
    GtkWidget *flow = resultFlow(3, 300);
    for (JsonObject *r : rows)
        stationRow(r, flow);
    return flow;
}

// The filter toggle and its bar under the header: fn(text) on every (delayed) change.
struct FilterBar {
    GtkWidget *toggle = nullptr, *bar = nullptr, *entry = nullptr;
};
FilterBar filterBar(const Page &p, const std::string &placeholder, std::function<void(const std::string &)> changed)
{
    FilterBar f;
    f.entry = delayedEntry(placeholder, 250, std::move(changed));
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 420);
    adw_clamp_set_child(ADW_CLAMP(clamp), f.entry);
    f.bar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(f.bar), clamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(f.bar), GTK_EDITABLE(f.entry));
    adw_toolbar_view_add_top_bar(p.toolbar, f.bar);
    f.toggle = headerButton("loom-filter-symbolic", "Filter", "Filter (/)", true);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), f.toggle);
    g_object_bind_property(f.toggle, "active", f.bar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    return f;
}

void setCount(const Page &p, const std::string &title, size_t n, const char *noun)
{
    p.setTitle(title, n ? fmtThousands(gint64(n)) + " " + noun : "");
}

} // namespace

// --- Listen Later ----------------------------------------------------------------------------
namespace {
GtkWidget *listenRow(JsonObject *r, bool played)
{
    const std::string kind = jstr(r, "kind");
    ResultOpts o;
    o.art = 56;
    o.round = kind == "artist";
    o.menu = !jstr(r, "oid").empty();
    o.play = kind == "album" || kind == "track";
    o.playSlot = true;   // an artist row's Remove sits in the same column as the others'
    o.trackKey = kind == "track" ? jstr(r, "trackKey") : std::string();
    std::string line2 = jstr(r, "subtitle");
    if (kind == "track")
        line2 = join2(line2, jstr(r, "albumTitle"));
    else if (kind == "artist")
        line2.clear();
    ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), line2, o);
    const std::string detail = join2(jstr(r, "detail"), jstr(r, "trailing"));
    GtkWidget *info = label(detail, {"dim-label", "caption"}, 1.0f);
    gtk_box_append(GTK_BOX(row.trail), info);
    // On a phone the format and year move from the end of the row to a line under the title: the buttons need the room.
    GtkWidget *under = label(detail, {"dim-label", "caption"}, 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(under), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(row.lines), under);
    auto place = [info, under, has = !detail.empty()] {
        gtk_widget_set_visible(info, has && !windowCollapsed());
        gtk_widget_set_visible(under, has && windowCollapsed());
    };
    place();
    onCollapsedChanged(info, place);
    GtkWidget *rm = iconButton("window-close-symbolic", "Remove from Listen Later", {"flat", "circular"});
    J copy(r);
    onClick(rm, [copy] {
        JsonObject *x = copy.obj();
        S().call("removeListenLater", J{{"itemOid", jstr(x, "listenLaterOid")}, {"kind", jstr(x, "kind")}, {"oid", jstr(x, "oid")}, {"title", jstr(x, "title")}});
    });
    gtk_box_append(GTK_BOX(row.trail), rm);
    if (played)
        gtk_widget_set_opacity(row.lines, 0.7);
    if (row.playButton)
        onClick(row.playButton, [copy] {
            JsonObject *x = copy.obj();
            if (jstr(x, "kind") == "album")
                S().call("playAlbum", J{{"key", jstr(x, "key")}, {"how", "now"}});
            else
                S().call("trackAction", J{{"oid", jstr(x, "oid")}, {"action", "now"}});
        });
    onContextMenu(row.root, [root = row.root, copy](double x, double y) {
        JsonObject *x2 = copy.obj();
        if (jstr(x2, "oid").empty())
            return;
        atPointer(root, x, y, [&] { trackMenuFor(root, x2, "listenLater"); });
    });
    if (row.more) {
        GtkWidget *more = row.more;
        onClick(more, [more, copy] {
            JsonObject *x = copy.obj();
            trackMenuFor(more, x, "listenLater");
        });
    }
    return row.root;
}
} // namespace

AdwNavigationPage *pageListenLater(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "Listen Later", {true, 900});
    // Roon's header: a mosaic of up to four covers and the serif title, the count under it ("N of M items" while filtering)
    GtkWidget *head = hbox(sp::l);
    gtk_widget_set_name(head, "listenlater-header");
    GtkWidget *mosaic = gtk_grid_new();
    gtk_widget_set_overflow(mosaic, GTK_OVERFLOW_HIDDEN);
    gtk_widget_add_css_class(mosaic, "cover");
    gtk_widget_add_css_class(mosaic, "large");
    GtkWidget *titles = vbox(sp::xs);
    gtk_widget_set_valign(titles, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(titles), label("Listen Later", {"title-1"}));
    GtkWidget *countLabel = label("", {"dim-label"});
    gtk_widget_set_name(countLabel, "listenlater-count");
    gtk_box_append(GTK_BOX(titles), countLabel);
    gtk_box_append(GTK_BOX(head), mosaic);
    gtk_box_append(GTK_BOX(head), titles);
    gtk_box_append(GTK_BOX(p.body), head);
    GtkWidget *waiting = boxedList();
    GtkWidget *empty = statusPage("alarm-symbolic", "You're all caught up", "Go find more stuff to add to Listen Later");
    gtk_widget_set_name(empty, "listenlater-empty");
    GtkWidget *jump = gtk_button_new_with_label("Jump to played items");
    addClasses(jump, {"flat", "accent"});
    gtk_widget_set_halign(jump, GTK_ALIGN_START);
    gtk_widget_set_name(jump, "listenlater-jump");
    GtkWidget *playedBox = vbox(sp::m);
    gtk_widget_set_name(playedBox, "listenlater-played");
    gtk_box_append(GTK_BOX(p.body), waiting);
    gtk_box_append(GTK_BOX(p.body), empty);
    gtk_box_append(GTK_BOX(p.body), jump);
    gtk_box_append(GTK_BOX(p.body), playedBox);

    // Roon's bulk actions for the played items: back to the list, or off it.
    GtkWidget *menuBtn = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menuBtn), "view-more-symbolic");
    gtk_widget_set_tooltip_text(menuBtn, "Played items");
    gtk_widget_set_name(menuBtn, "listenlater-menu");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *pbox = vbox(sp::xs);
    setMargins(pbox, sp::xs);
    GtkWidget *unplay = gtk_button_new_with_label("Mark all as unplayed");
    GtkWidget *clear = gtk_button_new_with_label("Clear all played");
    for (GtkWidget *b : {unplay, clear}) {
        addClasses(b, {"flat"});
        gtk_box_append(GTK_BOX(pbox), b);
    }
    gtk_widget_set_name(unplay, "listenlater-unplayed");
    gtk_widget_set_name(clear, "listenlater-clear");
    onClick(unplay, [pop] {
        gtk_popover_popdown(GTK_POPOVER(pop));
        S().call("listenLaterMarkAllUnplayed");
    });
    onClick(clear, [pop] {
        gtk_popover_popdown(GTK_POPOVER(pop));
        S().call("listenLaterClearPlayed");
    });
    gtk_popover_set_child(GTK_POPOVER(pop), pbox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menuBtn), pop);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), menuBtn);

    GtkWidget *scroll = p.scroll;
    auto scrollToWidget = [scroll, p](GtkWidget *target) {
        graphene_point_t pt;
        graphene_point_t zero = GRAPHENE_POINT_INIT(0, 0);
        GtkWidget *content = gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(scroll));
        if (content && gtk_widget_compute_point(target, content, &zero, &pt))
            scrollTo(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll)), scroll, pt.y);
    };
    onClick(jump, [playedBox, scrollToWidget] { scrollToWidget(playedBox); });

    auto filter = std::make_shared<std::string>();
    // Roon's selection (surface listenLater): the row covers pick items of one kind at a time; no Select all
    auto *sel = new Selection;
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    sel->surface = "listenLater";
    sel->kind = "album";
    sel->context = "listenLater";
    sel->allIds = [] {
        std::vector<std::string> v;
        for (JsonObject *r : modelRows("list:listenlater"))
            if (!jstr(r, "oid").empty())
                v.push_back(jstr(r, "oid"));
        return v;
    };
    attachSelection(p, *sel, "Select items");
    auto render = [p, waiting, empty, playedBox, jump, unplay, clear, scrollToWidget, filter, mosaic, countLabel, sel] {
        clearChildren(waiting);
        clearChildren(playedBox);
        std::vector<JsonObject *> wait, done;
        const auto all = modelRows("list:listenlater");
        for (JsonObject *r : all)
            if (matches(r, *filter))
                (jbool(r, "played") ? done : wait).push_back(r);
        Model *m = S().model("list:listenlater");
        clearChildren(mosaic);
        for (size_t i = 0; i < 4 && i < all.size(); ++i)
            gtk_grid_attach(GTK_GRID(mosaic), cover(jstr(all[i], "image"), all.size() == 1 ? 112 : 56), int(i % 2), int(i / 2), 1, 1);
        gtk_widget_set_visible(mosaic, !all.empty());
        const size_t total = all.size(), shownCount = wait.size() + done.size();
        const std::string noun = [](size_t n) { return n == 1 ? std::string("item") : std::string("items"); }(total);
        gtk_label_set_text(GTK_LABEL(countLabel), total == 0 ? "No items"
                                                  : filter->empty() ? (std::to_string(total) + " " + noun).c_str()
                                                                    : (std::to_string(shownCount) + " of " + std::to_string(total) + " " + noun).c_str());
        AdwStatusPage *sp = ADW_STATUS_PAGE(empty);
        if (total == 0) {
            adw_status_page_set_title(sp, "Your musical to do list");
            adw_status_page_set_description(sp, "Click the <b>Listen Later</b> button on any album, artist, tracks, or track to add it to your Listen Later");
        } else {
            adw_status_page_set_title(sp, "You're all caught up");
            adw_status_page_set_description(sp, "Go find more stuff to add to Listen Later");
        }
        gtk_widget_set_visible(waiting, !wait.empty());
        const bool none = wait.empty() && m->known && !m->loading;
        gtk_widget_set_visible(empty, none);
        // With played items below, the message is a banner, not the whole page.
        gtk_widget_set_vexpand(empty, done.empty());
        if (done.empty())
            gtk_widget_remove_css_class(empty, "compact");
        else
            gtk_widget_add_css_class(empty, "compact");
        gtk_widget_set_visible(jump, !wait.empty() && !done.empty());
        gtk_widget_set_sensitive(unplay, !done.empty());
        gtk_widget_set_sensitive(clear, !done.empty());
        setCount(p, "Listen Later", wait.size(), wait.size() == 1 ? "item" : "items");
        auto add = [sel](GtkWidget *list, JsonObject *r, bool played) {
            GtkWidget *row = listenRow(r, played);
            const std::string oid = jstr(r, "oid"), kind = jstr(r, "kind");
            if (!oid.empty() && GTK_IS_BOX(row)) {
                GtkWidget *check = gtk_check_button_new();
                addClasses(check, {"selection-mode"});
                gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
                gtk_widget_set_name(check, "row-check");
                gtk_widget_set_visible(check, sel->on());
                g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
                sel->attach(check, [oid] { return oid; });
                gtk_box_prepend(GTK_BOX(row), check);
            }
            gtk_list_box_append(GTK_LIST_BOX(list), row);
            J copy(r);
            setRowActivate(gtk_widget_get_parent(row), [copy, sel, oid, kind] {
                // one kind at a time: picking another kind starts over with it
                auto pick = [sel, oid, kind] {
                    const std::string k = kind == "show" ? "album" : kind;
                    if (sel->count() > 0 && sel->kind != k)
                        sel->selectNone();
                    sel->kind = k;
                    sel->toggle(oid);
                };
                if (!oid.empty() && !sel->on()) {
                    sel->kind = kind == "show" ? "album" : kind;
                    if (sel->ctrlClick(oid))
                        return;
                }
                if (!oid.empty() && sel->on()) {
                    pick();
                    return;
                }
                activateRow(copy.obj());
            });
        };
        for (JsonObject *r : wait)
            add(waiting, r, false);
        if (!done.empty()) {
            const std::string head = std::to_string(done.size()) + (done.size() == 1 ? " played item" : " played items");
            GtkWidget *hrow = hbox(sp::s);
            GtkWidget *hl = label(head, {"title-3"});
            gtk_widget_set_hexpand(hl, TRUE);
            gtk_box_append(GTK_BOX(hrow), hl);
            GtkWidget *back = gtk_button_new_with_label("Back to my list");
            addClasses(back, {"flat", "accent"});
            gtk_widget_set_name(back, "listenlater-back");
            gtk_widget_set_visible(back, !wait.empty());
            onClick(back, [waiting, scrollToWidget] { scrollToWidget(waiting); });
            gtk_box_append(GTK_BOX(hrow), back);
            gtk_box_append(GTK_BOX(playedBox), hrow);
            GtkWidget *list = boxedList();
            for (JsonObject *r : done)
                add(list, r, true);
            gtk_box_append(GTK_BOX(playedBox), list);
        }
    };
    S().watchModel(waiting, "list:listenlater", [render](const ModelChange &) { render(); });
    FilterBar fb = filterBar(p, "Filter Listen Later", [render, filter](const std::string &t) {
        *filter = t;
        render();
    });
    // On a phone the header bar already holds select, the played-items menu, search, alerts and the profile: Filter moves to a row under it
    // (the header is wider than the screen with any theme whose buttons are a little roomier than libadwaita's).
    GtkWidget *phoneRow = hbox(sp::s);
    gtk_widget_set_halign(phoneRow, GTK_ALIGN_END);
    gtk_box_insert_child_after(GTK_BOX(p.body), phoneRow, head);
    GtkWidget *header = p.header, *filterToggle = fb.toggle;
    auto place = [header, filterToggle, phoneRow] {
        const bool phone = windowCollapsed();
        const bool inRow = gtk_widget_get_parent(filterToggle) == phoneRow;
        if (phone == inRow)
            return;
        g_object_ref(filterToggle);
        if (phone) {
            adw_header_bar_remove(ADW_HEADER_BAR(header), filterToggle);
            gtk_box_append(GTK_BOX(phoneRow), filterToggle);
        } else {
            gtk_box_remove(GTK_BOX(phoneRow), filterToggle);
            adw_header_bar_pack_end(ADW_HEADER_BAR(header), filterToggle);
        }
        g_object_unref(filterToggle);
        gtk_widget_set_visible(phoneRow, phone);
    };
    gtk_widget_set_visible(phoneRow, false);
    place();
    onCollapsedChanged(phoneRow, place);
    render();
    p.onShowing([] { loadList("listenlater"); S().fetchRows("list:listenlater", 0, 100); });
    return p.page;
}

// --- My Live Radio ---------------------------------------------------------------------------
AdwNavigationPage *pageMyLiveRadio(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "My Live Radio", {true, 1100});
    auto filter = std::make_shared<std::string>();
    GtkWidget *holder = vbox(0);
    GtkWidget *empty = statusPage("loom-radio-symbolic", "You have no radio stations", "Stations you add to your library in Roon show up here.", "Browse Live Radio",
                                  [] { app().go("liveradio"); });
    gtk_box_append(GTK_BOX(p.body), holder);
    gtk_box_append(GTK_BOX(p.body), empty);

    auto render = [p, holder, empty, filter] {
        clearChildren(holder);
        const auto all = modelRows("list:myliveradio");
        Model *m = S().model("list:myliveradio");
        std::vector<JsonObject *> rows;
        for (JsonObject *r : all)
            if (matches(r, *filter))
                rows.push_back(r);
        setCount(p, "My Live Radio", all.size(), all.size() == 1 ? "station" : "stations");
        gtk_widget_set_visible(empty, all.empty() && m->known && !m->loading);
        if (all.empty())
            return;
        if (rows.empty()) {
            gtk_box_append(GTK_BOX(holder), statusPage("system-search-symbolic", "No stations match “" + *filter + "”"));
            return;
        }
        gtk_box_append(GTK_BOX(holder), stationFlow(rows));
    };
    filterBar(p, "Filter stations", [render, filter](const std::string &t) {
        *filter = t;
        render();
    });
    GtkWidget *addBtn = headerButton("list-add-symbolic", "Add station", "Add station", false);
    onClick(addBtn, [] { openAddStation(); });   // Roon: dialog_add_or_browse
    gtk_widget_set_visible(addBtn, S().feature("liveRadioEdit"));
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), addBtn);
    S().watchModel(holder, "list:myliveradio", [render](const ModelChange &) { render(); });
    render();
    p.onShowing([] { loadList("myliveradio"); S().fetchRows("list:myliveradio", 0, 100); });
    return p.page;
}

} // namespace loom::gtk
