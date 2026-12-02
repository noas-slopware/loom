// The artist page's Essentials strip and Upcoming concerts (prop artistExtras, docs/ipc-protocol.md "Artist
// extras"). An Essentials card plays its clip (a plain https audio file) with GtkMediaFile here in the client, not
// through a zone; one clip at a time.
#include "browse.h"
#include "detail_more.h"
#include "lists.h"

#include <libsoup/soup.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// --- clip player (one at a time) ----------------------------------------------------------------
// The clip is fetched with libsoup into memory (a few hundred kB of m4a) and played from there: GTK's own
// GFile route needs gvfs for https and fails on its first try without it.
struct Clip {
    GtkMediaStream *stream = nullptr;
    std::string url;
    bool fetching = false, failed = false;
    SoupSession *session = nullptr;
    guint gen = 0;                       // a newer request makes an older answer stale
    double volume = 0.8;
    bool muted = false;
    std::function<void()> changed;       // the strip's cards update their play buttons
    std::function<void()> deckChanged;   // the Essentials deck follows the clip (loading, playing, failed)
} g_clip;

void clipNotify()
{
    if (g_clip.changed)
        g_clip.changed();
    if (g_clip.deckChanged)
        g_clip.deckChanged();
}

bool clipPlaying(const std::string &url) { return g_clip.stream && g_clip.url == url && gtk_media_stream_get_playing(g_clip.stream); }

void clipApplyVolume()
{
    if (!g_clip.stream)
        return;
    gtk_media_stream_set_volume(g_clip.stream, g_clip.volume);
    gtk_media_stream_set_muted(g_clip.stream, g_clip.muted);
}

void clipFailed()
{
    if (!g_clip.deckChanged)   // the deck shows its own "Couldn't play this drop" overlay
        app().toast("Can't play this clip.");
    g_clip.failed = true;
    g_clip.fetching = false;
    clipNotify();
}

struct FetchCtx {
    guint gen;
    SoupMessage *msg;   // owned: its status tells a 404's HTML page from a clip
};

void clipFetched(GObject *src, GAsyncResult *res, gpointer data)
{
    std::unique_ptr<FetchCtx, void (*)(FetchCtx *)> ctx(static_cast<FetchCtx *>(data), +[](FetchCtx *c) {
        g_object_unref(c->msg);
        delete c;
    });
    GError *err = nullptr;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(src), res, &err);
    if (bytes && !SOUP_STATUS_IS_SUCCESSFUL(soup_message_get_status(ctx->msg))) {
        g_bytes_unref(bytes);
        bytes = nullptr;
    }
    if (ctx->gen != g_clip.gen) {   // asked for something else since
        if (err)
            g_error_free(err);
        if (bytes)
            g_bytes_unref(bytes);
        return;
    }
    g_clip.fetching = false;
    if (!bytes || g_bytes_get_size(bytes) == 0) {
        if (err)
            g_error_free(err);
        if (bytes)
            g_bytes_unref(bytes);
        clipFailed();
        return;
    }
    GInputStream *in = g_memory_input_stream_new_from_bytes(bytes);
    g_bytes_unref(bytes);
    g_clip.stream = gtk_media_file_new_for_input_stream(in);
    g_object_unref(in);
    clipApplyVolume();
    g_signal_connect(g_clip.stream, "notify::playing", cb(+[](GObject *, GParamSpec *, gpointer) { clipNotify(); }), nullptr);
    g_signal_connect(g_clip.stream, "notify::error", cb(+[](GObject *o, GParamSpec *, gpointer) {
        if (gtk_media_stream_get_error(GTK_MEDIA_STREAM(o)))
            clipFailed();
    }), nullptr);
    gtk_media_stream_play(g_clip.stream);
    clipNotify();
}

void clipStop()
{
    ++g_clip.gen;
    if (g_clip.stream) {
        gtk_media_stream_pause(g_clip.stream);
        g_object_unref(g_clip.stream);
        g_clip.stream = nullptr;
    }
    g_clip.url.clear();
    g_clip.fetching = g_clip.failed = false;
    clipNotify();
}

// Plays the clip from its start (fetched with libsoup, then played from memory); one clip at a time.
void clipStart(const std::string &url)
{
    clipStop();
    if (url.empty())
        return;
    if (!g_clip.session)
        g_clip.session = soup_session_new();
    SoupMessage *msg = soup_message_new("GET", url.c_str());
    if (!msg) {
        clipFailed();
        return;
    }
    g_clip.url = url;
    g_clip.fetching = true;
    soup_session_send_and_read_async(g_clip.session, msg, G_PRIORITY_DEFAULT, nullptr, clipFetched, new FetchCtx{g_clip.gen, msg});
    clipNotify();
}

void clipToggle(const std::string &url)
{
    if (url.empty() || (g_clip.fetching && g_clip.url == url))
        return;
    if (g_clip.stream && g_clip.url == url) {
        if (gtk_media_stream_get_playing(g_clip.stream))
            gtk_media_stream_pause(g_clip.stream);
        else
            gtk_media_stream_play(g_clip.stream);
        return;
    }
    clipStart(url);
}

GtkWidget *essentialCard(JsonObject *it, int index)
{
    const std::string url = jstr(it, "clipUrl");
    GtkWidget *card = vbox(4);
    gtk_widget_set_size_request(card, 150, -1);
    GtkWidget *ov = gtk_overlay_new();
    GtkWidget *art = cover(jstr(it, "image"), 150, CoverShape::Square, "audio-x-generic-symbolic");
    gtk_widget_set_cursor_from_name(art, "pointer");
    gtk_widget_set_name(art, ("essential-open-" + std::to_string(index)).c_str());
    onActivate(art, [index] { openEssentialsDeck(index); });   // Roon's deck at that card (artist_more.cpp)
    gtk_overlay_set_child(GTK_OVERLAY(ov), art);
    GtkWidget *play = iconButton(clipPlaying(url) ? "media-playback-pause-symbolic" : "media-playback-start-symbolic", "Play the clip", {"circular", "osd"});
    gtk_widget_set_halign(play, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(play, GTK_ALIGN_CENTER);
    gtk_widget_set_sensitive(play, !url.empty());
    gtk_widget_set_name(play, "essential-play");
    gtk_widget_set_tooltip_text(play, url.empty() ? "No clip for this one." : "Unmute your device to play Essentials");
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), play);
    gtk_box_append(GTK_BOX(card), ov);
    onClick(play, [url] { clipToggle(url); });
    setStepAction(play, [url](const std::string &) { clipToggle(url); });
    // the button follows the clip (the strip calls every card's sync when the clip starts or stops)
    GtkWidget *btn = play;
    auto sync = [btn, url] {
        if (GTK_IS_BUTTON(btn))
            gtk_button_set_icon_name(GTK_BUTTON(btn), clipPlaying(url) ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
    };
    g_object_set_data_full(G_OBJECT(btn), "sync", new std::function<void()>(sync), +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });

    GtkWidget *title = label(jstr(it, "track"), {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_box_append(GTK_BOX(card), title);
    std::string sub = jstr(it, "album");
    if (!jstr(it, "year").empty())
        sub += (sub.empty() ? "" : " · ") + jstr(it, "year");
    GtkWidget *sl = label(sub, {"dim-label", "caption"});
    gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(sl), 1);
    gtk_box_append(GTK_BOX(card), sl);
    JsonObject *sharer = jobj(it, "sharer");
    if (sharer && !jstr(sharer, "name").empty()) {
        GtkWidget *who = hbox(6);
        gtk_box_append(GTK_BOX(who), avatar(jstr(sharer, "name"), jstr(sharer, "avatar"), 18));
        GtkWidget *nl = label(jstr(sharer, "name"), {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(nl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(nl), 16);
        gtk_box_append(GTK_BOX(who), nl);
        gtk_box_append(GTK_BOX(card), who);
    }
    return card;
}

JsonObject *extrasFor(const std::string &key)
{
    JsonObject *x = S().propObj("artistExtras");
    return x && jstr(x, "key") == key ? x : nullptr;
}

} // namespace

// The deck's view of the one clip player (DT-77, DT-79).
void deckClipPlay(const std::string &url) { clipStart(url); }
void deckClipStop() { clipStop(); }
void deckClipSet(double volume, bool muted)
{
    g_clip.volume = volume;
    g_clip.muted = muted;
    clipApplyVolume();
}
DeckClipState deckClipState()
{
    DeckClipState st;
    st.loading = g_clip.fetching;
    st.playing = g_clip.stream && gtk_media_stream_get_playing(g_clip.stream);
    st.failed = g_clip.failed;
    return st;
}
void deckClipListen(std::function<void()> fn) { g_clip.deckChanged = std::move(fn); }

// The "For you" line under the band (Roon's strip_foryou_cta texts): how many of the artist's tracks nobody has shared yet.
std::string forYouLine(JsonObject *fy)
{
    if (!fy)
        return {};
    gint64 n = jint(fy, "count", 0);
    if (n <= 0)
        n = gint64(jlen(jarr(fy, "tracks")));
    if (n <= 0)
        return {};
    std::string label = jstr(fy, "clumpLabel");
    if (label.empty())
        label = jstr(fy, "headline");
    const std::string s = n == 1 ? "1 track" : std::to_string(n) + " tracks";
    const std::string verb = n == 1 ? "hasn\u2019t" : "haven\u2019t";
    auto digits = [](const std::string &t, size_t len) {
        return t.size() >= len && std::all_of(t.begin(), t.begin() + len, [](char c) { return c >= '0' && c <= '9'; });
    };
    if (label.size() == 4 && digits(label, 4) && std::atoi(label.c_str()) % 10 == 0)
        return s + " from the " + label + "s " + verb + " been shared yet";
    if (label.size() == 5 && digits(label, 4) && label[4] == 's')
        return s + " from the " + label + " " + verb + " been shared yet";
    if (lower(label).find("favorite") != std::string::npos)
        return (n == 1 ? std::string("1 of your favorites hasn\u2019t") : std::to_string(n) + " of your favorites haven\u2019t") + " been shared yet";
    if (!label.empty())
        return s + " from \u201c" + label + "\u201d " + verb + " been shared yet";
    return s + " " + verb + " been shared yet";
}

// DT-81 as far as a native client can: Roon's "Create your drop" dialog from the page's own state (dropsCreate.state) and strings.
// The Core serves a web page for it; Loom has no web view, so the state is drawn here and "installed" goes back to loomd.
void openDropsCreate()
{
    S().call("dropsCreateLoad", J{{"dark", adw_style_manager_get_dark(adw_style_manager_get_default()) != FALSE}, {"compact", windowCollapsed()}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Create your drop");
    adw_dialog_set_content_width(d, 440);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(12);
    setMargins(box, 18);
    gtk_widget_set_name(box, "drops-create");
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), scroll);
    adw_dialog_set_child(d, tv);
    auto fill = [box] {
        clearChildren(box);
        JsonObject *info = S().propObj("dropsCreate");
        JsonObject *state = jobj(info, "state");
        const bool installed = jbool(state, "installed");
        gtk_box_append(GTK_BOX(box), label(jstr(state, "headline").empty() ? "Share your favorites" : jstr(state, "headline"), {"title-3"}));
        gtk_box_append(GTK_BOX(box), label("Create your own Drops and help others experience the music you love.", {"dim-label"}));
        JsonArray *tracks = jarr(state, "tracks");
        if (!state || !tracks)
            gtk_box_append(GTK_BOX(box), spinnerPage());
        if (jlen(tracks)) {
            GtkWidget *list = boxedList();
            for (guint i = 0; i < jlen(tracks); ++i) {
                JsonObject *t = jat(tracks, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (jstr(t, "title").empty() ? std::string("this track") : jstr(t, "title")).c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), ("on " + jstr(t, "albumTitle") + " by " + jstr(state, "artistName")).c_str());
                const std::string img = !jstr(t, "imageKey").empty() ? jstr(t, "imageKey") : jstr(t, "image");
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(img, 44, CoverShape::Square, "audio-x-generic-symbolic"));
                gtk_list_box_append(GTK_LIST_BOX(list), row);
            }
            gtk_box_append(GTK_BOX(box), list);
        }
        gtk_box_append(GTK_BOX(box), label(installed ? "Open this track in Drops to start creating" : "Install Drops on your phone and start creating", {"heading"}));
        if (!installed)
            gtk_box_append(GTK_BOX(box), label("Scan the code to install Drops on your phone and start creating"));
        GtkWidget *row = hbox(8);
        GtkWidget *get = gtk_button_new_with_label("Install Drops");
        addClasses(get, {installed ? "flat" : "suggested-action", "pill"});
        gtk_widget_set_name(get, "drops-install");
        onClick(get, [] { app().openUri("https://go.roonlabs.com/Roon/gotdrops"); });
        gtk_box_append(GTK_BOX(row), get);
        GtkWidget *other = gtk_button_new_with_label(installed ? "What is Drops?" : "I've already installed Drops");
        addClasses(other, {"flat"});
        gtk_widget_set_name(other, "drops-installed");
        onClick(other, [installed] {
            if (installed)
                openDropsInfo();
            else
                S().call("dropsCreateInstalled", J{{"installed", true}});
        });
        gtk_box_append(GTK_BOX(row), other);
        gtk_box_append(GTK_BOX(box), row);
    };
    S().watch(box, "dropsCreate", fill);
    app().present(d);
}

// The band under the photo (drops_strip_band): overlapping thumbnails (one opens the deck at that card), "Discover <artist>"
// (the title opens the deck too), a shimmer while the clips load and a retry when they failed.
GtkWidget *essentialsBand(JsonObject *es, const std::string &artistKey)
{
    JsonArray *items = jarr(es, "items");
    const bool loading = jbool(es, "loading") && !jlen(items);
    const bool failed = jbool(es, "failed") && !jlen(items);
    const bool narrow = windowCollapsed();
    GtkWidget *band = hbox(12);
    addClasses(band, {"card", "essentials-band"});
    gtk_widget_set_name(band, "essentials-band");
    setMargins(band, 10, 12, 10, 12);
    const int size = 44, stride = 28;
    const int count = loading ? 4 : std::min<int>(int(jlen(items)), narrow ? 3 : 6);
    if (count > 0) {
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_set_size_request(ov, size + (count - 1) * stride, size);
        for (int i = 0; i < count; ++i) {
            GtkWidget *thumb;
            if (loading) {
                thumb = gtk_frame_new(nullptr);
                gtk_widget_set_size_request(thumb, size, size);
                gtk_widget_add_css_class(thumb, "dim-label");
                AdwAnimationTarget *tg = adw_property_animation_target_new(G_OBJECT(thumb), "opacity");
                AdwAnimation *an = adw_timed_animation_new(thumb, 0.25, 0.7, 700, tg);
                adw_timed_animation_set_repeat_count(ADW_TIMED_ANIMATION(an), 0);
                adw_timed_animation_set_alternate(ADW_TIMED_ANIMATION(an), TRUE);
                adw_animation_play(an);
            } else {
                thumb = gtk_button_new();
                addClasses(thumb, {"flat", "essentials-thumb"});
                gtk_widget_set_size_request(thumb, size, size);
                gtk_button_set_child(GTK_BUTTON(thumb), cover(jstr(jat(items, guint(i)), "image"), size - 4, CoverShape::Square, "audio-x-generic-symbolic"));
                gtk_widget_set_name(thumb, ("essentials-thumb-" + std::to_string(i)).c_str());
                onClick(thumb, [i] { openEssentialsDeck(i); });
            }
            gtk_widget_set_halign(thumb, GTK_ALIGN_START);
            gtk_widget_set_margin_start(thumb, i * stride);
            if (i == 0)
                gtk_overlay_set_child(GTK_OVERLAY(ov), thumb);
            else
                gtk_overlay_add_overlay(GTK_OVERLAY(ov), thumb);
        }
        gtk_box_append(GTK_BOX(band), ov);
    }
    JsonObject *ar = S().propObj("artist");
    const std::string name = jstr(ar, "key") == artistKey ? jstr(ar, "name") : std::string();
    GtkWidget *title = gtk_button_new_with_label(narrow || name.empty() ? "Discover the Essentials" : ("Discover " + name).c_str());
    addClasses(title, {"flat", "heading"});
    gtk_widget_set_hexpand(title, TRUE);
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_widget_set_name(title, "essentials-title");
    gtk_widget_set_sensitive(title, jlen(items) > 0);
    onClick(title, [] { openEssentialsDeck(0); });
    gtk_box_append(GTK_BOX(band), title);
    if (failed) {
        GtkWidget *retry = gtk_button_new_with_label("Try again");
        addClasses(retry, {"flat"});
        gtk_widget_set_name(retry, "essentials-retry");
        onClick(retry, [artistKey] { S().call("artistExtrasLoad", J{{"key", artistKey}}); });
        gtk_box_append(GTK_BOX(band), retry);
    }
    return band;
}

// Roon's "Discover the Essentials": a strip of clips from the artist's essential tracks, shared by listeners.
GtkWidget *artistEssentials(const std::string &artistKey)
{
    if (!stateBool("artist", "essentials", true))
        return nullptr;
    JsonObject *x = extrasFor(artistKey);
    JsonObject *es = jobj(x, "essentials");
    if (!es || !jbool(es, "supported", true))
        return nullptr;
    JsonArray *items = jarr(es, "items");
    JsonObject *fy = jobj(es, "forYou");
    // Hidden for this artist: the Core sends no clips, so the shelf stays as a header with "Show Essentials for this artist".
    const bool hidden = jbool(es, "hidden") || jbool(x, "essentialsHidden");
    if (!hidden && !jlen(items) && !jlen(jarr(fy, "tracks")) && !jbool(es, "loading") && !jbool(es, "failed"))
        return nullptr;
    GtkWidget *root = vbox(18);
    gtk_widget_set_name(root, "essentials");
    if (!hidden && (jlen(items) || jbool(es, "loading") || jbool(es, "failed")))
        gtk_box_append(GTK_BOX(root), essentialsBand(es, artistKey));
    if (hidden || jlen(items) || jbool(es, "loading")) {
        Shelf s = shelf(hidden ? "Discover the Essentials" : "Play the clips");
        GtkWidget *menu = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(menu), "view-more-symbolic");
        addClasses(menu, {"flat", "circular"});
        gtk_widget_set_tooltip_text(menu, "Essentials options");
        gtk_widget_set_name(menu, "essentials-menu");
        GtkWidget *pop = gtk_popover_new();
        GtkWidget *b = gtk_button_new_with_label(hidden ? "Show Essentials for this artist" : "Hide Essentials for this artist");
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, "essentials-hide");
        onClick(b, [pop, hidden] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("essentialsHide", J{{"hidden", !hidden}});
        });
        GtkWidget *pb = vbox(0);
        setMargins(pb, 4);
        gtk_box_append(GTK_BOX(pb), b);
        gtk_popover_set_child(GTK_POPOVER(pop), pb);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu), pop);
        shelfHeaderInsert(s, menu);
        if (!hidden) {
            for (guint i = 0; i < jlen(items); ++i)
                s.add(essentialCard(jat(items, i), int(i)));
            if (!jlen(items))
                s.add(spinnerPage());
        } else {
            s.add(label("Essentials are hidden for this artist.", {"dim-label"}));
        }
        gtk_box_append(GTK_BOX(root), s.root);
        // the play buttons follow the clip
        GtkWidget *rowW = s.row;
        g_clip.changed = [rowW] {
            for (GtkWidget *card = gtk_widget_get_first_child(rowW); card; card = gtk_widget_get_next_sibling(card)) {
                GtkWidget *ov = gtk_widget_get_first_child(card);
                for (GtkWidget *c = ov ? gtk_widget_get_first_child(ov) : nullptr; c; c = gtk_widget_get_next_sibling(c))
                    if (auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(c), "sync")))
                        (*fn)();
            }
        };
        onDestroy(root, [] { g_clip.changed = nullptr; });
    }
    if (!hidden && !forYouLine(fy).empty()) {
        // the "For you" call to action: Roon's strip_foryou_cta
        GtkWidget *cta = hbox(12);
        gtk_widget_set_name(cta, "essentials-foryou");
        GtkWidget *line = label(forYouLine(fy), {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(line), TRUE);
        gtk_widget_set_hexpand(line, TRUE);
        gtk_box_append(GTK_BOX(cta), line);
        GtkWidget *share = gtk_button_new_with_label("Share your favorite parts \u2192");
        addClasses(share, {"flat", "accent"});
        gtk_widget_set_name(share, "essentials-share");
        onClick(share, [] { openDropsCreate(); });
        gtk_box_append(GTK_BOX(cta), share);
        gtk_box_append(GTK_BOX(root), cta);
    }
    if (jlen(jarr(fy, "tracks"))) {
        Shelf s = shelf("Essentials to explore");
        for (guint i = 0; i < jlen(jarr(fy, "tracks")); ++i) {
            JsonObject *t = jat(jarr(fy, "tracks"), i);
            GtkWidget *card = vbox(4);
            gtk_widget_set_size_request(card, 150, -1);
            gtk_box_append(GTK_BOX(card), cover(jstr(t, "image"), 150, CoverShape::Square, "audio-x-generic-symbolic"));
            GtkWidget *tl = label(jstr(t, "title"), {"heading"});
            gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
            gtk_box_append(GTK_BOX(card), tl);
            GtkWidget *al = label(jstr(t, "album") + (jstr(t, "year").empty() ? "" : " · " + jstr(t, "year")), {"dim-label", "caption"});
            gtk_label_set_ellipsize(GTK_LABEL(al), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(al), 1);
            gtk_box_append(GTK_BOX(card), al);
            s.add(card);
        }
        if (!jstr(fy, "headline").empty())
            gtk_box_insert_child_after(GTK_BOX(s.root), label(jstr(fy, "headline") + (jstr(fy, "clumpLabel").empty() ? "" : " · " + jstr(fy, "clumpLabel")), {"dim-label"}),
                                       gtk_widget_get_first_child(s.root));
        gtk_box_append(GTK_BOX(root), s.root);
    }
    return root;
}

// Roon's "Upcoming Concerts" (Songkick): the featured ones first, "Show all" for the rest.
GtkWidget *artistConcerts(const std::string &artistKey)
{
    JsonObject *x = extrasFor(artistKey);
    JsonObject *cs = jobj(x, "concerts");
    if (!cs)
        return nullptr;
    JsonArray *featured = jarr(cs, "featured"), *all = jarr(cs, "all");
    if (!jlen(featured) && !jlen(all) && jbool(cs, "loading"))
        return nullptr;
    GtkWidget *root = vbox(12);
    gtk_widget_set_name(root, "concerts");
    gtk_box_append(GTK_BOX(root), sectionHeader("Upcoming Concerts"));
    JsonArray *shown = jlen(featured) ? featured : all;
    if (!jlen(shown)) {
        gtk_box_append(GTK_BOX(root), label("No upcoming concerts", {"dim-label"}));
        return root;
    }
    GtkWidget *list = boxedList();
    auto addRow = [](GtkWidget *list, JsonObject *c) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(c, "name").c_str());
        std::string sub = jstr(c, "venue");
        for (const std::string &p : {jstr(c, "location")})
            if (!p.empty())
                sub += (sub.empty() ? "" : " · ") + p;
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        std::string when = jstr(c, "date");
        if (!jstr(c, "endDate").empty() && jstr(c, "endDate") != when)
            when += " to " + jstr(c, "endDate");
        GtkWidget *w = label(when, {"numeric", "caption-heading"});
        gtk_widget_set_size_request(w, 90, -1);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), w);
        if (jbool(c, "canceled")) {
            GtkWidget *cl = label("Canceled", {"error", "caption-heading"});
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), cl);
        } else if (!jstr(c, "type").empty()) {
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(jstr(c, "type"), {"dim-label", "caption"}));
        }
        const std::string url = jstr(c, "url");
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !url.empty());
        if (!url.empty()) {
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
            setRowActivate(row, [url] { app().openUri(url); });
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    };
    for (guint i = 0; i < std::min<guint>(jlen(shown), 5); ++i)
        addRow(list, jat(shown, i));
    gtk_box_append(GTK_BOX(root), list);
    if (jlen(shown) > 5 || jlen(all) > jlen(shown)) {
        GtkWidget *rest = boxedList();
        for (guint i = 5; i < jlen(shown); ++i)
            addRow(rest, jat(shown, i));
        if (jlen(all) > jlen(shown))
            for (guint i = 0; i < jlen(all); ++i) {
                bool dup = false;
                for (guint k = 0; k < jlen(shown); ++k)
                    dup = dup || jstr(jat(all, i), "id") == jstr(jat(shown, k), "id");
                if (!dup)
                    addRow(rest, jat(all, i));
            }
        gtk_widget_set_visible(rest, FALSE);
        GtkWidget *toggle = gtk_button_new_with_label("Show all concerts");
        addClasses(toggle, {"flat"});
        gtk_widget_set_halign(toggle, GTK_ALIGN_START);
        gtk_widget_set_name(toggle, "concerts-all");
        onClick(toggle, [rest, toggle] {
            const bool show = !gtk_widget_get_visible(rest);
            gtk_widget_set_visible(rest, show);
            gtk_button_set_label(GTK_BUTTON(toggle), show ? "Show fewer concerts" : "Show all concerts");
        });
        gtk_box_append(GTK_BOX(root), toggle);
        gtk_box_append(GTK_BOX(root), rest);
    }
    return root;
}

} // namespace loom::gtk
