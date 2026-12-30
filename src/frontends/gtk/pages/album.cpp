// Album page (DMS AlbumPage.qml parity): hero with play split, heart, Listen Later, tags and ⋯;
// review + facts; Tracks / Credits / Versions; shelves of more albums.
#include "pages.h"
#include "../arc.h"
#include "../spacing.h"

#include "../menus.h"
#include "../selection.h"
#include "browse.h"
#include "detail_more.h"
#include "../nowplaying.h"

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// What the page remembers across the renders a prop change causes.
struct View {
    std::string tab = "tracks";
    std::string filter, creditKey, creditName, creditsFilter;
    std::string highlight;   // a shared track link: the track key to mark (SH-05)
    bool favorites = false, creditsOpen = false, focusOpen = false, picks = false, live = false;
    bool guestFocused = false;   // the album's openFocus was applied
    J focus;   // the album Focus: {focus: [{column, id, text, exclude}], modes: {column: all | any}}
    int disc = 0;   // 0 = all discs
    // Multi-select over the track list: the selection outlives the renders; the toggle is the current render's.
    std::unique_ptr<Selection> sel;
    GtkWidget *selToggle = nullptr;
};

// Whether a track has the person (any of its credit arrays holds their key).
bool credited(JsonObject *t, const std::string &key)
{
    GList *members = json_object_get_members(t);
    bool found = false;
    for (GList *it = members; it && !found; it = it->next) {
        JsonArray *arr = jarr(t, static_cast<const char *>(it->data));
        for (guint i = 0; i < jlen(arr) && !found; ++i)
            found = jstr(jat(arr, i), "key") == key;
    }
    g_list_free(members);
    return found;
}

bool focusMatches(JsonObject *t, const View &v)
{
    JsonArray *f = jarr(v.focus.obj(), "focus");
    std::map<std::string, std::pair<int, int>> inc;   // column -> (picked, matched)
    for (guint i = 0; i < jlen(f); ++i) {
        JsonObject *p = jat(f, i);
        const bool has = albumTrackHas(t, jstr(p, "column"), jstr(p, "id"));
        if (jbool(p, "exclude")) {
            if (has)
                return false;
            continue;
        }
        auto &c = inc[jstr(p, "column")];
        ++c.first;
        c.second += has ? 1 : 0;
    }
    for (const auto &[col, c] : inc) {
        const std::string mode = jstr(jobj(v.focus.obj(), "modes"), col.c_str());
        if (mode == "all" ? c.second < c.first : c.second == 0)
            return false;
    }
    return true;
}

bool trackMatches(JsonObject *t, const View &v)
{
    if (v.favorites && !jbool(t, "favorite"))
        return false;
    if (v.picks && !jbool(t, "isPick"))
        return false;
    if (v.live && !jbool(t, "isLive"))
        return false;
    if (!focusMatches(t, v))
        return false;
    if (v.disc > 0 && jint(t, "disc", 1) != v.disc)
        return false;
    if (!v.creditKey.empty() && !credited(t, v.creditKey))
        return false;
    if (!v.filter.empty()) {
        const std::string n = lower(v.filter);
        bool hit = lower(jstr(t, "title")).find(n) != std::string::npos || lower(jstr(t, "artist")).find(n) != std::string::npos;
        GList *members = json_object_get_members(t);
        for (GList *it = members; it && !hit; it = it->next) {
            JsonArray *arr = jarr(t, static_cast<const char *>(it->data));
            for (guint i = 0; i < jlen(arr) && !hit; ++i)
                hit = lower(jstr(jat(arr, i), "name")).find(n) != std::string::npos;
        }
        g_list_free(members);
        if (!hit)
            return false;
    }
    return true;
}

bool sameKeys(JsonArray *a, JsonArray *b)
{
    auto keys = [](JsonArray *x) {
        std::vector<std::string> k;
        for (guint i = 0; i < jlen(x); ++i)
            k.push_back(jstr(jat(x, i), "key"));
        std::sort(k.begin(), k.end());
        return k;
    };
    return keys(a) == keys(b);
}

// Which credit lines a track shows with Roon's "Show composer credits": Performed by only when
// the performers aren't the album artist; Lyrics by left out when the lyricists are the
// composers; Less/Default = Performed by only, More/Always = every line.
std::vector<std::pair<std::string, JsonArray *>> trackCredits(JsonObject *t, JsonObject *album)
{
    std::vector<std::pair<std::string, JsonArray *>> out;
    JsonArray *performed = sameKeys(jarr(t, "performedBy"), jarr(album, "artists")) ? nullptr : jarr(t, "performedBy");
    out.emplace_back("Performed by", performed);
    const std::string level = S().propStr("composerCredits");
    if (level == "less" || level == "default" || level.empty())
        return out;
    out.emplace_back("Composed by", jarr(t, "composedBy"));
    out.emplace_back("Arranged by", jarr(t, "arrangedBy"));
    if (!sameKeys(jarr(t, "lyricsBy"), jarr(t, "composedBy")))
        out.emplace_back("Lyrics by", jarr(t, "lyricsBy"));
    out.emplace_back("Libretto by", jarr(t, "librettistsBy"));
    out.emplace_back("Conducted by", jarr(t, "conductedBy"));
    out.emplace_back("Ensemble", jarr(t, "ensembles"));
    return out;
}

GtkWidget *hero(JsonObject *a, bool narrow)
{
    const std::string key = jstr(a, "key");
    // Wide: cover beside the text, bottom-aligned; narrow: cover on top, everything centred.
    GtkWidget *row = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? sp::l : sp::xl);
    GtkWidget *art = cover(jstr(a, "image"), narrow ? 220 : 240, CoverShape::Square, "media-optical-cd-audio-symbolic", "large");
    if (narrow)
        gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), art);
    // Roon's album gallery: the cover opens the album's images (and "Set as album cover")
    if (!jstr(a, "oid").empty() && S().feature("metadataEdit")) {
        const std::string albumOid = jstr(a, "oid");
        gtk_widget_set_name(art, "album-cover");
        gtk_widget_set_tooltip_text(art, "Album images");
        gtk_widget_set_cursor_from_name(art, "pointer");
        onActivate(art, [albumOid] { openAlbumImages(albumOid); });
    }

    GtkWidget *info = vbox(sp::s);
    gtk_widget_set_valign(info, GTK_ALIGN_END);
    gtk_widget_set_hexpand(info, TRUE);
    GtkWidget *title = label(jstr(a, "title"), {"hero-title"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(title), 3);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_label_set_selectable(GTK_LABEL(title), FALSE);
    copyOnHold(title, jstr(a, "title"));
    // Roon puts the release date above the title.
    if (!jstr(a, "date").empty())
        gtk_box_append(GTK_BOX(info), label(jstr(a, "date"), {"dim-label"}, narrow ? 0.5f : 0.0f));
    gtk_box_append(GTK_BOX(info), title);
    GtkWidget *artists = nullptr;
    if (jlen(jarr(a, "artists")))
        artists = linkLabel(peopleMarkup(jarr(a, "artists")), {"title-4", "credit-line"});
    else
        artists = label(jstr(a, "artist"), {"title-4"});
    gtk_label_set_max_width_chars(GTK_LABEL(artists), 1);
    gtk_box_append(GTK_BOX(info), artists);

    // The type is a plain label; genres are chips that open their page.
    GtkWidget *chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
    std::string meta = jstr(a, "typeName");
    bool anyChip = false;
    if (!meta.empty()) {
        GtkWidget *t = label(meta, {"dim-label"});
        gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
        adw_wrap_box_append(ADW_WRAP_BOX(chips), t);
    }
    if (jbool(a, "hidden")) {
        GtkWidget *h = label("Hidden", {"dim-label", "caption-heading"});
        gtk_widget_set_name(h, "album-hidden");
        gtk_widget_set_valign(h, GTK_ALIGN_CENTER);
        if (jbool(a, "isDuplicate"))
            gtk_widget_set_tooltip_text(h, "Roon flagged this album as a duplicate.");
        adw_wrap_box_append(ADW_WRAP_BOX(chips), h);
        anyChip = true;
    }
    JsonArray *genres = jarr(a, "genres");
    for (guint i = 0; i < jlen(genres); ++i) {
        const std::string g = jstrAt(genres, i);
        GtkWidget *b = gtk_button_new_with_label(g.c_str());
        addClasses(b, {"chip-genre"});
        onClick(b, [g] { app().openGenre(g); });
        adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
    }
    gtk_widget_set_visible(chips, !meta.empty() || anyChip || jlen(genres) > 0);
    gtk_box_append(GTK_BOX(info), chips);
    // DT-17: the album's tags, each opening its page (right-click: Remove tag)
    if (GtkWidget *tc = tagChips(jarr(a, "tags"), "album", jstr(a, "oid"), "album")) {
        gtk_widget_set_halign(tc, narrow ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(info), tc);
    }
    if (GtkWidget *ex = albumHeaderExtras(a)) {
        if (narrow)
            gtk_widget_set_halign(ex, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(info), ex);
    }

    // Roon's rating (this profile's, in half stars) and the album Pick.
    const std::string oid = jstr(a, "oid");
    GtkWidget *rateRow = adw_wrap_box_new();   // wraps on a phone: the stars, their clear button and Pick
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(rateRow), sp::m);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(rateRow), sp::s);
    if (narrow)
        adw_wrap_box_set_justify(ADW_WRAP_BOX(rateRow), ADW_JUSTIFY_NONE);
    gtk_widget_set_halign(rateRow, narrow ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
    adw_wrap_box_append(ADW_WRAP_BOX(rateRow), label("Rating", {"dim-label", "caption-heading"}));
    const int mine = int(jint(a, "profileRating", -1));
    GtkWidget *stars = starRating(mine > 0 ? mine : 0, [oid](int n) {
        S().call("albumRating", n > 0 ? J{{"oid", oid}, {"stars", n}} : J{{"oid", oid}, {"stars", 0}, {"clear", true}});
    });
    starRatingSet(stars, mine > 0 ? mine : 0);
    adw_wrap_box_append(ADW_WRAP_BOX(rateRow), stars);
    GtkWidget *clear = iconButton("edit-clear-symbolic", "Clear rating", {"flat", "circular"});
    gtk_widget_set_name(clear, "album-rating-clear");
    gtk_widget_set_visible(clear, mine > 0);
    onClick(clear, [oid] { S().call("albumRating", J{{"oid", oid}, {"stars", 0}, {"clear", true}}); });
    adw_wrap_box_append(ADW_WRAP_BOX(rateRow), clear);
    GtkWidget *pick = toggleButton("starred-symbolic", "Pick", jbool(a, "isPick") ? "Remove the pick from this album" : "Mark this album as a pick",
                                   [oid, on = jbool(a, "isPick")](bool) { S().call("albumPick", J{{"oid", oid}, {"on", !on}}); });
    gtk_widget_set_name(pick, "album-pick");
    toggleButtonSet(pick, jbool(a, "isPick"));
    gtk_widget_set_visible(pick, S().feature("metadataEdit"));
    adw_wrap_box_append(ADW_WRAP_BOX(rateRow), pick);
    // Roon's "Rating" row is for library albums that aren't shows; the editorial rating shows beside "Your rating"
    if (jint(a, "rating", -1) > 0) {
        adw_wrap_box_append(ADW_WRAP_BOX(rateRow), label("Editorial rating", {"dim-label", "caption"}));
        GtkWidget *ed = starRating(int(jint(a, "rating", 0)), [](int) {}, 16);
        gtk_widget_set_sensitive(ed, FALSE);
        gtk_widget_set_name(ed, "album-editorial-rating");
        adw_wrap_box_append(ADW_WRAP_BOX(rateRow), ed);
    }
    gtk_widget_set_visible(rateRow, !oid.empty() && (jstr(a, "source").empty() || jstr(a, "source") == "local") && !jbool(a, "isShow"));
    gtk_box_append(GTK_BOX(info), rateRow);

    GtkWidget *buttons = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
    gtk_widget_set_margin_top(buttons, sp::s);
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("album", [key](const std::string &how) { S().call("playAlbum", J{{"key", key}, {"how", how}}); }));
    // Roon's heart cycles favorite, then banned (non-local albums), then none
    const bool banned = jbool(a, "banned"), local = jstr(a, "source").empty() || jstr(a, "source") == "local";
    GtkWidget *heart = heartButton(jbool(a, "favorite") || banned, [banned, local, fav = jbool(a, "favorite")](bool) {
        S().call("albumAction", J{{"action", banned ? "unban" : fav ? (local ? "unfavorite" : "ban") : "favorite"}});
    });
    gtk_widget_set_name(heart, "album-heart");
    gtk_widget_set_tooltip_text(heart, banned ? "Banned" : jbool(a, "favorite") ? "Favorite" : "Add to favorites");
    if (banned)
        gtk_widget_add_css_class(heart, "error");
    gtk_widget_remove_css_class(heart, "flat");
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), heart);
    const bool inLater = jbool(a, "listenLater");
    GtkWidget *later = iconButton("alarm-symbolic", inLater ? "Remove from listen later" : "Add to listen later", {"circular"});
    gtk_widget_set_name(later, "album-listen-later");
    if (inLater)
        gtk_widget_add_css_class(later, "suggested-action");
    onClick(later, [inLater] { S().call("albumAction", J{{"action", inLater ? "removeListenLater" : "listenLater"}}); });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), later);
    if (arc::active())
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), arc::downloadButton("album", oid.empty() ? key : oid, jbool(a, "downloadable")));
    GtkWidget *tags = iconButton("loom-tag-symbolic", "Tags", {"circular"});
    onClick(tags, [tags] { openTagPicker(tags, "", ""); });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), tags);
    GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
    gtk_widget_set_name(more, "album-more");
    J hint{{"title", jstr(a, "title")}, {"subtitle", jstr(a, "artist")}, {"image", jstr(a, "image")}, {"hidden", jbool(a, "hidden")}, {"context", "albumPage"}};
    if (JsonNode *ar = jmember(a, "artists"))
        hint.set("artists", Jv(json_node_copy(ar)));
    onClick(more, [more, hint] { openItemMenu(more, "album", "", hint); });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), more);
    gtk_box_append(GTK_BOX(info), buttons);
    gtk_box_append(GTK_BOX(row), info);

    if (narrow) {
        for (GtkWidget *l : {title, artists}) {
            gtk_label_set_xalign(GTK_LABEL(l), 0.5f);
            gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        }
        gtk_widget_set_halign(chips, GTK_ALIGN_CENTER);
        gtk_widget_set_halign(buttons, GTK_ALIGN_CENTER);
        adw_wrap_box_set_justify(ADW_WRAP_BOX(chips), ADW_JUSTIFY_NONE);
    }
    return row;
}

GtkWidget *findNamedIn(GtkWidget *w, const char *name)
{
    if (!w)
        return nullptr;
    if (g_strcmp0(gtk_widget_get_name(w), name) == 0)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findNamedIn(c, name))
            return f;
    return nullptr;
}

// A search entry that reports its text after a pause.
GtkWidget *delayedEntryLocal(const std::string &placeholder, const std::string &initial, std::function<void(const std::string &)> changed)
{
    GtkWidget *e = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(e), placeholder.c_str());
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(e), 250);
    gtk_widget_set_name(e, "tracks-filter-entry");
    gtk_editable_set_text(GTK_EDITABLE(e), initial.c_str());
    auto *fn = new std::function<void(const std::string &)>(std::move(changed));
    g_object_set_data_full(G_OBJECT(e), "fn", fn, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    auto *last = new std::string(initial);
    g_object_set_data_full(G_OBJECT(e), "last", last, +[](gpointer p) { delete static_cast<std::string *>(p); });
    on(e, "search-changed", [e, fn, last] {
        const std::string now = gtk_editable_get_text(GTK_EDITABLE(e));
        if (now == *last)
            return;
        *last = now;
        auto copy = *fn;   // the handler rebuilds the page and so destroys this entry
        copy(now);
    });
    return e;
}

GtkWidget *tracksTab(JsonObject *a, bool narrow, View *view, std::function<void()> rerender)
{
    GtkWidget *outer = vbox(sp::s);
    GtkWidget *box = vbox(sp::s);
    JsonArray *tracks = jarr(a, "tracks");
    const bool multi = jbool(a, "multiDisc");
    const int discs = int(jint(a, "discs", 1));
    const bool numbers = S().propBool("showTrackNumbers", false);
    const bool mixed = jbool(a, "mixedFormats");
    const std::string albumKey = jstr(a, "key");
    GtkWidget *list = nullptr;
    int lastDisc = -1;
    // The toolbar over the list: the text Filter, All discs, the heart (Roon's track list toolbar)
    {
        // On a phone the Filter has a line of its own and the buttons wrap below it: in one line they were wider than the page.
        GtkWidget *bar = narrow ? vbox(sp::s) : hbox(sp::s);
        gtk_widget_set_name(bar, "tracks-toolbar");
        GtkWidget *filter = delayedEntryLocal("Filter tracks", view->filter, [view, rerender](const std::string &t) {
            view->filter = t;
            rerender();
        });
        gtk_widget_set_hexpand(filter, TRUE);
        gtk_box_append(GTK_BOX(bar), filter);
        GtkWidget *buttons = narrow ? adw_wrap_box_new() : bar;
        if (narrow) {
            adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), sp::s);
            adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), sp::s);
            gtk_box_append(GTK_BOX(bar), buttons);
        }
        auto add = [narrow, buttons](GtkWidget *w) {
            if (narrow)
                adw_wrap_box_append(ADW_WRAP_BOX(buttons), w);
            else
                gtk_box_append(GTK_BOX(buttons), w);
        };
        if (multi && discs > 1) {
            GtkStringList *sl = gtk_string_list_new(nullptr);
            gtk_string_list_append(sl, "All discs");
            for (int d = 1; d <= discs; ++d)
                gtk_string_list_append(sl, ("Disc " + std::to_string(d)).c_str());
            GtkWidget *dd = gtk_drop_down_new(G_LIST_MODEL(sl), nullptr);
            gtk_widget_set_name(dd, "tracks-discs");
            gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), guint(std::clamp(view->disc, 0, discs)));
            on(dd, "notify::selected", [dd, view, rerender] {
                const int d = int(gtk_drop_down_get_selected(GTK_DROP_DOWN(dd)));
                if (d != view->disc) {
                    view->disc = d;
                    rerender();
                }
            });
            add(dd);
        }
        if (view->sel) {
            GtkWidget *toggle = gtk_toggle_button_new();
            gtk_button_set_icon_name(GTK_BUTTON(toggle), "selection-mode-symbolic");
            gtk_widget_set_name(toggle, "select-toggle");
            gtk_widget_set_tooltip_text(toggle, "Select tracks");
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), view->sel->on());
            Selection *sel = view->sel.get();
            on(toggle, "toggled", [toggle, sel] { sel->setOn(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))); });
            view->selToggle = toggle;
            g_object_add_weak_pointer(G_OBJECT(toggle), reinterpret_cast<gpointer *>(&view->selToggle));
            add(toggle);
        }
        GtkWidget *heart = gtk_toggle_button_new();
        gtk_button_set_icon_name(GTK_BUTTON(heart), "loom-heart-symbolic");
        gtk_widget_set_tooltip_text(heart, "Favorites only");
        gtk_widget_set_name(heart, "tracks-favorites");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(heart), view->favorites);
        on(heart, "toggled", [heart, view, rerender] {
            view->favorites = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(heart));
            rerender();
        });
        add(heart);
        GtkWidget *pick = gtk_toggle_button_new();
        gtk_button_set_icon_name(GTK_BUTTON(pick), "starred-symbolic");
        gtk_widget_set_tooltip_text(pick, "Picks only");
        gtk_widget_set_name(pick, "tracks-picks");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pick), view->picks);
        on(pick, "toggled", [pick, view, rerender] {
            view->picks = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pick));
            rerender();
        });
        add(pick);
        GtkWidget *live = gtk_toggle_button_new_with_label("Live");
        gtk_widget_set_tooltip_text(live, "Live tracks only");
        gtk_widget_set_name(live, "tracks-live");
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(live), view->live);
        on(live, "toggled", [live, view, rerender] {
            view->live = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(live));
            rerender();
        });
        add(live);
        add(focusToggle(view->focusOpen, int(jlen(jarr(view->focus.obj(), "focus"))), [view, rerender](bool on) {
            view->focusOpen = on;
            g_idle_add_once(+[](gpointer p) { (*static_cast<std::function<void()> *>(p))(); delete static_cast<std::function<void()> *>(p); },
                            new std::function<void()>(rerender));
        }));
        if (!view->creditKey.empty()) {
            GtkWidget *chip = gtk_button_new();
            GtkWidget *cc = adw_button_content_new();
            adw_button_content_set_label(ADW_BUTTON_CONTENT(cc), view->creditName.c_str());
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(cc), "window-close-symbolic");
            gtk_button_set_child(GTK_BUTTON(chip), cc);
            addClasses(chip, {"pill-small", "suggested-action"});
            gtk_widget_set_name(chip, "credit-chip");
            gtk_widget_set_tooltip_text(chip, "Show every track again");
            onClick(chip, [view, rerender] {
                view->creditKey.clear();
                view->creditName.clear();
                rerender();
            });
            add(chip);
        }
        gtk_box_append(GTK_BOX(outer), bar);
        if (view->focusOpen) {
            JsonNode *cols = albumFocusColumns(a);
            gtk_box_append(GTK_BOX(outer), detailFocusPanel(jarr(cols), view->focus.obj(), [view, rerender](const Jv &focus, const Jv &modes) {
                view->focus = J{{"focus", focus}, {"modes", modes}};
                g_idle_add_once(+[](gpointer p) { (*static_cast<std::function<void()> *>(p))(); delete static_cast<std::function<void()> *>(p); },
                                new std::function<void()>(rerender));
            }));
            json_node_unref(cols);
        }
    }
    bool anyShown = false;
    int hiddenByFocus = 0;
    for (guint i = 0; i < jlen(tracks); ++i) {
        JsonObject *t = jat(tracks, i);
        if (!trackMatches(t, *view)) {
            hiddenByFocus += focusMatches(t, *view) && (view->creditKey.empty() || credited(t, view->creditKey)) ? 0 : 1;
            continue;
        }
        anyShown = true;
        const int disc = int(jint(t, "disc", 1)) > 0 ? int(jint(t, "disc", 1)) : 1;
        if (!list || (multi && disc != lastDisc)) {
            if (multi) {
                JsonObject *dm = jobj(jobj(a, "discHeaders"), std::to_string(disc).c_str());
                GtkWidget *line = hbox(sp::m), *head = line, *buttons = line;
                if (narrow) {   // a phone has no room for the buttons beside the title
                    head = vbox(sp::xs);
                    gtk_box_append(GTK_BOX(head), line);
                    buttons = hbox(sp::s);
                    gtk_box_append(GTK_BOX(head), buttons);
                }
                gtk_widget_add_css_class(head, "disc-header");
                gtk_widget_set_name(head, ("disc-header-" + std::to_string(disc)).c_str());
                GtkWidget *texts = vbox(0);
                gtk_widget_set_hexpand(texts, TRUE);
                const std::string dt = jstr(dm, "title");
                GtkWidget *name = label("Disc " + std::to_string(disc) + (dt.empty() ? "" : ": " + dt), {"heading"});
                gtk_label_set_wrap(GTK_LABEL(name), TRUE);
                gtk_label_set_wrap_mode(GTK_LABEL(name), PANGO_WRAP_WORD_CHAR);
                gtk_box_append(GTK_BOX(texts), name);
                const gint64 tc = jint(dm, "tracks", 0), secs = jint(dm, "lengthSeconds", 0);
                const std::string dd = jstr(dm, "date");
                if (tc > 0)
                    gtk_box_append(GTK_BOX(texts), label((dd.empty() ? "" : dd + " · ") + std::to_string(tc) + (tc == 1 ? " song" : " songs") + (secs > 0 ? " · " + fmtTime(double(secs)) : ""),
                                                         {"dim-label", "caption"}));
                if (GtkWidget *art = albumDiscCover(a, disc))
                    gtk_box_append(GTK_BOX(line), art);
                gtk_box_append(GTK_BOX(line), texts);
                if (GtkWidget *others = albumDiscVersions(a, disc))
                    gtk_box_append(GTK_BOX(buttons), others);
                GtkWidget *pd = gtk_button_new();
                GtkWidget *pc = adw_button_content_new();
                adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(pc), "media-playback-start-symbolic");
                adw_button_content_set_label(ADW_BUTTON_CONTENT(pc), "Play disc");
                gtk_button_set_child(GTK_BUTTON(pd), pc);
                addClasses(pd, {"pill-small"});
                gtk_widget_set_valign(pd, GTK_ALIGN_CENTER);
                onClick(pd, [disc] { S().call("playAlbumDisc", J{{"disc", disc}, {"how", "now"}}); });
                gtk_box_append(GTK_BOX(buttons), pd);
                gtk_box_append(GTK_BOX(box), head);
            }
            list = boxedList();
            gtk_box_append(GTK_BOX(box), list);
            lastDisc = disc;
        }
        TrackRowOptions o;
        o.context = "albumTrack";
        o.showPlays = !narrow;
        o.showRecordings = !narrow;
        o.credits = trackCredits(t, a);
        o.creditsMenu = true;   // DT-43
        if (S().propBool("showPlaylistLinks", false))
            o.links.push_back({"Playlists:", {jarr(t, "playlists"), "playlist"}});
        if (S().propBool("showTagLinks", false))
            o.links.push_back({"Tags:", {jarr(t, "tags"), "tag"}});
        if (mixed)
            o.formatLine = jstr(t, "format");
        {
            // Roon's location and date line under the credits (album_detail.track_info), and the bitrate of a lossy track
            std::string date = jstr(t, "performanceDate");
            if (!date.empty() && !jstr(t, "performanceEndDate").empty() && jstr(t, "performanceEndDate") != date)
                date += " – " + jstr(t, "performanceEndDate");
            for (const std::string &part : {jstr(t, "location"), date, jint(t, "kbps", 0) > 0 ? std::to_string(jint(t, "kbps", 0)) + " kbps" : std::string()})
                if (!part.empty())
                    o.placeLine += (o.placeLine.empty() ? "" : " · ") + part;
        }
        if (numbers && jint(t, "number", 0) > 0) {
            const gint64 d = jint(t, "disc", 0);
            o.number = (d > 0 ? std::to_string(d) + " - " : (discs > 1 ? "" : "1 - ")) + std::to_string(jint(t, "number", 0));
        }
        o.select = view->sel.get();
        const int index = int(i);
        o.activate = [index] { S().call("playAlbumTrack", J{{"index", index}, {"how", "from"}}); };
        o.menuHint = J{{"albumKey", albumKey}, {"hidden", jbool(t, "hidden")}, {"trackIndex", index}};
        {
            // Roon's `artistlist`: the credits of this row, for "Go to <name>"
            std::vector<Jv> credited;
            std::set<std::string> seen;
            for (const char *field : {"performedBy", "composedBy", "arrangedBy", "lyricsBy"}) {
                JsonArray *people = jarr(t, field);
                for (guint pi = 0; pi < jlen(people); ++pi) {
                    JsonObject *p = jat(people, pi);
                    if (!jstr(p, "oid").empty() && !jstr(p, "name").empty() && seen.insert(jstr(p, "oid")).second)
                        credited.push_back(J{{"oid", jstr(p, "oid")}, {"name", jstr(p, "name")}});
                }
            }
            if (!credited.empty())
                o.menuHint.set("credited", Jv::array(credited));
        }
        GtkWidget *row = trackRow(t, o);
        if (jbool(t, "hidden"))
            gtk_widget_add_css_class(row, "track-hidden");
        // the highlight is a track key, or a comma list of track oids / keys (a recording's album link, DT-98)
        const bool highlighted = !view->highlight.empty() && [&] {
            const std::string h = "," + view->highlight + ",";
            for (const char *k : {"trackKey", "key", "oid"})
                if (!jstr(t, k).empty() && h.find("," + jstr(t, k) + ",") != std::string::npos)
                    return true;
            return false;
        }();
        if (highlighted) {
            gtk_widget_add_css_class(row, "share-highlight");   // SH-05
            gtk_widget_set_name(row, "track-highlighted");
            g_idle_add_once(+[](gpointer w) {
                gtk_widget_grab_focus(GTK_WIDGET(w));   // scrolls the row into view
                g_object_unref(w);
            }, g_object_ref(row));
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    // a Focus (or one person's tracks) that hides tracks: the counts and "View complete album"
    if (hiddenByFocus > 0) {
        JsonArray *f = jarr(view->focus.obj(), "focus");
        std::string with = view->creditName, without;
        for (guint i = 0; i < jlen(f); ++i) {
            std::string &dst = jbool(jat(f, i), "exclude") ? without : with;
            dst += (dst.empty() ? "" : ", ") + jstr(jat(f, i), "text");
        }
        const int shown = int(jlen(tracks)) - hiddenByFocus;
        std::string line;
        if (!with.empty())
            line = (shown == 1 ? std::string("1 track with ") : std::to_string(shown) + " tracks with ") + with;
        if (!without.empty())
            line += (line.empty() ? "" : "; ") + (shown == 1 ? std::string("1 track without ") : std::to_string(shown) + " tracks without ") + without;
        GtkWidget *row = hbox(sp::s);
        GtkWidget *l = label(line, {"dim-label"});
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(row), l);
        GtkWidget *all = gtk_button_new_with_label("View complete album");
        addClasses(all, {"flat"});
        gtk_widget_set_name(all, "album-clear-focus");
        onClick(all, [view, rerender] {
            view->focus = J();
            view->creditKey.clear();
            view->creditName.clear();
            g_idle_add_once(+[](gpointer p) { (*static_cast<std::function<void()> *>(p))(); delete static_cast<std::function<void()> *>(p); },
                            new std::function<void()>(rerender));
        });
        gtk_box_append(GTK_BOX(row), all);
        gtk_box_append(GTK_BOX(box), row);
    }
    if (!jlen(tracks))
        gtk_box_append(GTK_BOX(box), spinnerPage());
    else if (!anyShown)
        gtk_box_append(GTK_BOX(box), statusPage("system-search-symbolic", "No tracks match."));
    gtk_box_append(GTK_BOX(outer), box);
    return outer;
}

// DT-44 `dialog_credits_track_listing`: from a credits tile, the tracks of this album the person is credited on, with
// Roon's row (number, play, "Track pick", now-playing bars, title + " Live", lyrics icons, the credits joined, heart / ban, length,
// More); a tap plays from that track. Loom's own "show only these tracks on the page" stays as a button.
void openCreditListing(JsonObject *a, const std::string &key, const std::string &name, std::function<void()> filterPage)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, name.c_str());
    adw_dialog_set_content_width(d, 560);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(sp::s);
    setMargins(box, sp::m);
    GtkWidget *head = vbox(sp::xs);
    gtk_box_append(GTK_BOX(head), label(name, {"title-3"}));
    gtk_box_append(GTK_BOX(head), label("Credited on " + jstr(a, "title"), {"dim-label"}));
    gtk_box_append(GTK_BOX(box), head);
    GtkWidget *list = boxedList();
    gtk_widget_set_name(list, "credit-listing");
    JsonArray *tracks = jarr(a, "tracks");
    for (guint i = 0; i < jlen(tracks); ++i) {
        JsonObject *t = jat(tracks, i);
        if (!credited(t, key))
            continue;
        TrackRowOptions o;
        o.context = "albumTrack";
        o.marks = true;
        for (const auto &[lbl, field] : std::vector<std::pair<const char *, const char *>>{{"Performed by", "performedBy"}, {"Composed by", "composedBy"}, {"Arranged by", "arrangedBy"},
                                                                                           {"Lyrics by", "lyricsBy"}, {"Libretto by", "librettistsBy"}, {"Conducted by", "conductedBy"}, {"Ensemble", "ensembles"}})
            o.credits.emplace_back(lbl, jarr(t, field));
        if (jint(t, "number", 0) > 0)
            o.number = std::to_string(jint(t, "number", 0));
        const int index = int(i);
        o.activate = [index] { S().call("playAlbumTrack", J{{"index", index}, {"how", "from"}}); };
        o.menuHint = J{{"albumKey", jstr(a, "key")}, {"hidden", jbool(t, "hidden")}, {"trackIndex", index}};
        gtk_list_box_append(GTK_LIST_BOX(list), trackRow(t, o));
    }
    gtk_box_append(GTK_BOX(box), list);
    GtkWidget *filter = gtk_button_new_with_label("Show only these tracks on the page");
    addClasses(filter, {"flat"});
    gtk_widget_set_halign(filter, GTK_ALIGN_START);
    gtk_widget_set_name(filter, "credit-listing-filter");
    onClick(filter, [d, filterPage] {
        adw_dialog_close(d);
        filterPage();
    });
    gtk_box_append(GTK_BOX(box), filter);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

GtkWidget *creditsTab(JsonObject *a, View *view, std::function<void(const std::string &key, const std::string &name)> showTracks)
{
    JsonArray *creditedList = jarr(a, "credited");
    if (!jlen(creditedList))
        return statusPage("system-users-symbolic", jhas(a, "credited") ? "Roon has no credits for this album." : "Loading the credits…");
    GtkWidget *outer = vbox(sp::m);
    if (GtkWidget *rel = albumReleaseInformation(a))
        gtk_box_append(GTK_BOX(outer), rel);
    // "Credits & roles": filter the tiles by name or role
    GtkWidget *search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(search), "Credits & roles");
    gtk_widget_set_name(search, "credits-search");
    gtk_editable_set_text(GTK_EDITABLE(search), view->creditsFilter.c_str());
    gtk_widget_set_halign(search, GTK_ALIGN_START);
    gtk_widget_set_size_request(search, 280, -1);
    gtk_box_append(GTK_BOX(outer), search);
    GtkWidget *fb = gtk_flow_box_new();
    JsonArray *credited = creditedList;
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 8);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::l);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), TRUE);
    auto *tiles = new std::vector<std::pair<GtkWidget *, std::string>>;
    g_object_set_data_full(G_OBJECT(fb), "tiles", tiles, +[](gpointer p) { delete static_cast<std::vector<std::pair<GtkWidget *, std::string>> *>(p); });
    for (guint i = 0; i < jlen(credited); ++i) {
        JsonObject *p = jat(credited, i);
        GtkWidget *tile = vboxFocus(sp::xs);
        gtk_widget_set_size_request(tile, 150, -1);
        gtk_widget_set_name(tile, ("credit-tile-" + jstr(p, "key")).c_str());
        GtkWidget *av = avatar(jstr(p, "name"), jstr(p, "image"), 120);
        gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_bottom(av, sp::s);
        gtk_box_append(GTK_BOX(tile), av);
        GtkWidget *name = label(jstr(p, "name"), {"heading"}, 0.5f);
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
        gtk_box_append(GTK_BOX(tile), name);
        GtkWidget *role = label(jstr(p, "role"), {"dim-label", "caption"}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(role), TRUE);
        gtk_label_set_lines(GTK_LABEL(role), 2);
        gtk_label_set_ellipsize(GTK_LABEL(role), PANGO_ELLIPSIZE_END);
        gtk_label_set_justify(GTK_LABEL(role), GTK_JUSTIFY_CENTER);
        gtk_label_set_max_width_chars(GTK_LABEL(role), 1);
        gtk_box_append(GTK_BOX(tile), role);
        const gint64 n = jint(p, "trackCount", 0);
        const std::string key = jstr(p, "key"), pname = jstr(p, "name");
        // Roon's "N tracks" filters the track list to this person (the tile itself opens the artist)
        GtkWidget *count = gtk_button_new_with_label(n == 1 ? "1 track" : (std::to_string(n) + " tracks").c_str());
        addClasses(count, {"flat", "accent", "caption"});
        gtk_widget_set_halign(count, GTK_ALIGN_CENTER);
        gtk_widget_set_name(count, ("credit-tracks-" + key).c_str());
        gtk_widget_set_tooltip_text(count, ("The tracks " + pname + " is credited on").c_str());
        onClick(count, [showTracks, key, pname] { openCreditListing(S().propObj("album"), key, pname, [showTracks, key, pname] { showTracks(key, pname); }); });
        gtk_box_append(GTK_BOX(tile), count);
        onActivate(tile, [key] { app().openArtist(key); });
        // right-click / long-press: the artist's menu (the person's own oid, which the Core sends with each credit)
        onContextMenu(tile, [tile, held = J(p)](double x, double y) { openRowMenuAt(tile, x, y, "artist", held.obj()); });
        flowAppend(fb, tile);
        tiles->emplace_back(gtk_widget_get_parent(tile), lower(pname + " " + jstr(p, "role")));
    }
    GtkWidget *moreBtn = gtk_button_new_with_label(view->creditsOpen ? "Show less" : "Show more");
    addClasses(moreBtn, {"flat"});
    gtk_widget_set_halign(moreBtn, GTK_ALIGN_CENTER);
    gtk_widget_set_name(moreBtn, "credits-more");
    auto apply = [fb, search, view, moreBtn] {
        const std::string n = lower(gtk_editable_get_text(GTK_EDITABLE(search)));
        auto *tl = static_cast<std::vector<std::pair<GtkWidget *, std::string>> *>(g_object_get_data(G_OBJECT(fb), "tiles"));
        int shown = 0;
        for (auto &[w, text] : *tl) {
            const bool hit = n.empty() || text.find(n) != std::string::npos;
            gtk_widget_set_visible(w, hit && (view->creditsOpen || !n.empty() || shown < 8));
            shown += hit ? 1 : 0;
        }
        gtk_widget_set_visible(moreBtn, n.empty() && shown > 8);
        gtk_button_set_label(GTK_BUTTON(moreBtn), view->creditsOpen ? "Show less" : "Show more");
    };
    onClick(moreBtn, [view, apply] {
        view->creditsOpen = !view->creditsOpen;
        apply();
    });
    on(search, "search-changed", [search, view, apply] {
        view->creditsFilter = gtk_editable_get_text(GTK_EDITABLE(search));
        apply();
    });
    apply();
    gtk_box_append(GTK_BOX(outer), fb);
    gtk_box_append(GTK_BOX(outer), moreBtn);
    return outer;
}

// Roon's "Other versions of this album": library versions (those grouped with this album first), streaming
// ones; a row's menu makes it primary or takes it out of the group; ticking two or more rows groups them.
GtkWidget *versionsTab(JsonObject *a)
{
    GtkWidget *box = vbox(sp::m);
    JsonArray *versions = jarr(a, "versions");
    auto selected = std::make_shared<std::set<std::string>>();
    GtkWidget *bar = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(bar), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(bar), sp::s);
    gtk_widget_set_name(bar, "versions-bar");
    GtkWidget *info = label("", {"dim-label"});
    gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
    adw_wrap_box_append(ADW_WRAP_BOX(bar), info);
    GtkWidget *group = gtk_button_new_with_label("Group selected versions");
    addClasses(group, {"suggested-action", "pill-small"});
    gtk_widget_set_name(group, "versions-group");
    gtk_widget_set_tooltip_text(group, "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album by clicking Other versions of this album");
    adw_wrap_box_append(ADW_WRAP_BOX(bar), group);
    GtkWidget *all = gtk_button_new_with_label("Group all");
    addClasses(all, {"pill-small"});
    gtk_widget_set_name(all, "versions-group-all");
    adw_wrap_box_append(ADW_WRAP_BOX(bar), all);
    auto sync = [selected, group, info] {
        gtk_widget_set_sensitive(group, selected->size() >= 2);
        gtk_label_set_text(GTK_LABEL(info), selected->empty() ? "Tick two or more versions to group them." : (std::to_string(selected->size()) + " selected").c_str());
    };
    std::vector<std::string> libraryOids;
    for (guint i = 0; i < jlen(versions); ++i)
        if (jbool(jat(versions, i), "library"))
            libraryOids.push_back(jstr(jat(versions, i), "oid"));
    onClick(group, [selected] {
        std::vector<std::string> oids(selected->begin(), selected->end());
        S().call("versionsGroup", J{{"oids", Jv::strings(oids)}});
        selected->clear();
    });
    onClick(all, [libraryOids] { S().call("versionsGroup", J{{"oids", Jv::strings(libraryOids)}}); });
    gtk_widget_set_visible(all, libraryOids.size() >= 2);
    const bool canGroup = S().feature("metadataEdit");
    gtk_widget_set_visible(bar, canGroup && libraryOids.size() >= 2);
    gtk_box_append(GTK_BOX(box), bar);
    sync();
    bool open = false;
    for (guint i = 0; i < jlen(versions); ++i)
        open |= jbool(jat(versions, i), "library") && jbool(jat(versions, i), "current");
    if (open && libraryOids.size() >= 2) {   // for the open album when it is one of them; the dialog lists the others
        GtkWidget *copy = gtk_button_new_with_label("Copy edits to another version");
        addClasses(copy, {"pill-small"});
        gtk_widget_set_halign(copy, GTK_ALIGN_START);
        gtk_widget_set_name(copy, "versions-copy-edits");
        S().watch(copy, "coreFeatures", [copy] { gtk_widget_set_visible(copy, jbool(S().propObj("coreFeatures"), "copyAlbumEdits")); });
        onClick(copy, [held = J(a)] { openCopyEdits(jstr(held.obj(), "oid"), jarr(held.obj(), "versions")); });
        gtk_box_append(GTK_BOX(box), copy);
    }
    if (jlen(versions) <= 1)
        gtk_box_append(GTK_BOX(box), label("No other versions", {"dim-label"}));
    for (bool lib : {true, false}) {
        std::vector<JsonObject *> rows;
        for (guint i = 0; i < jlen(versions); ++i)
            if (jbool(jat(versions, i), "library") == lib)
                rows.push_back(jat(versions, i));
        if (rows.empty())
            continue;
        gtk_box_append(GTK_BOX(box), label(std::string(lib ? "In your library" : "Streaming") + " · " + std::to_string(rows.size()), {"heading"}));
        GtkWidget *list = boxedList();
        for (JsonObject *v : rows) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(v, "title").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(v, "artist").c_str());
            const std::string aoid = jstr(v, "oid"), key = jstr(v, "key");
            const bool current = jbool(v, "current"), grouped = jbool(v, "grouped");
            if (lib && canGroup) {
                GtkWidget *check = gtk_check_button_new();
                gtk_widget_set_name(check, ("version-check-" + key).c_str());
                gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
                gtk_widget_set_tooltip_text(check, "Select this version");
                on(check, "toggled", [check, aoid, selected, sync] {
                    if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                        selected->insert(aoid);
                    else
                        selected->erase(aoid);
                    sync();
                });
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            }
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(v, "image"), 48));
            GtkWidget *meta = vbox(0);
            gtk_widget_set_valign(meta, GTK_ALIGN_CENTER);
            if (jbool(v, "primary"))
                gtk_box_append(GTK_BOX(meta), label("Primary version", {"accent", "caption"}, 1.0f));
            if (current)
                gtk_box_append(GTK_BOX(meta), label("Currently viewing", {"accent", "caption"}, 1.0f));
            else if (jint(v, "tracks", 0))
                gtk_box_append(GTK_BOX(meta), label(std::to_string(jint(v, "tracks", 0)) + " tracks", {"dim-label", "caption"}, 1.0f));
            gtk_box_append(GTK_BOX(meta), label(jstr(v, "format"), {"dim-label", "caption"}, 1.0f));
            if (jbool(v, "mixedFormats"))
                gtk_box_append(GTK_BOX(meta), label("Mixed track formats", {"dim-label", "caption"}, 1.0f));
            if (GtkWidget *vx = albumVersionExtras(v))
                gtk_box_append(GTK_BOX(meta), vx);
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), meta);
            if (lib && grouped && canGroup) {
                // Make primary / Remove from group, the row's menu (the ⋯ and a right-click or long press)
                GtkWidget *mb = gtk_menu_button_new();
                gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
                addClasses(mb, {"flat", "circular"});
                gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
                gtk_widget_set_tooltip_text(mb, "More");
                gtk_widget_set_name(mb, ("version-menu-" + key).c_str());
                GtkWidget *pop = gtk_popover_new();
                GtkWidget *mbox = vbox(sp::xs);
                setMargins(mbox, sp::xs);
                auto item = [&](const char *text, const char *tip, const char *name, std::function<void()> fn) {
                    GtkWidget *b = gtk_button_new_with_label(text);
                    addClasses(b, {"flat"});
                    gtk_widget_set_name(b, name);
                    gtk_widget_set_tooltip_text(b, tip);
                    onClick(b, [pop, fn] {
                        gtk_popover_popdown(GTK_POPOVER(pop));
                        fn();
                    });
                    gtk_box_append(GTK_BOX(mbox), b);
                };
                item("Make primary", "Makes this the primary version of the group.", ("version-primary-" + key).c_str(),
                     [aoid] { S().call("versionsMakePrimary", J{{"oid", aoid}}); });
                item("Remove from group", "Takes this album out of the group.", ("version-remove-" + key).c_str(),
                     [aoid] { S().call("versionsRemove", J{{"oid", aoid}}); });
                gtk_popover_set_child(GTK_POPOVER(pop), mbox);
                gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), mb);
                onContextMenu(row, [mb](double, double) { gtk_menu_button_popup(GTK_MENU_BUTTON(mb)); });
            }
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !current);
            if (!current)
                setRowActivate(row, [key] { app().openAlbum(key); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_box_append(GTK_BOX(box), list);
    }
    return box;
}

void render(const Page &p, GtkWidget *holder, JsonObject *a, View *view);

void render(const Page &p, GtkWidget *holder, JsonObject *a, View *view)
{
    std::string *tab = &view->tab;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p.scroll));
    const double keep = gtk_adjustment_get_value(adj);
    clearChildren(holder);
    p.setTitle(jstr(a, "title"), jstr(a, "artist"));
    gtk_box_append(GTK_BOX(holder), hero(a, p.narrow()));

    std::vector<std::pair<std::string, std::string>> facts{
        {"Length", jint(a, "lengthSeconds", 0) ? fmtAlbumLength(double(jint(a, "lengthSeconds", 0)), p.narrow()) : ""},
        {"Format", !jstr(a, "formatLong").empty() ? jstr(a, "formatLong") : !jstr(a, "formatName").empty() ? jstr(a, "formatName") : jstr(a, "formatString")},
        {"Dynamic range", jstr(a, "dynamicRange")},
        {"Added", jstr(a, "added")},
        {"Label", jstr(a, "label")},
        {"Type", jstr(a, "typeLine")},
        {"Version", jstr(a, "version")},
        {"Released", jstr(a, "releaseDate")},
        {"Recorded", jstr(a, "recordingEndDate").empty() ? std::string()
                     : jstr(a, "recordingStartDate").empty() || jstr(a, "recordingStartDate") == jstr(a, "recordingEndDate")
                         ? jstr(a, "recordingEndDate") : jstr(a, "recordingStartDate") + " - " + jstr(a, "recordingEndDate")},
        {"Source", jstr(a, "source") == "tidal" ? "TIDAL" : jstr(a, "source") == "qobuz" ? "Qobuz" : jstr(a, "source") == "kkbox" ? "KKBOX" : ""},
    };
    // small screens: the review and the facts live in an "Info" tab (Roon's $$tabs)
    GtkWidget *infoTab = nullptr;
    if (GtkWidget *ed = editorialCard(jarr(a, "reviews"), facts, p.narrow())) {
        if (p.narrow()) {
            infoTab = vbox(sp::m);
            gtk_box_append(GTK_BOX(infoTab), ed);
        } else
            gtk_box_append(GTK_BOX(holder), ed);
        if (GtkWidget *m = mentionsOf(jarr(a, "reviews"), "Mentioned in this review"))
            gtk_box_append(GTK_BOX(infoTab ? infoTab : holder), m);
    }
    if (GtkWidget *cb = albumCompleteBanners(a))
        gtk_box_append(GTK_BOX(holder), cb);

    GtkWidget *stack = adw_view_stack_new();
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(stack), FALSE);
    adw_view_stack_set_hhomogeneous(ADW_VIEW_STACK(stack), FALSE);   // a hidden tab must not widen the page
    adw_view_stack_set_enable_transitions(ADW_VIEW_STACK(stack), TRUE);
    // a filter, disc or heart change only redraws the track list: the stack's tracks page is rebuilt in place
    auto rerender = [p, holder, view] {
        JsonObject *al = S().propObj("album");
        if (!al)
            return;
        // the track list keeps its toolbar, so rebuild the whole page and put the focus back in the filter
        render(p, holder, al, view);
        if (GtkWidget *e = findNamedIn(holder, "tracks-filter-entry")) {
            gtk_widget_grab_focus(e);
            gtk_editable_set_position(GTK_EDITABLE(e), -1);
        }
    };
    auto showTracks = [p, holder, view](const std::string &key, const std::string &name) {
        view->creditKey = key;
        view->creditName = name;
        view->tab = "tracks";
        if (JsonObject *al = S().propObj("album"))
            render(p, holder, al, view);
    };
    adw_view_stack_add_titled(ADW_VIEW_STACK(stack), tracksTab(a, p.narrow(), view, rerender), "tracks", "Tracks");
    adw_view_stack_add_titled(ADW_VIEW_STACK(stack), creditsTab(a, view, showTracks), "credits", "Credits");
    if (jhas(a, "versions") && jbool(a, "available", true))
        adw_view_stack_add_titled(ADW_VIEW_STACK(stack), versionsTab(a), "versions", "Versions");
    if (infoTab)
        adw_view_stack_add_titled(ADW_VIEW_STACK(stack), infoTab, "info", "Info");
    GtkWidget *sw = adw_inline_view_switcher_new();
    adw_inline_view_switcher_set_stack(ADW_INLINE_VIEW_SWITCHER(sw), ADW_VIEW_STACK(stack));
    gtk_widget_set_halign(sw, GTK_ALIGN_START);
    GtkWidget *tabs = vbox(sp::m);   // the switcher and the page it switches are one section
    gtk_box_append(GTK_BOX(tabs), sw);
    gtk_box_append(GTK_BOX(tabs), stack);
    gtk_box_append(GTK_BOX(holder), tabs);
    if (adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), tab->c_str()))
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), tab->c_str());
    on(stack, "notify::visible-child-name", [stack, tab] {
        if (const char *n = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack)))
            *tab = n;
    });

    // Roon's sections under the track list.
    const std::string key = jstr(a, "key");
    JsonArray *more = jarr(a, "moreFromArtist");
    JsonArray *filtered = json_array_new();
    for (guint i = 0; i < jlen(more); ++i)
        if (jstr(jat(more, i), "key") != key)
            json_array_add_element(filtered, json_node_copy(json_array_get_element(more, i)));
    CellOptions co;
    co.playable = true;
    gtk_box_append(GTK_BOX(holder), rowsShelf("More from " + (jstr(a, "artist").empty() ? std::string("this artist") : jstr(a, "artist")) + " in your library", filtered, co));
    json_array_unref(filtered);
    gtk_box_append(GTK_BOX(holder), rowsShelf("Recommended for you", jarr(a, "recommended"), co));
    gtk_box_append(GTK_BOX(holder), rowsShelf("Similar albums", jarr(a, "similar"), co));
    albumDiscRuler(p.overlay, GTK_SCROLLED_WINDOW(p.scroll), holder, stack, p.narrow(), a);   // the box-set ruler
    if (GtkWidget *more = albumMoreSections(a))
        gtk_box_append(GTK_BOX(holder), more);
    g_idle_add_once(+[](gpointer d) {
        auto *pair = static_cast<std::pair<GtkAdjustment *, double> *>(d);
        gtk_adjustment_set_value(pair->first, pair->second);
        g_object_unref(pair->first);
        delete pair;
    }, new std::pair<GtkAdjustment *, double>(GTK_ADJUSTMENT(g_object_ref(adj)), keep));
}

} // namespace

AdwNavigationPage *pageAlbum(const NavArgs &args)
{
    Page p = makePage(args, "Album");
    const std::string key = args.get("key");
    GtkWidget *holder = vbox(sp::xl);
    GtkWidget *loading = spinnerPage();
    gtk_box_append(GTK_BOX(p.body), loading);
    gtk_box_append(GTK_BOX(p.body), holder);
    auto *tab = new View;
    tab->highlight = args.get("highlight");
    // On the page, not on the holder: the selection in it must outlive the bar (selection.h).
    g_object_set_data_full(G_OBJECT(p.page), "tab", tab, +[](gpointer d) { delete static_cast<View *>(d); });
    // Roon's selection bar for the track list (select tracks, then play, edit, the ⋯ menu or delete one).
    tab->sel = std::make_unique<Selection>();
    {
        Selection *sel = tab->sel.get();
        auto rowFor = [](const std::string &oid) -> JsonObject * {
            JsonArray *tracks = jarr(S().propObj("album"), "tracks");
            for (guint i = 0; i < jlen(tracks); ++i)
                if (jstr(jat(tracks, i), "oid") == oid)
                    return jat(tracks, i);
            return nullptr;
        };
        sel->allIds = [tab] {
            std::vector<std::string> v;
            JsonArray *tracks = jarr(S().propObj("album"), "tracks");
            for (guint i = 0; i < jlen(tracks); ++i)
                if (trackMatches(jat(tracks, i), *tab))
                    v.push_back(jstr(jat(tracks, i), "oid"));
            return v;
        };
        sel->surface = "album";
        sel->kind = "track";
        sel->context = "albumTrack";
        sel->singleHint = [rowFor, key](const std::string &oid) {
            J hint{{"context", "albumTrack"}, {"albumKey", key}};
            if (JsonObject *r = rowFor(oid))
                hint.set("title", jstr(r, "title")).set("image", jstr(r, "image")).set("hidden", jbool(r, "hidden"));
            return hint;
        };
        GtkWidget *bar = sel->bar();
        adw_toolbar_view_add_bottom_bar(p.toolbar, bar);
        adw_toolbar_view_set_reveal_bottom_bars(p.toolbar, FALSE);
        AdwToolbarView *toolbar = p.toolbar;
        sel->modeChanged = [tab, toolbar](bool on) {
            adw_toolbar_view_set_reveal_bottom_bars(toolbar, on);
            if (tab->selToggle && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(tab->selToggle)) != on)
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tab->selToggle), on);
        };
        onDestroy(p.widget(), [sel] { sel->modeChanged = nullptr; });
    }
    const std::string performer = args.get("performer");
    p.onShowing([key, performer] { S().call("openAlbum", performer.empty() ? J{{"key", key}} : J{{"key", key}, {"performer", performer}}); });
    // The album prop holds whichever album was opened last: only this page's album renders here.
    S().watch(holder, "album", [p, holder, loading, key, performer, tab] {
        JsonObject *a = S().propObj("album");
        if (!a || jstr(a, "key") != key)
            return;
        // Opened from a guest's artist page: it starts with a Focus on them, once ("View complete album" and other choices stay).
        if (JsonObject *guest = jobj(a, "openFocus"); !tab->guestFocused && !performer.empty() && jstr(guest, "key") == performer) {
            tab->guestFocused = true;
            tab->creditKey = performer;
            tab->creditName = jstr(guest, "name");
        }
        gtk_widget_set_visible(loading, FALSE);
        if (GtkWidget *sp = detailStatusPage(a)) {   // Roon's not found / network / unavailable / deleted texts
            clearChildren(holder);
            gtk_box_append(GTK_BOX(holder), sp);
            return;
        }
        render(p, holder, a, tab);
    });
    auto *first = new bool(true);
    g_object_set_data_full(G_OBJECT(holder), "first", first, +[](gpointer d) { delete static_cast<bool *>(d); });
    p.onLayout(holder, [p, holder, key, tab, first](bool) {
        if (*first) {
            *first = false;
            return;
        }
        JsonObject *a = S().propObj("album");
        if (a && jstr(a, "key") == key)
            render(p, holder, a, tab);
    });
    S().watchMany(holder, {"composerCredits", "showTrackNumbers", "showPlaylistLinks", "showTagLinks", "prefs"}, [p, holder, key, tab] {
        JsonObject *a = S().propObj("album");
        if (a && jstr(a, "key") == key)
            render(p, holder, a, tab);
    }, false);
    return p.page;
}

} // namespace loom::gtk
