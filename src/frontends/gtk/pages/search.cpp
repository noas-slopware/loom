// Search (DMS SearchPage.qml): typing shows Roon's autocomplete dropdown (searchSuggest after 250 ms; Enter or
// "See all results" runs the search), Roon's RECENT list while nothing is searched,
// then Top result and the nine sections, each with More (a view-all page: arg "section"). Library
// only filters client-side and is remembered. Tracks play on a click and have a ⋯ menu; opening
// a result records it as a recent search.
#include "lists.h"
#include "../spacing.h"
#include "../selection.h"

#include "../menus.h"

#include <algorithm>
#include <map>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// SV-91: results are selectable (Roon's unifiedalbum, unifiedtrack, performer, composer and work); one kind at a time, so picking another
// kind starts over with it. The surface follows the kind (loomd's bar surfaces albums, tracks, artists, composers, works).
Selection *g_sel = nullptr;
std::map<std::string, std::string> g_kinds;   // oid -> kind of the results shown now

bool selectableKind(const std::string &k) { return k == "album" || k == "track" || k == "artist" || k == "composer" || k == "work"; }
const char *surfaceOf(const std::string &k) { return k == "album" ? "albums" : k == "track" ? "tracks" : k == "artist" ? "artists" : k == "composer" ? "composers" : "works"; }

// A result's widget made pickable; `w` comes back unchanged when the row has nothing to pick.
GtkWidget *pickable(GtkWidget *w, JsonObject *r)
{
    const std::string oid = jstr(r, "oid"), kind = jstr(r, "kind");
    if (!g_sel || oid.empty() || !selectableKind(kind))
        return w;
    g_kinds[oid] = kind;
    GtkWidget *wrap = selectableWrap(*g_sel, w, jstr(r, "title"));
    selectableSetId(wrap, oid);
    return wrap;
}

enum class Style { Circles, AlbumRows, TrackRows, Works, Covers, Chips };

struct Sec {
    const char *id, *title, *noun;
    Style style;
};
const Sec kSections[] = {
    {"artists", "Artists", "artist", Style::Circles},    {"albums", "Albums", "album", Style::AlbumRows},
    {"tracks", "Tracks", "track", Style::TrackRows},     {"composers", "Composers", "composer", Style::Circles},
    {"works", "Compositions", "composition", Style::Works}, {"playlists", "Playlists", "playlist", Style::Covers},
    {"tags", "Tags", "tag", Style::Chips},               {"genres", "Genres", "genre", Style::Chips},
    {"stations", "Live Radio", "live radio", Style::Covers},
    {"labels", "Labels", "label", Style::Chips},
};

// Roon's section order: Composers and Compositions come first for a classical search (results.is_classical), Live Radio first
// when the search was started from a Live Radio page (searchfrom).
bool openedFromRadio()
{
    GListModel *stack = adw_navigation_view_get_navigation_stack(app().nav);
    const guint n = g_list_model_get_n_items(stack);
    bool radio = false;
    if (n >= 2) {
        GObject *prev = G_OBJECT(g_list_model_get_item(stack, n - 2));
        if (auto *a = static_cast<NavArgs *>(g_object_get_data(prev, "nav-args")))
            radio = a->page == "liveradio" || a->page == "myliveradio" || a->page == "radiocategory" || a->page == "radiostation";
        g_object_unref(prev);
    }
    g_object_unref(stack);
    return radio;
}

std::vector<size_t> sectionOrder(JsonObject *sv)
{
    std::vector<size_t> order;
    auto idx = [](const char *id) {
        for (size_t i = 0; i < std::size(kSections); ++i)
            if (std::string(kSections[i].id) == id)
                return i;
        return size_t(0);
    };
    std::vector<std::string> front;
    if (openedFromRadio())
        front.push_back("stations");
    if (jbool(sv, "isClassical")) {
        front.push_back("composers");
        front.push_back("works");
    }
    for (const std::string &f : front)
        order.push_back(idx(f.c_str()));
    for (size_t i = 0; i < std::size(kSections); ++i)
        if (std::find(order.begin(), order.end(), i) == order.end())
            order.push_back(i);
    return order;
}

struct State {
    Page page;
    GtkWidget *entry = nullptr, *recents = nullptr, *results = nullptr, *headline = nullptr;
    GtkWidget *suggest = nullptr, *suggestBox = nullptr;   // the autocomplete dropdown under the entry
    bool suggestOn = false;                                  // typing: the dropdown follows searchSuggest
    bool showResults = false;                                // the last submit: results instead of Recent
    guint dismissTimer = 0;
    std::string section;
    bool libraryOnly = false;
    std::vector<std::string> filterWords;   // Filter: every word must be in a result's text (client-side)
    GtkWidget *filterRow = nullptr;
    bool narrow = false;
    int width = 1000;   // the page's width: how many cells fit a row decides each preview
    int signature() const;
};

std::string text(const State &st) {
    std::string t = gtk_editable_get_text(GTK_EDITABLE(st.entry));
    const size_t a = t.find_first_not_of(" \t"), b = t.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
}

// The rows of one section; with Library only: the library items, as their library copy.
std::vector<JsonObject *> rowsOf(JsonObject *sv, const char *id, bool lib)
{
    std::vector<JsonObject *> out;
    JsonArray *arr = jarr(sv, id);
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *r = jat(arr, i);
        if (!r)
            continue;
        if (!lib) {
            out.push_back(r);
            continue;
        }
        if (!jbool(r, "lib"))
            continue;
        JsonObject *l = jobj(r, "libRow");
        out.push_back(l ? l : r);
    }
    return out;
}

// The Filter box of the results: every word in the row's title, artist or detail text.
bool passes(const State &st, JsonObject *r)
{
    if (st.filterWords.empty())
        return true;
    const std::string hay = lower(jstr(r, "title") + " " + jstr(r, "name") + " " + jstr(r, "subtitle") + " " + jstr(r, "artist") + " " + jstr(r, "detail") + " " + jstr(r, "album"));
    for (const std::string &w : st.filterWords)
        if (hay.find(w) == std::string::npos)
            return false;
    return true;
}

bool canOpen(JsonObject *it)
{
    const std::string k = jstr(it, "kind");
    if (k == "artist" || k == "composer" || k == "album" || k == "work")
        return !jstr(it, "key").empty();
    if (k == "track")
        return !jstr(it, "albumKey").empty();
    if (k == "playlist" || k == "station")
        return !jstr(it, "oid").empty();
    if (k == "genre" || k == "tag" || k == "label")
        return !jstr(it, "title").empty();
    return k == "query";
}

void record(JsonObject *it)
{
    if (!jstr(it, "oid").empty())
        S().call("addRecentSearch", J{{"kind", jstr(it, "kind")}, {"oid", jstr(it, "oid")}});
}

// Opens a result where it lives; recorded as a recent search like Roon (record=false for entries
// that already are recents).
void openItem(JsonObject *it, bool rec)
{
    if (!canOpen(it) || jstr(it, "kind") == "query")
        return;
    if (rec)
        record(it);
    App &a = app();
    const std::string k = jstr(it, "kind");
    if (k == "artist" || k == "composer")
        a.openArtist(jstr(it, "key"));
    else if (k == "album")
        a.openAlbum(jstr(it, "key"));
    else if (k == "work")
        a.openWork(jstr(it, "key"));
    else if (k == "track")
        a.openAlbum(jstr(it, "albumKey"));
    else if (k == "playlist")
        a.openPlaylist(jstr(it, "oid"));
    else if (k == "genre")
        a.openGenre(jstr(it, "title"));
    else if (k == "tag") {
        if (!jstr(it, "key").empty())
            a.openTag(jstr(it, "key"));
        else
            a.go("tags");
    } else if (k == "station")
        S().call("activateRow", J(it));
    else if (k == "label" && findPage("label"))
        a.go("label", {{"name", jstr(it, "title")}, {"key", jstr(it, "key")}, {"oid", jstr(it, "oid")}});
}

void playTrack(JsonObject *it)
{
    record(it);
    S().call("trackAction", J{{"oid", jstr(it, "oid")}, {"action", "now"}});
}

// A row's image placeholder by kind.
const char *placeholderFor(const std::string &kind)
{
    return kind == "track" ? "audio-x-generic-symbolic" : kind == "work" ? "loom-composition-symbolic" : kind == "station" ? "loom-radio-symbolic"
         : kind == "playlist" ? "loom-playlist-symbolic" : "media-optical-cd-audio-symbolic";
}

// Cells per row at the page's width (page margins 24 each side, 12 between).
int fit(int width, int cell, int most)
{
    const int room = std::max(0, std::min(width, 1100) - 48 + 12);
    return std::clamp(room / (cell + 12), 1, most);
}

int State::signature() const
{
    return fit(width, 162, 20) * 1000000 + fit(width, 180, 20) * 10000 + fit(width, 292, 3) * 100 + fit(width, 332, 2);
}

GtkWidget *sectionBody(const Sec &s, const std::vector<JsonObject *> &rows, bool narrow)
{
    switch (s.style) {
    case Style::Circles:
    case Style::Covers: {
        const bool round = s.style == Style::Circles;
        GtkWidget *fb = cellsFlow();
        const std::string id = s.id;
        for (JsonObject *r : rows) {
            const std::string kind = jstr(r, "kind");
            CellOptions co{round, round ? 150 : 168, !round, round ? "artist" : kind == "playlist" ? "playlist" : kind == "station" ? "station" : "album"};
            if (g_sel && selectableKind(kind) && !jstr(r, "oid").empty()) {
                co.select = g_sel;
                co.selectRole = "oid";
                g_kinds[jstr(r, "oid")] = kind;
            }
            auto *cell = new AlbumCell(co);
            cell->set(r);
            if (kind == "station")
                cell->setLines(jstr(r, "subtitle"), jstr(r, "detail"));
            else if (kind == "playlist")
                cell->setLines(jstr(r, "subtitle"), {});
            cell->onOpen = [](JsonObject *o) { openItem(o, true); };
            cell->onPlay = [](JsonObject *o) {
                record(o);
                if (jstr(o, "kind") == "playlist")
                    S().call("playHome", J{{"kind", "playlist"}, {"oid", jstr(o, "oid")}, {"how", "now"}});
                else
                    S().call("activateRow", J(o));
            };
            flowAppend(fb, cell->widget());
        }
        return fb;
    }
    case Style::AlbumRows: {
        GtkWidget *fb = resultFlow(3, 280);
        for (JsonObject *r : rows) {
            ResultOpts o;
            o.art = 64;
            o.placeholder = placeholderFor("album");
            ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), jstr(r, "subtitle"), o);
            GtkWidget *meta = hbox(sp::s);
            gtk_box_append(GTK_BOX(meta), sourceBadges(jarr(r, "sources")));
            const std::string fmt = jstr(r, "format");
            if (!fmt.empty()) {
                GtkWidget *f = label(fmt, {"dim-label", "caption"});
                gtk_label_set_ellipsize(GTK_LABEL(f), PANGO_ELLIPSIZE_END);
                gtk_box_append(GTK_BOX(meta), f);
            }
            gtk_box_append(GTK_BOX(row.lines), meta);
            J copy(r);
            flowAdd(fb, pickable(row.root, r), [copy] { openItem(copy.obj(), true); });
        }
        return fb;
    }
    case Style::TrackRows: {
        GtkWidget *fb = resultFlow(narrow ? 1 : 3, 280);
        for (JsonObject *r : rows) {
            ResultOpts o;
            o.art = 48;
            o.menu = !jstr(r, "oid").empty();
            o.placeholder = placeholderFor("track");
            o.trackKey = jstr(r, "trackKey");
            std::string sub = jstr(r, "subtitle");
            const std::string album = jstr(r, "detail");
            if (!album.empty())
                sub += (sub.empty() ? "" : " · ") + album;
            ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), sub, o);
            gtk_box_append(GTK_BOX(row.trail), sourceBadges(jarr(r, "sources")));
            J copy(r);
            if (row.more) {
                GtkWidget *more = row.more;
                onClick(more, [more, copy] { trackMenuFor(more, copy.obj(), "search"); });
            }
            flowAdd(fb, pickable(row.root, r), [copy] { playTrack(copy.obj()); });
        }
        return fb;
    }
    case Style::Works: {
        GtkWidget *fb = resultFlow(2, 320);
        for (JsonObject *r : rows) {
            ResultOpts o;
            o.art = 64;
            o.placeholder = placeholderFor("work");
            ResultRow row = resultRow(jstr(r, "image"), jstr(r, "title"), {}, o);
            const std::string by = jstr(r, "subtitle");
            if (!by.empty()) {
                const std::string ck = jstr(r, "composerKey");
                GtkWidget *l = linkLabel("Composed by " + (ck.empty() ? esc(by) : "<a href=\"" + esc(href("artist", ck)) + "\">" + esc(by) + "</a>"), {"dim-label", "caption"});
                gtk_label_set_wrap(GTK_LABEL(l), FALSE);
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                gtk_box_append(GTK_BOX(row.lines), l);
            }
            J copy(r);
            flowAdd(fb, pickable(row.root, r), jstr(r, "key").empty() ? std::function<void()>() : [copy] { openItem(copy.obj(), true); });
        }
        return fb;
    }
    case Style::Chips: {
        GtkWidget *wrap = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), sp::s);
        for (JsonObject *r : rows) {
            const std::string kind = jstr(r, "kind");
            GtkWidget *b = gtk_button_new();
            addClasses(b, {"pill"});
            GtkWidget *in = hbox(sp::s);
            gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name(kind == "tag" ? "loom-tag-symbolic" : "view-grid-symbolic"));
            gtk_box_append(GTK_BOX(in), label(jstr(r, "title")));
            gtk_button_set_child(GTK_BUTTON(b), in);
            J copy(r);
            onClick(b, [copy] { openItem(copy.obj(), true); });
            adw_wrap_box_append(ADW_WRAP_BOX(wrap), b);
        }
        return wrap;
    }
    }
    return nullptr;
}

// DMS: one row of circles and covers, two of albums and compositions, three of tracks.
size_t previewCount(const Sec &s, const State &st)
{
    switch (s.style) {
    case Style::Circles: return size_t(std::max(2, fit(st.width, 162, 20)));
    case Style::Covers: return size_t(std::max(2, fit(st.width, 180, 20)));
    case Style::AlbumRows: return size_t(fit(st.width, 292, 3) * 2);
    case Style::TrackRows: return size_t(fit(st.width, 292, 3) * 3);
    case Style::Works: return size_t(fit(st.width, 332, 2) * 2);
    case Style::Chips: return 12;
    }
    return 6;
}

GtkWidget *topResult(JsonObject *top)
{
    const std::string kind = jstr(top, "kind");
    const bool round = kind == "artist" || kind == "composer";
    GtkWidget *card = hboxFocus(sp::l);
    addClasses(card, {"card", "top-result", "activatable"});
    gtk_widget_set_halign(card, GTK_ALIGN_START);
    GtkWidget *art = round ? avatar(jstr(top, "title"), jstr(top, "image"), 112) : cover(jstr(top, "image"), 112, CoverShape::Square, placeholderFor(kind));
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(card), art);
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(col), label("Top result", {"dim-label", "heading"}));
    GtkWidget *t = label(jstr(top, "title"), {"title-2"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 28);
    gtk_box_append(GTK_BOX(col), t);
    std::string kindText = jstr(top, "label");
    if (!round && !jstr(top, "subtitle").empty())
        kindText += (kindText.empty() ? "" : " · ") + jstr(top, "subtitle");
    if (!kindText.empty()) {
        GtkWidget *k = label(kindText, {"top-kind"});
        gtk_widget_set_halign(k, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(k), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(col), k);
    }
    gtk_box_append(GTK_BOX(card), col);
    J copy(top);
    if (canOpen(top))
        onActivate(card, [copy] { openItem(copy.obj(), true); });
    return card;
}

void render(const std::shared_ptr<State> &st);

GtkWidget *findSuggestList(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (g_strcmp0(gtk_widget_get_name(w), "suggest-list") == 0)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findSuggestList(c))
            return f;
    return nullptr;
}

void dismissSuggest(const std::shared_ptr<State> &st, bool clear = true)
{
    st->suggestOn = false;
    if (st->suggest && gtk_widget_get_visible(st->suggest))
        gtk_popover_popdown(GTK_POPOVER(st->suggest));
    if (clear)
        S().call("searchSuggestClear");
}

void submit(const std::shared_ptr<State> &st)
{
    const std::string t = text(*st);
    if (t.empty())
        return;
    st->showResults = true;
    dismissSuggest(st);
    JsonObject *sv = S().propObj("searchView");
    if (jstr(sv, "terms") != gtk_editable_get_text(GTK_EDITABLE(st->entry)) || jstr(sv, "state") == "error")
        S().call("search", J{{"terms", gtk_editable_get_text(GTK_EDITABLE(st->entry))}});
    S().call("addRecentSearch", J{{"kind", "query"}, {"title", t}});
}

// The dropdown: Roon's autocomplete rows (searchSuggest), ranked, then "See all results".
void renderSuggest(const std::shared_ptr<State> &st)
{
    const std::string t = text(*st);
    JsonObject *sg = S().propObj("searchSuggest");
    if (!st->suggestOn || t.empty() || !sg || jstr(sg, "terms") != gtk_editable_get_text(GTK_EDITABLE(st->entry))) {
        if (t.empty() || !st->suggestOn)
            if (st->suggest && gtk_widget_get_visible(st->suggest))
                gtk_popover_popdown(GTK_POPOVER(st->suggest));
        return;
    }
    clearChildren(st->suggestBox);
    const std::string state = jstr(sg, "state");
    if (state == "Timeout" || state == "Error") {
        GtkWidget *n = label(!jstr(sg, "notice").empty() ? jstr(sg, "notice")
                                                          : state == "Timeout" ? "Can't connect to Roon Search. Library results only." : "Can't connect to Roon Search.",
                             {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(n), TRUE);
        gtk_label_set_xalign(GTK_LABEL(n), 0.0f);
        setMargins(n, sp::s, sp::m, sp::s, sp::m);
        gtk_box_append(GTK_BOX(st->suggestBox), n);
    }
    JsonArray *rows = jarr(sg, "rows");
    GtkWidget *list = boxedList();   // runs each row's activate function
    gtk_widget_remove_css_class(list, "boxed-list");
    gtk_widget_add_css_class(list, "suggest-list");
    gtk_widget_set_name(list, "suggest-list");
    std::weak_ptr<State> weak = st;
    for (guint i = 0; i < std::min<guint>(jlen(rows), 10); ++i) {
        JsonObject *r = jat(rows, i);
        const std::string kind = jstr(r, "suggestKind");
        GtkWidget *row = gtk_list_box_row_new();
        gtk_widget_set_focus_on_click(row, FALSE);
        gtk_widget_set_name(row, ("suggest-" + std::to_string(i)).c_str());
        GtkWidget *box = hbox(sp::m);
        setMargins(box, sp::s, sp::m, sp::s, sp::m);
        if (kind == "text") {
            GtkWidget *ic = gtk_image_new_from_icon_name("system-search-symbolic");
            gtk_widget_add_css_class(ic, "dim-label");
            gtk_box_append(GTK_BOX(box), ic);
        } else if (kind == "artist" || kind == "composer") {
            gtk_box_append(GTK_BOX(box), avatar(jstr(r, "title"), jstr(r, "image"), 32));
        } else {
            gtk_box_append(GTK_BOX(box), cover(jstr(r, "image"), 32, CoverShape::Square, placeholderFor(kind == "track" ? "track" : kind == "work" ? "work" : kind == "playlist" ? "playlist" : "album")));
        }
        GtkWidget *col = vbox(0);
        gtk_widget_set_hexpand(col, TRUE);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        GtkWidget *tl = label(jstr(r, "title"));
        gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
        gtk_box_append(GTK_BOX(col), tl);
        if (!jstr(r, "subtitle").empty()) {
            GtkWidget *sl = label(jstr(r, "subtitle"), {"dim-label", "caption"});
            gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(sl), 1);
            gtk_box_append(GTK_BOX(col), sl);
        }
        gtk_box_append(GTK_BOX(box), col);
        if (kind != "text") {
            static const std::map<std::string, std::string> names = {{"artist", "Artist"}, {"album", "Album"}, {"track", "Track"}, {"work", "Composition"},
                                                                     {"tag", "Tag"}, {"playlist", "Playlist"}, {"genre", "Genre"}, {"composer", "Composer"}};
            auto it = names.find(kind);
            gtk_box_append(GTK_BOX(box), label(it == names.end() ? kind : it->second, {"dim-label", "caption"}, 1.0f));
        }
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        J copy(r);
        setRowActivate(row, [copy, weak, kind] {
            auto s = weak.lock();
            if (!s)
                return;
            JsonObject *o = copy.obj();
            if (kind == "text") {
                gtk_editable_set_text(GTK_EDITABLE(s->entry), jstr(o, "title").c_str());
                gtk_editable_set_position(GTK_EDITABLE(s->entry), -1);
                g_object_set_data_full(G_OBJECT(s->entry), "search-last", g_strdup(jstr(o, "title").c_str()), g_free);
                S().call("search", J{{"terms", jstr(o, "title")}});
                submit(s);
                render(s);
            } else {
                dismissSuggest(s);
                openItem(o, true);
            }
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_box_append(GTK_BOX(st->suggestBox), list);
    if (!jlen(rows) && !jbool(sg, "loading"))
        gtk_box_append(GTK_BOX(st->suggestBox), label("No results found", {"dim-label"}, 0.5f));
    else if (!jlen(rows))
        gtk_box_append(GTK_BOX(st->suggestBox), spinnerPage());
    GtkWidget *all = gtk_button_new_with_label("See all results");
    addClasses(all, {"flat"});
    gtk_widget_set_focus_on_click(all, FALSE);
    gtk_widget_set_name(all, "suggest-all");
    onClick(all, [weak] {
        if (auto s = weak.lock()) {
            S().call("search", J{{"terms", std::string(gtk_editable_get_text(GTK_EDITABLE(s->entry)))}});
            submit(s);
            render(s);
        }
    });
    gtk_box_append(GTK_BOX(st->suggestBox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(st->suggestBox), all);
    // never wider than the window (a phone is 412 px)
    gtk_widget_set_size_request(st->suggest, std::clamp(gtk_widget_get_width(GTK_WIDGET(app().win)) - 32, 280, 440), -1);
    if (!gtk_widget_get_visible(st->suggest))
        gtk_popover_popup(GTK_POPOVER(st->suggest));
}

void renderRecents(const std::shared_ptr<State> &st)
{
    clearChildren(st->recents);
    JsonArray *arr = S().propArr("recentSearches");
    if (!jlen(arr)) {
        gtk_box_append(GTK_BOX(st->recents), statusPage("system-search-symbolic", "Search your music", "Search your library and streaming services."));
        return;
    }
    GtkWidget *clear = gtk_button_new_with_label("Clear all");
    gtk_widget_add_css_class(clear, "flat");
    onClick(clear, [] { S().call("clearRecentSearches"); });
    gtk_box_append(GTK_BOX(st->recents), sectionHeader("Recent", clear));
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *r = jat(arr, i);
        const std::string kind = jstr(r, "kind");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        if (kind != "query") {
            std::string sub = jstr(r, "label");
            if (!jstr(r, "subtitle").empty())
                sub += (sub.empty() ? "" : " · ") + jstr(r, "subtitle");
            if (!sub.empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        }
        if (kind == "query") {
            GtkWidget *ic = gtk_image_new_from_icon_name("system-search-symbolic");
            gtk_widget_add_css_class(ic, "dim-label");
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), ic);
        } else if (kind == "artist" || kind == "composer") {
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(r, "title"), jstr(r, "image"), 40));
        } else {
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(r, "image"), 40, CoverShape::Square, placeholderFor(kind)));
        }
        const std::string id = jstr(r, "id");
        GtkWidget *x = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
        gtk_widget_set_valign(x, GTK_ALIGN_CENTER);
        onClick(x, [id] { S().call("removeRecentSearch", J{{"id", id}}); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), x);
        J copy(r);
        if (canOpen(r)) {
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            std::weak_ptr<State> weak = st;
            setRowActivate(row, [copy, weak] {
                JsonObject *o = copy.obj();
                if (jstr(o, "kind") == "query") {
                    if (auto s = weak.lock()) {
                        gtk_editable_set_text(GTK_EDITABLE(s->entry), jstr(o, "title").c_str());
                        gtk_editable_set_position(GTK_EDITABLE(s->entry), -1);
                        s->showResults = true;
                        S().call("search", J{{"terms", jstr(o, "title")}});
                        S().call("addRecentSearch", J{{"kind", "query"}, {"title", jstr(o, "title")}});
                        render(s);
                    }
                } else {
                    openItem(o, false);
                }
            });
        } else {
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        }
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_box_append(GTK_BOX(st->recents), list);
}

void renderResults(const std::shared_ptr<State> &st)
{
    clearChildren(st->results);
    const std::string t = text(*st);
    JsonObject *sv = S().propObj("searchView");
    const std::string state = jstr(sv, "state");
    const bool current = jstr(sv, "terms") == gtk_editable_get_text(GTK_EDITABLE(st->entry));
    const Sec *only = nullptr;
    for (const Sec &s : kSections)
        if (st->section == s.id)
            only = &s;

    JsonObject *topObj = jobj(sv, st->libraryOnly ? "libTop" : "top");
    const bool haveTop = topObj && !jstr(topObj, "title").empty();
    std::vector<std::vector<JsonObject *>> rows;
    bool any = haveTop && !only, anyUnfiltered = jobj(sv, "top") != nullptr && !jstr(jobj(sv, "top"), "title").empty();
    for (const Sec &s : kSections) {
        rows.push_back(rowsOf(sv, s.id, st->libraryOnly));
        rows.back().erase(std::remove_if(rows.back().begin(), rows.back().end(), [&](JsonObject *r) { return !passes(*st, r); }), rows.back().end());
        if (!rows.back().empty() && (!only || only == &s))
            any = true;
        if (jlen(jarr(sv, s.id)))
            anyUnfiltered = true;
    }
    if (only && rows[size_t(only - kSections)].empty())
        any = false;

    GtkWidget *head = label(only ? "All " + std::string(only->noun) + " search results for “" + t + "”" : "Search results for “" + t + "”", {"title-2"});
    gtk_label_set_wrap(GTK_LABEL(head), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(head), PANGO_WRAP_WORD_CHAR);
    gtk_box_append(GTK_BOX(st->results), head);

    if (state == "timeout") {
        GtkWidget *banner = adw_banner_new("Can’t connect to Roon Search. Library results only.");
        adw_banner_set_revealed(ADW_BANNER(banner), TRUE);
        gtk_box_append(GTK_BOX(st->results), banner);
    }
    if (haveTop && !only)
        gtk_box_append(GTK_BOX(st->results), topResult(topObj));
    if (jbool(sv, "isClassical"))
        gtk_widget_add_css_class(st->results, "classical-results");
    else
        gtk_widget_remove_css_class(st->results, "classical-results");
    for (size_t i : sectionOrder(sv)) {
        const Sec &s = kSections[i];
        if (only && only != &s)
            continue;
        const auto &all = rows[i];
        if (all.empty())
            continue;
        const size_t n = only ? all.size() : std::min(all.size(), previewCount(s, *st));
        std::vector<JsonObject *> shown(all.begin(), all.begin() + long(n));
        GtkWidget *sec = vbox(sp::m);
        if (!only) {
            GtkWidget *more = nullptr;
            if (all.size() > n) {
                more = gtk_button_new_with_label("More");
                addClasses(more, {"flat"});
                const std::string id = s.id;
                std::weak_ptr<State> weak = st;
                onClick(more, [id, weak] {
                    if (auto sp = weak.lock())
                        app().go("search", {{"terms", text(*sp)}, {"section", id}});
                });
            }
            gtk_box_append(GTK_BOX(sec), sectionHeader(s.title, more));
        }
        gtk_box_append(GTK_BOX(sec), sectionBody(s, shown, st->narrow));
        gtk_box_append(GTK_BOX(st->results), sec);
    }
    // nugs "Shows": the Venues / Songs tabs (component_nugs_carousel_tabs), a tile opens the venue's or the song's shows
    JsonArray *venues = jarr(sv, "nugsVenues"), *songs = jarr(sv, "nugsSongs");
    if (!only && (jlen(venues) || jlen(songs))) {
        any = true;
        GtkWidget *sec = vbox(sp::m);
        gtk_widget_set_name(sec, "search-shows");
        GtkWidget *more = gtk_button_new_with_label("More");
        addClasses(more, {"flat"});
        auto tab = std::make_shared<std::string>(jlen(venues) ? "venues" : "songs");
        const std::string terms = t;
        onClick(more, [terms, tab] { app().go("nugssearch", {{"terms", terms}, {"tab", *tab}}); });
        GtkWidget *tg = adw_toggle_group_new();
        gtk_widget_set_name(tg, "search-shows-tabs");
        for (const auto &[label_, name] : {std::pair{"Venues", "venues"}, std::pair{"Songs", "songs"}}) {
            AdwToggle *tt = adw_toggle_new();
            adw_toggle_set_label(tt, label_);
            adw_toggle_set_name(tt, name);
            adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), tt);
        }
        adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), tab->c_str());
        GtkWidget *head = hbox(sp::m);
        GtkWidget *ht = label("Shows", {"title-3"});
        gtk_box_append(GTK_BOX(head), ht);
        gtk_box_append(GTK_BOX(head), tg);
        gtk_box_append(GTK_BOX(head), spacer());
        gtk_box_append(GTK_BOX(head), more);
        gtk_box_append(GTK_BOX(sec), head);
        GtkWidget *wrap = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), sp::s);
        gtk_box_append(GTK_BOX(sec), wrap);
        J held{{"v", Jv(json_node_copy(json_object_get_member(sv, "nugsVenues") ? json_object_get_member(sv, "nugsVenues") : json_node_new(JSON_NODE_ARRAY)))},
               {"s", Jv(json_node_copy(json_object_get_member(sv, "nugsSongs") ? json_object_get_member(sv, "nugsSongs") : json_node_new(JSON_NODE_ARRAY)))}};
        auto fill = [wrap, tab, held] {
            clearChildren(wrap);
            const bool v = *tab == "venues";
            JsonArray *rows = jarr(held.obj(), v ? "v" : "s");
            for (guint i = 0; i < jlen(rows) && i < 24; ++i) {
                JsonObject *r = jat(rows, i);
                GtkWidget *b = gtk_button_new_with_label(jstr(r, "title").c_str());
                addClasses(b, {"pill"});
                const std::string id = jstr(r, "id").empty() ? jstr(r, "key") : jstr(r, "id"), title = jstr(r, "title");
                onClick(b, [v, id, title] {
                    if (v)
                        app().go("nugsvenue", {{"venue", id}, {"name", title}});
                    else
                        app().go("nugssong", {{"song", title}});
                });
                adw_wrap_box_append(ADW_WRAP_BOX(wrap), b);
            }
        };
        fill();
        on(tg, "notify::active-name", [tg, tab, fill] {
            *tab = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
            fill();
        });
        gtk_box_append(GTK_BOX(st->results), sec);
    }
    if (any)
        return;

    // Searching / nothing found / failed (Roon's own wording).
    const bool searching = state == "searching" || !current || state.empty();
    if (searching) {
        GtkWidget *box = vbox(sp::m);
        gtk_widget_set_margin_top(box, sp::xl);
        gtk_box_append(GTK_BOX(box), spinnerPage());
        gtk_box_append(GTK_BOX(box), label("Searching for “" + t + "”…", {"title-4", "dim-label"}, 0.5f));
        gtk_box_append(GTK_BOX(st->results), box);
    } else if (state == "error") {
        gtk_box_append(GTK_BOX(st->results), statusPage("dialog-error-symbolic", "There was a problem with your search", {}, "Try again",
                                                         [t] { S().call("search", J{{"terms", t}}); }));
    } else if (st->libraryOnly && anyUnfiltered) {
        std::weak_ptr<State> weak = st;
        gtk_box_append(GTK_BOX(st->results), statusPage("system-search-symbolic", "No search results match “" + t + "” in your library", {}, "Show all results", [weak] {
            if (auto sp = weak.lock()) {
                sp->libraryOnly = false;
                stateSetBool("search", "library-only", false);
                if (auto *tg = GTK_TOGGLE_BUTTON(g_object_get_data(G_OBJECT(sp->entry), "lib-toggle")))
                    gtk_toggle_button_set_active(tg, FALSE);
                render(sp);
            }
        }));
    } else {
        gtk_box_append(GTK_BOX(st->results), statusPage("system-search-symbolic", "No results found for “" + t + "”",
                                                         "Please make sure your words are spelled correctly, or use fewer or different keywords."));
    }
}

void render(const std::shared_ptr<State> &st)
{
    const bool typed = !text(*st).empty() && st->showResults;
    gtk_widget_set_visible(st->recents, !typed);
    gtk_widget_set_visible(st->results, typed);
    if (typed)
        renderResults(st);
    else
        renderRecents(st);
}

} // namespace

AdwNavigationPage *pageSearch(const NavArgs &args)
{
    listsStyle();
    auto st = std::make_shared<State>();
    st->page = makePage(args, "Search", {true, 1100});
    st->section = args.get("section");
    st->libraryOnly = stateBool("search", "library-only", false);
    Page &p = st->page;

    {
        auto *sel = new Selection;
        sel->kind = "album";
        sel->surface = "albums";
        sel->context = "grid";
        sel->allIds = [sel] {
            std::vector<std::string> v;
            for (const auto &[oid, k] : g_kinds)
                if (k == sel->kind)
                    v.push_back(oid);
            return v;
        };
        sel->beforeSelect = [sel](const std::string &id) {
            auto it = g_kinds.find(id);
            if (it == g_kinds.end() || it->second == sel->kind)
                return;
            sel->ids.clear();
            sel->kind = it->second;
            sel->surface = surfaceOf(it->second);
            sel->context = sel->kind == "track" ? "tracks" : "grid";
        };
        g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) {
            if (g_sel == d)
                g_sel = nullptr;
            delete static_cast<Selection *>(d);
        });
        g_sel = sel;
        g_kinds.clear();
        attachSelection(p, *sel, "Select results");
    }

    st->entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(st->entry), "Artists, albums, tracks, composers…");
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(st->entry), 250);
    gtk_widget_set_hexpand(st->entry, TRUE);
    gtk_widget_set_name(st->entry, "search-entry");
    // The autocomplete dropdown: not modal and never taking the focus, so typing carries on in the entry.
    st->suggest = gtk_popover_new();
    gtk_widget_set_parent(st->suggest, st->entry);
    gtk_popover_set_autohide(GTK_POPOVER(st->suggest), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(st->suggest), FALSE);
    gtk_popover_set_position(GTK_POPOVER(st->suggest), GTK_POS_BOTTOM);
    gtk_widget_set_can_focus(st->suggest, FALSE);
    gtk_widget_set_focusable(st->suggest, FALSE);
    gtk_widget_add_css_class(st->suggest, "suggest-popover");
    st->suggestBox = vbox(0);
    gtk_popover_set_child(GTK_POPOVER(st->suggest), st->suggestBox);
    {
        GtkWidget *sug = st->suggest;
        on(st->entry, "destroy", [sug] {
            if (gtk_widget_get_parent(sug))
                gtk_widget_unparent(sug);
        });
    }
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 520);
    adw_clamp_set_child(ADW_CLAMP(clamp), st->entry);
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(p.header), clamp);

    GtkWidget *lib = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(lib), "folder-music-symbolic");
    gtk_widget_set_tooltip_text(lib, "Library only");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(lib), st->libraryOnly);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), lib);
    g_object_set_data(G_OBJECT(st->entry), "lib-toggle", lib);
    gtk_widget_set_name(lib, "search-library-only");
    S().watch(lib, "services", [lib] {
        bool streaming = false;
        JsonArray *services = S().propArr("services");
        for (guint i = 0; i < jlen(services); ++i) {
            const std::string id = jstr(jat(services, i), "id");
            streaming = streaming || id == "tidal" || id == "qobuz" || id == "kkbox";
        }
        gtk_widget_set_visible(lib, streaming);
    });
    std::weak_ptr<State> weak = st;
    on(lib, "toggled", [lib, weak] {
        auto s = weak.lock();
        if (!s)
            return;
        s->libraryOnly = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(lib));
        stateSetBool("search", "library-only", s->libraryOnly);
        render(s);
    });

    // Filter: narrows the results shown (the Core's answer stays as it is)
    GtkWidget *filterBtn = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(filterBtn), "loom-filter-symbolic");
    gtk_widget_set_tooltip_text(filterBtn, "Filter results");
    gtk_widget_set_name(filterBtn, "search-filter-toggle");
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), filterBtn);
    st->filterRow = gtk_search_bar_new();
    GtkWidget *fe = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(fe), "Filter results");
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(fe), 250);
    gtk_widget_set_name(fe, "search-filter-entry");
    gtk_widget_set_hexpand(fe, TRUE);
    GtkWidget *fclamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(fclamp), 420);
    adw_clamp_set_child(ADW_CLAMP(fclamp), fe);
    gtk_search_bar_set_child(GTK_SEARCH_BAR(st->filterRow), fclamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(st->filterRow), GTK_EDITABLE(fe));
    g_object_bind_property(filterBtn, "active", st->filterRow, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    adw_toolbar_view_add_top_bar(p.toolbar, st->filterRow);
    auto applyFilter = [weak, fe] {
        auto s = weak.lock();
        if (!s)
            return;
        s->filterWords.clear();
        std::string cur;
        for (char c : lower(gtk_editable_get_text(GTK_EDITABLE(fe))) + " ") {
            if (c == ' ') {
                if (!cur.empty())
                    s->filterWords.push_back(cur);
                cur.clear();
            } else {
                cur += c;
            }
        }
        render(s);
    };
    on(fe, "search-changed", applyFilter);
    on(st->filterRow, "notify::search-mode-enabled", [st = st.get(), fe, applyFilter] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(st->filterRow)) && gtk_editable_get_text(GTK_EDITABLE(fe))[0])
            gtk_editable_set_text(GTK_EDITABLE(fe), "");
    });

    // A zero-height strip across the page tells how wide it is (its resize only fires on change).
    GtkWidget *probe = gtk_drawing_area_new();
    gtk_widget_set_valign(probe, GTK_ALIGN_START);
    gtk_widget_set_size_request(probe, -1, 1);
    gtk_widget_set_can_target(probe, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(p.overlay), probe);
    g_signal_connect_data(probe, "resize", cb(+[](GtkDrawingArea *, int w, int, gpointer ud) {
        auto st = static_cast<std::weak_ptr<State> *>(ud)->lock();
        if (!st || w <= 0 || w == st->width)
            return;
        const int before = st->signature();
        st->width = w;
        if (st->signature() != before)
            render(st);
    }), new std::weak_ptr<State>(st), +[](gpointer d, GClosure *) { delete static_cast<std::weak_ptr<State> *>(d); }, GConnectFlags(0));
    st->recents = vbox(sp::s);
    st->results = vbox(sp::xl);
    gtk_box_append(GTK_BOX(p.body), st->recents);
    gtk_box_append(GTK_BOX(p.body), st->results);
    // The window state keeps the page alive for as long as it exists.
    g_object_set_data_full(G_OBJECT(p.page), "search-state", new std::shared_ptr<State>(st), +[](gpointer d) { delete static_cast<std::shared_ptr<State> *>(d); });

    const std::string terms = args.get("terms");
    st->showResults = !terms.empty();
    gtk_editable_set_text(GTK_EDITABLE(st->entry), terms.c_str());

    // The field reports after 250 ms of quiet (Roon's autocomplete waits too).
    g_signal_connect_data(st->entry, "search-changed", cb(+[](GtkSearchEntry *entry, gpointer ud) {
        auto st = *static_cast<std::shared_ptr<State> *>(ud);
        const char *now = gtk_editable_get_text(GTK_EDITABLE(entry));
        const char *last = static_cast<const char *>(g_object_get_data(G_OBJECT(entry), "search-last"));
        if (!g_strcmp0(now, last))
            return;
        g_object_set_data_full(G_OBJECT(entry), "search-last", g_strdup(now), g_free);
        if (!st->section.empty())
            st->section.clear();   // editing a view-all page goes back to all results
        // Roon's flow: typing shows suggestions, Enter or "See all results" runs the search
        if (!*now) {
            st->showResults = false;
            dismissSuggest(st);
            S().call("search", J{{"terms", ""}});
            render(st);
            return;
        }
        st->suggestOn = true;
        S().call("searchSuggest", J{{"terms", std::string(now)}});
    }), new std::shared_ptr<State>(st), +[](gpointer d, GClosure *) { delete static_cast<std::shared_ptr<State> *>(d); }, GConnectFlags(0));
    g_object_set_data_full(G_OBJECT(st->entry), "search-last", g_strdup(terms.c_str()), g_free);
    on(st->entry, "activate", [weak] {
        auto s = weak.lock();
        if (!s)
            return;
        GtkWidget *list = s->suggest && gtk_widget_get_visible(s->suggest) ? findSuggestList(s->suggestBox) : nullptr;
        if (GtkListBoxRow *row = list ? gtk_list_box_get_selected_row(GTK_LIST_BOX(list)) : nullptr) {
            if (auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(row), "loom-activate")))
                (*fn)();
            return;
        }
        submit(s);
    });
    {
        GtkEventController *keys = gtk_event_controller_key_new();
        gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
        g_signal_connect_data(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType, gpointer ud) -> gboolean {
            auto s = static_cast<std::weak_ptr<State> *>(ud)->lock();
            if (!s || (key != GDK_KEY_Down && key != GDK_KEY_Up) || !s->suggest || !gtk_widget_get_visible(s->suggest))
                return FALSE;
            GtkWidget *list = findSuggestList(s->suggestBox);
            if (!list)
                return FALSE;
            gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_SINGLE);
            GtkListBoxRow *cur = gtk_list_box_get_selected_row(GTK_LIST_BOX(list));
            int i = cur ? gtk_list_box_row_get_index(cur) : -1;
            i += key == GDK_KEY_Down ? 1 : -1;
            GtkListBoxRow *next = i >= 0 ? gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), i) : nullptr;
            if (next)
                gtk_list_box_select_row(GTK_LIST_BOX(list), next);
            else if (i < 0)
                gtk_list_box_unselect_all(GTK_LIST_BOX(list));   // back up to the field: no highlight
            return TRUE;
        }), new std::weak_ptr<State>(st), +[](gpointer d, GClosure *) { delete static_cast<std::weak_ptr<State> *>(d); }, GConnectFlags(0));
        gtk_widget_add_controller(st->entry, keys);
    }
    on(st->entry, "stop-search", [weak] {
        if (auto s = weak.lock()) {
            dismissSuggest(s);
            s->showResults = false;
            gtk_editable_set_text(GTK_EDITABLE(s->entry), "");
            S().call("search", J{{"terms", ""}});
            render(s);
        }
    });

    S().watch(st->results, "searchView", [weak] {
        if (auto s = weak.lock())
            if (!text(*s).empty())
                render(s);
    }, false);
    S().watch(st->suggestBox, "searchSuggest", [weak] {
        if (auto s = weak.lock())
            renderSuggest(s);
    }, false);
    setStepAction(st->entry, [weak](const std::string &) {
        if (auto s = weak.lock())
            submit(s);
    });
    on(p.widget(), "hidden", [weak] {
        if (auto s = weak.lock())
            dismissSuggest(s);
    });
    S().watch(st->recents, "recentSearches", [weak] {
        if (auto s = weak.lock())
            if (text(*s).empty())
                render(s);
    }, false);
    p.onLayout(st->results, [weak](bool narrow) {
        if (auto s = weak.lock()) {
            s->narrow = narrow;
            render(s);
        }
    });

    p.onShowing([weak] {
        auto s = weak.lock();
        if (!s)
            return;
        S().call("loadRecentSearches");
        const std::string t = text(*s);
        JsonObject *sv = S().propObj("searchView");
        if (t.empty()) {
            if (!jstr(sv, "terms").empty())
                S().call("search", J{{"terms", ""}});
        } else if (s->showResults && (jstr(sv, "terms") != gtk_editable_get_text(GTK_EDITABLE(s->entry)) || jstr(sv, "state") == "error")) {
            S().call("search", J{{"terms", gtk_editable_get_text(GTK_EDITABLE(s->entry))}});
        }
        render(s);
        gtk_widget_grab_focus(s->entry);
    });
    return p.page;
}

} // namespace loom::gtk
