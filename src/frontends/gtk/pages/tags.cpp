// Tags (DMS TagsPage / TagPage / CreateTagDialog, Roon [N3]): "My Tags" with a scope menu (My Tags,
// other profiles, the Shared Tags switch, New Tag…), sort and filter; and a tag's page with one
// section per kind, a play split and ⋯ (Rename, Shared, Delete).
#include "lists.h"
#include "../spacing.h"
#include "detail_more.h"

#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *view() { return S().propObj("tagsView"); }

void setView(const J &delta)
{
    S().setProp("tagsView", Jv(delta));
}

void createTagDialog()
{
    promptDialog("Create tag", {}, "Name", {}, "Create", [](const std::string &name) {
        S().call("createTag", J{{"name", name}, {"forAlbum", false}});
        S().call("loadList", J{{"name", "tags"}});
    });
}

std::string profileName(const std::string &id)
{
    JsonArray *ps = S().propArr("profiles");
    for (guint i = 0; i < jlen(ps); ++i)
        if (jstr(jat(ps, i), "id") == id)
            return jstr(jat(ps, i), "name");
    return {};
}

GtkWidget *tagBadge(bool smart, int size)
{
    GtkWidget *b = gtk_center_box_new();
    gtk_widget_add_css_class(b, "tag-badge");
    gtk_widget_set_size_request(b, size, size);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    GtkWidget *ic = gtk_image_new_from_icon_name(smart ? "loom-playlist-smart-symbolic" : "loom-tag-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ic), size / 2);
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(b), ic);
    return b;
}

struct TagsState {
    Page page;
    GtkWidget *scope = nullptr, *sort = nullptr, *list = nullptr, *empty = nullptr;
    Actions actions;
    bool filtering = false;
    Selection sel;   // Roon's selection bar on the tags: Play (Shuffle), ⋯, Delete
};

} // namespace

// --- Tags ------------------------------------------------------------------------------------
AdwNavigationPage *pageTags(const NavArgs &args)
{
    listsStyle();
    auto st = std::make_shared<TagsState>();
    st->page = makePage(args, "My Tags", {true, 900});
    Page &p = st->page;

    // Scope (whose tags, shared, new) and sort live in one row above the list.
    GtkWidget *tools = hbox(sp::s);
    st->scope = gtk_menu_button_new();
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(st->scope), TRUE);
    gtk_widget_set_tooltip_text(st->scope, "Whose tags");
    st->sort = gtk_menu_button_new();
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(st->sort), TRUE);
    gtk_widget_set_tooltip_text(st->sort, "Sort by");
    gtk_box_append(GTK_BOX(tools), st->scope);
    gtk_box_append(GTK_BOX(tools), spacer());
    gtk_box_append(GTK_BOX(tools), st->sort);
    gtk_box_append(GTK_BOX(p.body), tools);

    st->list = boxedList();
    st->empty = vbox(0);
    gtk_box_append(GTK_BOX(p.body), st->list);
    gtk_box_append(GTK_BOX(p.body), st->empty);

    // The filter: a search bar under the header, sent to the Core (it filters the query).
    GtkWidget *entry = delayedEntry("Filter tags", 300, [](const std::string &t) { setView(J{{"filter", t}}); });
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 420);
    adw_clamp_set_child(ADW_CLAMP(clamp), entry);
    GtkWidget *bar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(bar), clamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(bar), GTK_EDITABLE(entry));
    adw_toolbar_view_add_top_bar(p.toolbar, bar);
    GtkWidget *filterToggle = headerButton("loom-filter-symbolic", "Filter", "Filter (/)", true);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), filterToggle);
    g_object_bind_property(filterToggle, "active", bar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    on(bar, "notify::search-mode-enabled", [bar, entry] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(bar)) && gtk_editable_get_text(GTK_EDITABLE(entry))[0]) {
            delayedEntrySet(entry, "");
            setView(J{{"filter", ""}});
        }
    });

    {
        Selection &sel = st->sel;
        sel.surface = "tags";
        sel.kind = "tag";
        sel.context = "grid";
        sel.allIds = [] {
            std::vector<std::string> v;
            Model *m = S().model("list:tags");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i))
                    v.push_back(jstr(r, "oid"));
            return v;
        };
        sel.singleHint = [](const std::string &oid) {
            J hint{{"context", "grid"}, {"subtitle", "Tag"}};
            Model *m = S().model("list:tags");
            for (int i = 0; i < m->count(); ++i)
                if (JsonObject *r = m->row(i); r && jstr(r, "oid") == oid)
                    hint.set("title", jstr(r, "title")).set("shared", jbool(r, "shared"));
            return hint;
        };
        attachSelection(p, sel, "Select tags");
    }

    Actions &a = st->actions;
    a.radio("scope", "", [](const std::string &profile) { setView(J{{"profile", profile}}); });
    a.toggle("shared", true, [](bool on) { setView(J{{"shared", on}}); });
    a.add("new", [] { createTagDialog(); });
    a.radio("sort", "name", [](const std::string &key) { setView(J{{"sort", key}}); });
    a.install(st->scope, "tags");
    a.install(st->sort, "tags");

    std::weak_ptr<TagsState> weak = st;
    auto refresh = [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        JsonObject *v = view();
        const std::string profile = jstr(v, "profile");
        s->actions.setRadio("scope", profile);
        s->actions.setToggle("shared", jbool(v, "shared", true));
        const std::string sort = jstr(v, "sort").empty() ? "name" : jstr(v, "sort");
        s->actions.setRadio("sort", sort);

        const std::string other = profileName(profile);
        const std::string scopeTitle = other.empty() ? "My Tags" : other + "’s Tags";
        gtk_menu_button_set_label(GTK_MENU_BUTTON(s->scope), scopeTitle.c_str());
        gtk_menu_button_set_label(GTK_MENU_BUTTON(s->sort), sort == "created" ? "By date created" : sort == "modified" ? "By date modified" : "By name");

        GMenu *menu = g_menu_new();
        GMenu *who = g_menu_new();
        menuItem(who, "My Tags", "tags.scope", "");
        JsonArray *ps = S().propArr("profiles");
        for (guint i = 0; i < jlen(ps); ++i) {
            if (jstr(jat(ps, i), "id") == S().propStr("profileId"))
                continue;
            menuItem(who, jstr(jat(ps, i), "name") + "’s Tags", "tags.scope", jstr(jat(ps, i), "id").c_str());
        }
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(who));
        GMenu *shared = g_menu_new();
        menuItem(shared, "Shared Tags", "tags.shared");
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(shared));
        GMenu *newTag = g_menu_new();
        menuItem(newTag, "New Tag…", "tags.new");
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(newTag));
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(s->scope), G_MENU_MODEL(menu));
        for (GObject *o : {G_OBJECT(menu), G_OBJECT(who), G_OBJECT(shared), G_OBJECT(newTag)})
            g_object_unref(o);

        GMenu *sortMenu = g_menu_new();
        GMenu *sortSec = g_menu_new();
        menuItem(sortSec, "Name", "tags.sort", "name");
        menuItem(sortSec, "Date created", "tags.sort", "created");
        menuItem(sortSec, "Date modified", "tags.sort", "modified");
        g_menu_append_section(sortMenu, "Sort by", G_MENU_MODEL(sortSec));
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(s->sort), G_MENU_MODEL(sortMenu));
        g_object_unref(sortMenu);
        g_object_unref(sortSec);
    };

    auto render = [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        JsonObject *v = view();
        const std::string filter = jstr(v, "filter");
        S().ensureAll("list:tags");
        Model *m = S().model("list:tags");
        clearChildren(s->list);
        clearChildren(s->empty);
        const std::string profile = jstr(v, "profile");
        const std::string other = profileName(profile);
        const std::string title = other.empty() ? "My Tags" : other + "’s Tags";
        const int n = m->count();
        s->page.setTitle(title, n == 0 ? std::string() : n == 1 ? "1 tag" : std::to_string(n) + " tags");
        for (int i = 0; i < n; ++i) {
            JsonObject *r = m->row(i);
            if (!r)
                continue;
            const bool smart = jstr(r, "subtitle").rfind("Smart", 0) == 0;
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
            if (!jstr(r, "subtitle").empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "subtitle").c_str());
            GtkWidget *badge = tagBadge(smart, 40);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), badge);
            if (!jstr(r, "trailing").empty())
                {
                std::string tr = jstr(r, "trailing");
                if (tr == "1 items")
                    tr = "1 item";
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(tr, {"dim-label", "numeric"}));
            }
            const std::string key = jstr(r, "key"), toid = jstr(r, "oid");   // the Tag object: loomd refuses a TagId sent as oid
            const J rowHint{{"title", jstr(r, "title")}, {"subtitle", "Tag"}, {"context", "grid"}, {"shared", jbool(r, "shared")}};
            GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
            gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
            gtk_widget_set_sensitive(more, !toid.empty());
            onClick(more, [more, toid, rowHint] { openItemMenu(more, "tag", toid, rowHint); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), more);
            if (!toid.empty())
                onContextMenu(row, [row, toid, rowHint](double x, double y) { openItemMenuAt(row, x, y, "tag", toid, rowHint); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            Selection *sel = &s->sel;
            if (!toid.empty()) {
                // selecting: a check in front of the row, and a click picks the tag instead of opening it
                GtkWidget *check = gtk_check_button_new();
                addClasses(check, {"selection-mode"});
                gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
                gtk_widget_set_name(check, "row-check");
                gtk_widget_set_visible(check, sel->on());
                g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
                gtk_accessible_update_property(GTK_ACCESSIBLE(check), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Select " + jstr(r, "title")).c_str(), -1);
                sel->attach(check, [toid] { return toid; });
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            }
            setRowActivate(row, [key, toid, sel] {
                if (!toid.empty() && sel->ctrlClick(toid))
                    return;
                if (sel->on() && !toid.empty())
                    sel->toggle(toid);
                else
                    app().openTag(key);
            });
            gtk_list_box_append(GTK_LIST_BOX(s->list), row);
        }
        gtk_widget_set_visible(s->list, n > 0);
        gtk_widget_set_visible(s->empty, n == 0 && jbool(v, "ready"));
        if (n == 0 && jbool(v, "ready")) {
            if (!filter.empty())
                gtk_box_append(GTK_BOX(s->empty), statusPage("system-search-symbolic", "No tags match “" + filter + "”"));
            else
                gtk_box_append(GTK_BOX(s->empty), statusPage("loom-tag-symbolic", "You have no tags", "Tag albums, tracks and artists from their pages, or make one here.", "New Tag…",
                                                              [] { createTagDialog(); }));
        } else if (n == 0) {
            gtk_box_append(GTK_BOX(s->empty), spinnerPage());
            gtk_widget_set_visible(s->empty, true);
        }
    };
    S().watchMany(st->scope, {"tagsView", "profiles", "profileId"}, refresh);
    S().watchMany(st->list, {"tagsView"}, render, false);
    S().watchModel(st->list, "list:tags", [render](const ModelChange &) { render(); });
    render();
    p.onShowing([] {
        S().call("loadList", J{{"name", "tags"}});
        S().fetchRows("list:tags", 0, 100);
    });
    g_object_set_data_full(G_OBJECT(p.page), "tags-state", new std::shared_ptr<TagsState>(st), +[](gpointer d) { delete static_cast<std::shared_ptr<TagsState> *>(d); });
    return p.page;
}

// --- Tag -------------------------------------------------------------------------------------
namespace {

struct TagPageState {
    Page page;
    std::string id, filter;
    GtkWidget *hero = nullptr, *content = nullptr, *filterToggle = nullptr;
    Actions actions;
    bool filtering = false;
};

std::string summary(JsonObject *info)
{
    JsonObject *c = jobj(info, "counts");
    static const struct {
        const char *k, *one, *many;
    } names[] = {{"album", "album", "albums"}, {"artist", "artist", "artists"}, {"composer", "composer", "composers"}, {"track", "track", "tracks"},
                 {"genre", "genre", "genres"}, {"work", "composition", "compositions"}, {"tag", "tag", "tags"}, {"playlist", "playlist", "playlists"}};
    std::string out;
    for (const auto &n : names) {
        const gint64 v = jint(c, n.k, 0);
        if (v > 0)
            out += (out.empty() ? "" : ", ") + std::to_string(v) + " " + (v == 1 ? n.one : n.many);
    }
    return out;
}

bool itemMatches(JsonObject *r, const std::string &f)
{
    if (f.empty())
        return true;
    const std::string n = lower(f);
    return lower(jstr(r, "title")).find(n) != std::string::npos || lower(jstr(r, "subtitle")).find(n) != std::string::npos;
}

void openRow(JsonObject *r)
{
    const std::string k = jstr(r, "kind");
    App &a = app();
    if (k == "track")
        S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
    else if (k == "playlist")
        a.openPlaylist(jstr(r, "oid"));
    else if (k == "genre")
        a.openGenre(jstr(r, "title"));
    else if (k == "tag")
        a.openTag(jstr(r, "key"));
    else if (k == "work")
        a.openWork(jstr(r, "key"));
    else if (k == "album")
        a.openAlbum(jstr(r, "key"));
    else if (k == "artist" || k == "composer")
        a.openArtist(jstr(r, "key"));
}

GtkWidget *sectionFor(const std::string &kind, const std::string &title, const std::vector<JsonObject *> &rows)
{
    GtkWidget *sec = vbox(sp::m);
    gtk_box_append(GTK_BOX(sec), sectionHeader(title, label(std::to_string(rows.size()), {"dim-label", "numeric"})));
    if (kind == "album" || kind == "artist" || kind == "composer") {
        const bool round = kind != "album";
        GtkWidget *fb = cellsFlow();
        for (JsonObject *r : rows) {
            auto *cell = new AlbumCell(CellOptions{round, round ? 150 : 168, !round, round ? "artist" : "album"});
            cell->set(r);
            if (!round)
                cell->setLines(jstr(r, "subtitle"), jstr(r, "detail"));
            cell->onOpen = [](JsonObject *o) { openRow(o); };
            flowAppend(fb, cell->widget());
        }
        gtk_box_append(GTK_BOX(sec), fb);
        return sec;
    }
    GtkWidget *list = boxedList();
    for (JsonObject *r : rows) {
        const bool track = kind == "track";
        ResultOpts o;
        o.art = 48;
        o.menu = (track || kind == "playlist" || kind == "work") && !jstr(r, "oid").empty();
        o.play = track;
        o.trackKey = track ? jstr(r, "trackKey") : std::string();
        o.placeholder = kind == "playlist" ? "loom-playlist-symbolic" : track ? "audio-x-generic-symbolic" : kind == "work" ? "loom-composition-symbolic"
                      : kind == "genre" ? "view-grid-symbolic" : "loom-tag-symbolic";
        std::string line2 = jstr(r, "subtitle");
        if (track && !jstr(r, "albumTitle").empty())
            line2 += (line2.empty() ? "" : " · ") + jstr(r, "albumTitle");
        ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), line2, o);
        if (!jstr(r, "trailing").empty())
            gtk_box_append(GTK_BOX(row.trail), label(jstr(r, "trailing"), {"dim-label", "numeric", "caption"}));
        J copy(r);
        if (row.playButton)
            onClick(row.playButton, [copy] { openRow(copy.obj()); });
        if (row.more) {
            GtkWidget *more = row.more;
            auto tagOid = [] {
                JsonObject *info = S().propObj("tagInfo");
                return jstr(info, "oid");
            };
            onClick(more, [more, copy, tagOid] { trackMenuFor(more, copy.obj(), "tagItem", J{{"tagOid", tagOid()}}); });
            onContextMenu(row.root, [root = row.root, copy, tagOid](double x, double y) {
                if (!jstr(copy.obj(), "oid").empty())
                    atPointer(root, x, y, [&] { trackMenuFor(root, copy.obj(), "tagItem", J{{"tagOid", tagOid()}}); });
            });
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row.root);
        setRowActivate(gtk_widget_get_parent(row.root), [copy] { openRow(copy.obj()); });
    }
    gtk_box_append(GTK_BOX(sec), list);
    return sec;
}

void deleteTagConfirm(const std::string &oid, const std::string &name)
{
    AdwDialog *d = adw_alert_dialog_new("Delete tag?", ("Are you sure you want to delete the tag “" + name + "”?").c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "delete", "Delete", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "delete", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "cancel");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer data) {
        if (g_strcmp0(resp, "delete"))
            return;
        S().call("deleteTag", J{{"oid", *static_cast<std::string *>(data)}});
        S().call("loadList", J{{"name", "tags"}});
        app().back();
    }), new std::string(oid), +[](gpointer p, GClosure *) { delete static_cast<std::string *>(p); }, GConnectFlags(0));
    app().present(d);
}

void renderTag(const std::shared_ptr<TagPageState> &st)
{
    clearChildren(st->hero);
    clearChildren(st->content);
    JsonObject *info = S().propObj("tagInfo");
    const bool current = jstr(info, "id") == st->id;
    const std::string state = current ? jstr(info, "state") : std::string("loading");
    const bool smart = jbool(info, "smart"), shared = jbool(info, "shared");
    const std::string name = current ? jstr(info, "name") : std::string();
    const gint64 count = jint(info, "count", 0);
    const std::string sum = summary(info);
    std::string sub;
    if (state == "loading")
        sub = "Loading…";
    else {
        if (smart)
            sub = "Smart tag";
        if (shared)
            sub += (sub.empty() ? "" : " · ") + std::string("Shared");
        if (!sum.empty())
            sub += (sub.empty() ? "" : " · ") + sum;
    }
    st->page.setTitle(name.empty() ? "Tag" : name, "");

    const bool narrow = st->page.narrow();
    GtkWidget *row = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, sp::l);
    GtkWidget *badge = tagBadge(smart, narrow ? 96 : 128);
    if (narrow)
        gtk_widget_set_halign(badge, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), badge);
    GtkWidget *info_ = vbox(sp::s);
    gtk_widget_set_valign(info_, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(info_, TRUE);
    GtkWidget *title = label(name.empty() ? (state == "notfound" ? "Tag" : "") : name, {"hero-title"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_box_append(GTK_BOX(info_), title);
    GtkWidget *subtitle = label(sub, {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_box_append(GTK_BOX(info_), subtitle);
    if (current)   // the sample-image mosaic, the counts and "View all"
        if (GtkWidget *tx = tagHeaderExtras(info, jstr(info, "oid")))
            gtk_box_append(GTK_BOX(info_), tx);
    if (current && state == "ready") {
        GtkWidget *buttons = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
        if (smart || count > 0) {
            const std::string id = st->id;
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("tag", [id](const std::string &how) { S().call("playTag", J{{"id", id}, {"how", how}}); }));
        }
        if (!smart) {
            GtkWidget *mb = iconButton("view-more-symbolic", "More", {"circular"});
            gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
            gtk_widget_set_name(mb, "tag-more");
            const std::string tagOid = jstr(info, "oid");
            gtk_widget_set_sensitive(mb, !tagOid.empty());
            onClick(mb, [mb, tagOid, name, shared] {
                openItemMenu(mb, "tag", tagOid, J{{"title", name}, {"subtitle", "Tag"}, {"shared", shared}, {"context", "tagPage"}});
            });
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), mb);
        }
        gtk_box_append(GTK_BOX(info_), buttons);
    }
    gtk_box_append(GTK_BOX(row), info_);
    if (narrow) {
        for (GtkWidget *l : {title, subtitle}) {
            gtk_label_set_xalign(GTK_LABEL(l), 0.5f);
            gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        }
        gtk_widget_set_halign(info_, GTK_ALIGN_CENTER);
    }
    gtk_box_append(GTK_BOX(st->hero), row);
    gtk_widget_set_visible(st->filterToggle, current && state == "ready" && count > 0);

    // Sections in Roon's card order.
    if (state == "loading") {
        gtk_box_append(GTK_BOX(st->content), spinnerPage());
        return;
    }
    if (state == "notfound") {
        gtk_box_append(GTK_BOX(st->content), statusPage("loom-tag-symbolic", "This tag was not found in your library."));
        return;
    }
    if (state == "error") {
        gtk_box_append(GTK_BOX(st->content), statusPage("dialog-error-symbolic", "Roon couldn’t open this tag (" + jstr(info, "status") + ")."));
        return;
    }
    if (smart) {
        gtk_box_append(GTK_BOX(st->content), statusPage("loom-playlist-smart-symbolic", "Roon fills this smart tag from its rules.", "Play it to hear what it holds right now."));
        return;
    }
    S().ensureAll("list:tagItems");
    Model *m = S().model("list:tagItems");
    static const struct {
        const char *kind, *title;
    } order[] = {{"album", "Albums"}, {"artist", "Artists"}, {"composer", "Composers"}, {"track", "Tracks"},
                 {"genre", "Genres"}, {"work", "Compositions"}, {"tag", "Tags"}, {"playlist", "Playlists"}};
    bool any = false;
    for (const auto &o : order) {
        std::vector<JsonObject *> rows;
        for (int i = 0; i < m->count(); ++i) {
            JsonObject *r = m->row(i);
            if (r && jstr(r, "kind") == o.kind && itemMatches(r, st->filter))
                rows.push_back(r);
        }
        if (rows.empty())
            continue;
        any = true;
        gtk_box_append(GTK_BOX(st->content), sectionFor(o.kind, o.title, rows));
    }
    if (!any) {
        if (!st->filter.empty())
            gtk_box_append(GTK_BOX(st->content), statusPage("system-search-symbolic", "Nothing in this tag matches “" + st->filter + "”."));
        else if (m->loading || (m->count() == 0 && count > 0))
            gtk_box_append(GTK_BOX(st->content), spinnerPage());
        else
            gtk_box_append(GTK_BOX(st->content), statusPage("loom-tag-symbolic", "This tag is empty.", "Add albums, tracks or artists to it from their pages."));
    }
}

} // namespace

AdwNavigationPage *pageTag(const NavArgs &args)
{
    listsStyle();
    auto st = std::make_shared<TagPageState>();
    st->page = makePage(args, "Tag", {true, 1100});
    st->id = args.get("id");
    Page &p = st->page;
    st->hero = vbox(0);
    st->content = vbox(sp::xl);
    gtk_box_append(GTK_BOX(p.body), st->hero);
    gtk_box_append(GTK_BOX(p.body), st->content);
    std::weak_ptr<TagPageState> weak = st;

    // Filter (client side, by title and subtitle).
    GtkWidget *entry = delayedEntry("Filter this tag", 200, [weak](const std::string &t) {
        if (auto s = weak.lock()) {
            s->filter = t;
            renderTag(s);
        }
    });
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 420);
    adw_clamp_set_child(ADW_CLAMP(clamp), entry);
    GtkWidget *bar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(bar), clamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(bar), GTK_EDITABLE(entry));
    adw_toolbar_view_add_top_bar(p.toolbar, bar);
    st->filterToggle = headerButton("loom-filter-symbolic", "Filter", "Filter (/)", true);
    gtk_widget_set_visible(st->filterToggle, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), st->filterToggle);
    g_object_bind_property(st->filterToggle, "active", bar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    on(bar, "notify::search-mode-enabled", [bar, entry, weak] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(bar)) && gtk_editable_get_text(GTK_EDITABLE(entry))[0]) {
            delayedEntrySet(entry, "");
            if (auto s = weak.lock()) {
                s->filter.clear();
                renderTag(s);
            }
        }
    });

    st->actions.add("rename", [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        JsonObject *info = S().propObj("tagInfo");
        const std::string oid = jstr(info, "oid");
        promptDialog("Rename tag", {}, "Name", jstr(info, "name"), "Save", [oid](const std::string &n) {
            S().call("renameTag", J{{"oid", oid}, {"name", n}});
        });
    });
    st->actions.add("delete", [] {
        JsonObject *info = S().propObj("tagInfo");
        const std::string oid = jstr(info, "oid");
        deleteTagConfirm(oid, jstr(info, "name"));
    });

    S().watch(st->content, "tagInfo", [weak] {
        if (auto s = weak.lock())
            renderTag(s);
    }, false);
    S().watchModel(st->content, "list:tagItems", [weak](const ModelChange &) {
        if (auto s = weak.lock())
            renderTag(s);
    });
    p.onLayout(st->hero, [weak](bool) {
        if (auto s = weak.lock())
            renderTag(s);
    });
    p.onShowing([weak] {
        auto s = weak.lock();
        if (!s)
            return;
        S().call("openTag", J{{"id", s->id}});
        S().fetchRows("list:tagItems", 0, 125);
    });
    g_object_set_data_full(G_OBJECT(p.page), "tag-state", new std::shared_ptr<TagPageState>(st), +[](gpointer d) { delete static_cast<std::shared_ptr<TagPageState> *>(d); });
    return p.page;
}

} // namespace loom::gtk
