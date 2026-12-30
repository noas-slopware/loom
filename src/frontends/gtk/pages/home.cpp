// Home (DMS HomePage.qml): greeting + library tiles, Recent activity, Listen Later, Daily Picks,
// New releases, Daily Mixes, Playlists by Roon, Recent listening, What you've been listening to,
// Popular local stations, Your recent artists, Genres for you, TIDAL playlists.
#include "home_more.h"
#include "../arc.h"
#include "../spacing.h"
#include "pages.h"
#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }
Selection *g_homeSel = nullptr;   // the Home page's selection (Roon: every Home cell selects)
// Roon's graph colours for the genres donut (#atom-graph-1..; the exact values are not in the outline: GNOME's palette here).
const GdkRGBA kGraph[] = {{0.21f, 0.52f, 0.89f, 1}, {0.15f, 0.64f, 0.41f, 1}, {0.90f, 0.65f, 0.04f, 1}, {0.85f, 0.38f, 0.10f, 1},
                          {0.57f, 0.25f, 0.67f, 1}, {0.60f, 0.60f, 0.60f, 1}};
void openTopGenres();
GtkWidget *moreButton(const char *name, std::function<void()> fn);

std::string hm(double minutes)
{
    const gint64 m = gint64(std::llround(minutes));
    return m >= 60 ? std::to_string(m / 60) + "h " + std::to_string(m % 60) + "m" : std::to_string(m) + "m";
}

GtkWidget *statTiles(JsonObject *stats)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), windowCollapsed() ? 2 : 4);   // a phone shows two by two, never three and one left over
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::m);
    struct T {
        const char *icon, *key, *label, *page;
    };
    for (const T &t : {T{"avatar-default-symbolic", "artists", "Artists", "artists"}, T{"media-optical-cd-audio-symbolic", "albums", "Albums", "albums"},
                       T{"audio-x-generic-symbolic", "tracks", "Tracks", "tracks"}, T{"loom-composer-symbolic", "composers", "Composers", "composers"}}) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"card", "stat-tile"});
        GtkWidget *row = hbox(sp::m);
        GtkWidget *ic = gtk_image_new_from_icon_name(t.icon);
        gtk_image_set_pixel_size(GTK_IMAGE(ic), 20);
        gtk_widget_add_css_class(ic, "accent");
        gtk_box_append(GTK_BOX(row), ic);
        GtkWidget *col = vbox(0);
        JsonNode *n = jmember(stats, t.key);
        gtk_box_append(GTK_BOX(col), label(n ? fmtThousands(gint64(jnum(n))) : "–", {"stat-value", "numeric"}));
        gtk_box_append(GTK_BOX(col), label(t.label, {"dim-label"}));
        gtk_box_append(GTK_BOX(row), col);
        gtk_button_set_child(GTK_BUTTON(b), row);
        const std::string page = t.page;
        onClick(b, [page] { app().go(page); });
        flowAppend(fb, b);
    }
    return fb;
}

bool nothingRecent()
{
    JsonObject *h = S().propObj("home"), *rc = jobj(h, "recents");
    return rc ? !jlen(jarr(rc, "played")) && !jlen(jarr(rc, "added")) : !jlen(jarr(h, "recentPlayed")) && !jlen(jarr(h, "recentAdded"));
}

GtkWidget *recentShelf(JsonObject *h, std::string *tab)
{
    JsonObject *rc = jobj(h, "recents");
    JsonArray *played = rc ? jarr(rc, "played") : jarr(h, "recentPlayed"), *added = rc ? jarr(rc, "added") : jarr(h, "recentAdded");
    if (nothingRecent() && !continueSession())
        return nullptr;
    Shelf s = shelf("Recent activity", [tab] { app().go("homemore", {{"field", *tab == "played" ? "recentPlayed" : "recentAdded"}, {"title", "Recent activity"}, {"kind", "activity"}}); });
    GtkWidget *tg = adw_toggle_group_new();
    for (const auto &[text, name] : {std::pair{"Played", "played"}, std::pair{"Added", "added"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, text);
        adw_toggle_set_name(t, name);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), tab->c_str());
    gtk_widget_set_valign(tg, GTK_ALIGN_CENTER);
    gtk_box_insert_child_after(GTK_BOX(s.header), tg, gtk_widget_get_first_child(s.header));
    // On a phone the Played | Added switch drops under the title so the title keeps its room.
    auto placeToggle = [header = s.header, root = s.root, tg] {
        GtkWidget *now = gtk_widget_get_parent(tg);
        const bool narrow = windowCollapsed();
        if (narrow == (now == root))
            return;
        g_object_ref(tg);
        gtk_box_remove(GTK_BOX(now), tg);
        if (narrow)
            gtk_box_insert_child_after(GTK_BOX(root), tg, header);
        else
            gtk_box_insert_child_after(GTK_BOX(header), tg, gtk_widget_get_first_child(header));
        gtk_widget_set_halign(tg, narrow ? GTK_ALIGN_START : GTK_ALIGN_FILL);
        g_object_unref(tg);
    };
    placeToggle();
    onCollapsedChanged(tg, placeToggle);
    // Roon's Continue Listening goes first in the Played row. It changes in place: the row keeps its place and the keyboard focus.
    auto tile = [s, tab] {
        GtkWidget *first = gtk_widget_get_first_child(s.row);
        GtkWidget *old = first && g_object_get_data(G_OBJECT(first), "continue-session") ? first : nullptr;
        JsonObject *session = *tab == "played" ? continueSession() : nullptr;
        const std::string now = session ? J(session).text() : "";
        if (old ? now == static_cast<const char *>(g_object_get_data(G_OBJECT(old), "continue-session")) : !session)
            return;
        GtkWidget *next = old ? gtk_widget_get_next_sibling(old) : first;
        const bool focused = old && gtk_widget_get_focus_child(s.row) == old;
        if (session) {
            GtkWidget *fresh = continueTile(session, [] { return g_homeSel && g_homeSel->on(); });
            g_object_set_data_full(G_OBJECT(fresh), "continue-session", g_strdup(now.c_str()), g_free);
            int w = -1;
            if (GtkWidget *like = old ? old : next)
                gtk_widget_get_size_request(like, &w, nullptr);
            if (w > 0 && !windowCollapsed())
                gtk_widget_set_size_request(fresh, w, -1);
            gtk_box_prepend(GTK_BOX(s.row), fresh);
            next = fresh;
        }
        if (focused && next)
            gtk_widget_child_focus(next, GTK_DIR_TAB_FORWARD);
        if (old)
            gtk_box_remove(GTK_BOX(s.row), old);
    };
    auto fill = [s, played, added, tab, tile] {
        s.clear();
        JsonArray *rows = *tab == "played" ? played : added;
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            const std::string kind = jstr(r, "kind");
            const bool person = kind == "artist" || kind == "composer";
            const bool albumLike = kind == "album" || kind == "show" || kind == "track";
            CellOptions co{person, person ? 150 : 168, albumLike, person ? "artist" : kind == "show" ? "album" : kind};
            co.select = g_homeSel;
            co.selectRole = "oid";
            noteKind(g_homeSel, jstr(r, "oid"), kind);
            auto *cell = new AlbumCell(co);
            cell->set(r);
            const bool track = kind == "track";
            const std::string when = relativeTime(jstr(r, "time"));
            if (track)
                cell->setLines("on " + jstr(r, "detail"), "by " + jstr(r, "subtitle"));
            else if (albumLike)
                cell->setLines(jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"), jstr(r, "format").empty() ? when : jstr(r, "format"));
            else
                cell->setLines(jstr(r, "subtitle").empty() ? when : jstr(r, "subtitle"), "");
            cell->onOpen = [](JsonObject *r) {
                const std::string k = jstr(r, "kind");
                if (k == "track" || k == "album" || k == "show")
                    app().openAlbum(k == "track" ? jstr(r, "albumKey") : jstr(r, "key"));
                else if (k == "station")
                    S().call("activateRow", J(r));
                else if (k == "genre")
                    app().openGenre(jstr(r, "title"));
                else if (k == "tag")
                    app().openTag(jstr(r, "key").empty() ? jstr(r, "oid") : jstr(r, "key"));
                else
                    openRowDefault(r, k == "composer" ? "artist" : k);
            };
            cell->onPlay = [](JsonObject *r) {
                if (jstr(r, "kind") == "track")
                    S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
                else
                    S().call("playAlbum", J{{"key", jstr(r, "key")}, {"how", "now"}});
            };
            s.add(cell->widget());
        }
        tile();
    };
    fill();
    S().watch(s.root, "continueListening", tile, false);
    on(tg, "notify::active-name", [tg, tab, fill] {
        *tab = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
        g_key_file_set_string(app().state, "home", "recentsTab", tab->c_str());   // Roon's overview_recents_tab
        app().saveState();
        fill();
    });
    return s.root;
}

GtkWidget *listenLater()
{
    GtkWidget *box = vbox(sp::m);
    GtkWidget *more = gtk_button_new_with_label("More");
    gtk_widget_add_css_class(more, "flat");
    onClick(more, [] { app().go("listenlater"); });
    gtk_box_append(GTK_BOX(box), sectionHeader("Listen Later", more));
    GtkWidget *empty = vbox(0);
    addClasses(empty, {"card"});
    gtk_widget_set_name(empty, "home-listenlater-empty");
    GtkWidget *emptyInner = vbox(sp::xs);
    setMargins(emptyInner, sp::l);
    gtk_widget_set_hexpand(emptyInner, TRUE);
    GtkWidget *emptyTitle = label("Your musical to do list", {"title-4"}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(emptyTitle), TRUE);
    gtk_label_set_justify(GTK_LABEL(emptyTitle), GTK_JUSTIFY_CENTER);
    GtkWidget *emptyDesc = label("", {"dim-label"}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(emptyDesc), TRUE);
    gtk_label_set_justify(GTK_LABEL(emptyDesc), GTK_JUSTIFY_CENTER);
    gtk_label_set_markup(GTK_LABEL(emptyDesc), "Click the <b>Listen Later</b> button on any album, artist or track to add it to your Listen Later");
    gtk_box_append(GTK_BOX(emptyInner), emptyTitle);
    gtk_box_append(GTK_BOX(emptyInner), emptyDesc);
    gtk_box_append(GTK_BOX(empty), emptyInner);
    Shelf s = shelf("");
    gtk_widget_set_visible(s.header, FALSE);
    g_object_set_data(G_OBJECT(s.header), "header-pinned", GINT_TO_POINTER(1));
    gtk_box_append(GTK_BOX(box), empty);
    gtk_box_append(GTK_BOX(box), s.root);
    auto update = [s, empty, emptyTitle, emptyDesc](const ModelChange &) {
        Model *m = S().model("list:listenlater");
        s.clear();
        int unplayed = 0;
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                if (jbool(r, "played"))
                    continue;
                ++unplayed;
                CellOptions o;
                o.playable = jstr(r, "kind") == "album";
                s.add(albumCell(r, o));
            }
        // Empty: "Your musical to do list"; NoUnplayed: "You're all caught up"; HasUnplayed: the pending items
        if (m->count() == 0) {
            gtk_label_set_text(GTK_LABEL(emptyTitle), "Your musical to do list");
            gtk_label_set_markup(GTK_LABEL(emptyDesc), "Click the <b>Listen Later</b> button on any album, artist or track to add it to your Listen Later");
        } else {
            gtk_label_set_text(GTK_LABEL(emptyTitle), "You're all caught up");
            gtk_label_set_text(GTK_LABEL(emptyDesc), "Go find more stuff to add to Listen Later");
        }
        gtk_widget_set_visible(empty, m->known && unplayed == 0);
        gtk_widget_set_visible(s.root, unplayed > 0);
    };
    S().watchModel(box, "list:listenlater", update);
    update({});
    S().call("loadList", J{{"name", "listenlater"}});
    S().fetchRows("list:listenlater", 0, 60);
    return box;
}

GtkWidget *dailyPicks(JsonArray *boxes, int *pick, bool narrow)
{
    if (JsonArray *full = jarr(S().propObj("home"), "dailyPicksBoxes"); jlen(full))
        boxes = full;
    if (!jlen(boxes))
        return nullptr;
    GtkWidget *card = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, sp::xl);
    gtk_widget_add_css_class(card, "daily-picks");
    GtkWidget *col = vbox(sp::s);
    gtk_widget_set_hexpand(col, TRUE);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    GtkWidget *date = label("", {"accent", "heading"});
    GtkWidget *title = label("Daily Picks", {"title-1"});
    GtkWidget *what = label("", {"title-4"});
    gtk_label_set_wrap(GTK_LABEL(what), TRUE);
    GtkWidget *why = label("", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(why), TRUE);
    GtkWidget *pager = hbox(sp::s);
    if (narrow)
        gtk_widget_set_margin_top(pager, sp::m);
    else {   // on a desktop the pager sits at the card's far end, so the card is not a block of text and empty space
        gtk_widget_set_valign(pager, GTK_ALIGN_START);
        gtk_widget_set_halign(pager, GTK_ALIGN_END);
    }
    GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"circular"});
    GtkWidget *count = label("", {"numeric", "dim-label"});
    GtkWidget *next = iconButton("go-next-symbolic", "Next", {"circular"});
    gtk_box_append(GTK_BOX(pager), prev);
    gtk_box_append(GTK_BOX(pager), count);
    gtk_box_append(GTK_BOX(pager), next);
    GtkWidget *all = gtk_button_new_with_label("View all");
    addClasses(all, {"flat"});
    gtk_widget_set_name(all, "dailypicks-viewall");
    onClick(all, [pick] { app().go("dailypicks", {{"box", std::to_string(*pick)}}); });
    gtk_box_append(GTK_BOX(pager), all);
    for (GtkWidget *w : {date, title, what, why})
        gtk_box_append(GTK_BOX(col), w);
    if (narrow)
        gtk_box_append(GTK_BOX(col), pager);
    gtk_box_append(GTK_BOX(card), col);
    if (!narrow)
        gtk_box_append(GTK_BOX(card), pager);
    GtkWidget *art = cover("", narrow ? 200 : 180, CoverShape::Square, "media-optical-cd-audio-symbolic", "large");
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    if (narrow)
        gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
    GtkWidget *artStop = focusWrap(art);   // the cover opens the album: a Tab stop of its own
    gtk_box_prepend(GTK_BOX(card), artStop);   // the cover leads, the words follow it
    auto *keyHolder = new std::string;
    g_object_set_data_full(G_OBJECT(card), "key", keyHolder, +[](gpointer d) { delete static_cast<std::string *>(d); });
    onActivate(artStop, [keyHolder] {
        if (hasPrefix(*keyHolder, "artist:"))
            app().openArtist(keyHolder->substr(7));
        else
            app().openAlbum(*keyHolder);
    });
    JsonArray *held = json_array_ref(boxes);
    g_object_set_data_full(G_OBJECT(card), "boxes", held, +[](gpointer d) { json_array_unref(static_cast<JsonArray *>(d)); });
    auto show = [=] {
        const guint n = jlen(held);
        *pick = std::clamp(*pick, 0, int(n) - 1);
        JsonObject *box = jat(held, guint(*pick));
        const std::string tpl = jstr(box, "oneBoxType");
        const bool performerBox = tpl == "performer_with_performers" || tpl == "performer_with_albums";
        JsonArray *shown = jlen(jarr(box, "displayAlbums")) ? jarr(box, "displayAlbums") : jarr(box, "albums");
        JsonObject *album = performerBox && jlen(jarr(box, "performers")) ? jat(jarr(box, "performers"), 0)
                            : jlen(shown) ? jat(shown, 0) : jobj(box, "seed");
        GDateTime *dt = nullptr;
        const std::string d = jstr(box, "date");
        if (d.size() >= 10)
            dt = g_date_time_new_local(std::atoi(d.substr(0, 4).c_str()), std::atoi(d.substr(5, 2).c_str()), std::atoi(d.substr(8, 2).c_str()), 0, 0, 0);
        if (dt) {
            gchar *f = g_date_time_format(dt, "%B %-d");
            gtk_label_set_text(GTK_LABEL(date), f);
            g_free(f);
            g_date_time_unref(dt);
        }
        gtk_label_set_text(GTK_LABEL(what), (jstr(album, "title") + (jstr(album, "artist").empty() ? "" : " by " + jstr(album, "artist"))).c_str());
        // Roon's reason lines (which Reason picks which line is not readable: inferred from the reason's name)
        const std::string reason = jstr(box, "reason");
        JsonObject *seed = jobj(box, "seedAlbum") ? jobj(box, "seedAlbum") : jobj(box, "seedPerformer") ? jobj(box, "seedPerformer") : jobj(box, "seed");
        const std::string seedName = jstr(seed, "title").empty() ? jstr(seed, "name") : jstr(seed, "title");
        // Roon's reason lines: the Core's `reason` is a key ("recent", "added", "all_time"...), never text, so the line is made of the
        // seed it names (same inference as the DMS page: which Core reason picks which Roon line is not readable).
        std::string line;
        if (!jstr(box, "releaseLine").empty())
            line = jstr(box, "releaseLine");
        else if (reason == "new_release" || tpl == "new_release")
            line = "New release today";
        else if (!seedName.empty())
            line = std::string(reason == "recent" ? "Because you recently played " : reason == "added" || reason == "library" ? "Because you added " : "Because you played ") + seedName;
        gtk_label_set_text(GTK_LABEL(why), line.c_str());
        gtk_widget_set_visible(why, !line.empty());
        gtk_label_set_text(GTK_LABEL(count), (std::to_string(*pick + 1) + " / " + std::to_string(n)).c_str());
        gtk_widget_set_sensitive(prev, *pick > 0);
        gtk_widget_set_sensitive(next, *pick < int(n) - 1);
        coverSetKey(art, jstr(album, "image"));
        *keyHolder = (performerBox ? "artist:" : "") + jstr(album, "key");
    };
    show();
    onClick(prev, [pick, show] { --*pick; show(); });
    onClick(next, [pick, show] { ++*pick; show(); });
    return card;
}

GtkWidget *newReleases(JsonObject *h, bool *singles)
{
    JsonArray *albums = jarr(h, "newAlbums"), *sing = jarr(h, "newSingles");
    if (!albums && !sing)
        return nullptr;
    Shelf s = shelf("New releases for you", [singles] { app().go("homemore", {{"field", *singles ? "newSingles" : "newAlbums"}, {"title", *singles ? "New singles for you" : "New releases for you"}, {"kind", "release"}}); });
    GtkWidget *tg = adw_toggle_group_new();
    for (const auto &[text, name] : {std::pair{"Albums", "albums"}, std::pair{"Singles", "singles"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, text);
        adw_toggle_set_name(t, name);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), *singles ? "singles" : "albums");
    gtk_widget_set_valign(tg, GTK_ALIGN_CENTER);
    GtkWidget *controls = hbox(sp::m);   // the toggle and the sort: after the title on a desktop, a row of their own under it on a phone
    gtk_box_append(GTK_BOX(controls), tg);
    // "SORT BY" Relevance / Newest (client setting newreleasessort, default Relevance)
    gchar *saved = g_key_file_get_string(app().state, "home", "newReleasesSort", nullptr);
    auto newest = std::make_shared<bool>(saved && g_strcmp0(saved, "Newest") == 0);
    g_free(saved);
    GtkWidget *sortBox = hbox(sp::s);
    GtkWidget *sortCaption = label("SORT BY", {"caption-heading", "dim-label"});
    gtk_widget_set_visible(sortCaption, !windowCollapsed());   // the drop-down says it on a phone, where the header has no room
    gtk_box_append(GTK_BOX(sortBox), sortCaption);
    GtkWidget *dd = gtk_drop_down_new_from_strings((const char *const[]){"Relevance", "Newest", nullptr});
    gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), *newest ? 1 : 0);
    gtk_widget_set_name(dd, "newreleases-sort");
    gtk_box_append(GTK_BOX(sortBox), dd);
    gtk_widget_set_valign(sortBox, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(controls), sortBox);
    {
        GtkWidget *header = s.header, *root = s.root;
        auto place = [controls, header, root, sortCaption] {
            const bool phone = windowCollapsed();
            gtk_widget_set_visible(sortCaption, !phone);
            GtkWidget *parent = gtk_widget_get_parent(controls);
            if (parent == (phone ? root : header))
                return;
            g_object_ref(controls);
            if (parent)
                gtk_box_remove(GTK_BOX(parent), controls);
            if (phone)
                gtk_box_insert_child_after(GTK_BOX(root), controls, header);
            else
                gtk_box_insert_child_after(GTK_BOX(header), controls, gtk_widget_get_first_child(header));
            g_object_unref(controls);
        };
        place();
        onCollapsedChanged(controls, place);
    }
    GtkWidget *emptyBox = vbox(sp::xs);
    gtk_widget_set_name(emptyBox, "newreleases-empty");
    GtkWidget *emptyTitle = label("", {"heading"}), *emptyHint = label("", {"dim-label"});
    gtk_box_append(GTK_BOX(emptyBox), emptyTitle);
    gtk_box_append(GTK_BOX(emptyBox), emptyHint);
    gtk_box_insert_child_after(GTK_BOX(s.root), emptyBox, gtk_widget_get_parent(controls) == s.root ? controls : s.header);
    auto fill = [s, albums, sing, singles, newest, emptyBox, emptyTitle, emptyHint] {
        s.clear();
        JsonArray *rows = *singles ? sing : albums;
        std::vector<JsonObject *> order;
        for (guint i = 0; i < jlen(rows); ++i)
            order.push_back(jat(rows, i));
        if (*newest)
            std::stable_sort(order.begin(), order.end(), [](JsonObject *a, JsonObject *b) {
                const gint64 da = jint(a, "releaseDays", jint(a, "releaseDay", 1 << 30)), db = jint(b, "releaseDays", jint(b, "releaseDay", 1 << 30));
                return da != db ? da < db : jstr(a, "releaseDate") > jstr(b, "releaseDate");
            });
        gtk_widget_set_visible(emptyBox, order.empty());
        gtk_label_set_text(GTK_LABEL(emptyTitle), *singles ? "No newly released singles for you" : "No newly released albums for you");
        gtk_label_set_text(GTK_LABEL(emptyHint), *singles ? "Try switching to album releases" : "Try switching to single releases");
        for (JsonObject *r : order) {
            GtkWidget *card = hboxFocus(sp::m);
            addClasses(card, {"card", "release-card"});
            gtk_widget_set_size_request(card, 360, 156);
            g_object_set_data(G_OBJECT(card), "shelf-fit-width", GINT_TO_POINTER(360));   // the shelf shares its width out over whole cards
            GtkWidget *col = vbox(sp::xs);
            gtk_widget_set_hexpand(col, TRUE);
            GtkWidget *ar = label(jstr(r, "artist"), {"title-4"});
            GtkWidget *ti = label(jstr(r, "title"));
            GtkWidget *dt = label(jstr(r, "date"), {"dim-label", "caption"});
            GtkWidget *rv = label(jstr(r, "review"), {"dim-label", "caption"});
            for (GtkWidget *l : {ar, ti, dt, rv}) {
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                gtk_box_append(GTK_BOX(col), l);
            }
            gtk_label_set_wrap(GTK_LABEL(rv), TRUE);
            gtk_label_set_lines(GTK_LABEL(rv), 2);
            gtk_widget_set_margin_top(rv, sp::xs);
            gtk_widget_set_visible(rv, !jstr(r, "review").empty());
            gtk_box_append(GTK_BOX(card), col);
            GtkWidget *c = cover(jstr(r, "image"), 128);
            gtk_box_append(GTK_BOX(card), c);
            const std::string key = jstr(r, "key");
            onActivate(card, [key] { app().openAlbum(key); });
            // the ⋯ of a recommendation box offers "Dismiss from this list" (hint.dismissList)
            onContextMenu(card, [card, held = J(r)](double x, double y) {
                openItemMenuAt(card, x, y, "album", jstr(held.obj(), "oid"),
                               J{{"title", jstr(held.obj(), "title")}, {"subtitle", jstr(held.obj(), "artist")}, {"image", jstr(held.obj(), "image")},
                                 {"context", "home"}, {"dismissList", "NewReleasesForYou"}});
            });
            s.add(card);
        }
    };
    fill();
    on(dd, "notify::selected", [dd, newest, fill] {
        *newest = gtk_drop_down_get_selected(GTK_DROP_DOWN(dd)) == 1;
        g_key_file_set_string(app().state, "home", "newReleasesSort", *newest ? "Newest" : "Relevance");
        app().saveState();
        fill();
    });
    on(tg, "notify::active-name", [tg, singles, fill] {
        *singles = std::string(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg))) == "singles";
        fill();
    });
    return s.root;
}

GtkWidget *mixes(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf("Your Daily Mixes");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_add_css_class(ov, "mix-card");
        gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
        GtkWidget *bg = cover(jstr(r, "image"), 300, CoverShape::Square, "loom-playlist-symbolic");
        gtk_widget_set_size_request(bg, 300, 190);
        g_object_set_data(G_OBJECT(ov), "shelf-fit-width", GINT_TO_POINTER(300));
        coverSetKey(bg, jstr(r, "image"));
        gtk_overlay_set_child(GTK_OVERLAY(ov), bg);
        GtkWidget *scrim = vbox(0);
        gtk_widget_add_css_class(scrim, "mix-scrim");
        gtk_widget_set_can_target(scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
        GtkWidget *texts = vbox(0);
        gtk_widget_set_valign(texts, GTK_ALIGN_END);
        setMargins(texts, sp::m);
        gtk_widget_set_can_target(texts, FALSE);
        gtk_box_append(GTK_BOX(texts), label("Daily mix", {"caption-heading"}));
        GtkWidget *t = label(jstr(r, "title"), {"title-3"});
        gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
        gtk_box_append(GTK_BOX(texts), t);
        GtkWidget *sub = label(jstr(r, "subtitle"), {"caption"});
        gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
        gtk_label_set_lines(GTK_LABEL(sub), 2);
        gtk_label_set_ellipsize(GTK_LABEL(sub), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(sub), 1);
        gtk_box_append(GTK_BOX(texts), sub);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), texts);
        GtkWidget *play = iconButton("media-playback-start-symbolic", ("Play " + jstr(r, "title")).c_str(), {"circular", "suggested-action"});
        const std::string oid = jstr(r, "oid");
        onClick(play, [oid] { S().call("playHome", J{{"kind", "mix"}, {"oid", oid}, {"how", "now"}}); });
        // Roon's daily mix menu (Export..., Save daily mix): the ⋯ beside play, or a right-click / long-press on the card
        GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular", "osd"});
        gtk_widget_set_name(more, "mix-more");
        const J mixHint{{"title", jstr(r, "title")}, {"subtitle", jstr(r, "subtitle")}, {"image", jstr(r, "image")}, {"context", "home"}};
        onClick(more, [more, oid, mixHint] { openItemMenu(more, "mix", oid, mixHint); });
        onContextMenu(ov, [ov, oid, mixHint](double x, double y) { openItemMenuAt(ov, x, y, "mix", oid, mixHint); });
        onActivate(bg, [oid] { app().go("mix", {{"oid", oid}}); });   // Roon's mix page (pages/viewall.cpp)
        GtkWidget *btns = hbox(sp::s);
        gtk_widget_set_halign(btns, GTK_ALIGN_END);
        gtk_widget_set_valign(btns, GTK_ALIGN_START);
        setMargins(btns, sp::m);
        gtk_box_append(GTK_BOX(btns), more);
        gtk_box_append(GTK_BOX(btns), play);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), btns);
        s.add(ov);
    }
    return s.root;
}

// Week bars + day dots (Roon's Recent listening).
struct Listening {
    JsonObject *l;
};

void listeningDraw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    JsonObject *l = static_cast<Listening *>(data)->l;
    GdkRGBA fg, accent;
    gtk_widget_get_color(GTK_WIDGET(area), &accent);
    fg = accent;
    JsonArray *weeks = jarr(l, "weeks");
    const double maxWeek = std::max(1.0, jnum(l, "maxWeek")), maxDay = std::max(1.0, jnum(l, "maxDay"));
    const int rows = int(jlen(weeks));
    if (!rows)
        return;
    const double rowH = double(h) / rows, dotsW = 7 * 26.0, barMax = std::max(20.0, w - dotsW - 70);
    PangoLayout *pl = gtk_widget_create_pango_layout(GTK_WIDGET(area), nullptr);
    for (int i = 0; i < rows; ++i) {
        JsonObject *wk = jat(weeks, guint(i));
        const double cy = rowH * i + rowH / 2;
        const double bw = std::max(10.0, barMax * jnum(wk, "minutes") / maxWeek);
        gdk_cairo_set_source_rgba(cr, &accent);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 5, cy, 5, M_PI / 2, 3 * M_PI / 2);
        cairo_arc(cr, bw - 5, cy, 5, -M_PI / 2, M_PI / 2);
        cairo_close_path(cr);
        cairo_fill(cr);
        pango_layout_set_text(pl, hm(jnum(wk, "minutes")).c_str(), -1);
        int tw, th;
        pango_layout_get_pixel_size(pl, &tw, &th);
        GdkRGBA dim = fg;
        dim.alpha = 0.6f;
        gdk_cairo_set_source_rgba(cr, &dim);
        cairo_move_to(cr, bw + 8, cy - th / 2.0);
        pango_cairo_show_layout(cr, pl);
        JsonArray *days = jarr(wk, "days");
        for (guint d = 0; d < 7; ++d) {
            const double v = jnum(jlen(days) > d ? json_array_get_element(days, d) : nullptr);
            const double r = v > 0 ? 3 + 8 * v / maxDay : 2;
            GdkRGBA c = accent;
            if (v <= 0)
                c.alpha = 0.25f;
            gdk_cairo_set_source_rgba(cr, &c);
            cairo_arc(cr, w - dotsW + 13 + d * 26, cy, r, 0, 2 * M_PI);
            cairo_fill(cr);
        }
    }
    g_object_unref(pl);
}

GtkWidget *recentListening(JsonObject *l, bool narrow)
{
    if (!l)
        return nullptr;
    GtkWidget *card = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? 0 : sp::xl);
    gtk_widget_add_css_class(card, "card");
    GtkWidget *left = vbox(sp::xs);
    setMargins(left, sp::xl, sp::xl, narrow ? 0 : sp::xl, sp::xl);
    gtk_widget_set_valign(left, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(left), label("Recent listening", {"heading"}));
    gtk_box_append(GTK_BOX(left), label(hm(jnum(l, "total")), {"title-1", "accent"}));
    gtk_box_append(GTK_BOX(left), label("Time listened last 4 weeks", {"dim-label"}));
    {
        GtkWidget *total = GTK_WIDGET(gtk_widget_get_prev_sibling(gtk_widget_get_last_child(left)));
        GtkGesture *tg = gtk_gesture_click_new();
        on(tg, "released", [l] {   // the total: the whole span
            const int days = int(jlen(jarr(l, "weeks"))) * 7;
            if (S().feature("listeningDetails"))
                openListeningDetails(0, std::max(0, days - 1));
        });
        gtk_widget_add_controller(total, GTK_EVENT_CONTROLLER(tg));
        if (S().feature("listeningDetails"))
            gtk_widget_set_cursor_from_name(total, "pointer");
        gtk_widget_set_tooltip_text(total, "Listening details");
    }
    gtk_box_append(GTK_BOX(card), left);
    GtkWidget *right = vbox(sp::xs);
    gtk_widget_set_hexpand(right, TRUE);
    setMargins(right, sp::l, narrow ? sp::m : sp::xl, sp::l, narrow ? sp::m : 0);
    GtkWidget *days = hbox(0);
    gtk_widget_set_halign(days, GTK_ALIGN_END);
    for (const char *d : {"M", "T", "W", "T", "F", "S", "S"}) {
        GtkWidget *dl = label(d, {"dim-label", "caption"}, 0.5f);
        gtk_widget_set_size_request(dl, 26, -1);
        gtk_box_append(GTK_BOX(days), dl);
    }
    gtk_box_append(GTK_BOX(right), days);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(area, "accent");
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), int(std::max<guint>(1, jlen(jarr(l, "weeks")))) * 30);
    gtk_widget_set_hexpand(area, TRUE);
    auto *data = new Listening{json_object_ref(l)};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), listeningDraw, data, +[](gpointer p) {
        auto *d = static_cast<Listening *>(p);
        json_object_unref(d->l);
        delete d;
    });
    gtk_box_append(GTK_BOX(right), area);
    gtk_box_append(GTK_BOX(card), right);
    // calendar_click: a day dot opens that day, a week bar that week (indexes into home.listening.weeks[*].days, oldest first)
    gtk_widget_set_name(area, "listening-calendar");
    gtk_widget_set_has_tooltip(area, TRUE);
    auto hit = [area, l](double x, double y, int *first, int *last) {
        const int rows = int(jlen(jarr(l, "weeks")));
        const int w = gtk_widget_get_width(area), h = gtk_widget_get_height(area);
        if (rows <= 0 || h <= 0)
            return false;
        const int row = std::clamp(int(y / (double(h) / rows)), 0, rows - 1);
        const double dotsX = w - 7 * 26.0;
        if (x >= dotsX) {
            const int d = std::clamp(int((x - dotsX) / 26.0), 0, 6);
            *first = *last = row * 7 + d;
        } else {
            *first = row * 7;
            *last = row * 7 + 6;
        }
        return true;
    };
    GtkGesture *click = gtk_gesture_click_new();
    g_object_set_data_full(G_OBJECT(click), "hit", new std::function<bool(double, double, int *, int *)>(hit),
                           +[](gpointer p) { delete static_cast<std::function<bool(double, double, int *, int *)> *>(p); });
    g_signal_connect(click, "released", cb(+[](GtkGestureClick *g, int, double x, double y, gpointer) {
        auto *f = static_cast<std::function<bool(double, double, int *, int *)> *>(g_object_get_data(G_OBJECT(g), "hit"));
        int a = 0, b = 0;
        if (S().feature("listeningDetails") && (*f)(x, y, &a, &b))
            openListeningDetails(a, b);
    }), nullptr);
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    setStepAction(area, [l](const std::string &arg) {   // act:listening-calendar=<first>,<last>
        const size_t c = arg.find(',');
        openListeningDetails(std::atoi(arg.c_str()), c == std::string::npos ? std::atoi(arg.c_str()) : std::atoi(arg.c_str() + c + 1));
        (void)l;
    });
    // make_week_tooltip: the week's name and its time
    g_object_set_data_full(G_OBJECT(area), "l", json_object_ref(l), +[](gpointer p) { json_object_unref(static_cast<JsonObject *>(p)); });
    g_signal_connect(area, "query-tooltip", cb(+[](GtkWidget *w, int, int y, gboolean, GtkTooltip *tip, gpointer) -> gboolean {
        JsonObject *lo = static_cast<JsonObject *>(g_object_get_data(G_OBJECT(w), "l"));
        JsonArray *weeks = jarr(lo, "weeks");
        const int rows = int(jlen(weeks));
        if (rows <= 0)
            return FALSE;
        const int row = std::clamp(int(y / (double(gtk_widget_get_height(w)) / rows)), 0, rows - 1);
        const int ago = rows - 1 - row;
        const char *names[] = {"This week", "Last week", "Two weeks ago", "Older"};
        const std::string name = names[std::min(ago, 3)];
        gtk_tooltip_set_text(tip, (name + ": " + hm(jnum(jat(weeks, guint(row)), "minutes"))).c_str());
        return TRUE;
    }), nullptr);
    return card;
}

struct Donut {
    JsonArray *genres;
};
const double kSteps[] = {1.0, 0.74, 0.54, 0.38, 0.26, 0.17};

void donutDraw(GtkDrawingArea *, cairo_t *cr, int w, int h, gpointer data)
{
    JsonArray *g = static_cast<Donut *>(data)->genres;
    double total = 0;
    for (guint i = 0; i < jlen(g); ++i)
        total += jnum(jat(g, i), "minutes");
    total = std::max(1.0, total);
    const double gap = jlen(g) > 1 ? 0.03 : 0;
    double a0 = -M_PI / 2;
    cairo_set_line_width(cr, 26);
    const double r = std::min(w, h) / 2.0 - 14;
    for (guint i = 0; i < jlen(g); ++i) {
        const double a1 = a0 + 2 * M_PI * jnum(jat(g, i), "minutes") / total;
        if (a1 - a0 > gap) {
            gdk_cairo_set_source_rgba(cr, &kGraph[jbool(jat(g, i), "isOther") ? 5 : i % 5]);
            cairo_arc(cr, w / 2.0, h / 2.0, r, a0 + gap / 2, a1 - gap / 2);
            cairo_stroke(cr);
        }
        a0 = a1;
    }
}

GtkWidget *moreButton(const char *name, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new_with_label("More");
    gtk_widget_add_css_class(b, "flat");
    gtk_widget_set_name(b, name);
    onClick(b, std::move(fn));
    return b;
}

// --- the top lists: Your top artists / releases (pages) and Your top genres (a modal), each with its own period ---
std::string periodName(const std::string &k)
{
    return k == "week" ? "Last week" : k == "month" ? "Last month" : k == "year" ? "Last year" : k == "alltime" ? "All time" : k;
}

GtkWidget *statsMoreBody(const std::string &kind)
{
    GtkWidget *box = vbox(sp::m);
    GtkWidget *bar = hbox(sp::s);
    GtkWidget *dd = gtk_drop_down_new(nullptr, nullptr);
    gtk_widget_set_name(dd, "stats-period");
    gtk_widget_set_halign(dd, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(bar), dd);
    gtk_box_append(GTK_BOX(box), bar);
    GtkWidget *list = boxedList();
    gtk_widget_set_name(list, "stats-list");
    gtk_box_append(GTK_BOX(box), list);
    GtkWidget *status = vbox(0);   // a spinner while the list loads, a status page when it is empty or failed
    gtk_box_append(GTK_BOX(box), status);
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(box), "upd", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    auto *periods = new std::vector<std::string>;
    g_object_set_data_full(G_OBJECT(box), "periods", periods, +[](gpointer p) { delete static_cast<std::vector<std::string> *>(p); });
    auto *ddSelf = new std::pair<std::string, GtkWidget *>(kind, box);
    g_signal_connect(dd, "notify::selected", cb(+[](GObject *o, GParamSpec *, gpointer ud) {
        auto *self = static_cast<std::pair<std::string, GtkWidget *> *>(ud);
        auto *upd = static_cast<bool *>(g_object_get_data(G_OBJECT(self->second), "upd"));
        auto *ps = static_cast<std::vector<std::string> *>(g_object_get_data(G_OBJECT(self->second), "periods"));
        const guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
        if (!*upd && i < ps->size())
            S().call("homeStatsMore", J{{"kind", self->first}, {"period", (*ps)[i]}});
    }), ddSelf);
    g_object_set_data_full(G_OBJECT(box), "dd-self", ddSelf, +[](gpointer p) { delete static_cast<std::pair<std::string, GtkWidget *> *>(p); });
    S().watch(box, "homeStatsMore", [box, dd, list, status, kind, updating, periods] {
        JsonObject *x = S().propObj("homeStatsMore");
        if (!x || jstr(x, "kind") != kind) {
            clearChildren(list);
            clearChildren(status);
            gtk_box_append(GTK_BOX(status), spinnerPage());
            gtk_widget_set_visible(status, TRUE);
            return;
        }
        *updating = true;
        periods->clear();
        JsonArray *ps = jarr(x, "periods");
        GtkStringList *sl = gtk_string_list_new(nullptr);
        guint sel = 0;
        for (guint i = 0; i < jlen(ps); ++i) {
            periods->push_back(jstrAt(ps, i));
            gtk_string_list_append(sl, periodName(jstrAt(ps, i)).c_str());
            if (jstrAt(ps, i) == jstr(x, "period"))
                sel = i;
        }
        gtk_drop_down_set_model(GTK_DROP_DOWN(dd), G_LIST_MODEL(sl));
        g_object_unref(sl);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), sel);
        *updating = false;
        clearChildren(list);
        JsonArray *rows = jarr(x, "rows");
        const double mx = std::max(1.0, jnum(x, "max"));
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            const std::string title = jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title");
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
            if (kind == "albums")
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "artist").c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), kind == "artists" ? avatar(title, jstr(r, "image"), 48) : cover(jstr(r, "image"), 48));
            GtkWidget *end = vbox(sp::xs);
            gtk_widget_set_valign(end, GTK_ALIGN_CENTER);
            GtkWidget *t = label(hm(jnum(r, "minutes")), {"dim-label", "caption", "numeric"}, 1.0f);
            gtk_box_append(GTK_BOX(end), t);
            GtkWidget *lb = gtk_level_bar_new_for_interval(0, mx);
            gtk_level_bar_set_value(GTK_LEVEL_BAR(lb), jnum(r, "minutes"));
            gtk_widget_set_size_request(lb, 90, -1);
            gtk_box_append(GTK_BOX(end), lb);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), end);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string key = jstr(r, "key");
            setRowActivate(row, [kind, key, title] {
                if (kind == "artists")
                    app().openArtist(key);
                else if (kind == "albums")
                    app().openAlbum(key);
                else
                    app().openGenre(title);
            });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_widget_set_visible(status, jlen(rows) == 0);
        clearChildren(status);
        if (jlen(rows) == 0) {
            if (jbool(x, "failed"))
                gtk_box_append(GTK_BOX(status), statusPage("dialog-warning-symbolic", "Roon couldn't load this list."));
            else if (jbool(x, "loading"))
                gtk_box_append(GTK_BOX(status), spinnerPage());
            else
                gtk_box_append(GTK_BOX(status), statusPage("document-open-recent-symbolic", "Nothing played in this period."));
        }
    });
    S().call("homeStatsMore", J{{"kind", kind}});
    return box;
}

void openTopGenres()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Your top genres");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), statsMoreBody("genres"));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    g_signal_connect(d, "closed", cb(+[](AdwDialog *, gpointer) { S().call("homeStatsMoreClear"); }), nullptr);
    app().present(d);
}

GtkWidget *statsCards(JsonObject *s7)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::m);
    // Genres donut
    GtkWidget *gc = vbox(sp::m);
    gtk_widget_add_css_class(gc, "card");
    gtk_widget_set_size_request(gc, 260, 340);
    GtkWidget *gt = hbox(sp::s);
    setMargins(gt, sp::l, sp::l, 0, sp::l);
    GtkWidget *gtl = label("Genres", {"heading"});
    gtk_widget_set_hexpand(gtl, TRUE);
    gtk_box_append(GTK_BOX(gt), gtl);
    gtk_box_append(GTK_BOX(gt), moreButton("home-more-genres", [] { openTopGenres(); }));
    gtk_box_append(GTK_BOX(gc), gt);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(area, "accent");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 180);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 180);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    JsonArray *genres = jlen(jarr(s7, "genresDonut")) ? jarr(s7, "genresDonut") : jarr(s7, "genres");
    auto *dd = new Donut{genres ? json_array_ref(genres) : json_array_new()};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), donutDraw, dd, +[](gpointer p) {
        json_array_unref(static_cast<Donut *>(p)->genres);
        delete static_cast<Donut *>(p);
    });
    gtk_box_append(GTK_BOX(gc), area);
    GtkWidget *legend = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(legend), sp::l);
    gtk_grid_set_row_spacing(GTK_GRID(legend), sp::xs);
    gtk_widget_set_halign(legend, GTK_ALIGN_CENTER);
    setMargins(legend, 0, sp::l, sp::l, sp::l);
    for (guint i = 0; i < jlen(genres); ++i) {
        JsonObject *gi = jat(genres, i);
        const bool other = jbool(gi, "isOther");
        GtkWidget *row = gtk_button_new();
        addClasses(row, {"flat"});
        GtkWidget *in = hbox(sp::s);
        GtkWidget *sw = gtk_drawing_area_new();
        gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(sw), 10);
        gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(sw), 10);
        gtk_widget_set_valign(sw, GTK_ALIGN_CENTER);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(sw), +[](GtkDrawingArea *, cairo_t *cr, int w, int h, gpointer c) {
            gdk_cairo_set_source_rgba(cr, static_cast<const GdkRGBA *>(c));
            cairo_arc(cr, w / 2.0, h / 2.0, std::min(w, h) / 2.0, 0, 2 * M_PI);
            cairo_fill(cr);
        }, const_cast<GdkRGBA *>(&kGraph[other ? 5 : i % 5]), nullptr);
        gtk_box_append(GTK_BOX(in), sw);
        GtkWidget *n = label(jstr(gi, "title"), {"caption"});
        gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(n), 14);
        gtk_box_append(GTK_BOX(in), n);
        gtk_button_set_child(GTK_BUTTON(row), in);
        gtk_widget_set_name(row, ("donut-legend-" + std::to_string(i)).c_str());
        const std::string gname = jstr(gi, "title");
        onClick(row, [other, gname] {   // a genre opens its page, "Other" the top genres dialog
            if (other)
                openTopGenres();
            else
                app().openGenre(gname);
        });
        gtk_grid_attach(GTK_GRID(legend), row, int(i % 2), int(i / 2), 1, 1);
    }
    gtk_box_append(GTK_BOX(gc), legend);
    flowAppend(fb, gc);
    // top artists / releases
    for (bool artists : {true, false}) {
        GtkWidget *c = vbox(sp::m);
        gtk_widget_add_css_class(c, "card");
        gtk_widget_set_size_request(c, 260, 340);
        GtkWidget *inner = vbox(sp::m);
        setMargins(inner, sp::l);
        GtkWidget *head = hbox(sp::s);
        GtkWidget *headLabel = label(artists ? "Your top artists" : "Your top releases", {"heading"});
        gtk_widget_set_hexpand(headLabel, TRUE);
        gtk_box_append(GTK_BOX(head), headLabel);
        gtk_box_append(GTK_BOX(head), moreButton(artists ? "home-more-artists" : "home-more-releases", [artists] {
            app().go("homestats", {{"kind", artists ? "artists" : "albums"}});
        }));
        gtk_box_append(GTK_BOX(inner), head);
        JsonArray *rows = jarr(s7, artists ? "artists" : "albums");
        const double mx = std::max(1.0, jnum(s7, artists ? "maxArtist" : "maxAlbum"));
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *row = hboxFocus(sp::m);
            gtk_box_append(GTK_BOX(row), artists ? avatar(jstr(r, "title"), jstr(r, "image"), 48) : cover(jstr(r, "image"), 48));
            GtkWidget *col = vbox(sp::xs);
            gtk_widget_set_hexpand(col, TRUE);
            gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
            GtkWidget *line = hbox(sp::s);
            GtkWidget *n = label(jstr(r, "title"), {"heading"});
            gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(n), 1);
            gtk_widget_set_hexpand(n, TRUE);
            gtk_box_append(GTK_BOX(line), n);
            gtk_box_append(GTK_BOX(line), label(hm(jnum(r, "minutes")), {"dim-label", "caption", "numeric"}));
            gtk_box_append(GTK_BOX(col), line);
            if (!artists) {
                GtkWidget *sub = hbox(sp::s);
                GtkWidget *ar = label(jstr(r, "artist"), {"dim-label", "caption"});
                gtk_label_set_ellipsize(GTK_LABEL(ar), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(ar), 1);
                gtk_widget_set_hexpand(ar, TRUE);
                gtk_box_append(GTK_BOX(sub), ar);
                if (!jstr(r, "formatLine").empty())
                    gtk_box_append(GTK_BOX(sub), label(jstr(r, "formatLine"), {"dim-label", "caption"}));
                if (jbool(r, "inLibrary")) {
                    GtkWidget *lib = gtk_image_new_from_icon_name("object-select-symbolic");
                    gtk_widget_set_tooltip_text(lib, "In your library");
                    gtk_widget_add_css_class(lib, "dim-label");
                    gtk_box_append(GTK_BOX(sub), lib);
                }
                gtk_box_append(GTK_BOX(col), sub);
            }
            GtkWidget *bar = gtk_level_bar_new_for_interval(0, mx);
            gtk_level_bar_set_value(GTK_LEVEL_BAR(bar), jnum(r, "minutes"));
            gtk_box_append(GTK_BOX(col), bar);
            gtk_box_append(GTK_BOX(row), col);
            const std::string key = jstr(r, "key");
            onActivate(row, [key, artists] {
                if (artists)
                    app().openArtist(key);
                else
                    app().openAlbum(key);
            });
            gtk_box_append(GTK_BOX(inner), row);
        }
        gtk_box_append(GTK_BOX(c), inner);
        flowAppend(fb, c);
    }
    return fb;
}

GtkWidget *statsSection(JsonObject *s7)
{
    if (!s7)
        return nullptr;
    GtkWidget *box = vbox(sp::m);
    static const std::pair<const char *, const char *> names[] = {{"week", "Last week"}, {"month", "Last month"}, {"year", "Last year"}, {"alltime", "All time"}};
    auto nameOf = [](const std::string &k) {
        for (const auto &[key, n] : names)
            if (k == key)
                return std::string(n);
        return k;
    };
    const std::string period = jstr(s7, "period");
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), nameOf(period.empty() ? "week" : period).c_str());
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Period");
    gtk_widget_add_css_class(pop, "menu");
    GtkWidget *list = vbox(0);
    setMargins(list, sp::s);
    JsonArray *periods = jarr(s7, "periods");
    for (guint i = 0; i < jlen(periods); ++i) {
        const std::string k = jstrAt(periods, i);
        GtkWidget *b = gtk_button_new();
        gtk_widget_add_css_class(b, "flat");
        GtkWidget *row = hbox(sp::m);
        GtkWidget *l = label(nameOf(k));
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(row), l);
        if (k == period)
            gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name("object-select-symbolic"));
        gtk_button_set_child(GTK_BUTTON(b), row);
        onClick(b, [pop, mb, k, period, nameOf] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            if (k == period)
                return;
            gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), nameOf(k).c_str());
            S().setSetting("homeStatsPeriod", Jv(k));
        });
        gtk_box_append(GTK_BOX(list), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), list);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_box_append(GTK_BOX(box), sectionHeader("What you've been listening to", mb));
    gtk_box_append(GTK_BOX(box), statsCards(s7));
    return box;
}

GtkWidget *featured(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(sp::m);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *f = jat(rows, i);
        GtkWidget *card = hbox(sp::xl);
        gtk_widget_add_css_class(card, "card");
        GtkWidget *col = vbox(sp::s);
        setMargins(col, sp::xl);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(col, TRUE);
        gtk_box_append(GTK_BOX(col), label(jstr(f, "kind") == "collaboration" ? "COLLABORATORS" : jstr(f, "label"), {"accent", "heading"}));
        const std::string title = jstr(f, "title");
        GtkWidget *tl = jstr(f, "kind") == "covered" ? linkLabel("<a href=\"" + esc(href("artist", jstr(f, "key"))) + "\">" + esc(title) + "</a>", {"title-1"})
                                                     : label(title, {"title-1"});
        gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
        gtk_box_append(GTK_BOX(col), tl);
        GtkWidget *play = gtk_button_new();
        GtkWidget *pc = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(pc), "media-playback-start-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(pc), "Play tracks");
        gtk_button_set_child(GTK_BUTTON(play), pc);
        addClasses(play, {"pill", "suggested-action"});
        gtk_widget_set_halign(play, GTK_ALIGN_START);
        gtk_widget_set_margin_top(play, sp::s);
        std::string ids;
        JsonArray *tracks = jarr(f, "tracks");
        for (guint k = 0; k < jlen(tracks); ++k)
            ids += (k ? "," : "") + jstrAt(tracks, k);
        gtk_widget_set_sensitive(play, !ids.empty());
        onClick(play, [ids] { S().call("playHome", J{{"kind", "tracks"}, {"oid", ids}, {"how", "now"}}); });
        // HM-36 / HM-37: "View all" opens the card's tracks as track rows (home.featured[].trackRows)
        GtkWidget *playRow = hbox(sp::s);
        gtk_box_append(GTK_BOX(playRow), play);
        if (jlen(jarr(f, "trackRows")) > 0) {
            GtkWidget *all = gtk_button_new_with_label("View all tracks");
            addClasses(all, {"pill"});
            gtk_widget_set_margin_top(all, sp::s);
            gtk_widget_set_name(all, "featured-view-all");
            const std::string field = "featured." + std::to_string(i) + ".trackRows";
            onClick(all, [field, title] { app().go("viewall", {{"prop", "home"}, {"field", field}, {"kind", "tracks"}, {"title", title}, {"subtitle", "Tracks"}}); });
            gtk_box_append(GTK_BOX(playRow), all);
        }
        gtk_box_append(GTK_BOX(col), playRow);
        gtk_box_append(GTK_BOX(card), col);
        GtkWidget *people = hbox(sp::l);
        setMargins(people, sp::xl);
        gtk_widget_set_valign(people, GTK_ALIGN_CENTER);
        JsonArray *ps = jarr(f, "people");
        for (guint k = 0; k < jlen(ps); ++k) {
            JsonObject *p = jat(ps, k);
            const std::string name = jstr(p, "title").empty() ? jstr(p, "name") : jstr(p, "title");
            GtkWidget *pc2 = vbox(sp::s);
            gtk_widget_set_size_request(pc2, 120, -1);
            gtk_box_append(GTK_BOX(pc2), jstr(f, "kind") == "collaboration" ? avatar(name, jstr(p, "image"), 120) : cover(jstr(p, "image"), 120));
            GtkWidget *nl = linkLabel("<a href=\"" + esc(href("artist", jstr(p, "key"))) + "\">" + esc(name) + "</a>", {"heading"}, 0.5f);
            gtk_label_set_max_width_chars(GTK_LABEL(nl), 1);
            gtk_box_append(GTK_BOX(pc2), nl);
            if (!jstr(p, "subtitle").empty())
                gtk_box_append(GTK_BOX(pc2), label(jstr(p, "subtitle"), {"dim-label", "caption"}, 0.5f));
            onContextMenu(pc2, [pc2, held = J(p)](double x, double y) { openRowMenuAt(pc2, x, y, "artist", held.obj()); });
            gtk_box_append(GTK_BOX(people), pc2);
        }
        gtk_box_append(GTK_BOX(card), hscroller(people));
        gtk_box_append(GTK_BOX(box), card);
    }
    return box;
}

// What a Home section is built from: the home fields it reads, as text. A section whose fingerprint is unchanged keeps its widgets.
std::string homeSig(std::initializer_list<const char *> fields, const std::string &extra = {})
{
    JsonObject *h = S().propObj("home");
    std::string out = extra;
    for (const char *f : fields) {
        out += '\x1f';
        if (JsonNode *n = h ? json_object_get_member(h, f) : nullptr) {
            gchar *t = json_to_string(n, FALSE);
            out += t;
            g_free(t);
        }
    }
    return out;
}

// The same for a whole prop (the service shelves show while their service is signed in: `services`).
std::string propSig(const char *name)
{
    JsonNode *n = S().prop(name);
    if (!n)
        return {};
    gchar *t = json_to_string(n, FALSE);
    std::string out = t;
    g_free(t);
    return out;
}

// A column of sections that are built when they come near the viewport (see the comment at its use). It lives as long as the
// page: each render names its sections (key + fingerprint of their data) between begin() and end(); a section seen before with
// the same fingerprint keeps its widgets, a changed one is rebuilt in its place, and only the sections that changed cost
// anything. Going back to Home used to throw the whole page away and build it again on every answer (#20).
class LazyHome {
public:
    LazyHome(GtkWidget *holder, GtkWidget *body, GtkAdjustment *adj) : m_holder(holder), m_body(body), m_adj(GTK_ADJUSTMENT(g_object_ref(adj)))
    {
        m_h1 = g_signal_connect(m_adj, "value-changed", G_CALLBACK(+[](GtkAdjustment *, gpointer d) { static_cast<LazyHome *>(d)->schedule(); }), this);
        m_h2 = g_signal_connect(m_adj, "changed", G_CALLBACK(+[](GtkAdjustment *, gpointer d) { static_cast<LazyHome *>(d)->schedule(); }), this);
    }
    ~LazyHome()
    {
        g_signal_handler_disconnect(m_adj, m_h1);
        g_signal_handler_disconnect(m_adj, m_h2);
        if (m_idle)
            g_source_remove(m_idle);
        g_object_unref(m_adj);
        for (Item &it : m_items)
            release(it);
    }
    void begin()
    {
        for (Item &it : m_items)
            it.used = false;
        m_order.clear();
    }
    void add(const std::string &key, const std::string &sig, int estimate, std::function<GtkWidget *()> build, bool now = false)
    {
        auto found = std::find_if(m_items.begin(), m_items.end(), [&](const Item &it) { return it.key == key; });
        if (found == m_items.end()) {
            Item it;
            it.key = key;
            it.sig = sig;
            it.slot = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
            it.build = std::move(build);
            it.used = true;
            gtk_box_append(GTK_BOX(m_holder), it.slot);
            m_items.push_back(std::move(it));
            Item &added = m_items.back();
            if (now)
                fill(added);
            else
                gtk_widget_set_size_request(added.slot, -1, estimate);
            m_order.push_back(key);
            return;
        }
        Item &it = *found;
        it.used = true;
        it.build = std::move(build);
        m_order.push_back(key);
        if (it.sig == sig)
            return;
        it.sig = sig;
        const bool wasBuilt = it.done;
        clearChildren(it.slot);
        release(it);
        it.done = false;
        // A section on screen is rebuilt right away in its place; one not built yet stays lazy.
        if (wasBuilt || now)
            fill(it);
        else {
            gtk_widget_set_visible(it.slot, TRUE);
            gtk_widget_set_size_request(it.slot, -1, estimate);
        }
    }
    void end()
    {
        for (auto it = m_items.begin(); it != m_items.end();) {
            if (!it->used) {
                gtk_box_remove(GTK_BOX(m_holder), it->slot);
                release(*it);
                it = m_items.erase(it);
            } else
                ++it;
        }
        GtkWidget *prev = nullptr;
        for (const std::string &k : m_order) {
            auto it = std::find_if(m_items.begin(), m_items.end(), [&](const Item &x) { return x.key == k; });
            if (it == m_items.end())
                continue;
            gtk_box_reorder_child_after(GTK_BOX(m_holder), it->slot, prev);
            prev = it->slot;
        }
        schedule();
    }
    bool empty() const { return m_items.empty(); }

private:
    struct Item {
        std::string key, sig;
        GtkWidget *slot = nullptr;
        std::function<GtkWidget *()> build;
        bool done = false, used = false;
        // The home answer the widgets were built from: they keep pointers into it (a tab switch reads its lists again),
        // and a reused section outlives the prop's later values. Held until the section is rebuilt or goes.
        JsonObject *built = nullptr;
    };
    static void release(Item &it)
    {
        if (it.built)
            json_object_unref(it.built);
        it.built = nullptr;
    }
    void fill(Item &it)
    {
        it.done = true;
        if (JsonObject *h = S().propObj("home"))
            it.built = json_object_ref(h);
        GtkWidget *w = it.build();
        gtk_widget_set_size_request(it.slot, -1, -1);
        if (w) {
            gtk_box_append(GTK_BOX(it.slot), w);
            // A section that hides itself (no TIDAL playlists yet) takes its slot with it, or the page keeps an empty gap.
            gtk_widget_set_visible(it.slot, gtk_widget_get_visible(w));
            g_signal_connect(w, "notify::visible", G_CALLBACK(+[](GObject *o, GParamSpec *, gpointer slot) {
                gtk_widget_set_visible(GTK_WIDGET(slot), gtk_widget_get_visible(GTK_WIDGET(o)));
            }), it.slot);
        } else
            gtk_widget_set_visible(it.slot, FALSE);
    }
    void schedule()
    {
        if (m_idle)
            return;
        m_idle = g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer d) -> gboolean {
            auto *self = static_cast<LazyHome *>(d);
            self->m_idle = 0;
            self->step();
            return G_SOURCE_REMOVE;
        }, this, nullptr);
    }
    // Builds the first section that is not built and within a screen and a half of the viewport; asks again after the layout.
    void step()
    {
        const double reach = gtk_adjustment_get_value(m_adj) + gtk_adjustment_get_page_size(m_adj) * 1.5 + 200;
        for (Item &it : m_items) {
            if (it.done)
                continue;
            graphene_point_t zero = GRAPHENE_POINT_INIT(0, 0), out;
            if (!gtk_widget_compute_point(it.slot, m_body, &zero, &out))
                return;
            if (gtk_adjustment_get_page_size(m_adj) <= 0 || out.y > reach)
                return;   // not laid out yet (the "changed" signal asks again), or still far below
            fill(it);
            schedule();
            return;
        }
    }
    GtkWidget *m_holder, *m_body;
    GtkAdjustment *m_adj;
    gulong m_h1 = 0, m_h2 = 0;
    guint m_idle = 0;
    std::vector<Item> m_items;
    std::vector<std::string> m_order;
};

} // namespace

AdwNavigationPage *pageHome(const NavArgs &args)
{
    Page p = makePage(args, "Home");
    gtk_widget_set_name(p.overlay, "home-page");
    g_homeSel = mixedSelection(p, "home", "Select");
    onDestroy(p.widget(), [sel = g_homeSel] {   // a newer page may have its own by then
        if (g_homeSel == sel)
            g_homeSel = nullptr;
    });
    GtkWidget *holder = vbox(sp::xl);
    gtk_box_append(GTK_BOX(p.body), holder);
    gchar *savedTab = g_key_file_get_string(app().state, "home", "recentsTab", nullptr);
    auto *recentTab = new std::string(savedTab && g_strcmp0(savedTab, "added") == 0 ? "added" : "played");
    g_free(savedTab);
    auto *singles = new bool(false);
    auto *pick = new int(0);
    g_object_set_data_full(G_OBJECT(holder), "a", recentTab, +[](gpointer d) { delete static_cast<std::string *>(d); });
    g_object_set_data_full(G_OBJECT(holder), "b", singles, +[](gpointer d) { delete static_cast<bool *>(d); });
    g_object_set_data_full(G_OBJECT(holder), "c", pick, +[](gpointer d) { delete static_cast<int *>(d); });
    p.onShowing([] { S().call("loadHome"); });
    auto render = [p, holder, recentTab, singles, pick] {
        JsonObject *h = S().propObj("home");
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p.scroll));
        auto *lz = static_cast<LazyHome *>(g_object_get_data(G_OBJECT(holder), "lazy"));
        if (!h || json_object_get_size(h) == 0) {
            g_object_set_data(G_OBJECT(holder), "lazy", nullptr);   // the sections go with the old answer
            clearChildren(holder);
            gtk_box_append(GTK_BOX(holder), spinnerPage());
            return;
        }
        if (!lz) {
            clearChildren(holder);   // the spinner
            // Sections below the screen are built when the page scrolls near them, one per idle turn: every widget of a
            // section costs style and layout time, and a phone pays for all of them before the first frame otherwise.
            lz = new LazyHome(holder, GTK_WIDGET(p.body), adj);
            g_object_set_data_full(G_OBJECT(holder), "lazy", lz, +[](gpointer d) { delete static_cast<LazyHome *>(d); });
        }
        const bool narrow = p.narrow();
        const std::string n = narrow ? "narrow" : "wide";
        lz->begin();
        lz->add("top", homeSig({"greeting", "stats"}), 300, [] {
            JsonObject *h = S().propObj("home");
            GtkWidget *top = vbox(sp::card);
            GtkWidget *hello = hbox(sp::m);
            GtkWidget *greeting = label(jstr(h, "greeting").empty() ? "Home" : jstr(h, "greeting"), {"title-1"});
            gtk_widget_set_hexpand(greeting, TRUE);
            gtk_box_append(GTK_BOX(hello), greeting);
            gtk_box_append(GTK_BOX(top), hello);
            gtk_box_append(GTK_BOX(top), statTiles(jobj(h, "stats")));
            JsonObject *st = jobj(h, "stats");
            if (st && jint(st, "tracks", -1) == 0 && jint(st, "albums", -1) == 0)
                gtk_box_append(GTK_BOX(top), homeEmptyState());
            if (arc::active())
                gtk_box_append(GTK_BOX(top), arc::continueCard());
            if (S().feature("discover"))
                gtk_box_append(GTK_BOX(top), homeDiscoverTile());
            return top;
        }, true);
        // The recents shelf switches its own tab (recentTab) in place; its data is both lists.
        lz->add("recents", homeSig({"recentPlayed", "recentAdded"}, n + (nothingRecent() && continueSession() ? "+" : "")), 300, [recentTab] { return recentShelf(S().propObj("home"), recentTab); }, true);
        // Roon's order: the Qobuz and TIDAL playlist rows come after the Discover tile, Qobuz first. Both watch their own shelf.
        lz->add("qobuz", propSig("services"), 300, [] { return servicePlaylists("qobuz", "GetAllEditorPickPlaylists", "Qobuz Playlists"); });
        lz->add("tidal", propSig("services"), 300, [] { return servicePlaylists("tidal", "GetRecommendedPlaylists", "TIDAL Playlists"); });
        if (S().propBool("listenLaterOnHome", false))
            lz->add("listenLater", "listenLater", 300, [] { return listenLater(); });
        lz->add("dailyPicks", homeSig({"dailyPicks"}, n), 420, [pick, narrow] { return dailyPicks(jarr(S().propObj("home"), "dailyPicks"), pick, narrow); });
        lz->add("newReleases", homeSig({"newReleases"}, n), 320, [singles] { return newReleases(S().propObj("home"), singles); });
        lz->add("mixes", homeSig({"mixes"}, n), 280, [] { return mixes(jarr(S().propObj("home"), "mixes")); });
        if (jlen(jarr(h, "roonPlaylists")))
            lz->add("roonPlaylists", homeSig({"roonPlaylists"}, n), 300, [] {
                return rowsShelf("Playlists by Roon", jarr(S().propObj("home"), "roonPlaylists"), CellOptions{false, 168, true, "playlist"},
                                 [] { app().go("homemore", {{"field", "roonPlaylists"}, {"title", "Playlists by Roon"}, {"kind", "playlist"}}); });
            });
        lz->add("listening", homeSig({"listening"}, n), 300, [narrow] { return recentListening(jobj(S().propObj("home"), "listening"), narrow); });
        lz->add("stats7", homeSig({"stats7"}, n), 420, [] { return statsSection(jobj(S().propObj("home"), "stats7")); });
        lz->add("radio", homeSig({"radio", "stations"}, n), 300, [] { return radioCard(jobj(S().propObj("home"), "radio"), jarr(S().propObj("home"), "stations")); });
        if (jlen(jarr(h, "recentArtists")))
            lz->add("recentArtists", homeSig({"recentArtists"}, n), 240, [] {
                return rowsShelf("Your recent artists", jarr(S().propObj("home"), "recentArtists"), CellOptions{true, 150, false, "artist"},
                                 [] { app().go("homemore", {{"field", "recentArtists"}, {"title", "Your recent artists"}, {"kind", "artist"}}); });
            });
        lz->add("genresForYou", homeSig({"genresForYou"}, n), 300, [] { return genresForYou(jarr(S().propObj("home"), "genresForYou")); });
        lz->add("recommendedArtists", homeSig({"recommendedArtists"}, n), 260, [] { return recommendedArtists(jarr(S().propObj("home"), "recommendedArtists")); });
        lz->add("featured", homeSig({"featured"}, n), 300, [] { return featured(jarr(S().propObj("home"), "featured")); });
        lz->end();
    };
    S().watchMany(holder, {"home", "listenLaterOnHome", "services"}, render);
    S().watch(holder, "continueListening", [render] {   // the tile is all there is in Recent activity: the shelf comes and goes with it
        if (nothingRecent())
            render();
    }, false);
    auto *first = new bool(true);
    g_object_set_data_full(G_OBJECT(holder), "first", first, +[](gpointer d) { delete static_cast<bool *>(d); });
    p.onLayout(holder, [render, first](bool) {
        if (*first)
            *first = false;
        else
            render();
    });
    return p.page;
}

// Your top artists / releases: the whole list for a period.
AdwNavigationPage *pageHomeStats(const NavArgs &args)
{
    const std::string kind = args.get("kind");
    Page p = makePage(args, kind == "artists" ? "Your top artists" : "Your top releases", {true, 900});
    gtk_box_append(GTK_BOX(p.body), statsMoreBody(kind));
    onDestroy(p.widget(), [] { S().call("homeStatsMoreClear"); });
    return p.page;
}

AdwNavigationPage *pageHomeMore(const NavArgs &args)
{
    const std::string field = args.get("field"), kind = args.get("kind");
    Page p = makePage(args, args.get("title").empty() ? "More" : args.get("title"), {true, 1200});
    GtkWidget *flow = gtk_flow_box_new();
    gtk_widget_set_name(flow, "homemore-flow");
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 12);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), sp::l);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), sp::l);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(flow), FALSE);
    gtk_box_append(GTK_BOX(p.body), flow);
    auto render = [p, flow, field, kind] {
        clearChildren(flow);
        JsonArray *rows = jarr(S().propObj("home"), field.c_str());
        p.setTitle(p.args.get("title").empty() ? "More" : p.args.get("title"), jlen(rows) ? fmtThousands(jlen(rows)) + (jlen(rows) == 1 ? " item" : " items") : "");
        if (!jlen(rows)) {
            gtk_flow_box_append(GTK_FLOW_BOX(flow), statusPage("view-list-symbolic", "Nothing here yet."));
            return;
        }
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *cellW;
            if (kind == "activity") {
                auto *cell = new AlbumCell(CellOptions{false, 168, true, "album"});
                cell->set(r);
                if (jstr(r, "kind") == "track")
                    cell->setLines("on " + jstr(r, "detail"), "by " + jstr(r, "subtitle"));
                else
                    cell->setLines(jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"), jstr(r, "format").empty() ? jstr(r, "when") : jstr(r, "format"));
                cell->onOpen = [](JsonObject *r) { app().openAlbum(jstr(r, "kind") == "track" ? jstr(r, "albumKey") : jstr(r, "key")); };
                cell->onPlay = [](JsonObject *r) {
                    if (jstr(r, "kind") == "track")
                        S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
                    else
                        S().call("playAlbum", J{{"key", jstr(r, "key")}, {"how", "now"}});
                };
                cellW = cell->widget();
            } else if (kind == "release") {
                cellW = albumCell(r, CellOptions{false, 168, true, "album"});
            } else if (kind == "artist") {
                cellW = albumCell(r, CellOptions{true, 150, false, "artist"});
            } else {
                cellW = albumCell(r, CellOptions{false, 168, true, "playlist"});
            }
            flowAppend(flow, cellW);
        }
    };
    S().watch(flow, "home", render);
    p.onShowing([] { S().call("loadHome"); });
    return p.page;
}

} // namespace loom::gtk
