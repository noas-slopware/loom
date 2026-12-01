// Listen Later, Live Radio and My Live Radio (DMS LibraryListPage / LiveRadioPage, Roon's
// Listen Later and radio pages): rows play or open on a click, ⋯ opens Roon's menu.
#include "lists.h"

#include "../menus.h"

#include <algorithm>
#include <memory>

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
    o.placeholder = "loom-radio-symbolic";
    ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), join2(jstr(r, "subtitle"), jstr(r, "detail")), o);
    J copy(r);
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
    f.toggle = gtk_toggle_button_new_with_label("Filter");
    gtk_widget_set_tooltip_text(f.toggle, "Filter");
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
    o.trackKey = kind == "track" ? jstr(r, "trackKey") : std::string();
    std::string line2 = jstr(r, "subtitle");
    if (kind == "track")
        line2 = join2(line2, jstr(r, "albumTitle"));
    else if (kind == "artist")
        line2.clear();
    ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), line2, o);
    gtk_box_append(GTK_BOX(row.trail), label(join2(jstr(r, "detail"), jstr(r, "trailing")), {"dim-label", "caption"}, 1.0f));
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
        if (jstr(x2, "kind") == "track")
            atPointer(root, x, y, [&] { trackMenuFor(root, x2, ""); });
        else
            openItemMenuAt(root, x, y, jstr(x2, "kind"), jstr(x2, "oid"), J{{"title", jstr(x2, "title")}, {"subtitle", jstr(x2, "subtitle")}, {"image", jstr(x2, "image")}});
    });
    if (row.more) {
        GtkWidget *more = row.more;
        onClick(more, [more, copy] {
            JsonObject *x = copy.obj();
            if (jstr(x, "kind") == "track")
                trackMenuFor(more, x, "");
            else
                openItemMenu(more, jstr(x, "kind"), jstr(x, "oid"), J{{"title", jstr(x, "title")}, {"subtitle", jstr(x, "subtitle")}, {"image", jstr(x, "image")}});
        });
    }
    return row.root;
}
} // namespace

AdwNavigationPage *pageListenLater(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "Listen Later", {true, 900});
    GtkWidget *waiting = boxedList();
    GtkWidget *empty = statusPage("alarm-symbolic", "You’re all caught up", "Go find more stuff to add to Listen Later.");
    GtkWidget *playedBox = vbox(12);
    gtk_box_append(GTK_BOX(p.body), waiting);
    gtk_box_append(GTK_BOX(p.body), empty);
    gtk_box_append(GTK_BOX(p.body), playedBox);

    auto render = [p, waiting, empty, playedBox] {
        clearChildren(waiting);
        clearChildren(playedBox);
        std::vector<JsonObject *> wait, done;
        for (JsonObject *r : modelRows("list:listenlater"))
            (jbool(r, "played") ? done : wait).push_back(r);
        Model *m = S().model("list:listenlater");
        gtk_widget_set_visible(waiting, !wait.empty());
        const bool none = wait.empty() && m->known && !m->loading;
        gtk_widget_set_visible(empty, none);
        // With played items below, the message is a banner, not the whole page.
        gtk_widget_set_vexpand(empty, done.empty());
        if (done.empty())
            gtk_widget_remove_css_class(empty, "compact");
        else
            gtk_widget_add_css_class(empty, "compact");
        setCount(p, "Listen Later", wait.size(), wait.size() == 1 ? "item" : "items");
        auto add = [](GtkWidget *list, JsonObject *r, bool played) {
            GtkWidget *row = listenRow(r, played);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
            J copy(r);
            setRowActivate(gtk_widget_get_parent(row), [copy] { activateRow(copy.obj()); });
        };
        for (JsonObject *r : wait)
            add(waiting, r, false);
        if (!done.empty()) {
            std::string head = jstr(done.front(), "section");
            if (head.empty())
                head = std::to_string(done.size()) + (done.size() == 1 ? " played item" : " played items");
            gtk_box_append(GTK_BOX(playedBox), label(head, {"title-3"}));
            GtkWidget *list = boxedList();
            for (JsonObject *r : done)
                add(list, r, true);
            gtk_box_append(GTK_BOX(playedBox), list);
        }
    };
    S().watchModel(waiting, "list:listenlater", [render](const ModelChange &) { render(); });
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
    GtkWidget *addBtn = gtk_button_new();
    GtkWidget *addContent = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(addContent), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(addContent), "Add station");
    gtk_button_set_child(GTK_BUTTON(addBtn), addContent);
    onClick(addBtn, [] {
        AdwDialog *d = adw_dialog_new();
        adw_dialog_set_title(d, "Add station");
        adw_dialog_set_content_width(d, 440);
        adw_dialog_set_follows_content_size(d, TRUE);
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hb = adw_header_bar_new();
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        GtkWidget *save = gtk_button_new_with_label("Add");
        gtk_widget_add_css_class(save, "suggested-action");
        gtk_widget_set_sensitive(save, FALSE);
        adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
        adw_header_bar_pack_end(ADW_HEADER_BAR(hb), save);
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
        GtkWidget *group = adw_preferences_group_new();
        setMargins(group, 18, 18, 18, 18);
        GtkWidget *urlRow = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(urlRow), "Stream URL");
        GtkWidget *nameRow = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(nameRow), "Name (optional)");
        GtkWidget *descRow = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(descRow), "Description (optional)");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), urlRow);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), nameRow);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), descRow);
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), group);
        adw_dialog_set_child(d, tv);
        on(urlRow, "changed", [urlRow, save] {
            const char *t = gtk_editable_get_text(GTK_EDITABLE(urlRow));
            gtk_widget_set_sensitive(save, t && *t != '\0');
        });
        onClick(cancel, [d] { adw_dialog_close(d); });
        onClick(save, [d, urlRow, nameRow, descRow] {
            const std::string url = gtk_editable_get_text(GTK_EDITABLE(urlRow));
            const std::string name = gtk_editable_get_text(GTK_EDITABLE(nameRow));
            const std::string desc = gtk_editable_get_text(GTK_EDITABLE(descRow));
            if (!url.empty())
                S().call("addRadioStation", J{{"name", name}, {"url", url}, {"description", desc}});
            adw_dialog_close(d);
        });
        app().present(d);
    });
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), addBtn);
    S().watchModel(holder, "list:myliveradio", [render](const ModelChange &) { render(); });
    render();
    p.onShowing([] { loadList("myliveradio"); S().fetchRows("list:myliveradio", 0, 100); });
    return p.page;
}

// --- Live Radio ------------------------------------------------------------------------------
namespace {
struct RadioState {
    std::string category, filter;
    GtkWidget *chips = nullptr, *stations = nullptr, *local = nullptr, *heading = nullptr;
    Page page;
};
} // namespace

AdwNavigationPage *pageLiveRadio(const NavArgs &args)
{
    listsStyle();
    auto st = std::make_shared<RadioState>();
    st->page = makePage(args, "Live Radio", {true, 1100});
    Page &p = st->page;
    st->local = vbox(12);
    st->chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(st->chips), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(st->chips), 8);
    st->heading = label("", {"title-3"});
    st->stations = vbox(0);
    gtk_box_append(GTK_BOX(p.body), st->local);
    gtk_box_append(GTK_BOX(p.body), st->chips);
    gtk_box_append(GTK_BOX(p.body), st->heading);
    gtk_box_append(GTK_BOX(p.body), st->stations);
    std::weak_ptr<RadioState> weak = st;

    auto renderLocal = [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        clearChildren(s->local);
        JsonArray *arr = jarr(S().propObj("home"), "stations");
        std::vector<JsonObject *> rows;
        for (guint i = 0; i < jlen(arr); ++i)
            if (matches(jat(arr, i), s->filter))
                rows.push_back(jat(arr, i));
        gtk_widget_set_visible(s->local, !rows.empty() && s->category.empty());
        if (rows.empty())
            return;
        gtk_box_append(GTK_BOX(s->local), label("Local stations", {"title-3"}));
        gtk_box_append(GTK_BOX(s->local), stationFlow(rows));
    };
    auto renderStations = [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        clearChildren(s->stations);
        const auto all = modelRows("list:liveradio");
        Model *m = S().model("list:liveradio");
        std::vector<JsonObject *> rows;
        for (JsonObject *r : all)
            if (matches(r, s->filter))
                rows.push_back(r);
        std::string name = "Popular stations";
        if (!s->category.empty()) {
            const auto cats = modelRows("list:radiocategories");
            for (JsonObject *c : cats)
                if (jstr(c, "key") == s->category)
                    name = jstr(c, "title");
        }
        gtk_label_set_text(GTK_LABEL(s->heading), name.c_str());
        gtk_widget_set_margin_top(s->heading, 18);
        gtk_widget_set_margin_bottom(s->heading, 8);
        setCount(s->page, "Live Radio", all.size(), all.size() == 1 ? "station" : "stations");
        if (all.empty()) {
            if (m->known && !m->loading)
                gtk_box_append(GTK_BOX(s->stations), statusPage("loom-radio-symbolic", "No stations", "Roon has no stations in this category."));
            else
                gtk_box_append(GTK_BOX(s->stations), spinnerPage());
            return;
        }
        if (rows.empty()) {
            gtk_box_append(GTK_BOX(s->stations), statusPage("system-search-symbolic", "No stations match “" + s->filter + "”"));
            return;
        }
        gtk_box_append(GTK_BOX(s->stations), stationFlow(rows));
    };
    auto renderChips = [weak, renderStations] {
        auto s = weak.lock();
        if (!s)
            return;
        clearChildren(s->chips);
        GtkWidget *first = nullptr;
        auto add = [&](const std::string &title, const std::string &key) {
            GtkWidget *b = gtk_toggle_button_new_with_label(title.c_str());
            addClasses(b, {"pill", "chip-toggle"});
            if (first)
                gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(first));
            else
                first = b;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), s->category == key);
            on(b, "toggled", [b, key, weak = std::weak_ptr<RadioState>(s)] {
                auto sp = weak.lock();
                if (!sp || !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)) || sp->category == key)
                    return;
                sp->category = key;
                loadList("liveradio", key);
                S().fetchRows("list:liveradio", 0, 100);
            });
            adw_wrap_box_append(ADW_WRAP_BOX(s->chips), b);
        };
        add("Popular", "");
        for (JsonObject *c : modelRows("list:radiocategories"))
            add(jstr(c, "title"), jstr(c, "key"));
        (void)renderStations;
    };
    auto renderAll = [renderLocal, renderStations] {
        renderLocal();
        renderStations();
    };
    S().watchModel(st->stations, "list:liveradio", [renderAll](const ModelChange &) { renderAll(); });
    S().watchModel(st->chips, "list:radiocategories", [renderChips, renderStations](const ModelChange &) {
        renderChips();
        renderStations();
    });
    S().watch(st->local, "home", renderLocal, false);
    FilterBar fb = filterBar(p, "Filter stations", [weak, renderAll](const std::string &t) {
        if (auto s = weak.lock())
            s->filter = t;
        renderAll();
    });
    (void)fb;
    renderChips();
    renderAll();
    p.onShowing([weak] {
        auto s = weak.lock();
        if (!s)
            return;
        loadList("liveradio", s->category);
        loadList("radiocategories");
        S().fetchRows("list:liveradio", 0, 100);
        S().fetchRows("list:radiocategories", 0, 50);
    });
    g_object_set_data_full(G_OBJECT(p.page), "radio-state", new std::shared_ptr<RadioState>(st), +[](gpointer d) { delete static_cast<std::shared_ptr<RadioState> *>(d); });
    return p.page;
}

} // namespace loom::gtk
