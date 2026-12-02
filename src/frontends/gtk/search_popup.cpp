// Roon's top bar search popup (topbar.broo popup_search): a field over the page you are on, the recent searches while it is empty
// (recentSearches), the autocomplete rows while typing (searchSuggest, a spinner while it searches, "No results found"), Up / Down
// through the rows, Enter opens the highlighted one or runs the search, "See all results" opens the Search page, Esc or a click
// elsewhere closes it. Ctrl+F and the header's search button open it.
#include "shell.h"
#include "spacing.h"

#include "widgets.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Popup {
    GtkWidget *pop = nullptr, *entry = nullptr, *list = nullptr, *status = nullptr;
};

void openRow(JsonObject *r, const std::string &terms)
{
    App &a = app();
    const std::string k = jstr(r, "suggestKind").empty() ? jstr(r, "kind") : jstr(r, "suggestKind");
    if (!jstr(r, "oid").empty() && k != "text" && k != "query")
        S().call("addRecentSearch", J{{"kind", jstr(r, "kind")}, {"oid", jstr(r, "oid")}});
    if (k == "artist" || k == "composer")
        a.openArtist(jstr(r, "key"));
    else if (k == "album")
        a.openAlbum(jstr(r, "key"));
    else if (k == "track")
        a.openAlbum(jstr(r, "albumKey"));
    else if (k == "work")
        a.openWork(jstr(r, "key"));
    else if (k == "playlist")
        a.openPlaylist(jstr(r, "oid"));
    else if (k == "genre")
        a.openGenre(jstr(r, "title"));
    else if (k == "tag")
        a.openTag(jstr(r, "key"));
    else {
        const std::string t = jstr(r, "title").empty() ? terms : jstr(r, "title");
        S().call("search", J{{"terms", t}});
        S().call("addRecentSearch", J{{"kind", "query"}, {"title", t}});
        a.go("search", {{"terms", t}});
    }
}

void render(const std::shared_ptr<Popup> &p)
{
    clearChildren(p->list);
    const std::string t = gtk_editable_get_text(GTK_EDITABLE(p->entry));
    JsonArray *rows = nullptr;
    if (t.empty()) {
        rows = S().propArr("recentSearches");
        gtk_label_set_text(GTK_LABEL(p->status), jlen(rows) ? "Recent searches" : "");
    } else {
        JsonObject *sg = S().propObj("searchSuggest");
        const bool mine = jstr(sg, "terms") == t;
        rows = mine ? jarr(sg, "rows") : nullptr;
        gtk_label_set_text(GTK_LABEL(p->status), !mine || jbool(sg, "loading") ? "Searching..." : jlen(rows) ? "" : "No results found");
    }
    gtk_widget_set_visible(p->status, *gtk_label_get_text(GTK_LABEL(p->status)) != 0);
    for (guint i = 0; i < jlen(rows) && i < 10; ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "subtitle").c_str());
        const std::string kind = jstr(r, "suggestKind").empty() ? jstr(r, "kind") : jstr(r, "suggestKind");
        if (kind == "text" || kind == "query")
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("system-search-symbolic"));
        else if (kind == "artist" || kind == "composer")
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(r, "title"), jstr(r, "image"), 32));
        else
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(r, "image"), 32));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, ("search-popup-row-" + std::to_string(i)).c_str());
        J held(r);
        std::weak_ptr<Popup> weak = p;
        on(row, "activated", [held, weak] {
            auto s = weak.lock();
            if (!s)
                return;
            const std::string terms = gtk_editable_get_text(GTK_EDITABLE(s->entry));
            gtk_popover_popdown(GTK_POPOVER(s->pop));
            openRow(held.obj(), terms);
        });
        gtk_list_box_append(GTK_LIST_BOX(p->list), row);
    }
    gtk_widget_set_visible(p->list, jlen(rows) > 0);
}

void seeAll(const std::shared_ptr<Popup> &p)
{
    const std::string t = gtk_editable_get_text(GTK_EDITABLE(p->entry));
    gtk_popover_popdown(GTK_POPOVER(p->pop));
    if (t.empty()) {
        app().search();
        return;
    }
    S().call("search", J{{"terms", t}});
    S().call("addRecentSearch", J{{"kind", "query"}, {"title", t}});
    app().go("search", {{"terms", t}});
}

} // namespace

// Fills a fresh popover for the header's search menu button (its create-popup function).
void searchPopupFor(GtkWidget *menuButton)
{
    auto p = std::make_shared<Popup>();
    p->pop = gtk_popover_new();
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menuButton), p->pop);
    gtk_widget_set_name(p->pop, "search-popup");
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::s);
    gtk_widget_set_size_request(box, std::min(420, std::max(280, gtk_widget_get_width(GTK_WIDGET(app().win)) - 40)), -1);
    p->entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(p->entry), "Search");
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(p->entry), 250);
    gtk_widget_set_name(p->entry, "search-popup-entry");
    gtk_box_append(GTK_BOX(box), p->entry);
    p->status = label("", {"dim-label", "caption"});
    gtk_box_append(GTK_BOX(box), p->status);
    p->list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(p->list), GTK_SELECTION_SINGLE);
    gtk_widget_add_css_class(p->list, "boxed-list");
    gtk_widget_set_name(p->list, "search-popup-list");
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 420);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), p->list);
    gtk_box_append(GTK_BOX(box), sw);
    GtkWidget *all = gtk_button_new_with_label("See all results");
    addClasses(all, {"flat"});
    gtk_widget_set_name(all, "search-popup-all");
    gtk_box_append(GTK_BOX(box), all);
    gtk_popover_set_child(GTK_POPOVER(p->pop), box);
    std::weak_ptr<Popup> weak = p;
    onClick(all, [weak] {
        if (auto s = weak.lock())
            seeAll(s);
    });
    on(p->entry, "search-changed", [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(s->entry));
        if (!t.empty())
            S().call("searchSuggest", J{{"terms", t}});
        render(s);
    });
    on(p->entry, "activate", [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        if (GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(s->list)))
            g_signal_emit_by_name(row, "activate");
        else
            seeAll(s);
    });
    // Up / Down through the rows (the cursor starts on none)
    GtkEventController *keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect_data(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType, gpointer ud) -> gboolean {
        auto s = static_cast<std::weak_ptr<Popup> *>(ud)->lock();
        if (!s || (key != GDK_KEY_Down && key != GDK_KEY_Up))
            return FALSE;
        GtkListBoxRow *cur = gtk_list_box_get_selected_row(GTK_LIST_BOX(s->list));
        const int i = (cur ? gtk_list_box_row_get_index(cur) : -1) + (key == GDK_KEY_Down ? 1 : -1);
        if (GtkListBoxRow *next = i >= 0 ? gtk_list_box_get_row_at_index(GTK_LIST_BOX(s->list), i) : nullptr)
            gtk_list_box_select_row(GTK_LIST_BOX(s->list), next);
        else if (i < 0)
            gtk_list_box_unselect_all(GTK_LIST_BOX(s->list));
        return TRUE;
    }), new std::weak_ptr<Popup>(p), +[](gpointer d, GClosure *) { delete static_cast<std::weak_ptr<Popup> *>(d); }, GConnectFlags(0));
    gtk_widget_add_controller(p->entry, keys);
    S().watchMany(p->list, {"searchSuggest", "recentSearches"}, [weak] {
        if (auto s = weak.lock())
            render(s);
    });
    // the popup owns its state; it goes when it closes
    g_object_set_data_full(G_OBJECT(p->pop), "state", new std::shared_ptr<Popup>(p), +[](gpointer d) { delete static_cast<std::shared_ptr<Popup> *>(d); });
    g_signal_connect(p->pop, "closed", cb(+[](GtkPopover *, gpointer) { S().call("searchSuggestClear"); }), nullptr);
    S().call("loadRecentSearches");
    setStepAction(p->entry, [weak](const std::string &t) {   // act:search-popup-entry=<text>
        if (auto s = weak.lock())
            gtk_editable_set_text(GTK_EDITABLE(s->entry), t.c_str());
    });
    g_signal_connect(p->pop, "show", cb(+[](GtkWidget *, gpointer e) { gtk_widget_grab_focus(GTK_WIDGET(e)); }), p->entry);
}

} // namespace loom::gtk
