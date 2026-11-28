// Album page (DMS AlbumPage.qml parity): hero with play split, heart, Listen Later, tags and ⋯;
// review + facts; Tracks / Credits / Versions; shelves of more albums.
#include "pages.h"

#include "../menus.h"

#include <algorithm>
#include <map>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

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
    return out;
}

GtkWidget *hero(JsonObject *a, bool narrow)
{
    const std::string key = jstr(a, "key");
    // Wide: cover beside the text, bottom-aligned; narrow: cover on top, everything centred.
    GtkWidget *row = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? 18 : 24);
    GtkWidget *art = cover(jstr(a, "image"), narrow ? 220 : 240, CoverShape::Square, "media-optical-cd-audio-symbolic", "large");
    if (narrow)
        gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), art);

    GtkWidget *info = vbox(8);
    gtk_widget_set_valign(info, GTK_ALIGN_END);
    gtk_widget_set_hexpand(info, TRUE);
    GtkWidget *title = label(jstr(a, "title"), {"hero-title"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(title), 3);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_label_set_selectable(GTK_LABEL(title), FALSE);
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
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), 6);
    std::string meta = jstr(a, "typeName");
    if (!meta.empty()) {
        GtkWidget *t = label(meta, {"dim-label"});
        gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
        adw_wrap_box_append(ADW_WRAP_BOX(chips), t);
    }
    JsonArray *genres = jarr(a, "genres");
    for (guint i = 0; i < jlen(genres); ++i) {
        const std::string g = jstrAt(genres, i);
        GtkWidget *b = gtk_button_new_with_label(g.c_str());
        addClasses(b, {"chip-genre"});
        onClick(b, [g] { app().openGenre(g); });
        adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
    }
    gtk_widget_set_visible(chips, !meta.empty() || jlen(genres) > 0);
    gtk_box_append(GTK_BOX(info), chips);

    GtkWidget *buttons = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), 8);
    gtk_widget_set_margin_top(buttons, 6);
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("album", [key](const std::string &how) { S().call("playAlbum", J{{"key", key}, {"how", how}}); }));
    GtkWidget *heart = heartButton(jbool(a, "favorite"), [](bool on) { S().call("albumAction", J{{"action", on ? "favorite" : "unfavorite"}}); });
    gtk_widget_remove_css_class(heart, "flat");
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), heart);
    GtkWidget *later = iconButton("alarm-symbolic", "Add to Listen Later", {"circular"});
    onClick(later, [] {
        S().call("albumAction", J{{"action", "listenLater"}});
    });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), later);
    GtkWidget *tags = iconButton("loom-tag-symbolic", "Tags", {"circular"});
    onClick(tags, [tags] { openTagPicker(tags, "", ""); });
    adw_wrap_box_append(ADW_WRAP_BOX(buttons), tags);
    GtkWidget *more = iconButton("view-more-symbolic", "More", {"circular"});
    J hint{{"title", jstr(a, "title")}, {"subtitle", jstr(a, "artist")}, {"image", jstr(a, "image")}};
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

GtkWidget *tracksTab(JsonObject *a, bool narrow)
{
    GtkWidget *box = vbox(6);
    JsonArray *tracks = jarr(a, "tracks");
    const bool multi = jbool(a, "multiDisc");
    const int discs = int(jint(a, "discs", 1));
    const bool numbers = S().propBool("showTrackNumbers", false);
    const bool mixed = jbool(a, "mixedFormats");
    const std::string albumKey = jstr(a, "key");
    GtkWidget *list = nullptr;
    int lastDisc = -1;
    for (guint i = 0; i < jlen(tracks); ++i) {
        JsonObject *t = jat(tracks, i);
        const int disc = int(jint(t, "disc", 1)) > 0 ? int(jint(t, "disc", 1)) : 1;
        if (!list || (multi && disc != lastDisc)) {
            if (multi) {
                JsonObject *dm = jobj(jobj(a, "discHeaders"), std::to_string(disc).c_str());
                GtkWidget *head = hbox(12);
                gtk_widget_add_css_class(head, "disc-header");
                GtkWidget *texts = vbox(0);
                gtk_widget_set_hexpand(texts, TRUE);
                const std::string dt = jstr(dm, "title");
                gtk_box_append(GTK_BOX(texts), label("Disc " + std::to_string(disc) + (dt.empty() ? "" : ": " + dt), {"heading"}));
                const gint64 tc = jint(dm, "tracks", 0), secs = jint(dm, "lengthSeconds", 0);
                if (tc > 0)
                    gtk_box_append(GTK_BOX(texts), label(std::to_string(tc) + (tc == 1 ? " track" : " tracks") + (secs > 0 ? " · " + fmtTime(double(secs)) : ""),
                                                         {"dim-label", "caption"}));
                gtk_box_append(GTK_BOX(head), texts);
                GtkWidget *pd = gtk_button_new();
                GtkWidget *pc = adw_button_content_new();
                adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(pc), "media-playback-start-symbolic");
                adw_button_content_set_label(ADW_BUTTON_CONTENT(pc), "Play disc");
                gtk_button_set_child(GTK_BUTTON(pd), pc);
                addClasses(pd, {"pill-small"});
                gtk_widget_set_valign(pd, GTK_ALIGN_CENTER);
                onClick(pd, [disc] { S().call("playAlbumDisc", J{{"disc", disc}, {"how", "now"}}); });
                gtk_box_append(GTK_BOX(head), pd);
                gtk_box_append(GTK_BOX(box), head);
            }
            list = boxedList();
            gtk_box_append(GTK_BOX(box), list);
            lastDisc = disc;
        }
        TrackRowOptions o;
        o.context = "album";
        o.showPlays = !narrow;
        o.showRecordings = !narrow;
        o.credits = trackCredits(t, a);
        if (S().propBool("showPlaylistLinks", false))
            o.links.push_back({"Playlists:", {jarr(t, "playlists"), "playlist"}});
        if (S().propBool("showTagLinks", false))
            o.links.push_back({"Tags:", {jarr(t, "tags"), "tag"}});
        if (mixed)
            o.formatLine = jstr(t, "format");
        if (numbers && jint(t, "number", 0) > 0) {
            const gint64 d = jint(t, "disc", 0);
            o.number = (d > 0 ? std::to_string(d) + " - " : (discs > 1 ? "" : "1 - ")) + std::to_string(jint(t, "number", 0));
        }
        const int index = int(i);
        o.activate = [index] { S().call("playAlbumTrack", J{{"index", index}, {"how", "from"}}); };
        o.menuHint = J{{"albumKey", albumKey}};
        GtkWidget *row = trackRow(t, o);
        setRowActivate(row, o.activate);
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    if (!jlen(tracks))
        gtk_box_append(GTK_BOX(box), spinnerPage());
    return box;
}

GtkWidget *creditsTab(JsonObject *a)
{
    JsonArray *credited = jarr(a, "credited");
    if (!jlen(credited))
        return statusPage("system-users-symbolic", jhas(a, "credited") ? "Roon has no credits for this album." : "Loading the credits…");
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 8);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 18);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), TRUE);
    for (guint i = 0; i < jlen(credited); ++i) {
        JsonObject *p = jat(credited, i);
        GtkWidget *tile = vbox(4);
        gtk_widget_set_size_request(tile, 150, -1);
        GtkWidget *av = avatar(jstr(p, "name"), jstr(p, "image"), 120);
        gtk_widget_set_halign(av, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_bottom(av, 6);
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
        gtk_box_append(GTK_BOX(tile), label(n == 1 ? "1 track" : std::to_string(n) + " tracks", {"accent", "caption"}, 0.5f));
        const std::string key = jstr(p, "key");
        onActivate(tile, [key] { app().openArtist(key); });
        gtk_flow_box_append(GTK_FLOW_BOX(fb), tile);
    }
    return fb;
}

GtkWidget *versionsTab(JsonObject *a)
{
    GtkWidget *box = vbox(12);
    JsonArray *versions = jarr(a, "versions");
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
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(v, "image"), 48));
            GtkWidget *meta = vbox(0);
            gtk_widget_set_valign(meta, GTK_ALIGN_CENTER);
            const bool current = jbool(v, "current");
            const gint64 tc = jint(v, "tracks", 0);
            gtk_box_append(GTK_BOX(meta), label(current ? "Viewing now" : (tc ? std::to_string(tc) + " tracks" : ""), {current ? "accent" : "dim-label", "caption"}, 1.0f));
            gtk_box_append(GTK_BOX(meta), label(jstr(v, "format"), {"dim-label", "caption"}, 1.0f));
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), meta);
            const std::string key = jstr(v, "key");
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !current);
            if (!current)
                setRowActivate(row, [key] { app().openAlbum(key); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_box_append(GTK_BOX(box), list);
    }
    return box;
}

void render(const Page &p, GtkWidget *holder, JsonObject *a, std::string *tab)
{
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p.scroll));
    const double keep = gtk_adjustment_get_value(adj);
    clearChildren(holder);
    p.setTitle(jstr(a, "title"), jstr(a, "artist"));
    gtk_box_append(GTK_BOX(holder), hero(a, p.narrow()));

    std::vector<std::pair<std::string, std::string>> facts{
        {"Length", jint(a, "lengthSeconds", 0) ? fmtLength(double(jint(a, "lengthSeconds", 0))) : ""},
        {"Format", !jstr(a, "formatLong").empty() ? jstr(a, "formatLong") : !jstr(a, "formatName").empty() ? jstr(a, "formatName") : jstr(a, "formatString")},
        {"Dynamic range", jstr(a, "dynamicRange")},
        {"Added", jstr(a, "added")},
        {"Label", jstr(a, "label")},
    };
    if (GtkWidget *ed = editorialCard(jarr(a, "reviews"), facts, p.narrow()))
        gtk_box_append(GTK_BOX(holder), ed);

    GtkWidget *stack = adw_view_stack_new();
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(stack), FALSE);
    adw_view_stack_set_enable_transitions(ADW_VIEW_STACK(stack), TRUE);
    adw_view_stack_add_titled(ADW_VIEW_STACK(stack), tracksTab(a, p.narrow()), "tracks", "Tracks");
    adw_view_stack_add_titled(ADW_VIEW_STACK(stack), creditsTab(a), "credits", "Credits");
    if (jlen(jarr(a, "versions")) > 1)
        adw_view_stack_add_titled(ADW_VIEW_STACK(stack), versionsTab(a), "versions", "Versions");
    GtkWidget *sw = adw_inline_view_switcher_new();
    adw_inline_view_switcher_set_stack(ADW_INLINE_VIEW_SWITCHER(sw), ADW_VIEW_STACK(stack));
    gtk_widget_set_halign(sw, GTK_ALIGN_START);
    gtk_widget_set_margin_top(sw, 6);
    gtk_box_append(GTK_BOX(holder), sw);
    gtk_box_append(GTK_BOX(holder), stack);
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
    GtkWidget *holder = vbox(24);
    GtkWidget *loading = spinnerPage();
    gtk_box_append(GTK_BOX(p.body), loading);
    gtk_box_append(GTK_BOX(p.body), holder);
    auto *tab = new std::string("tracks");
    g_object_set_data_full(G_OBJECT(holder), "tab", tab, +[](gpointer d) { delete static_cast<std::string *>(d); });
    p.onShowing([key] { S().call("openAlbum", J{{"key", key}}); });
    // The album prop holds whichever album was opened last: only this page's album renders here.
    S().watch(holder, "album", [p, holder, loading, key, tab] {
        JsonObject *a = S().propObj("album");
        if (!a || jstr(a, "key") != key)
            return;
        gtk_widget_set_visible(loading, FALSE);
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
