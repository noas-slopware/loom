// Artist and composer page (DMS ArtistPage.qml parity): 16:7 banner hero with the play split,
// heart, Listen Later and ⋯; Overview / Discography / Compositions tabs. Each section is rebuilt
// only when its own data changes, because the Core fills the page in over several seconds.
#include "browse.h"
#include "detail_more.h"
#include "lists.h"

#include "../menus.h"
#include "../selection.h"

#include <algorithm>
#include <map>
#include <optional>

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

std::string siteName(const std::string &url)
{
    static const std::pair<const char *, const char *> sites[] = {
        {"wikipedia.org", "Wikipedia"}, {"youtube.com", "YouTube"}, {"youtu.be", "YouTube"}, {"x.com", "X"}, {"twitter.com", "X"},
        {"instagram.com", "Instagram"}, {"facebook.com", "Facebook"}, {"tiktok.com", "TikTok"}, {"soundcloud.com", "SoundCloud"},
        {"bandcamp.com", "Bandcamp"}, {"nicovideo.jp", "niconico"}, {"spotify.com", "Spotify"}, {"apple.com", "Apple Music"},
        {"discogs.com", "Discogs"}, {"musicbrainz.org", "MusicBrainz"}, {"allmusic.com", "AllMusic"}, {"linktr.ee", "Linktree"},
        {"qobuz.com", "Qobuz"}, {"tidal.com", "TIDAL"}, {"pixiv.net", "pixiv"}, {"bsky.app", "Bluesky"},
    };
    GUri *u = g_uri_parse(url.c_str(), G_URI_FLAGS_NONE, nullptr);
    std::string host = u && g_uri_get_host(u) ? lower(g_uri_get_host(u)) : url;
    if (u)
        g_uri_unref(u);
    if (hasPrefix(host, "www."))
        host = host.substr(4);
    for (const auto &[d, n] : sites) {
        const std::string dom = d;
        if (host == dom || (host.size() > dom.size() && host.compare(host.size() - dom.size() - 1, dom.size() + 1, "." + dom) == 0))
            return n;
    }
    return host;
}

struct WorkSort {
    std::string text, value;
    bool asc;
};

struct State {
    Page p;
    std::string key, oid;   // oid: opened by the PerformerLite object (no PerformerId yet): the key is taken from the first answer
    bool asked = false, answered = false;
    std::string staleKey;   // the artist prop's key when the page asked: not the answer to an oid request
    bool built = false;
    bool askedMenu = false;
    bool narrow = false;
    std::string tracksWhich = "popular";
    bool tracksOpen = false;
    std::string libTab;
    std::map<std::string, bool> discoOpen;
    std::unique_ptr<Slots> heroSlots, overview, disco, works, info;   // info: the small-screen Info tab (DT-52)
    GtkWidget *heart = nullptr, *later = nullptr;
    GtkWidget *stack = nullptr, *compBox = nullptr, *libBtn = nullptr, *favBtn = nullptr, *filter = nullptr, *count = nullptr;
    OptionsButton *sortBtn = nullptr;
    GtkWidget *footer = nullptr;
    bool compAdded = false;
    std::unique_ptr<Selection> wsel;   // the compositions' selection (Merge compositions)
};
using StateP = std::shared_ptr<State>;

JsonObject *artistNow(const StateP &st)
{
    JsonObject *ar = S().propObj("artist");
    if (st->key.empty() && st->asked && ar && !jstr(ar, "name").empty() && (st->answered || jstr(ar, "key") != st->staleKey))
        st->key = jstr(ar, "key");   // the answer to openArtist {oid}: the prop's key is that PerformerId
    return ar && jstr(ar, "key") == st->key && !jstr(ar, "name").empty() ? ar : nullptr;
}

JsonObject *viewOf(JsonObject *ar) { return jobj(ar, "worksView"); }

std::vector<WorkSort> workSorts(JsonObject *ar)
{
    std::vector<WorkSort> out{{"Composition date", "CompositionDate", true}, {"Popularity", "Popularity", false}, {"Title", "Title", true}};
    JsonArray *cats = jarr(ar, "catalogSystems");
    for (guint i = 0; i < jlen(cats); ++i)
        out.push_back({jstrAt(cats, i) + " number", "CatalogNumber:" + jstrAt(cats, i), true});
    return out;
}

struct WorkSortNow {
    WorkSort sort;
    bool asc;
};
WorkSortNow currentSort(JsonObject *ar)
{
    JsonObject *v = viewOf(ar);
    const auto sorts = workSorts(ar);
    const std::string ordering = jstr(v, "ordering");
    const std::string value = ordering == "CatalogNumber" ? "CatalogNumber:" + jstr(v, "catalog") : ordering.empty() ? "Popularity" : ordering;
    WorkSort cur = sorts[1];
    for (const auto &s : sorts)
        if (s.value == value)
            cur = s;
    JsonNode *a = jmember(v, "ascending");
    return {cur, a ? jbool(a) : cur.asc};
}

void changeWorks(JsonObject *ar, const ViewDelta &delta) { S().call("artistWorksView", mergedView(viewOf(ar), delta)); }

// --- hero -------------------------------------------------------------------------------------
void syncHeart(const StateP &st)
{
    JsonObject *ar = artistNow(st);
    if (!ar)
        return;
    bool fav = false, later = false;
    JsonObject *tm = S().propObj("trackMenu");
    const bool menuIsOurs = tm && jstr(tm, "kind") == "artist" && jstr(tm, "artistName") == jstr(ar, "name");
    if (menuIsOurs) {
        fav = jbool(tm, "favorite");
        later = jbool(tm, "listenLater");
    }
    if (jhas(ar, "favorite"))
        fav = jbool(ar, "favorite");
    if (st->heart)
        heartSet(st->heart, fav);
    if (st->later) {
        gtk_widget_set_sensitive(st->later, !later);
        gtk_widget_set_tooltip_text(st->later, later ? "In Listen Later" : "Add to Listen Later");
    }
}

GtkWidget *buildHero(const StateP &st, JsonObject *ar, bool narrow)
{
    const std::string name = jstr(ar, "name");
    HeroSpec h;
    h.name = name;
    h.native = jstr(ar, "nativeName") != name ? jstr(ar, "nativeName") : std::string();   // DT-49: only when it differs from the name
    const std::string from = jstr(ar, "from"), country = jstr(ar, "country");
    h.meta = from;
    if (!country.empty() && from.find(country) == std::string::npos)
        h.meta += (h.meta.empty() ? "" : " · ") + country;
    h.banner = jstr(ar, "banner");
    h.avatarName = name;
    h.avatarImage = !jstr(ar, "image").empty() ? jstr(ar, "image") : jstr(ar, "avatar");
    const std::string img = h.avatarImage;
    const std::string performerId = jstr(ar, "roonPerformerId");
    h.buttons = [st, name, img, performerId](bool onImage) {
        GtkWidget *buttons = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(buttons), 8);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(buttons), 8);
        adw_wrap_box_append(ADW_WRAP_BOX(buttons), playSplit("artist", [](const std::string &how) { S().call("playArtist", J{{"how", how}}); }));
        GtkWidget *heart = heartButton(false, [](bool on) {
            S().call("itemAction", J{{"kind", "artist"}, {"oid", ""}, {"action", on ? "favorite" : "unfavorite"}, {"args", J()}});
        });
        gtk_widget_remove_css_class(heart, "flat");
        GtkWidget *later = onImage ? iconButton("alarm-symbolic", "Add to Listen Later", {"circular", "osd"}) : iconButton("alarm-symbolic", "Add to Listen Later", {"circular"});
        if (onImage)
            gtk_widget_add_css_class(heart, "osd");
        onClick(later, [] { S().call("itemAction", J{{"kind", "artist"}, {"oid", ""}, {"action", "listenLater"}, {"args", J()}}); });
        GtkWidget *more = onImage ? iconButton("view-more-symbolic", "More", {"circular", "osd"}) : iconButton("view-more-symbolic", "More", {"circular"});
        J hint{{"title", name}, {"image", img}, {"round", true}, {"context", "artistPage"}};
        onClick(more, [more, hint] { openItemMenu(more, "artist", "", hint); });
        for (GtkWidget *w : {heart, later, more})
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), w);
        // DT-50: "Improve this photo" ("Add a photo" without one) and the photo credit, both Roon's artdirector page
        if (!performerId.empty()) {
            const std::string url = "https://go.roonlabs.com/Roon/artdirector-artist/" + performerId;
            GtkWidget *improve = gtk_button_new_with_label(img.empty() ? "Add a photo" : "Improve this photo");
            addClasses(improve, onImage ? std::initializer_list<const char *>{"pill", "osd"} : std::initializer_list<const char *>{"pill"});
            gtk_widget_set_name(improve, "artist-improve-photo");
            onClick(improve, [url] { app().openUri(url); });
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), improve);
            GtkWidget *credit = iconButton("help-about-symbolic", "Photo credit", onImage ? std::initializer_list<const char *>{"circular", "osd"} : std::initializer_list<const char *>{"circular", "flat"});
            gtk_widget_set_name(credit, "artist-photo-credit");
            onClick(credit, [url] { app().openUri(url); });
            adw_wrap_box_append(ADW_WRAP_BOX(buttons), credit);
        }
        st->heart = heart;
        st->later = later;
        g_object_add_weak_pointer(G_OBJECT(heart), reinterpret_cast<gpointer *>(&st->heart));
        g_object_add_weak_pointer(G_OBJECT(later), reinterpret_cast<gpointer *>(&st->later));
        return buttons;
    };
    GtkWidget *w = heroBanner(h, narrow);
    syncHeart(st);
    return w;
}

// --- overview sections --------------------------------------------------------------------------
GtkWidget *fact(const std::string &name, GtkWidget *value)
{
    GtkWidget *b = vbox(2);
    gtk_box_append(GTK_BOX(b), label(name, {"dim-label", "caption-heading"}));
    gtk_box_append(GTK_BOX(b), value);
    return b;
}

GtkWidget *factText(const std::string &name, const std::string &text)
{
    GtkWidget *l = label(text);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 36);
    return fact(name, l);
}

GtkWidget *buildFacts(JsonObject *ar)
{
    GtkWidget *wrap = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wrap), 32);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(wrap), 12);
    bool any = false;
    auto add = [&](GtkWidget *w) {
        adw_wrap_box_append(ADW_WRAP_BOX(wrap), w);
        any = true;
    };
    // DT-54: Roon's " (aged N)" (artist.agedText, floor of the years between the dates) goes after the death, else after the birth
    const std::string aged = jstr(ar, "agedText");
    std::string born = jstr(ar, "born");
    if (!jstr(ar, "from").empty())
        born += (born.empty() ? "" : " · ") + jstr(ar, "from");
    if (!born.empty())
        add(factText(jbool(ar, "isGroup") ? "Formed" : "Born", born + (jstr(ar, "died").empty() ? aged : "")));
    std::string died = jstr(ar, "died");
    if (!aged.empty() && !died.empty()) {
        const size_t k = died.find(" (aged");
        if (k != std::string::npos)
            died.erase(k);   // the calendar-count one the Core text already carries
        died += aged;
    }
    if (!jstr(ar, "diedPlace").empty())
        died += (died.empty() ? "" : " · ") + jstr(ar, "diedPlace");
    if (!died.empty())
        add(factText(jbool(ar, "isGroup") ? "Disbanded" : "Died", died));
    if (!jstr(ar, "aka").empty())
        add(factText("Also known as", jstr(ar, "aka")));
    if (JsonArray *mem = jarr(ar, "memberOf"); jlen(mem)) {
        GtkWidget *l = linkLabel(peopleMarkup(mem), {"credit-line"});
        gtk_label_set_max_width_chars(GTK_LABEL(l), 40);
        add(fact("Member of", l));
    }
    JsonArray *links = jarr(ar, "links");
    GtkWidget *web = nullptr;
    if (jlen(links)) {
        GtkWidget *chips = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), 6);
        for (guint i = 0; i < jlen(links); ++i) {
            const std::string url = jstrAt(links, i);
            if (url.empty())
                continue;
            GtkWidget *b = gtk_button_new_with_label(siteName(url).c_str());
            gtk_widget_add_css_class(b, "chip-genre");
            gtk_widget_set_tooltip_text(b, url.c_str());
            onClick(b, [url] { app().openUri(url); });
            adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
        }
        web = fact("Around the web", chips);
    }
    if (!any && !web)
        return nullptr;
    GtkWidget *box = vbox(12);
    if (any)
        gtk_box_append(GTK_BOX(box), wrap);
    if (web)
        gtk_box_append(GTK_BOX(box), web);
    return box;
}

GtkWidget *buildTracks(const StateP &st, JsonObject *ar, const std::function<void()> &redo)
{
    JsonArray *popular = jarr(ar, "popularTracks"), *library = jarr(ar, "libraryTracks");
    if (jlen(popular) + jlen(library) == 0)
        return nullptr;
    const bool both = jlen(popular) > 0 && jlen(library) > 0;
    std::string which = st->tracksWhich;
    if (which == "popular" && jlen(popular) == 0)
        which = "library";
    if (which == "library" && jlen(library) == 0)
        which = "popular";
    JsonArray *rows = which == "popular" ? popular : library;
    GtkWidget *box = vbox(12);
    GtkWidget *head = hbox(12);
    gtk_box_append(GTK_BOX(head), label(both ? "Tracks" : "Tracks in my library", {"title-4"}));
    if (both)
        gtk_box_append(GTK_BOX(head), segmented({{"popular", "Popular"}, {"library", "My library"}}, which, [st, redo](const std::string &v) {
            st->tracksWhich = v;
            redo();
        }));
    gtk_box_append(GTK_BOX(head), spacer());
    {
        // component_artist_toptracks: "Popular tracks by" / "Top tracks in my library by" + the name
        const std::string name = jstr(ar, "name");
        const bool pop = which != "library";
        GtkWidget *more = gtk_button_new_with_label("View all");
        gtk_widget_add_css_class(more, "flat");
        gtk_widget_set_name(more, "artist-tracks-viewall");
        onClick(more, [name, pop] {
            app().go("viewall", {{"prop", "artist"}, {"field", pop ? "popularTracks" : "libraryTracks"}, {"kind", "tracks"},
                                 {"title", (pop ? "Popular tracks by " : "Top tracks in my library by ") + name}});
        });
        gtk_box_append(GTK_BOX(head), more);
    }
    gtk_box_append(GTK_BOX(box), head);
    GtkWidget *list = boxedList();
    const guint shown = st->tracksOpen ? jlen(rows) : std::min<guint>(jlen(rows), 5);
    for (guint i = 0; i < shown; ++i) {
        JsonObject *t = jat(rows, i);
        TrackRowOptions o;
        o.showCover = true;
        const std::string album = !jstr(t, "albumTitle").empty() ? jstr(t, "albumTitle") : jstr(t, "detail");
        o.subtitle = album.empty() ? std::string() : "on " + album;
        const std::string oid = jstr(t, "oid");
        o.activate = [oid] { S().call("trackAction", J{{"oid", oid}, {"action", "now"}}); };
        o.menuHint = J{{"albumKey", jstr(t, "albumKey")}};
        gtk_list_box_append(GTK_LIST_BOX(list), trackRow(t, o));
    }
    gtk_box_append(GTK_BOX(box), list);
    if (jlen(rows) > 5) {
        GtkWidget *b = gtk_button_new_with_label(st->tracksOpen ? "Show less" : "Show more");
        addClasses(b, {"flat"});
        gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
        onClick(b, [st, redo] {
            st->tracksOpen = !st->tracksOpen;
            redo();
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    return box;
}

// DT-56: "Sort by" of Overview's library albums (settings.artist_library_albums_sort and its flip), remembered between runs.
std::string libSortNow()
{
    gchar *v = g_key_file_get_string(app().state, "artist", "libSort", nullptr);
    const std::string s = v ? v : "";
    g_free(v);
    return s == "Release date" || s == "Title" ? s : "Popularity";
}

bool libAscNow()
{
    const std::string sort = libSortNow();
    GError *err = nullptr;
    const bool v = g_key_file_get_boolean(app().state, "artist", "libAsc", &err);
    if (err) {
        g_error_free(err);
        return sort != "Popularity";   // Roon's default direction: Popularity descending, the others ascending
    }
    return v;
}

// The album's release date as a sortable number: "28 October 2020", "October 2020", "2020-10-28" or "2020".
gint64 libDateOf(JsonObject *a)
{
    std::string d;
    for (const char *k : {"originalReleaseDate", "releaseDate", "date", "year"})
        if (d.empty())
            d = jstr(a, k);
    if (d.empty())
        return 0;
    static const char *months[] = {"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
    int year = 0, month = 1, day = 1;
    std::string word;
    std::vector<int> nums;
    for (size_t i = 0; i <= d.size(); ++i) {
        const char c = i < d.size() ? d[i] : ' ';
        if (g_ascii_isalpha(c)) {
            word += char(g_ascii_tolower(c));
        } else if (g_ascii_isdigit(c)) {
            size_t j = i;
            int v = 0;
            while (j < d.size() && g_ascii_isdigit(d[j]))
                v = v * 10 + (d[j++] - '0');
            nums.push_back(v);
            i = j - 1;
        } else if (!word.empty()) {
            for (int m = 0; m < 12; ++m)
                if (word.rfind(months[m], 0) == 0)
                    month = m + 1;
            word.clear();
        }
    }
    for (int v : nums) {
        if (v > 31)
            year = v;
    }
    if (nums.size() >= 3 && nums[0] > 31) {   // 2020-10-28
        year = nums[0];
        month = nums[1];
        day = nums[2];
    } else if (!nums.empty() && nums[0] <= 31) {
        day = nums[0];
    }
    return year ? gint64(year) * 10000 + month * 100 + day : 0;
}

GtkWidget *buildLibrary(const StateP &st, JsonObject *ar)
{
    JsonArray *groups = jarr(ar, "libraryGroups");
    JsonArray *main = nullptr;
    struct Tab {
        std::string title;
        std::vector<JsonObject *> albums;
    };
    std::vector<Tab> tabs;
    for (guint g = 0; g < jlen(groups); ++g) {
        JsonObject *grp = jat(groups, g);
        if (jstr(grp, "type") == "MainAlbums") {
            main = jarr(grp, "albums");
            continue;
        }
        const std::string title = jstr(grp, "type") == "WithCollaboratorAlbums" ? "Appearances" : jstr(grp, "title");
        auto it = std::find_if(tabs.begin(), tabs.end(), [&](const Tab &t) { return t.title == title; });
        if (it == tabs.end()) {
            tabs.push_back({title, {}});
            it = tabs.end() - 1;
        }
        JsonArray *albums = jarr(grp, "albums");
        for (guint i = 0; i < jlen(albums); ++i)
            it->albums.push_back(jat(albums, i));
    }
    const std::vector<std::string> order{"Singles & EPs", "Appearances", "Compilations"};
    auto rank = [&](const std::string &t) {
        auto f = std::find(order.begin(), order.end(), t);
        return f == order.end() ? 99 : int(f - order.begin());
    };
    std::stable_sort(tabs.begin(), tabs.end(), [&](const Tab &a, const Tab &b) { return rank(a.title) < rank(b.title); });

    GtkWidget *box = vbox(24);
    if (jlen(main)) {
        // Roon's header-less grid with its "Sort by" drop-down (Popularity / Release date / Title) and a direction toggle
        const std::string sort = libSortNow();
        const bool asc = libAscNow();
        std::vector<JsonObject *> rows;
        for (guint i = 0; i < jlen(main); ++i)
            rows.push_back(jat(main, i));
        if (sort == "Release date")
            std::stable_sort(rows.begin(), rows.end(), [](JsonObject *x, JsonObject *y) { return libDateOf(x) < libDateOf(y); });
        else if (sort == "Title")
            std::stable_sort(rows.begin(), rows.end(), [](JsonObject *x, JsonObject *y) { return g_utf8_collate(jstr(x, "title").c_str(), jstr(y, "title").c_str()) < 0; });
        if (asc == (sort == "Popularity"))
            std::reverse(rows.begin(), rows.end());
        Shelf s = shelf("Albums in my library");
        CellOptions co;
        co.playable = true;
        for (JsonObject *r : rows)
            s.add(albumCell(r, co));
        OptionsButton *ob = optionsButton("Sort albums in my library");
        gtk_widget_set_name(ob->widget, "artist-lib-sort");
        std::vector<OptionItem> items;
        for (const char *t : {"Popularity", "Release date", "Title"})
            items.push_back({t, t, sort == t, sort == t ? (asc ? 1 : 0) : -1});
        ob->set("Sort by " + lower(sort), {{"sort", "SORT BY", items}});
        ob->onChosen = [st](const std::string &, const std::string &value) {
            if (value == libSortNow()) {
                g_key_file_set_boolean(app().state, "artist", "libAsc", !libAscNow());
            } else {
                g_key_file_set_string(app().state, "artist", "libSort", value.c_str());
                g_key_file_remove_key(app().state, "artist", "libAsc", nullptr);
            }
            app().saveState();
            st->overview->refresh();
        };
        shelfHeaderInsert(s, ob->widget);
        gtk_box_append(GTK_BOX(box), s.root);
    }
    if (!tabs.empty()) {
        Shelf s = shelf(jlen(main) ? "More from my library" : "From my library");
        GtkWidget *pages = gtk_stack_new();
        gtk_stack_set_hhomogeneous(GTK_STACK(pages), FALSE);
        gtk_stack_set_vhomogeneous(GTK_STACK(pages), FALSE);
        gtk_widget_set_valign(pages, GTK_ALIGN_START);
        std::vector<std::pair<std::string, std::string>> opts;
        CellOptions co;
        co.playable = true;
        for (const Tab &t : tabs) {
            GtkWidget *row = hbox(18);
            for (JsonObject *a : t.albums)
                gtk_box_append(GTK_BOX(row), albumCell(a, co));
            gtk_stack_add_named(GTK_STACK(pages), row, t.title.c_str());
            opts.emplace_back(t.title, t.title);
        }
        std::string cur = st->libTab;
        if (std::none_of(tabs.begin(), tabs.end(), [&](const Tab &t) { return t.title == cur; }))
            cur = tabs.front().title;
        gtk_stack_set_visible_child_name(GTK_STACK(pages), cur.c_str());
        gtk_box_append(GTK_BOX(s.row), pages);
        if (tabs.size() > 1)
            shelfHeaderInsert(s, segmented(opts, cur, [st, pages](const std::string &v) {
                st->libTab = v;
                gtk_stack_set_visible_child_name(GTK_STACK(pages), v.c_str());
            }));
        gtk_box_append(GTK_BOX(box), s.root);
    }
    if (!jlen(main) && tabs.empty())
        return nullptr;
    return box;
}

GtkWidget *buildLibraryWorks(JsonObject *ar)
{
    JsonArray *works = jarr(ar, "libraryWorks");
    if (jlen(works) == 0)
        return nullptr;
    GtkWidget *box = vbox(12);
    gtk_box_append(GTK_BOX(box), label("Compositions in your library", {"title-4"}));
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(fb), FALSE);
    for (guint i = 0; i < jlen(works); ++i) {
        GtkWidget *c = workCard(jat(works, i), false);
        gtk_widget_set_hexpand(c, TRUE);
        flowAppend(fb, c);
    }
    gtk_box_append(GTK_BOX(box), fb);
    return box;
}

GtkWidget *buildForms(JsonObject *ar)
{
    JsonArray *forms = jarr(ar, "worksByForm");
    if (jlen(forms) == 0)
        return nullptr;
    GtkWidget *box = vbox(24);
    for (guint i = 0; i < jlen(forms); ++i) {
        JsonObject *f = jat(forms, i);
        const std::string form = jstr(f, "form").empty() ? "composition" : jstr(f, "form");
        if (GtkWidget *s = worksShelf("Notable " + pluralForm(form), jarr(f, "works")))
            gtk_box_append(GTK_BOX(box), s);
    }
    return box;
}

// --- tabs -------------------------------------------------------------------------------------
GtkWidget *buildDisco(const StateP &st, JsonObject *ar, const std::function<void()> &redo)
{
    if (!jhas(ar, "discography"))
        return statusPage("media-optical-cd-audio-symbolic", "Loading the discography…");
    JsonArray *groups = jarr(ar, "discography");
    if (jlen(groups) == 0)
        return statusPage("media-optical-cd-audio-symbolic", "Roon has no discography for this artist.");
    GtkWidget *box = vbox(24);
    for (guint g = 0; g < jlen(groups); ++g) {
        JsonObject *grp = jat(groups, g);
        JsonArray *albums = jarr(grp, "albums");
        const std::string title = jstr(grp, "title");
        GtkWidget *sec = vbox(12);
        gtk_box_append(GTK_BOX(sec), label(title + " · " + std::to_string(jlen(albums)), {"title-4"}));
        const bool open = st->discoOpen[title];
        const guint shown = open ? jlen(albums) : std::min<guint>(jlen(albums), 10);
        std::vector<JsonObject *> rows;
        for (guint i = 0; i < shown; ++i)
            rows.push_back(jat(albums, i));
        gtk_box_append(GTK_BOX(sec), albumFlow(rows, st->narrow ? 150 : 168));
        if (!jstr(grp, "viewAllTitle").empty()) {
            GtkWidget *va = gtk_button_new_with_label("View all");
            addClasses(va, {"flat"});
            gtk_widget_set_halign(va, GTK_ALIGN_START);
            gtk_widget_set_name(va, ("disco-viewall-" + std::to_string(g)).c_str());
            const std::string field = "discography." + std::to_string(g) + ".albums", t = jstr(grp, "viewAllTitle");
            onClick(va, [field, t] { app().go("viewall", {{"prop", "artist"}, {"field", field}, {"kind", "albums"}, {"title", t}}); });
            gtk_box_append(GTK_BOX(sec), va);
        }
        if (jlen(albums) > 10) {
            GtkWidget *b = gtk_button_new_with_label(open ? "Show less" : "Show more");
            gtk_widget_add_css_class(b, "flat");
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
            onClick(b, [st, title, redo] {
                st->discoOpen[title] = !st->discoOpen[title];
                redo();
            });
            gtk_box_append(GTK_BOX(sec), b);
        }
        gtk_box_append(GTK_BOX(box), sec);
    }
    return box;
}

void syncWorks(const StateP &st, JsonObject *ar)
{
    if (!st->compAdded)
        return;
    JsonObject *v = viewOf(ar);
    toggleButtonSet(st->libBtn, jbool(v, "library"));
    toggleButtonSet(st->favBtn, jbool(v, "favorites"));
    filterEntrySet(st->filter, jstr(v, "text"));
    const gint64 total = jint(ar, "worksTotal", 0);
    gtk_label_set_text(GTK_LABEL(st->count), total > 0 ? (fmtThousands(total) + (total == 1 ? " composition" : " compositions")).c_str() : "");
    const WorkSortNow cur = currentSort(ar);
    OptionSection sec{"sort", "SORT BY", {}};
    for (const WorkSort &s : workSorts(ar))
        sec.items.push_back({s.text, s.value, s.value == cur.sort.value, s.value == cur.sort.value ? (cur.asc ? 1 : 0) : -1});
    st->sortBtn->set("By " + lower(cur.sort.text), {sec});
}

void buildCompositionsTab(const StateP &st)
{
    GtkWidget *box = vbox(12);
    GtkWidget *bar = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(bar), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(bar), 8);
    st->libBtn = toggleButton("folder-music-symbolic", "Library", "Only compositions in my library", [st](bool on) {
        if (JsonObject *ar = artistNow(st))
            changeWorks(ar, {{"library", Jv(on)}});
    });
    st->favBtn = toggleButton("loom-heart-symbolic", "", "Only favourites", [st](bool on) {
        if (JsonObject *ar = artistNow(st))
            changeWorks(ar, {{"favorites", Jv(on)}});
    });
    st->count = label("", {"dim-label"});
    gtk_widget_set_valign(st->count, GTK_ALIGN_CENTER);
    st->filter = filterEntry("Filter", [st](const std::string &t) {
        if (JsonObject *ar = artistNow(st))
            changeWorks(ar, {{"text", Jv(t)}});
    });
    st->sortBtn = optionsButton("Sort compositions");
    st->sortBtn->onChosen = [st](const std::string &, const std::string &value) {
        JsonObject *ar = artistNow(st);
        if (!ar)
            return;
        const WorkSortNow cur = currentSort(ar);
        if (value == cur.sort.value)
            changeWorks(ar, {{"ascending", Jv(!cur.asc)}});
        else if (hasPrefix(value, "CatalogNumber:"))
            changeWorks(ar, {{"ordering", Jv("CatalogNumber")}, {"catalog", Jv(value.substr(14))}, {"ascending", std::nullopt}});
        else
            changeWorks(ar, {{"ordering", Jv(value)}, {"catalog", std::nullopt}, {"ascending", std::nullopt}});
    };
    for (GtkWidget *w : {st->libBtn, st->favBtn, st->count, st->filter, st->sortBtn->widget})
        adw_wrap_box_append(ADW_WRAP_BOX(bar), w);
    adw_wrap_box_append(ADW_WRAP_BOX(bar), focusToggle(focusOpen("works"), 0, [st](bool on) {
        focusOpen("works") = on;
        st->works->refresh();
    }));
    gtk_box_append(GTK_BOX(box), bar);
    GtkWidget *listBox = vbox(0);
    gtk_box_append(GTK_BOX(box), listBox);
    st->works = std::make_unique<Slots>(listBox);
    st->works->add([st] { return sigOf(artistNow(st), {"worksFocus", "worksView"}) + (focusOpen("works") ? "o" : "c"); }, [st]() -> GtkWidget * {
        JsonObject *ar = artistNow(st);
        if (!ar || !focusOpen("works"))
            return nullptr;
        return detailFocusPanel(jarr(ar, "worksFocus"), viewOf(ar), [st](const Jv &focus, const Jv &modes) {
            if (JsonObject *ar = artistNow(st))
                changeWorks(ar, {{"focus", focus}, {"modes", modes}});
        });
    });
    st->works->add([st] { return sigOf(artistNow(st), {"works", "worksTotal", "worksLoading"}); }, [st]() -> GtkWidget * {
        JsonObject *ar = artistNow(st);
        JsonArray *works = jarr(ar, "works");
        const bool loading = jbool(ar, "worksLoading");
        if (jlen(works) == 0)
            return loading || !jhas(ar, "worksTotal") ? spinnerPage() : statusPage("loom-composition-symbolic", "No compositions match.");
        GtkWidget *col = vbox(6);
        for (guint i = 0; i < jlen(works); ++i)
            gtk_box_append(GTK_BOX(col), st->wsel ? withSelectionCheck(*st->wsel, jstr(jat(works, i), "oid"), workCard(jat(works, i), true)) : workCard(jat(works, i), true));
        if (loading) {
            GtkWidget *sp = adw_spinner_new();
            gtk_widget_set_size_request(sp, 24, 24);
            setMargins(sp, 12);
            gtk_box_append(GTK_BOX(col), sp);
        }
        return col;
    });
    st->compBox = box;
    st->compAdded = true;
}

void update(const StateP &st)
{
    JsonObject *ar = artistNow(st);
    if (!ar)
        return;
    if (!st->built) {
        st->built = true;
        GtkWidget *holder = GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "holder"));
        GtkWidget *loading = GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "loading"));
        gtk_widget_set_visible(loading, FALSE);
        gtk_widget_set_visible(holder, TRUE);
        st->heroSlots = std::make_unique<Slots>(holder);
        st->heroSlots->add([st] { return sigOf(artistNow(st), {"name", "nativeName", "image", "banner", "avatar", "from", "country"}) + (st->narrow ? "n" : "w"); },
                           [st]() -> GtkWidget * { return buildHero(st, artistNow(st), st->narrow); });
        st->stack = adw_view_stack_new();
        adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(st->stack), FALSE);
        GtkWidget *sw = adw_inline_view_switcher_new();
        adw_inline_view_switcher_set_stack(ADW_INLINE_VIEW_SWITCHER(sw), ADW_VIEW_STACK(st->stack));
        gtk_widget_set_halign(sw, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(holder), sw);
        gtk_box_append(GTK_BOX(holder), st->stack);

        GtkWidget *ov = vbox(24);
        GtkWidget *dg = vbox(0);
        adw_view_stack_add_titled(ADW_VIEW_STACK(st->stack), ov, "overview", "Overview");
        st->overview = std::make_unique<Slots>(ov);
        st->disco = std::make_unique<Slots>(dg);
        // DT-52: on small screens the bio, facts, genres, tags and links move from Overview to an "Info" tab
        GtkWidget *infoBox = vbox(24);
        gtk_widget_set_name(infoBox, "artist-info");
        AdwViewStackPage *infoPage = adw_view_stack_add_titled(ADW_VIEW_STACK(st->stack), infoBox, "info", "Info");
        adw_view_stack_page_set_visible(infoPage, st->narrow);
        g_object_set_data(G_OBJECT(st->stack), "info-page", infoPage);
        adw_view_stack_add_titled(ADW_VIEW_STACK(st->stack), dg, "discography", "Discography");
        st->info = std::make_unique<Slots>(infoBox);
        auto addInfo = [st](std::function<std::string()> sig, std::function<GtkWidget *()> build) {
            st->overview->add([st, sig] { return sig() + (st->narrow ? "n" : "w"); }, [st, build]() -> GtkWidget * { return st->narrow ? nullptr : build(); });
            st->info->add([st, sig] { return sig() + (st->narrow ? "n" : "w"); }, [st, build]() -> GtkWidget * { return st->narrow ? build() : nullptr; });
        };

        // refreshes a section after a user choice (the signature includes the choice)
        auto redoOverview = [st] { st->overview->refresh(); };
        addInfo([st] { return sigOf(artistNow(st), {"genres"}); }, [st]() -> GtkWidget * {
            JsonArray *genres = jarr(artistNow(st), "genres");
            if (jlen(genres) == 0)
                return nullptr;
            GtkWidget *chips = adw_wrap_box_new();
            adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), 6);
            adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), 6);
            for (guint i = 0; i < jlen(genres); ++i) {
                const std::string g = jstrAt(genres, i);
                if (g.empty())
                    continue;
                GtkWidget *b = gtk_button_new_with_label(g.c_str());
                addClasses(b, {"chip-genre"});
                onClick(b, [g] { app().openGenre(g); });
                adw_wrap_box_append(ADW_WRAP_BOX(chips), b);
            }
            return chips;
        });
        // DT-55: the performer's and the composer's tags
        addInfo([st] { return sigOf(artistNow(st), {"tags", "composerTags", "oid"}); }, [st]() -> GtkWidget * {
            JsonObject *ar = artistNow(st);
            GtkWidget *a = tagChips(jarr(ar, "tags"), "artist", jstr(ar, "oid"), "artist");
            GtkWidget *c = tagChips(jarr(ar, "composerTags"), "composer", jstr(ar, "oid"), "composer");
            if (!a && !c)
                return nullptr;
            GtkWidget *box = vbox(6);
            if (a)
                gtk_box_append(GTK_BOX(box), a);
            if (c)
                gtk_box_append(GTK_BOX(box), c);
            return box;
        });
        st->overview->add([st] { return jsonText(S().prop("artistExtras")) + (stateBool("artist", "essentials", true) ? "e" : "-"); },
                          [st]() -> GtkWidget * { return artistEssentials(st->key); });
        addInfo([st] { return sigOf(artistNow(st), {"born", "died", "diedPlace", "agedText", "aka", "from", "isGroup", "memberOf", "links"}); },
                [st]() -> GtkWidget * { return buildFacts(artistNow(st)); });
        addInfo([st] { return sigOf(artistNow(st), {"relatives", "isGroup", "died"}); }, [st]() -> GtkWidget * { return artistRelatives(artistNow(st)); });
        addInfo([st] { return sigOf(artistNow(st), {"bioSources"}); },
                [st]() -> GtkWidget * { return editorialCard(jarr(artistNow(st), "bioSources"), {}, st->narrow); });
        addInfo([st] { return sigOf(artistNow(st), {"bioSources"}); },
                [st]() -> GtkWidget * { return mentionsOf(jarr(artistNow(st), "bioSources"), "Mentioned in this biography"); });
        st->overview->add([st] { return sigOf(artistNow(st), {"key", "oid", "name"}); }, [st]() -> GtkWidget * { return artistViewAllMenu(artistNow(st)); });
        st->overview->add([st] { return sigOf(artistNow(st), {"popularTracks", "libraryTracks", "name"}) + st->tracksWhich + (st->tracksOpen ? "o" : "c"); },
                          [st, redoOverview]() -> GtkWidget * { return buildTracks(st, artistNow(st), redoOverview); });
        st->overview->add([st] { return sigOf(artistNow(st), {"libraryGroups"}) + libSortNow() + (libAscNow() ? "a" : "d"); }, [st]() -> GtkWidget * { return buildLibrary(st, artistNow(st)); });
        st->overview->add([st] { return sigOf(artistNow(st), {"libraryWorks"}); }, [st]() -> GtkWidget * { return buildLibraryWorks(artistNow(st)); });
        st->overview->add([st] { return sigOf(artistNow(st), {"latest", "recommended", "appearsOn"}); }, [st]() -> GtkWidget * {
            return artistReleaseTabs(artistNow(st), [st] { adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(st->stack), "discography"); });
        });
        st->overview->add([st] { return sigOf(artistNow(st), {"newReleases", "name"}); },
                          [st]() -> GtkWidget * { return releasesShelf("New releases for fans of " + jstr(artistNow(st), "name"), jarr(artistNow(st), "newReleases")); });

        st->overview->add([st] { return sigOf(artistNow(st), {"worksByForm"}); }, [st]() -> GtkWidget * { return buildForms(artistNow(st)); });
        const std::vector<std::pair<const char *, const char *>> people{{"similarComposers", "Similar composers"}, {"topConductors", "Top conductors"},
                                                                        {"topPerformers", "Top performers"}};
        for (const auto &[field, title] : people) {
            const std::string f = field, t = title;
            st->overview->add([st, f] { return sigOf(artistNow(st), {f.c_str()}); },
                              [st, f, t]() -> GtkWidget * {
                                  // the composer's top performers / conductors open their view-all page
                                  return viewAllShelf(t == "Top conductors" ? "Top conductors of " + jstr(artistNow(st), "name") : t, "artist", f, "people", jarr(artistNow(st), f.c_str()));
                              });
        }
        st->overview->add([st] { return sigOf(artistNow(st), {"featuredCollaboration", "coveredPerformer", "heyday", "alsoFrom", "topEnsembles", "related", "name"}); },
                          [st]() -> GtkWidget * { return artistMoreStrips(artistNow(st)); });
        st->overview->add([st] { return sigOf(artistNow(st), {"members", "name"}); }, [st]() -> GtkWidget * {
            return peopleShelf("Key members of " + jstr(artistNow(st), "name"), jarr(artistNow(st), "members"));
        });
        st->overview->add([st] { return sigOf(artistNow(st), {"similar"}); },
                          [st]() -> GtkWidget * { return peopleShelf("Similar artists", jarr(artistNow(st), "similar")); });
        st->overview->add([st] { return jsonText(S().prop("artistExtras")); }, [st]() -> GtkWidget * { return artistConcerts(st->key); });

        auto redoDisco = [st] { st->disco->refresh(); };
        artistDiscoRefresh() = redoDisco;
        onDestroy(GTK_WIDGET(st->stack), [] { artistDiscoRefresh() = nullptr; });
        st->disco->add([st] {
            return sigOf(artistNow(st), {"discographyView", "recordingsView", "discographyViews", "discographyFocusCounts", "discographyStatus", "discographyFocus", "recordingsFocus"})
                   + artistDiscoMode() + (focusOpen("disco") ? "o" : "c");
        },
                       [st]() -> GtkWidget * { return artistDiscographyBar(artistNow(st)); });
        st->disco->add([st] { return sigOf(artistNow(st), {"recordings", "recordingsLoading", "recordingsMore", "recordingsStatusText"}) + artistDiscoMode(); },
                       [st]() -> GtkWidget * { return artistRecordings(artistNow(st)); });
        st->disco->add([st] {
            std::string s = sigOf(artistNow(st), {"discography"}) + (st->narrow ? "n" : "w");
            for (const auto &[k, v] : st->discoOpen)
                s += k + (v ? "o" : "c");
            return s;
        }, [st, redoDisco]() -> GtkWidget * {
            return artistDiscoMode() == "recordings" && jlen(jarr(artistNow(st), "discographyViews")) > 1 ? nullptr : buildDisco(st, artistNow(st), redoDisco);
        });

        S().call("itemMenu", J{{"kind", "artist"}, {"oid", ""}, {"hint", J{{"title", jstr(ar, "name")}}}});
        st->askedMenu = true;
    }
    st->p.setTitle(jstr(ar, "name"));
    applyPendingComposerRecordings(st->stack, jstr(ar, "key"));   // DT-64: a composer's top performer opened here
    st->heroSlots->refresh();
    st->overview->refresh();
    st->info->refresh();
    st->disco->refresh();
    // the Shows tab (nugs releases) when there are any
    if (jlen(jarr(jobj(ar, "shows"), "rows")) && !adw_view_stack_get_child_by_name(ADW_VIEW_STACK(st->stack), "shows")) {
        GtkWidget *sh = vbox(0);
        gtk_widget_set_name(sh, "artist-shows");
        adw_view_stack_add_titled(ADW_VIEW_STACK(st->stack), sh, "shows", "Shows");
    }
    if (GtkWidget *sh = adw_view_stack_get_child_by_name(ADW_VIEW_STACK(st->stack), "shows")) {
        const std::string sig = sigOf(ar, {"shows", "nugsRecent"});
        if (sig != static_cast<const char *>(g_object_get_data(G_OBJECT(sh), "sig") ? static_cast<const char *>(g_object_get_data(G_OBJECT(sh), "sig")) : "")) {
            g_object_set_data_full(G_OBJECT(sh), "sig", g_strdup(sig.c_str()), g_free);
            clearChildren(sh);
            gtk_box_append(GTK_BOX(sh), artistShows(ar));
        }
    }
    if (jbool(ar, "hasWorks") && !st->compAdded) {
        buildCompositionsTab(st);
        adw_view_stack_add_titled(ADW_VIEW_STACK(st->stack), st->compBox, "compositions", "Compositions");
        st->wsel = std::make_unique<Selection>();
        setupComposerWorksSelection(st->p, *st->wsel, st->stack, [st] {
            std::vector<std::string> ids;
            JsonArray *w = jarr(artistNow(st), "works");
            for (guint i = 0; i < jlen(w); ++i)
                ids.push_back(jstr(jat(w, i), "oid"));
            return ids;
        });
    }
    if (st->compAdded) {
        syncWorks(st, ar);
        st->works->refresh();
    }
    applyPendingComposerWorks(st->stack, jstr(ar, "key"));   // DT-95: "View all" of a composition's Popular <forms>
    syncHeart(st);
}
} // namespace

AdwNavigationPage *pageArtist(const NavArgs &args)
{
    browseStyle();
    Page p = makePage(args, "Artist", {true, 1200});
    pageNaturalHeight(p);
    auto st = std::make_shared<State>();
    st->p = p;
    st->key = args.get("key");
    st->oid = st->key.empty() ? args.get("oid") : std::string();
    GtkWidget *loading = spinnerPage();
    GtkWidget *holder = vbox(24);
    gtk_widget_set_visible(holder, FALSE);
    gtk_box_append(GTK_BOX(p.body), loading);
    gtk_box_append(GTK_BOX(p.body), holder);
    g_object_set_data(G_OBJECT(p.page), "holder", holder);
    g_object_set_data(G_OBJECT(p.page), "loading", loading);
    const std::string key = st->key, oid = st->oid;
    std::weak_ptr<State> weakSt = st;
    p.onShowing([weakSt, key, oid] {
        if (auto s = weakSt.lock(); s && key.empty() && !s->asked) {
            s->asked = true;
            s->staleKey = jstr(S().propObj("artist"), "key");
        }
        S().call("openArtist", key.empty() ? J{{"oid", oid}} : J{{"key", key}});
    });
    onDestroy(holder, [st] {   // the slots' closures hold st: break the cycle
        st->heroSlots.reset();
        st->overview.reset();
        st->disco.reset();
        st->works.reset();
    });
    S().watch(holder, "artist", [st, holder] {
        if (st->asked)
            st->answered = true;
        // Roon's not found / network / unavailable / deleted texts
        JsonObject *ar = S().propObj("artist");
        if (GtkWidget *sp = !st->built && ar && (st->key.empty() || jstr(ar, "key") == st->key) ? detailStatusPage(ar) : nullptr) {
            GtkWidget *loading = GTK_WIDGET(g_object_get_data(G_OBJECT(st->p.page), "loading"));
            gtk_widget_set_visible(loading, FALSE);
            clearChildren(holder);
            gtk_box_append(GTK_BOX(holder), sp);
            gtk_widget_set_visible(holder, TRUE);
            return;
        }
        update(st);
    });
    S().watch(holder, "artistExtras", [st] {
        if (st->built && st->overview)
            st->overview->refresh();
    }, false);
    S().watch(holder, "trackMenu", [st] { syncHeart(st); }, false);
    p.onLayout(holder, [st](bool narrow) {
        if (st->narrow == narrow)
            return;
        st->narrow = narrow;
        if (st->built) {
            if (auto *ip = static_cast<AdwViewStackPage *>(g_object_get_data(G_OBJECT(st->stack), "info-page"))) {
                adw_view_stack_page_set_visible(ip, narrow);
                if (!narrow && std::string(adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(st->stack))) == "info")
                    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(st->stack), "overview");
            }
            st->heroSlots->refresh(true);
            st->overview->refresh();
            st->info->refresh();
            st->disco->refresh();
        }
    });
    onNearEnd(p.scroll, holder, 800, [st] {
        if (!st->compAdded || !st->stack)
            return;
        const char *tab = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(st->stack));
        JsonObject *ar = artistNow(st);
        if (tab && std::string(tab) == "compositions" && ar && jbool(ar, "worksMore") && !jbool(ar, "worksLoading"))
            S().call("artistWorksMore");
    });
    return p.page;
}

} // namespace loom::gtk
