// Roon's artist page beyond the basics (artistdetails.broo): relatives, the view-all menu, the release tabs, the
// one-box strips with their view-all pages, the Discography bar and Recordings view, the Shows tab, the Essentials deck.
#include "detail_more.h"

#include "../menus.h"
#include "../nowplaying.h"
#include "browse.h"

#include <adwaita.h>

#include <algorithm>
#include <map>
#include <memory>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

JsonObject *viewOf(JsonObject *ar, const char *field) { return jobj(ar, field); }
} // namespace

namespace {
struct PendingRecordings {
    std::string artistKey, composerOid, composerName;
} g_pendingRec;
} // namespace

std::function<void(JsonObject *)> composerPersonOpener(const std::string &prop, const std::string &field)
{
    if (prop != "artist" || (field != "topPerformers" && field != "topConductors" && field != "topEnsembles"))
        return {};
    JsonObject *ar = S().propObj("artist");
    const std::string oid = jstr(ar, "oid"), name = jstr(ar, "name");
    if (oid.empty())
        return {};
    return [oid, name](JsonObject *p) {
        const std::string key = jstr(p, "key");
        if (key.empty())
            return;
        g_pendingRec = {key, oid, name};
        app().openArtist(key);
    };
}

namespace {
struct PendingWorks {
    std::string artistKey, form;
} g_pendingWorks;
} // namespace

void openComposerCompositions(const std::string &composerKey, const std::string &form)
{
    if (composerKey.empty())
        return;
    g_pendingWorks = {composerKey, form};
    app().openArtist(composerKey);
}

void applyPendingComposerWorks(GtkWidget *stack, const std::string &artistKey)
{
    if (g_pendingWorks.artistKey.empty() || g_pendingWorks.artistKey != artistKey)
        return;
    if (!adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), "compositions"))
        return;   // the tab arrives with the composer's works: try again on the next update
    const PendingWorks p = g_pendingWorks;
    g_pendingWorks = {};
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), "compositions");
    if (!p.form.empty()) {
        J focus = J{{"column", "form"}, {"id", p.form}, {"text", p.form}, {"exclude", false}};
        S().call("artistWorksView", mergedView(jobj(S().propObj("artist"), "worksView"), {{"focus", Jv::array({Jv(focus)})}}));
    }
}

void applyPendingComposerRecordings(GtkWidget *stack, const std::string &artistKey)
{
    if (g_pendingRec.artistKey.empty() || g_pendingRec.artistKey != artistKey)
        return;
    const PendingRecordings p = g_pendingRec;
    g_pendingRec = {};
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), "discography");
    artistDiscoMode() = "recordings";
    J focus = J{{"column", "composers"}, {"id", p.composerOid}, {"text", p.composerName}, {"exclude", false}};
    S().call("artistRecordingsView", J{{"view", J{{"focus", Jv::array({Jv(focus)})}, {"complete", true}}}});
    if (artistDiscoRefresh())
        artistDiscoRefresh()();
}

std::string &artistDiscoMode()
{
    static std::string mode = "albums";
    return mode;
}
std::function<void()> &artistDiscoRefresh()
{
    static std::function<void()> fn;
    return fn;
}

namespace {

// The stored view with one member changed (artistDiscographyView / artistRecordingsView take the whole view).
J viewWith(JsonObject *v, const char *key, const Jv &value)
{
    J out = v ? J(v) : J();
    out.set(key, value);
    return out;
}

GtkWidget *dropDown(const std::vector<std::string> &items, guint selected, const char *name)
{
    GtkStringList *sl = gtk_string_list_new(nullptr);
    for (const auto &i : items)
        gtk_string_list_append(sl, i.c_str());
    GtkWidget *dd = gtk_drop_down_new(G_LIST_MODEL(sl), nullptr);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), selected);
    gtk_widget_set_name(dd, name);
    gtk_widget_set_valign(dd, GTK_ALIGN_CENTER);
    return dd;
}
} // namespace

GtkWidget *artistRelatives(JsonObject *ar)
{
    JsonArray *rel = jarr(ar, "relatives");
    GtkWidget *box = vbox(12);
    for (guint i = 0; i < jlen(rel); ++i) {
        JsonObject *r = jat(rel, i);
        JsonArray *people = jarr(r, "people");
        if (!jlen(people))
            continue;
        // members are people tiles, the other relations a line of names
        if (jstr(r, "field") == "Members") {
            gtk_box_append(GTK_BOX(box), peopleShelf(jstr(r, "heading"), people));
            continue;
        }
        GtkWidget *f = vbox(2);
        gtk_box_append(GTK_BOX(f), label(jstr(r, "heading"), {"dim-label", "caption-heading"}));
        if (GtkWidget *cl = creditLine(people, "")) {
            gtk_label_set_wrap(GTK_LABEL(cl), TRUE);
            gtk_box_append(GTK_BOX(f), cl);
        }
        gtk_box_append(GTK_BOX(box), f);
    }
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

GtkWidget *artistViewAllMenu(JsonObject *ar)
{
    // menu_artist_view_all: the track or album browser with this artist as the Focus
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "View all");
    addClasses(mb, {"pill-small"});
    gtk_widget_set_name(mb, "artist-viewall");
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 4);
    const std::string key = jstr(ar, "key"), name = jstr(ar, "name");
    // the performer object id the artist's item menu carries ("View albums in library": open.performer), read at the click
    auto resolve = [key]() -> std::string {
        std::function<std::string(JsonNode *)> performerOf = [&](JsonNode *n) -> std::string {
            if (JsonObject *o = jobj(n)) {
                if (jstr(o, "id") == "viewAlbums" || jstr(o, "id") == "viewTracks")
                    return jstr(jobj(o, "open"), "performer");
                GList *ms = json_object_get_members(o);
                std::string found;
                for (GList *m = ms; m && found.empty(); m = m->next)
                    found = performerOf(json_object_get_member(o, static_cast<const char *>(m->data)));
                g_list_free(ms);
                return found;
            }
            if (JsonArray *a = jarr(n))
                for (guint i = 0; i < jlen(a); ++i)
                    if (std::string f = performerOf(json_array_get_element(a, i)); !f.empty())
                        return f;
            return {};
        };
        JsonObject *tm = S().propObj("trackMenu");
        std::string id = jstr(tm, "kind") == "artist" ? performerOf(jmember(tm, "menu")) : std::string();
        if (id.empty())
            id = jstr(S().propObj("artist"), "oid");
        return id.empty() ? key : id;
    };
    auto item = [&](const char *text, const char *wname, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, wname);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    item("View all tracks", "artist-viewall-tracks", [resolve, name] {
        const std::string id = resolve();
        S().call("browserView", J{{"page", "tracks"}, {"view", J{{"focus", Jv::array({J{{"column", "performers"}, {"id", id}, {"text", name}, {"exclude", false}}})}}}});
        app().go("tracks");
    });
    item("View all albums", "artist-viewall-albums", [resolve, name] {
        const std::string id = resolve();
        S().setProp("albumsView", J{{"focus", Jv::array({J{{"column", "performers"}, {"id", id}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
        app().go("albums");
    });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

GtkWidget *artistReleaseTabs(JsonObject *ar, std::function<void()> toDiscography)
{
    // performer_recommended_albums: tabs "Recommended", "Latest", "Appearances" (those with items) and "Discography"
    std::vector<std::pair<std::string, std::string>> tabs;
    for (auto [f, t] : {std::pair<const char *, const char *>{"recommended", "Recommended"}, {"latest", "Latest"}, {"appearsOn", "Appearances"}})
        if (jlen(jarr(ar, f)))
            tabs.emplace_back(f, t);
    if (tabs.empty())
        return nullptr;
    GtkWidget *box = vbox(10);
    GtkWidget *head = hbox(8);
    GtkWidget *stack = gtk_stack_new();
    gtk_stack_set_vhomogeneous(GTK_STACK(stack), FALSE);
    for (const auto &[f, t] : tabs) {
        std::vector<JsonObject *> rows;
        for (guint i = 0; i < jlen(jarr(ar, f.c_str())); ++i)
            rows.push_back(jat(jarr(ar, f.c_str()), i));
        gtk_stack_add_titled(GTK_STACK(stack), hscroller(albumFlow(rows, 150)), f.c_str(), t.c_str());
    }
    GtkWidget *sw = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(sw), GTK_STACK(stack));
    gtk_widget_set_name(sw, "artist-release-tabs");
    gtk_box_append(GTK_BOX(head), sw);
    GtkWidget *disco = gtk_button_new_with_label("Discography");
    addClasses(disco, {"flat"});
    gtk_widget_set_name(disco, "artist-to-discography");
    onClick(disco, toDiscography);
    gtk_box_append(GTK_BOX(head), disco);
    gtk_box_append(GTK_BOX(box), head);
    gtk_box_append(GTK_BOX(box), stack);
    return box;
}

GtkWidget *artistMoreStrips(JsonObject *ar)
{
    GtkWidget *box = vbox(24);
    const std::string name = jstr(ar, "name");
    // featured collaboration (albums and tracks) and "Performing the music of"
    if (JsonObject *fc = jobj(ar, "featuredCollaboration")) {
        JsonArray *people = jarr(fc, "people");
        std::string with;
        for (guint i = 0; i < jlen(people); ++i)
            with += (with.empty() ? "" : ", ") + jstr(jat(people, i), "name");
        if (jlen(jarr(fc, "albums")))
            gtk_box_append(GTK_BOX(box), viewAllShelf("With " + with, "artist", "featuredCollaboration.albums", "albums", jarr(fc, "albums")));
        if (jlen(jarr(fc, "tracks")))
            gtk_box_append(GTK_BOX(box), viewAllShelf("Tracks with " + with, "artist", "featuredCollaboration.tracks", "tracks", nullptr));
    }
    if (JsonObject *cp = jobj(ar, "coveredPerformer"); cp && jlen(jarr(cp, "tracks")))
        gtk_box_append(GTK_BOX(box), viewAllShelf(jstr(cp, "title"), "artist", "coveredPerformer.tracks", "tracks", nullptr));
    if (JsonObject *h = jobj(ar, "heyday"); h && jlen(jarr(h, "albums")))
        gtk_box_append(GTK_BOX(box), viewAllShelf(jstr(h, "title") + " " + name, "artist", "heyday.albums", "albums", jarr(h, "albums"),
                                                  jstr(h, "startYear") + "-" + jstr(h, "endYear"), true));
    if (JsonObject *af = jobj(ar, "alsoFrom"); af && jlen(jarr(af, "people")))
        gtk_box_append(GTK_BOX(box), viewAllShelf(jstr(af, "title"), "artist", "alsoFrom.people", "people", jarr(af, "people")));
    if (JsonArray *te = jarr(ar, "topEnsembles"); jlen(te))
        gtk_box_append(GTK_BOX(box), viewAllShelf("Top ensembles", "artist", "topEnsembles", "people", te));
    // related artists: the first list as a strip, every list on the view-all page
    JsonArray *rel = jarr(ar, "related");
    if (jlen(rel)) {
        JsonArray *all = json_array_new();
        for (guint i = 0; i < jlen(rel); ++i)
            for (guint k = 0; k < jlen(jarr(jat(rel, i), "people")); ++k)
                json_array_add_element(all, json_node_copy(json_array_get_element(jarr(jat(rel, i), "people"), k)));
        GtkWidget *s = peopleShelf("Related artists", all, [name] {
            app().go("viewall", {{"prop", "artist"}, {"field", "related"}, {"kind", "sections"}, {"title", "Related artists"}, {"subtitle", name}});
        });
        json_array_unref(all);
        gtk_widget_set_name(s, "artist-related");
        gtk_box_append(GTK_BOX(box), s);
    }
    return gtk_widget_get_first_child(box) ? box : nullptr;
}

bool &focusOpen(const std::string &page)
{
    static std::map<std::string, bool> open;
    return open[page];
}

namespace {
// The bar and, while it is open, the Focus panel of the view that shows (albums: discographyFocus, recordings: recordingsFocus).
GtkWidget *withFocus(GtkWidget *bar, JsonObject *ar, bool recordings)
{
    const char *viewField = recordings ? "recordingsView" : "discographyView";
    JsonObject *v = jobj(ar, viewField);
    adw_wrap_box_append(ADW_WRAP_BOX(bar), focusToggle(focusOpen("disco"), int(jlen(jarr(v, "focus"))), [](bool on) {
        focusOpen("disco") = on;
        g_idle_add_once(+[](gpointer) {
            if (artistDiscoRefresh())
                artistDiscoRefresh()();
        }, nullptr);
    }));
    if (!focusOpen("disco"))
        return bar;
    GtkWidget *box = vbox(10);
    gtk_box_append(GTK_BOX(box), bar);
    gtk_box_append(GTK_BOX(box), detailFocusPanel(jarr(ar, recordings ? "recordingsFocus" : "discographyFocus"), v, [recordings, viewField](const Jv &focus, const Jv &modes) {
        JsonObject *cur = jobj(S().propObj("artist"), viewField);
        J nv = viewWith(viewWith(cur, "focus", focus).obj(), "modes", modes);
        S().call(recordings ? "artistRecordingsView" : "artistDiscographyView", J{{"view", nv}});
    }));
    return box;
}
} // namespace

GtkWidget *artistDiscographyBar(JsonObject *ar)
{
    JsonObject *v = viewOf(ar, "discographyView");
    GtkWidget *bar = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(bar), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(bar), 8);
    gtk_widget_set_name(bar, "disco-bar");
    // View: Albums / Recordings (classical performers)
    JsonArray *views = jarr(ar, "discographyViews");
    const std::string view = artistDiscoMode();
    if (jlen(views) > 1) {
        GtkWidget *seg = segmented({{"albums", "Albums"}, {"recordings", "Recordings"}}, view, [](const std::string &v) {
            artistDiscoMode() = v;
            if (v == "recordings" && !jhas(S().propObj("artist"), "recordings"))
                S().call("artistRecordingsView", J{{"view", J(jobj(S().propObj("artist"), "recordingsView"))}});
            g_idle_add_once(+[](gpointer) {
                if (artistDiscoRefresh())
                    artistDiscoRefresh()();
            }, nullptr);
        });
        gtk_widget_set_name(seg, "disco-view");
        adw_wrap_box_append(ADW_WRAP_BOX(bar), seg);
    }
    if (view == "recordings" && jlen(views) > 1) {
        JsonObject *rv = viewOf(ar, "recordingsView");
        static const char *kSorts[] = {"ReleaseDate", "Date", "Popularity", "Title"};
        const std::string cur = jstr(rv, "sort").empty() ? "Popularity" : jstr(rv, "sort");
        guint sel = 2;
        for (guint i = 0; i < 4; ++i)
            if (cur == kSorts[i])
                sel = i;
        GtkWidget *sort = dropDown({"Release date", "Recording date", "Popularity", "Title"}, sel, "recordings-sort");
        on(sort, "notify::selected", [sort] {
            JsonObject *rv = jobj(S().propObj("artist"), "recordingsView");
            S().call("artistRecordingsView", J{{"view", viewWith(rv, "sort", kSorts[gtk_drop_down_get_selected(GTK_DROP_DOWN(sort))])}});
        });
        adw_wrap_box_append(ADW_WRAP_BOX(bar), label("Sort by", {"dim-label"}));
        adw_wrap_box_append(ADW_WRAP_BOX(bar), sort);
        GtkWidget *complete = gtk_check_button_new_with_label("Only complete performances");
        gtk_check_button_set_active(GTK_CHECK_BUTTON(complete), jbool(rv, "complete", S().pref("onlyCompletePerformances", true)));
        gtk_widget_set_name(complete, "recordings-complete");
        on(complete, "toggled", [complete] {
            JsonObject *rv = jobj(S().propObj("artist"), "recordingsView");
            S().call("artistRecordingsView", J{{"view", viewWith(rv, "complete", bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(complete))))}});
        });
        adw_wrap_box_append(ADW_WRAP_BOX(bar), complete);
        GtkWidget *f = filterEntry("Filter", [](const std::string &t) {
            S().call("artistRecordingsView", J{{"view", viewWith(jobj(S().propObj("artist"), "recordingsView"), "text", t)}});
        });
        filterEntrySet(f, jstr(rv, "text"));
        adw_wrap_box_append(ADW_WRAP_BOX(bar), f);
        return withFocus(bar, ar, true);
    }
    // Sort by: Date / Popularity / Title, and the direction
    static const char *kSorts[] = {"Date", "Popularity", "Title"};
    std::string cur = jstr(v, "sort");
    guint sel = 1;
    for (guint i = 0; i < 3; ++i)
        if (lower(cur) == lower(kSorts[i]))
            sel = i;
    GtkWidget *sort = dropDown({"Date", "Popularity", "Title"}, sel, "disco-sort");
    on(sort, "notify::selected", [sort] {
        J nv = viewWith(jobj(S().propObj("artist"), "discographyView"), "sort", kSorts[gtk_drop_down_get_selected(GTK_DROP_DOWN(sort))]);
        json_object_remove_member(nv.obj(), "ascending");   // picking a sort sets its own direction
        S().call("artistDiscographyView", J{{"view", nv}});
    });
    adw_wrap_box_append(ADW_WRAP_BOX(bar), label("Sort by", {"dim-label"}));
    adw_wrap_box_append(ADW_WRAP_BOX(bar), sort);
    const bool asc = jbool(v, "ascending", lower(cur) != "popularity" && !cur.empty());
    GtkWidget *dir = iconButton(asc ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic", asc ? "Ascending" : "Descending", {"flat", "circular"});
    gtk_widget_set_name(dir, "disco-direction");
    onClick(dir, [asc] { S().call("artistDiscographyView", J{{"view", viewWith(jobj(S().propObj("artist"), "discographyView"), "ascending", !asc)}}); });
    adw_wrap_box_append(ADW_WRAP_BOX(bar), dir);
    // Roon's "Library" toggle (with a streaming service): its count is discographyFocusCounts.inLibrary
    const gint64 inLib = jint(jobj(ar, "discographyFocusCounts"), "inLibrary", 0);
    GtkWidget *lib = toggleButton("folder-music-symbolic", "Library" + (inLib ? " (" + std::to_string(inLib) + ")" : std::string()), "Only albums in my library",
                                  [](bool on) { S().call("artistDiscographyView", J{{"view", viewWith(jobj(S().propObj("artist"), "discographyView"), "library", on)}}); });
    toggleButtonSet(lib, jbool(v, "library"));
    gtk_widget_set_name(lib, "disco-library");
    adw_wrap_box_append(ADW_WRAP_BOX(bar), lib);
    GtkWidget *fav = toggleButton("loom-heart-symbolic", "", "Only favorites",
                                  [](bool on) { S().call("artistDiscographyView", J{{"view", viewWith(jobj(S().propObj("artist"), "discographyView"), "favorites", on)}}); });
    toggleButtonSet(fav, jbool(v, "favorites"));
    adw_wrap_box_append(ADW_WRAP_BOX(bar), fav);
    GtkWidget *f = filterEntry("Filter", [](const std::string &t) {
        S().call("artistDiscographyView", J{{"view", viewWith(jobj(S().propObj("artist"), "discographyView"), "text", t)}});
    });
    filterEntrySet(f, jstr(v, "text"));
    gtk_widget_set_name(f, "disco-filter");
    adw_wrap_box_append(ADW_WRAP_BOX(bar), f);
    if (jstr(ar, "discographyStatus") != "Loaded" && !jstr(ar, "discographyStatusText").empty()) {
        GtkWidget *err = vbox(2);
        gtk_box_append(GTK_BOX(err), label(jstr(ar, "discographyStatusText"), {"heading"}));
        gtk_box_append(GTK_BOX(err), label(jstr(ar, "discographyStatusDetail"), {"dim-label"}));
        adw_wrap_box_append(ADW_WRAP_BOX(bar), err);
    }
    return withFocus(bar, ar, false);
}

GtkWidget *artistRecordings(JsonObject *ar)
{
    if (artistDiscoMode() != "recordings" || jlen(jarr(ar, "discographyViews")) < 2)
        return nullptr;
    JsonArray *rows = jarr(ar, "recordings");
    if (!jlen(rows)) {
        if (jbool(ar, "recordingsLoading") || !jhas(ar, "recordings"))
            return spinnerPage();
        return statusPage("audio-x-generic-symbolic", jstr(ar, "recordingsStatusText").empty() ? "No recordings match." : jstr(ar, "recordingsStatusText"),
                          "Make sure your storage device is connected or check your internet connection and streaming services settings.");
    }
    GtkWidget *list = boxedList();
    gtk_widget_set_name(list, "artist-recordings");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *h = hbox(12);
        setMargins(h, 8);
        gtk_box_append(GTK_BOX(h), cover(jstr(r, "image"), 56));
        GtkWidget *t = vbox(2);
        gtk_widget_set_hexpand(t, TRUE);
        GtkWidget *tl = label(jstr(r, "title"), {"heading"});
        gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
        gtk_box_append(GTK_BOX(t), tl);
        auto line = [&](const char *lbl, JsonArray *people, const std::string &fallback) {
            if (GtkWidget *cl = creditLine(people, lbl)) {
                gtk_label_set_wrap(GTK_LABEL(cl), TRUE);
                gtk_box_append(GTK_BOX(t), cl);
            } else if (!fallback.empty())
                gtk_box_append(GTK_BOX(t), label(std::string(lbl) + " " + fallback, {"dim-label", "caption"}));
        };
        line("Performed by", jarr(r, "performedByPeople"), jstr(r, "performedBy"));
        line("Composed by", jarr(r, "composedBy"), "");
        line("Conducted by", jarr(r, "conductedBy"), "");
        line("Featuring", jarr(r, "featuring"), "");
        if (!jstr(r, "performedText").empty())
            gtk_box_append(GTK_BOX(t), label(jstr(r, "performedLabel") + " " + jstr(r, "performedText"), {"dim-label", "caption"}));
        if (!jstr(r, "album").empty()) {
            const std::string ak = jstr(r, "albumKey");
            gtk_box_append(GTK_BOX(t), linkLabel("Appears on <a href=\"" + esc(href("album", ak)) + "\">" + esc(jstr(r, "album")) + "</a>", {"caption"}));
        }
        gtk_box_append(GTK_BOX(h), t);
        GtkWidget *meta = vbox(2);
        gtk_box_append(GTK_BOX(meta), label(jstr(r, "dateText"), {"dim-label", "caption"}, 1.0f));
        gtk_box_append(GTK_BOX(meta), label(fmtTime(jnum(r, "length")), {"dim-label", "caption", "numeric"}, 1.0f));
        gtk_box_append(GTK_BOX(h), meta);
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"flat", "circular"});
        gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
        const std::string oid = jstr(r, "oid");
        J hint{{"title", jstr(r, "title")}, {"image", jstr(r, "image")}};
        onClick(more, [more, oid, hint] { openItemMenu(more, "performance", oid, hint); });
        gtk_box_append(GTK_BOX(h), more);
        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), h);
        JsonArray *oids = jarr(r, "oids");
        std::vector<std::string> ids;
        for (guint k = 0; k < jlen(oids); ++k)
            ids.push_back(jstrAt(oids, k));
        if (ids.empty())
            ids.push_back(oid);
        setRowActivate(row, [ids] { S().call("playSelection", J{{"kind", "track"}, {"oids", Jv::strings(ids)}, {"how", "now"}}); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    GtkWidget *box = vbox(8);
    gtk_box_append(GTK_BOX(box), list);
    if (jbool(ar, "recordingsMore")) {
        GtkWidget *more = gtk_button_new_with_label("Show more");
        addClasses(more, {"flat"});
        gtk_widget_set_halign(more, GTK_ALIGN_CENTER);
        gtk_widget_set_name(more, "recordings-more");
        onClick(more, [] { S().call("artistRecordingsMore"); });
        gtk_box_append(GTK_BOX(box), more);
    }
    return box;
}

GtkWidget *artistShows(JsonObject *ar)
{
    JsonObject *sh = jobj(ar, "shows");
    GtkWidget *box = vbox(16);
    if (JsonObject *nr = jobj(ar, "nugsRecent")) {
        std::vector<std::pair<std::string, std::string>> tabs{{"latest", "Latest"}, {"popular", "Popular"}};
        GtkWidget *stack = gtk_stack_new();
        gtk_stack_set_vhomogeneous(GTK_STACK(stack), FALSE);
        for (const auto &[f, t] : tabs) {
            std::vector<JsonObject *> rows;
            for (guint i = 0; i < jlen(jarr(nr, f.c_str())); ++i)
                rows.push_back(jat(jarr(nr, f.c_str()), i));
            gtk_stack_add_titled(GTK_STACK(stack), hscroller(albumFlow(rows, 150)), f.c_str(), t.c_str());
        }
        GtkWidget *head = hbox(8);
        gtk_box_append(GTK_BOX(head), label(jstr(nr, "title").empty() ? "Shows" : jstr(nr, "title"), {"title-4"}));
        GtkWidget *sw = gtk_stack_switcher_new();
        gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(sw), GTK_STACK(stack));
        gtk_box_append(GTK_BOX(head), sw);
        gtk_box_append(GTK_BOX(box), head);
        gtk_box_append(GTK_BOX(box), stack);
    }
    JsonArray *rows = jarr(sh, "rows");
    if (!jlen(rows)) {
        gtk_box_append(GTK_BOX(box), label(jbool(sh, "loading") ? jstr(sh, "loadingText") : jstr(sh, "empty").empty() ? "No nugs releases found" : jstr(sh, "empty"), {"dim-label"}));
        return box;
    }
    // one section per run of the same year
    std::string year;
    std::vector<JsonObject *> run;
    auto flush = [&] {
        if (run.empty())
            return;
        gtk_box_append(GTK_BOX(box), label(year, {"title-3"}));
        gtk_box_append(GTK_BOX(box), albumFlow(run, 150));
        run.clear();
    };
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        if (jstr(r, "year") != year)
            flush();
        year = jstr(r, "year");
        run.push_back(r);
    }
    flush();
    if (jbool(sh, "more")) {
        GtkWidget *more = gtk_button_new_with_label(jbool(sh, "loading") ? "Loading shows..." : "Show more");
        addClasses(more, {"flat"});
        gtk_widget_set_halign(more, GTK_ALIGN_CENTER);
        gtk_widget_set_name(more, "shows-more");
        onClick(more, [] { S().call("artistShowsMore"); });
        gtk_box_append(GTK_BOX(box), more);
    }
    return box;
}

// ============================================================================================
// Essentials: the Drops info dialog and the deck
// ============================================================================================
void openDropsInfo()
{
    AdwDialog *d = adw_alert_dialog_new("Share the part that hits.", nullptr);
    GtkWidget *box = vbox(10);
    for (const char *t : {"Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the "
                          "person who shared it, so you can hear exactly what they heard in it.",
                          "Make your own Drops, save finds to collections, and follow people whose taste you love."}) {
        GtkWidget *l = label(t, {}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        gtk_box_append(GTK_BOX(box), l);
    }
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "no", "No thanks");
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "get", "Get Drops");
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "get", ADW_RESPONSE_SUGGESTED);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *r, gpointer) {
        if (g_strcmp0(r, "get") == 0)
            app().openUri("https://go.roonlabs.com/Roon/gotdrops");
    }), nullptr);
    app().present(d);
}

namespace {
const bool kShotHooks = [] {
    pageShotHooks()["deck"] = [] {
        openEssentialsDeck(0);
        return (GtkWidget *)nullptr;
    };
    pageShotHooks()["dropsinfo"] = [] {
        openDropsInfo();
        return (GtkWidget *)nullptr;
    };
    return true;
}();
} // namespace

namespace {
// One open deck: the cards' clip indicators and overlays (essentials_eq, essentials_muted, essentials-card-retry), the volume.
struct DeckCardW {
    GtkWidget *eq = nullptr, *spin = nullptr, *mutedOv = nullptr, *failOv = nullptr, *failText = nullptr, *retry = nullptr;
    std::string url;
    bool failure = false;
};
struct DeckUi {
    double volume = 0.8;
    bool muted = false, noticeClosed = false, retrying = false;
    int focus = 0;
    std::string playedUrl;
    std::vector<DeckCardW> cards;
    GtkWidget *muteBtn = nullptr, *scale = nullptr;
};

// Roon's equalizer bars: moving while the clip plays, resting while it is paused (a drawing area ticking only while it plays).
GtkWidget *eqBars()
{
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_set_size_request(da, 22, 16);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), +[](GtkDrawingArea *w, cairo_t *cr, int width, int height, gpointer) {
        const bool playing = g_object_get_data(G_OBJECT(w), "playing") != nullptr;
        const gint64 t = playing ? g_get_monotonic_time() / 1000 : 0;
        GdkRGBA c;
        gtk_widget_get_color(GTK_WIDGET(w), &c);
        gdk_cairo_set_source_rgba(cr, &c);
        const double bw = width / 5.0;
        for (int i = 0; i < 3; ++i) {
            const double f = playing ? 0.35 + 0.65 * std::fabs(std::sin(t / 220.0 + i * 1.7)) : 0.4;
            const double h = height * f;
            cairo_rectangle(cr, bw * (1 + 2 * i) - bw * 0.0, height - h, bw, h);
        }
        cairo_fill(cr);
    }, nullptr, nullptr);
    return da;
}

void eqSetPlaying(GtkWidget *da, bool playing)
{
    const bool was = g_object_get_data(G_OBJECT(da), "playing") != nullptr;
    g_object_set_data(G_OBJECT(da), "playing", playing ? GINT_TO_POINTER(1) : nullptr);
    if (playing && !g_object_get_data(G_OBJECT(da), "tick")) {
        const guint id = gtk_widget_add_tick_callback(da, +[](GtkWidget *w, GdkFrameClock *, gpointer) -> gboolean {
            if (!g_object_get_data(G_OBJECT(w), "playing")) {
                g_object_set_data(G_OBJECT(w), "tick", nullptr);
                return G_SOURCE_REMOVE;
            }
            gtk_widget_queue_draw(w);
            return G_SOURCE_CONTINUE;
        }, nullptr, nullptr);
        g_object_set_data(G_OBJECT(da), "tick", GUINT_TO_POINTER(id));
    }
    if (was != playing)
        gtk_widget_queue_draw(da);
}

// The overlay over a card's cover for the muted notice and the failed clip, black and translucent as Roon's.
GtkWidget *deckOverlayBox()
{
    GtkWidget *b = vbox(8);
    gtk_widget_add_css_class(b, "osd");
    gtk_widget_set_valign(b, GTK_ALIGN_FILL);
    gtk_widget_set_halign(b, GTK_ALIGN_FILL);
    setMargins(b, 12);
    gtk_widget_set_visible(b, FALSE);
    return b;
}

void deckSync(const std::shared_ptr<DeckUi> &ui)
{
    const DeckClipState cs = deckClipState();
    for (size_t i = 0; i < ui->cards.size(); ++i) {
        DeckCardW &w = ui->cards[i];
        const bool focused = int(i) == ui->focus;
        const bool failed = focused && (cs.failed || w.failure);
        const bool mutedNotice = focused && ui->muted && !ui->noticeClosed;
        if (w.eq)
            gtk_widget_set_visible(w.eq, focused && !failed && !cs.loading);
        if (w.eq)
            eqSetPlaying(w.eq, focused && cs.playing);
        if (w.spin)
            gtk_widget_set_visible(w.spin, focused && cs.loading && !failed);
        if (w.mutedOv)
            gtk_widget_set_visible(w.mutedOv, mutedNotice);
        if (w.failOv)
            gtk_widget_set_visible(w.failOv, failed && !mutedNotice);
        if (w.failText)
            gtk_label_set_text(GTK_LABEL(w.failText), ui->retrying ? "Trying again…" : "Couldn't play this drop");
        if (w.retry)
            gtk_widget_set_visible(w.retry, !w.failure && !ui->retrying);
    }
    if (cs.playing || cs.loading)
        ui->retrying = false;
}

// Plays the focused card's clip once per URL (the cards' props arrive one lookup at a time, and a retry brings a new URL).
void deckPlayFocused(const std::shared_ptr<DeckUi> &ui)
{
    if (ui->focus < 0 || size_t(ui->focus) >= ui->cards.size())
        return;
    const DeckCardW &w = ui->cards[size_t(ui->focus)];
    if (w.url.empty() || w.failure || w.url == ui->playedUrl)
        return;
    ui->playedUrl = w.url;
    deckClipSet(ui->volume, ui->muted);
    deckClipPlay(w.url);
}
} // namespace

void openEssentialsDeck(int index)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Essentials");
    adw_dialog_set_content_width(d, 420);
    adw_dialog_set_content_height(d, 620);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"flat"});
    GtkWidget *next = iconButton("go-next-symbolic", "Next", {"flat"});
    gtk_widget_set_name(prev, "deck-prev");
    gtk_widget_set_name(next, "deck-next");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), prev);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), next);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *carousel = adw_carousel_new();
    gtk_widget_set_name(carousel, "deck");
    gtk_widget_set_vexpand(carousel, TRUE);
    GtkWidget *body = vbox(6);
    gtk_box_append(GTK_BOX(body), carousel);
    GtkWidget *dots = adw_carousel_indicator_dots_new();
    adw_carousel_indicator_dots_set_carousel(ADW_CAROUSEL_INDICATOR_DOTS(dots), ADW_CAROUSEL(carousel));
    gtk_box_append(GTK_BOX(body), dots);
    // essentials_volume / essentials_volume_mute: the clip's own volume and mute (the clips play here, not on a zone)
    auto ui = std::make_shared<DeckUi>();
    ui->focus = index;
    {
        GtkWidget *vol = hbox(8);
        setMargins(vol, 0, 24, 0, 24);
        ui->muteBtn = iconButton("audio-volume-high-symbolic", "Mute", {"flat", "circular"});
        gtk_widget_set_name(ui->muteBtn, "deck-mute");
        ui->scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 1, 0.05);
        gtk_scale_set_draw_value(GTK_SCALE(ui->scale), FALSE);
        gtk_range_set_value(GTK_RANGE(ui->scale), ui->volume);
        gtk_widget_set_hexpand(ui->scale, TRUE);
        gtk_widget_set_name(ui->scale, "deck-volume");
        gtk_accessible_update_property(GTK_ACCESSIBLE(ui->scale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Volume", -1);
        onClick(ui->muteBtn, [ui] {
            ui->muted = !ui->muted;
            ui->noticeClosed = false;
            gtk_button_set_icon_name(GTK_BUTTON(ui->muteBtn), ui->muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
            gtk_widget_set_tooltip_text(ui->muteBtn, ui->muted ? "Unmute" : "Mute");
            deckClipSet(ui->volume, ui->muted);
            deckSync(ui);
        });
        on(ui->scale, "value-changed", [ui] {
            ui->volume = gtk_range_get_value(GTK_RANGE(ui->scale));
            deckClipSet(ui->volume, ui->muted);
        });
        gtk_box_append(GTK_BOX(vol), ui->muteBtn);
        gtk_box_append(GTK_BOX(vol), ui->scale);
        gtk_box_append(GTK_BOX(body), vol);
    }
    gtk_box_append(GTK_BOX(body), label("Drops play on this device, not through your Roon zone.", {"dim-label", "caption"}, 0.5f));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), body);
    adw_dialog_set_child(d, tv);
    auto *focus = new int(index);
    g_object_set_data_full(G_OBJECT(d), "focus", focus, +[](gpointer p) { delete static_cast<int *>(p); });
    S().call("essentialsDeckLoad", J{{"focus", index}});
    auto build = [carousel, focus, ui] {
        // keep the cards; rebuild their contents
        while (adw_carousel_get_n_pages(ADW_CAROUSEL(carousel)) > 0)
            adw_carousel_remove(ADW_CAROUSEL(carousel), adw_carousel_get_nth_page(ADW_CAROUSEL(carousel), 0));
        JsonObject *deck = S().propObj("essentialsDeck");
        JsonArray *cards = jarr(deck, "cards");
        ui->cards.assign(jlen(cards), DeckCardW{});
        for (guint i = 0; i < jlen(cards); ++i) {
            JsonObject *c = jat(cards, i);
            DeckCardW &cw = ui->cards[i];
            cw.url = jstr(c, "clipUrl");
            cw.failure = !jstr(c, "failure").empty();
            GtkWidget *card = vbox(8);
            setMargins(card, 12);
            gtk_widget_set_hexpand(card, TRUE);
            GtkWidget *art = cover(jstr(c, "image"), 300);
            gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
            // the cover with its overlays: the equalizer chip, the muted notice and the failed-clip notice
            GtkWidget *ov = gtk_overlay_new();
            gtk_widget_set_halign(ov, GTK_ALIGN_CENTER);
            gtk_overlay_set_child(GTK_OVERLAY(ov), art);
            GtkWidget *chip = hbox(0);
            gtk_widget_add_css_class(chip, "osd");
            gtk_widget_add_css_class(chip, "pill");
            gtk_widget_set_halign(chip, GTK_ALIGN_END);
            gtk_widget_set_valign(chip, GTK_ALIGN_END);
            setMargins(chip, 4, 8, 4, 8);
            gtk_widget_set_margin_end(chip, 10);
            gtk_widget_set_margin_bottom(chip, 10);
            cw.eq = eqBars();
            gtk_widget_set_name(cw.eq, "deck-eq");
            cw.spin = adw_spinner_new();
            gtk_widget_set_size_request(cw.spin, 16, 16);
            gtk_widget_set_name(cw.spin, "deck-loading");
            gtk_box_append(GTK_BOX(chip), cw.eq);
            gtk_box_append(GTK_BOX(chip), cw.spin);
            gtk_overlay_add_overlay(GTK_OVERLAY(ov), chip);
            // DT-79: "Your device is muted" / "Unmute your device to play Essentials" / Close
            cw.mutedOv = deckOverlayBox();
            gtk_widget_set_name(cw.mutedOv, "deck-muted");
            gtk_widget_set_valign(cw.mutedOv, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(cw.mutedOv, TRUE);
            gtk_box_append(GTK_BOX(cw.mutedOv), label("Your device is muted", {"title-4"}, 0.5f));
            gtk_box_append(GTK_BOX(cw.mutedOv), label("Unmute your device to play Essentials", {}, 0.5f));
            GtkWidget *closeMuted = gtk_button_new_with_label("Close");
            addClasses(closeMuted, {"pill"});
            gtk_widget_set_halign(closeMuted, GTK_ALIGN_CENTER);
            gtk_widget_set_name(closeMuted, "deck-muted-close");
            onClick(closeMuted, [ui] {
                ui->noticeClosed = true;
                deckSync(ui);
            });
            gtk_box_append(GTK_BOX(cw.mutedOv), closeMuted);
            gtk_overlay_add_overlay(GTK_OVERLAY(ov), cw.mutedOv);
            // "Try again" (a round button) and "Trying again…", or "Couldn't play this drop" when the card cannot play
            cw.failOv = deckOverlayBox();
            gtk_widget_set_name(cw.failOv, "deck-failed");
            gtk_widget_set_valign(cw.failOv, GTK_ALIGN_CENTER);
            gtk_widget_set_vexpand(cw.failOv, TRUE);
            cw.failText = label("Couldn't play this drop", {"title-4"}, 0.5f);
            gtk_box_append(GTK_BOX(cw.failOv), cw.failText);
            cw.retry = iconButton("view-refresh-symbolic", "Try again", {"circular", "suggested-action"});
            gtk_widget_set_halign(cw.retry, GTK_ALIGN_CENTER);
            gtk_widget_set_name(cw.retry, "essentials-card-retry");
            onClick(cw.retry, [ui, focus] {
                ui->retrying = true;
                ui->playedUrl.clear();   // the clip URLs expire: refetch the strip, then the card brings a new one
                S().call("artistExtrasLoad", J{{"key", jstr(S().propObj("essentialsDeck"), "key")}});
                S().call("essentialsDeckLoad", J{{"focus", *focus}});
                deckSync(ui);
            });
            gtk_box_append(GTK_BOX(cw.failOv), cw.retry);
            gtk_overlay_add_overlay(GTK_OVERLAY(ov), cw.failOv);
            gtk_box_append(GTK_BOX(card), ov);
            const std::string ak = jstr(c, "albumKey");
            gtk_box_append(GTK_BOX(card), linkLabel(ak.empty() ? esc(jstr(c, "trackTitle")) : "<a href=\"" + esc(href("album", ak)) + "\">" + esc(jstr(c, "trackTitle")) + "</a>", {"title-4"}, 0.5f));
            gtk_box_append(GTK_BOX(card), label(jstr(c, "subtitle"), {"dim-label"}, 0.5f));
            if (!jstr(c, "sharedBy").empty()) {
                GtkWidget *sb = gtk_button_new_with_label(jstr(c, "sharedBy").c_str());
                addClasses(sb, {"flat", "caption"});
                gtk_widget_set_halign(sb, GTK_ALIGN_CENTER);
                gtk_widget_set_name(sb, "deck-shared-by");
                onClick(sb, [] { openDropsInfo(); });
                gtk_box_append(GTK_BOX(card), sb);
            }
            GtkWidget *row = hbox(8);
            gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
            const int idx = int(jint(c, "index", i));
            if (jbool(deck, "listenLaterSupported") && jbool(c, "listenLaterReady")) {
                GtkWidget *ll = iconButton("alarm-symbolic", jbool(c, "inListenLater") ? "Remove from listen later" : "Add to listen later", {"flat", "circular"});
                if (jbool(c, "inListenLater"))
                    gtk_widget_add_css_class(ll, "accent");
                gtk_widget_set_name(ll, "deck-listen-later");
                onClick(ll, [idx] { S().call("essentialsListenLater", J{{"index", idx}}); });
                gtk_box_append(GTK_BOX(row), ll);
            }
            // menu_essentials_card: "Go to album" (when known), "Contribute Essentials"
            GtkWidget *mb = gtk_menu_button_new();
            gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
            addClasses(mb, {"flat", "circular"});
            gtk_widget_set_name(mb, "deck-card-menu");
            GtkWidget *pop = gtk_popover_new();
            GtkWidget *pb = vbox(2);
            setMargins(pb, 4);
            if (jbool(c, "albumKnown")) {
                GtkWidget *go = gtk_button_new_with_label("Go to album");
                addClasses(go, {"flat"});
                onClick(go, [pop, ak] {
                    gtk_popover_popdown(GTK_POPOVER(pop));
                    app().openAlbum(ak);
                });
                gtk_box_append(GTK_BOX(pb), go);
            }
            GtkWidget *contrib = gtk_button_new_with_label("Contribute Essentials");
            addClasses(contrib, {"flat"});
            onClick(contrib, [pop] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                openDropsInfo();
            });
            gtk_box_append(GTK_BOX(pb), contrib);
            gtk_popover_set_child(GTK_POPOVER(pop), pb);
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
            gtk_box_append(GTK_BOX(row), mb);
            gtk_box_append(GTK_BOX(card), row);
            adw_carousel_append(ADW_CAROUSEL(carousel), card);
        }
        if (*focus >= 0 && guint(*focus) < adw_carousel_get_n_pages(ADW_CAROUSEL(carousel)))
            adw_carousel_scroll_to(ADW_CAROUSEL(carousel), adw_carousel_get_nth_page(ADW_CAROUSEL(carousel), guint(*focus)), FALSE);
        ui->focus = *focus;
        deckPlayFocused(ui);
        deckSync(ui);
    };
    S().watch(carousel, "essentialsDeck", build);
    on(carousel, "page-changed", [carousel, focus, ui] {
        const int at = int(std::lround(adw_carousel_get_position(ADW_CAROUSEL(carousel))));
        if (at != *focus) {
            *focus = at;
            ui->focus = at;
            ui->retrying = false;
            S().call("essentialsDeckLoad", J{{"focus", at}});
            deckClipStop();
            ui->playedUrl.clear();
            deckPlayFocused(ui);
            deckSync(ui);
        }
    });
    deckClipListen([ui] { deckSync(ui); });
    auto step = [carousel](int dir) {
        const int n = int(adw_carousel_get_n_pages(ADW_CAROUSEL(carousel)));
        const int at = std::clamp(int(std::lround(adw_carousel_get_position(ADW_CAROUSEL(carousel)))) + dir, 0, std::max(0, n - 1));
        if (n)
            adw_carousel_scroll_to(ADW_CAROUSEL(carousel), adw_carousel_get_nth_page(ADW_CAROUSEL(carousel), guint(at)), TRUE);
    };
    onClick(prev, [step] { step(-1); });
    onClick(next, [step] { step(1); });
    // LEFT / RIGHT step the cards (Escape closes the dialog)
    GtkEventController *keys = gtk_event_controller_key_new();
    auto *stepFn = new std::function<void(int)>(step);
    g_object_set_data_full(G_OBJECT(d), "step", stepFn, +[](gpointer p) { delete static_cast<std::function<void(int)> *>(p); });
    g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType, gpointer p) -> gboolean {
        auto *s = static_cast<std::function<void(int)> *>(p);
        if (key == GDK_KEY_Left)
            (*s)(-1);
        else if (key == GDK_KEY_Right)
            (*s)(1);
        else
            return FALSE;
        return TRUE;
    }), stepFn);
    gtk_widget_add_controller(GTK_WIDGET(d), keys);
    on(d, "closed", [] {
        deckClipListen(nullptr);
        deckClipStop();
        S().call("essentialsDeckClear");
    });
    app().present(d);
}

} // namespace loom::gtk
