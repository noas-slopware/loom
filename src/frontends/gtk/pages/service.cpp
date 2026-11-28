// A streaming service (TIDAL, as Roon's TIDAL browser): tabs What's new / Explore / Playlists / My
// TIDAL collection, each a stack of shelves in Roon's order with Roon's titles. Other services in
// the `services` prop get their entry in the sidebar and this page says what isn't built yet.
#include "service-common.h"

#include <memory>

namespace loom::gtk {

namespace {

using svc::Section;
using svc::Spec;

struct Tab {
    const char *id, *title, *icon;
    std::vector<Section> shelves;
};

const std::vector<Tab> &tabs()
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

GtkWidget *tabScroller(GtkWidget **boxOut)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *clamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(clamp), 1200);
    adw_clamp_set_tightening_threshold(ADW_CLAMP(clamp), 900);
    GtkWidget *box = vbox(30);
    gtk_widget_add_css_class(box, "page-body");
    adw_clamp_set_child(ADW_CLAMP(clamp), box);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), clamp);
    *boxOut = box;
    return sw;
}

} // namespace

AdwNavigationPage *pageService(const NavArgs &args)
{
    svc::css();
    const std::string service = args.page.substr(8);
    const std::string name = svc::serviceName(service);
    Page p = makePage(args, name, {false, 0});
    if (service != "tidal") {
        p.setContent(statusPage("loom-stream-symbolic", name, name + " browsing isn't built yet."));
        return p.page;
    }

    GtkWidget *stack = adw_view_stack_new();
    adw_view_stack_set_vhomogeneous(ADW_VIEW_STACK(stack), FALSE);
    std::string first = args.get("section").empty() ? "new" : args.get("section");
    for (const Tab &t : tabs()) {
        GtkWidget *box = nullptr;
        GtkWidget *sw = tabScroller(&box);
        g_object_set_data(G_OBJECT(sw), "tab-box", box);
        AdwViewStackPage *page = adw_view_stack_add_titled(ADW_VIEW_STACK(stack), sw, t.id, t.title);
        adw_view_stack_page_set_icon_name(page, t.icon);
    }
    if (!adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), first.c_str()))
        first = "new";

    auto populate = [stack, service] {
        const char *cur = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack));
        if (!cur)
            return;
        GtkWidget *sw = adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), cur);
        GtkWidget *box = GTK_WIDGET(g_object_get_data(G_OBJECT(sw), "tab-box"));
        if (!box || gtk_widget_get_first_child(box))
            return;
        for (const Tab &t : tabs())
            if (std::string(t.id) == cur)
                for (const Section &sec : t.shelves) {
                    Spec spec;
                    spec.service = service;
                    spec.method = sec.method;
                    gtk_box_append(GTK_BOX(box), svc::shelfFor(spec, sec));
                }
    };
    p.setContent(stack);
    p.onLayout(stack, [stack](bool narrow) {
        svc::shelvesCompact(narrow);
        // Four tabs at the bottom of a phone: the long name gets a short one.
        if (AdwViewStackPage *tab = adw_view_stack_get_page(ADW_VIEW_STACK(stack), adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), "collection")))
            adw_view_stack_page_set_title(tab, narrow ? "Collection" : "My TIDAL collection");
    });
    GtkWidget *overlay = p.overlay;
    auto onTab = [stack, overlay, populate] {
        populate();
        const char *cur = adw_view_stack_get_visible_child_name(ADW_VIEW_STACK(stack));
        if (GtkWidget *sw = cur ? adw_view_stack_get_child_by_name(ADW_VIEW_STACK(stack), cur) : nullptr)
            attachScrollTop(overlay, GTK_SCROLLED_WINDOW(sw));
    };
    on(stack, "notify::visible-child-name", onTab);
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), first.c_str());
    onTab();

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
    on(bp, "apply", [bottom, place] { bottom->first = true; place(); });
    on(bp, "unapply", [bottom, place] { bottom->first = false; place(); });
    p.onLayout(switcher, [bottom, place](bool narrow) { bottom->second = narrow; place(); });
    adw_breakpoint_bin_add_breakpoint(ADW_BREAKPOINT_BIN(p.bin), bp);
    return p.page;
}

} // namespace loom::gtk
