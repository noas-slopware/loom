// A TIDAL genre or mood opened from its tile (Roon's component_tidal_view_genre): the name as the
// title, then New playlists, New albums and New tracks for a genre, or the mood's playlists. Each
// shelf has MORE.
#include "service-common.h"

namespace loom::gtk {

AdwNavigationPage *pageServiceGenre(const NavArgs &args)
{
    svc::css();
    std::string service = "tidal", kind = "genre", name, path;
    if (JsonNode *n = jsonParse(args.get("spec"))) {
        JsonObject *o = jobj(n);
        if (!jstr(o, "service").empty())
            service = jstr(o, "service");
        kind = jstr(o, "kind") == "mood" ? "mood" : "genre";
        name = jstr(o, "name");
        path = jstr(o, "path");
        json_node_unref(n);
    }
    Page p = makePage(args, name, {true, 1200});
    svc::markTitle(p, service);
    p.setTitle(name, kind == "mood" ? "Mood" : "Genre");
    using svc::Section;
    const std::vector<Section> shelves = kind == "mood"
        ? std::vector<Section>{{"New playlists", "GetMoodPlaylists", "playlists"}}
        : std::vector<Section>{{"New playlists", "GetGenrePlaylists", "playlists"},
                               {"New albums", "GetGenreAlbums", "albums"},
                               {"New tracks", "GetGenreTracks", "tracks"}};
    p.onLayout(p.body, [](bool narrow) { svc::shelvesCompact(narrow); });
    for (const Section &sec : shelves) {
        svc::Spec spec;
        spec.service = service;
        spec.method = sec.method;
        spec.argKind = kind;
        spec.argName = name;
        spec.argPath = path;
        // Roon's More pages: "New <name> playlists" / " albums" / " tracks" (desktoptidal.broo 882 / 910 / 929)
        const std::string what = std::string(sec.kind) == "albums" ? " albums" : std::string(sec.kind) == "tracks" ? " tracks" : " playlists";
        spec.title = "New " + name + what;
        gtk_box_append(GTK_BOX(p.body), svc::shelfFor(spec, sec));
    }
    return p.page;
}

} // namespace loom::gtk
