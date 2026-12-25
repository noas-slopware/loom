// A streaming service (TIDAL, as Roon's TIDAL browser): tabs What's new / Explore / Playlists / My
// TIDAL collection, each a stack of shelves in Roon's order with Roon's titles. Other services in
// the `services` prop get their entry in the sidebar and this page says what isn't built yet.
#include "service-common.h"
#include "settings.h"
#include "../spacing.h"

#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

using svc::Section;
using svc::Spec;

struct Tab {
    const char *id, *title, *icon;
    std::vector<Section> shelves;
};

const std::vector<Tab> &tidalTabs()
{
    static const std::vector<Tab> t = {
        {"new", "What's new", "star-new-symbolic",
         {{"Mixes for you", "GetDailyMixes", "mixes"},
          {"Recommended new tracks", "GetNewTracks", "tracks"},
          {"Suggested new albums", "GetNewAlbums", "albums"},
          {"Popular playlists on TIDAL", "GetPopularPlaylists", "playlists"},
          {"Your listening history", "GetHistoryMixes", "mixes", true},
          {"Just updated", "GetRecentlyUpdatedPlaylists", "playlists", true}}},
        {"explore", "Explore", "web-browser-symbolic",
         {{"Genres", "GetGenres", "genres"},
          {"HiRes: Headphone Classics", "GetHiResHeadphoneClassicsPlaylists", "playlists", true},
          {"Staff Picks: Albums", "GetRecommendedAlbums", "albums"},
          {"Staff Picks: Playlists", "GetRecommendedPlaylists", "playlists"},
          {"Staff Picks: Tracks", "GetRecommendedTracks", "tracks"},
          {"Moods", "GetMoods", "moods"},
          {"Top albums", "GetTopAlbums", "albums"},
          {"Top tracks", "GetTopTracks", "tracks"},
          {"TIDAL rising", "GetRisingAlbums", "albums"},
          {"Rising tracks", "GetRisingTracks", "tracks"}}},
        {"playlists", "Playlists", "loom-playlist-symbolic",
         {{"New playlists", "GetNewPlaylists", "playlists"},
          {"Staff picks", "GetRecommendedPlaylists", "playlists"},
          {"Popular playlists on TIDAL", "GetPopularPlaylists", "playlists"},
          {"Essentials to explore", "GetEssentialPlaylists", "playlists", true}}},
        {"collection", "My TIDAL collection", "loom-heart-symbolic",
         {{"Favorite Artists", "GetFavoriteArtists", "artists", false, true, "You don't have any favorited artists."},
          {"Favorite Albums", "GetFavoriteAlbums", "albums", false, true, "You don't have any favorited albums."},
          {"Favorite Tracks", "GetFavoriteTracks", "tracks", false, false, "You don't have any favorited tracks."}}},
    };
    return t;
}

// Qobuz, KKBOX and nugs: the tabs of Roon's own browsers (qobuz.broo / kkbox.broo / nugs.broo), a shelf per Core call
// (the table is allShelfSpecs() in intern/GapCalls.h). Qobuz's album and playlist shelves take the page's genre filter.
const std::vector<Tab> &qobuzTabs()
{
    static const std::vector<Tab> t = {
        {"new", "New releases", "star-new-symbolic",
         {{"Qobuz Grand Selection", "GetNewAlbums", "albums", true, false, "", true},
          {"Qobuz still trending", "GetStillTrendingAlbums", "albums", true, false, "", true},
          {"Qobuz press awards", "GetPressAwardsAlbums", "albums", true, false, "", true},
          {"Qobuz Top albums", "GetTopAlbums", "albums", true, false, "", true}}},
        {"playlists", "Playlists", "loom-playlist-symbolic",
         {{"Qobuz new releases", "GetNewPlaylists", "playlists", true, false, "", true},
          {"Qobuz focus", "GetFocusPlaylists", "playlists", true, false, "", true},
          {"Qobuz listening with", "GetListeningWithPlaylists", "playlists", true, false, "", true},
          {"Qobuz label stories", "GetLabelStoriesPlaylists", "playlists", true, false, "", true},
          {"Qobuz moods", "GetMoodPlaylists", "playlists", true, false, "", true},
          {"Qobuz artists", "GetArtistPlaylists", "playlists", true, false, "", true},
          {"Qobuz events and media", "GetEventPlaylists", "playlists", true, false, "", true},
          {"Qobuz Hi-Fi audio partners", "GetHiFiAudioPartnerPlaylists", "playlists", true, false, "", true}}},
        {"taste", "Taste of Qobuz", "starred-symbolic",
         {{"Qobuz ideal discography", "GetIdealDiscographyAlbums", "albums", true, false, "", true},
          {"Qobuzissimes", "GetQobuzissimesAlbums", "albums", true, false, "", true}}},
        {"my", "My Qobuz", "loom-heart-symbolic",
         {{"My Qobuz playlists", "GetMyPlaylists", "playlists", false, false, "You don't have any favorited playlists"},
          {"Qobuz favorite artists", "GetFavoriteArtists", "artists", false, true, "You don't have any favorited artists"},
          {"Qobuz favorite albums", "GetFavoriteAlbums", "albums", false, true, "You don't have any favorite albums", false,
           "Roon is loading your Qobuz favorites, please wait"},
          {"Qobuz favorite tracks", "GetFavoriteTracks", "tracks", false, false, "You don't have any Favorite tracks", false,
           "Roon is loading your Qobuz favorites, please wait"}}},
    };
    return t;
}

const std::vector<Tab> &kkboxTabs()
{
    static const std::vector<Tab> t = {
        {"foryou", "For you", "star-new-symbolic",
         {{"Because you listened to", "GetRecommendedSeeds", "playlists", true},
          {"Daily picks for you", "GetRadioCategories", "playlists", true}}},
        {"playlists", "Playlists", "loom-playlist-symbolic",
         {{"New hits playlists", "GetNewHitsPlaylists", "playlists", true},
          {"Session playlists", "GetSessionPlaylists", "playlists", true},
          {"Featured playlists", "GetFeaturedPlaylists", "playlists", true},
          {"Genre playlists", "GetGenres", "playlists", true},
          {"Mood playlists", "GetMoods", "playlists", true}}},
        {"library", "My library", "loom-heart-symbolic",
         {{"Favorite playlists", "GetCollectedPlaylists", "playlists", false, true, "You don't have any favorited playlists."},
          {"Favorite albums", "GetFavoriteAlbums", "albums", false, true, "You don't have any favorited albums."},
          {"Favorite tracks", "GetFavoriteTracks", "tracks", false, false, "You don't have any favorited tracks."}}},
    };
    return t;
}

const std::vector<Tab> &nugsTabs()
{
    static const std::vector<Tab> t = {
        {"new", "What's New", "star-new-symbolic",
         {{"Followed Artists", "GetFavoriteArtists", "artists", true},
          {"Recently Added Releases", "GetRecentReleases", "albums", false, false, "No recently added releases available"},
          {"Most Popular Releases", "GetPopularReleases", "albums", false, false, "No popular releases available"},
          {"Artists You Might Like", "GetRecommendedArtists", "artists", false, false, "No recommended artists available"},
          {"Recommended Releases", "GetRecommendedReleases", "albums", false, false, "No recommended releases available"},
          {"Featured Artists", "GetFeaturedArtists", "artists", false, false, "No recommended artists available"}}},
        {"browse", "Browse", "web-browser-symbolic",
         {{"Browse all nugs Artists", "GetAllArtists", "artists", false, false, "No artists available"},
          {"Years", "GetAllPerformanceYears", "years", false, true, "No years available"}}},
        {"my", "My nugs", "loom-heart-symbolic",
         {{"Followed Artists", "GetFavoriteArtists", "artists", false, true, "No followed artists available"},
          {"Shows", "GetFavoriteReleases", "albums", false, true, "No favorite shows available"}}},
    };
    return t;
}

const std::vector<Tab> *tabsFor(const std::string &service)
{
    return service == "tidal" ? &tidalTabs() : service == "qobuz" ? &qobuzTabs() : service == "kkbox" ? &kkboxTabs() : service == "nugs" ? &nugsTabs() : nullptr;
}

GtkWidget *tabScroller(GtkWidget **boxOut)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 1200);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 1200);
    GtkWidget *box = vbox(sp::xl);
    gtk_widget_add_css_class(box, "page-body");
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    *boxOut = box;
    return sw;
}

// "Genres: All genres": the Qobuz filter in the header. Changing it rebuilds the tab you are on and empties the
// others, which build again when they are shown.
void qobuzGenreFilter(const Page &p, GtkWidget *stack, const std::shared_ptr<std::set<std::string>> &genres, const std::function<void()> &rebuild)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_name(mb, "qobuz-genres");
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "loom-filter-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(content), "Genres: All genres");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    GtkWidget *pop = gtk_popover_new();
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), mb);
    S().call("shelf", J{{"service", "qobuz"}, {"method", "GetGenres"}, {"key", "qobuz/GetGenres"}});
    auto reload = [stack, rebuild] {
        GtkSelectionModel *pages = adw_view_stack_get_pages(ADW_VIEW_STACK(stack));
        for (guint i = 0; i < g_list_model_get_n_items(G_LIST_MODEL(pages)); ++i) {
            auto *pg = ADW_VIEW_STACK_PAGE(g_list_model_get_item(G_LIST_MODEL(pages), i));
            GtkWidget *sw = adw_view_stack_page_get_child(pg);
            if (GtkWidget *box = GTK_WIDGET(g_object_get_data(G_OBJECT(sw), "tab-box")))
                clearChildren(box);
            g_object_unref(pg);
        }
        g_object_unref(pages);
        rebuild();
    };
    auto retitle = [mb, content, genres] {
        Model *m = S().model("shelf:qobuz/GetGenres");
        std::vector<std::string> names;
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i); r && genres->count(jstr(r, "key")))
                names.push_back(jstr(r, "title"));
        std::string text = "Genres: ";
        if (genres->empty())
            text += "All genres";
        else {
            for (size_t i = 0; i < names.size() && i < 2; ++i)
                text += (i ? ", " : "") + names[i];
            if (genres->size() > 2)
                text += " +" + std::to_string(genres->size() - 2);
        }
        gtk_widget_set_tooltip_text(mb, text.c_str());
        adw_button_content_set_label(ADW_BUTTON_CONTENT(content), windowCollapsed() ? "" : text.c_str());
    };
    onCollapsedChanged(mb, retitle);
    auto refill = [pop, content, genres, reload, retitle] {
        Model *m = S().model("shelf:qobuz/GetGenres");
        GtkWidget *box = vbox(sp::xs);
        setMargins(box, sp::s);
        GtkWidget *links = hbox(sp::s);
        GtkWidget *all = gtk_button_new_with_label("Select all");
        GtkWidget *none = gtk_button_new_with_label("Select none");
        addClasses(all, {"flat"});
        addClasses(none, {"flat"});
        gtk_widget_set_name(all, "qobuz-genre-all");
        gtk_widget_set_name(none, "qobuz-genre-none");
        gtk_box_append(GTK_BOX(links), all);
        gtk_box_append(GTK_BOX(links), none);
        onClick(all, [genres, reload, retitle] {
            Model *gm = S().model("shelf:qobuz/GetGenres");
            for (int i = 0; i < gm->count(); ++i)
                if (JsonObject *r = gm->row(i))
                    genres->insert(jstr(r, "key"));
            retitle();
            reload();
        });
        onClick(none, [genres, reload, retitle] {
            if (genres->empty())
                return;
            genres->clear();
            retitle();
            reload();
        });
        gtk_box_append(GTK_BOX(box), links);
        for (int i = 0; i < m->count(); ++i) {
            JsonObject *r = m->row(i);
            if (!r)
                continue;
            const std::string id = jstr(r, "key"), title = jstr(r, "title");
            GtkWidget *cb = gtk_check_button_new_with_label(title.c_str());
            gtk_widget_set_name(cb, ("qobuz-genre-" + id).c_str());
            gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), genres->count(id) > 0);
            on(cb, "toggled", [cb, id, genres, reload, retitle] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(cb)))
                    genres->insert(id);
                else
                    genres->erase(id);
                retitle();
                reload();
            });
            gtk_box_append(GTK_BOX(box), cb);
        }
        retitle();
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 360);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
        gtk_popover_set_child(GTK_POPOVER(pop), sw);
    };
    refill();
    S().watchModel(mb, "shelf:qobuz/GetGenres", [refill](const ModelChange &) { refill(); });
    // Roon hides the genre row on the My Qobuz tab
    auto showFor = [mb, stack] {
        const char *cur = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack));
        gtk_widget_set_visible(mb, !cur || std::string(cur) != "my");
    };
    on(stack, "notify::visible-child-name", showFor);
    showFor();
    // after a full refill the buttons are rebuilt; the selection already changed the shelves
}

} // namespace

AdwNavigationPage *pageService(const NavArgs &args)
{
    svc::css();
    const std::string service = args.page.substr(8);
    const std::string name = svc::serviceName(service);
    Page p = makePage(args, name, {false, 0});
    const std::vector<Tab> *tabset = tabsFor(service);
    if (!tabset) {
        p.setContent(statusPage("loom-stream-symbolic", name, "Roon has no pages for " + name + "."));
        return p.page;
    }
    // Qobuz: the genre filter of its album and playlist shelves (comma separated Qobuz genre ids; none = All genres).
    auto genres = std::make_shared<std::set<std::string>>();

    GtkWidget *stack = adw_view_stack_new();
    gtk_widget_set_name(stack, "svc-stack");
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(stack), FALSE);
    std::string first = args.get("section").empty() ? "new" : args.get("section");
    for (const Tab &t : *tabset) {
        GtkWidget *box = nullptr;
        GtkWidget *sw = tabScroller(&box);
        g_object_set_data(G_OBJECT(sw), "tab-box", box);
        AdwViewStackPage *page = adw_view_stack_add_titled(ADW_VIEW_STACK(stack), sw, t.id, t.title);
        adw_view_stack_page_set_icon_name(page, t.icon);
    }
    if (!adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), first.c_str()))
        first = "new";

    auto populate = [stack, service, tabset, genres] {
        const char *cur = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack));
        if (!cur)
            return;
        GtkWidget *sw = adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), cur);
        GtkWidget *box = GTK_WIDGET(g_object_get_data(G_OBJECT(sw), "tab-box"));
        if (!box || gtk_widget_get_first_child(box))
            return;
        std::string path;
        for (const std::string &g : *genres)
            path += (path.empty() ? "" : ",") + g;
        auto ids = std::make_shared<std::vector<std::string>>();
        for (const Tab &t : *tabset)
            if (std::string(t.id) == cur)
                for (size_t si = 0; si < t.shelves.size(); ++si) {
                    Section sec = t.shelves[si];
                    if (si == 0)
                        sec.hideEmpty = false;   // the first shelf of a tab shows its spinner, so the page is never blank
                    Spec spec;
                    spec.service = service;
                    spec.method = sec.method;
                    if (sec.filtered)
                        spec.argPath = path;
                    gtk_box_append(GTK_BOX(box), svc::shelfFor(spec, sec));
                    ids->push_back(spec.modelId());
                }
        // SV-11: a spinner over the whole tab while its shelves load (until the first one has something to show)
        GtkWidget *tabSpin = adw_spinner_new();
        gtk_widget_set_size_request(tabSpin, 48, 48);
        gtk_widget_set_halign(tabSpin, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(tabSpin, 96);
        gtk_widget_set_name(tabSpin, "svc-tab-spinner");
        gtk_box_prepend(GTK_BOX(box), tabSpin);
        auto syncSpin = [tabSpin, ids, box] {
            bool loading = false, any = false;
            for (const std::string &id : *ids) {
                Model *m = S().model(id);
                loading = loading || !m->known || m->loading;
                any = any || m->count() > 0;
            }
            const bool on = loading && !any;
            gtk_widget_set_visible(tabSpin, on);
            g_object_set_data(G_OBJECT(box), "tab-spin-on", on ? GINT_TO_POINTER(1) : nullptr);
        };
        syncSpin();
        for (const std::string &id : *ids)
            S().watchModel(tabSpin, id, [syncSpin](const ModelChange &) { syncSpin(); });
        GtkWidget *none = label("No results", {"title-3", "dim-label"}, 0.5f);
        gtk_widget_set_name(none, "svc-no-results");
        gtk_widget_set_margin_top(none, 48);
        gtk_widget_set_visible(none, FALSE);
        gtk_box_append(GTK_BOX(box), none);
        auto check = [none, ids] {
            bool all = !ids->empty();
            for (const std::string &id : *ids) {
                Model *m = S().model(id);
                all = all && m->known && !m->loading && m->count() == 0;
            }
            gtk_widget_set_visible(none, all);
        };
        for (const std::string &id : *ids)
            S().watchModel(none, id, [check](const ModelChange &) { check(); });
    };
    p.setContent(stack);
    // Roon's Settings button (only where the tabs' names leave room: the sidebar leads to the same page), and a banner when the account
    // went away or lost its plan while the page is open.
    GtkWidget *account = iconButton("emblem-system-symbolic", (name + " Settings").c_str(), {});
    gtk_widget_set_name(account, "svc-settings");
    onClick(account, [] { openSettings("services"); });
    gtk_widget_set_visible(account, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), account);
    GtkWidget *notice = adw_banner_new("");
    gtk_widget_set_name(notice, "svc-account");
    adw_banner_set_use_markup(ADW_BANNER(notice), FALSE);
    adw_banner_set_button_label(ADW_BANNER(notice), "Settings");
    on(notice, "button-clicked", [] { openSettings("services"); });
    adw_toolbar_view_add_top_bar(p.toolbar, notice);
    S().watch(notice, "serviceLogins", [notice, service] {
        std::string text;
        JsonArray *rows = S().propArr("serviceLogins");
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *s = jat(rows, i);
            const std::string status = jstr(s, "status");
            if (jstr(s, "id") != service)
                continue;
            if (status == "InvalidSubscription")
                text = "Upgrade your " + jstr(s, "name") + " account.";
            else if (!jbool(s, "signedIn") && status != "AttemptingLogin")
                text = "You aren't currently signed into " + jstr(s, "name") + ".";
        }
        if (!text.empty())
            adw_banner_set_title(ADW_BANNER(notice), text.c_str());
        adw_banner_set_revealed(ADW_BANNER(notice), !text.empty());
    });
    p.onLayout(stack, [stack](bool narrow) {
        svc::shelvesCompact(narrow);
        // Four tabs at the bottom of a phone: the long name gets a short one.
        if (GtkWidget *coll = adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), "collection"))
            adw_view_stack_page_set_title(adw_view_stack_get_page(ADW_VIEW_STACK(stack), coll), narrow ? "Collection" : "My TIDAL collection");
    });
    GtkWidget *overlay = p.overlay;
    AdwNavigationPage *navPage = p.page;
    auto onTab = [stack, overlay, populate, navPage] {
        populate();
        const char *cur = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack));
        if (auto *na = static_cast<NavArgs *>(g_object_get_data(G_OBJECT(navPage), "nav-args")); na && cur)
            na->a["section"] = cur;
        if (GtkWidget *sw = cur ? adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), cur) : nullptr)
            attachScrollTop(overlay, GTK_SCROLLED_WINDOW(sw));
    };
    on(stack, "notify::visible-child-name", onTab);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), first.c_str());
    onTab();

    if (service == "qobuz")
        qobuzGenreFilter(p, stack, genres, onTab);
    GtkWidget *switcher = g_object_ref_sink(adw_view_switcher_new());
    adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(switcher), ADW_VIEW_STACK(stack));
    adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(switcher), ADW_VIEW_SWITCHER_POLICY_WIDE);
    GtkWidget *bar = adw_view_switcher_bar_new();
    adw_view_switcher_bar_set_stack(ADW_VIEW_SWITCHER_BAR(bar), ADW_VIEW_STACK(stack));
    adw_toolbar_view_add_bottom_bar(p.toolbar, bar);
    g_object_ref(p.title);
    GtkWidget *header = p.header;
    AdwWindowTitle *title = p.title;
    onDestroy(p.widget(), [title, switcher] {
        g_object_unref(title);
        g_object_unref(switcher);
    });
    // The tabs sit in the header bar while it has room for them, else at the bottom of the page. A
    // breakpoint only applies alone, so the middle one covers 601..900sp and the page's narrow
    // layout (<= 600sp) asks for the bottom bar too.
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), switcher);
    auto bottom = std::make_shared<std::pair<bool, bool>>(false, false);   // mid, narrow
    auto place = [header, bar, title, switcher, bottom] {
        const bool low = bottom->first || bottom->second;
        adw_header_bar_set_title_widget(ADW_HEADER_BAR(header), low ? GTK_WIDGET(title) : switcher);
        adw_view_switcher_bar_set_reveal(ADW_VIEW_SWITCHER_BAR(bar), low);
    };
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("min-width: 601sp and max-width: 900sp"));
    on(bp, "apply", [bottom, place, account] { bottom->first = true; gtk_widget_set_visible(account, TRUE); place(); });
    on(bp, "unapply", [bottom, place, account] { bottom->first = false; gtk_widget_set_visible(account, FALSE); place(); });
    AdwBreakpoint *wide = adw_breakpoint_new(adw_breakpoint_condition_parse("min-width: 1150sp"));
    on(wide, "apply", [account] { gtk_widget_set_visible(account, TRUE); });
    on(wide, "unapply", [account] { gtk_widget_set_visible(account, FALSE); });
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(p.bin), wide);
    p.onLayout(switcher, [bottom, place](bool narrow) { bottom->second = narrow; place(); });
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(p.bin), bp);
    return p.page;
}

} // namespace loom::gtk
