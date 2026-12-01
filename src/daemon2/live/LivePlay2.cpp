// Roon's play menu (pawmasher_menu / play_button_logic) for the single-item menus: the facts play_button_logic reads about
// one object, turned into the user's Settings > Play actions list (PlayActions2.cpp). Lists and selections go through
// selectionPlayActions (ItemMenu2.cpp) with the same rules.
#include "LiveSource2.h"

namespace loom::daemon2 {

using loom::base::Json;
using loom::base::jstr;

// trackMenu.menu.play for one item. The opener's context decides the category for tracks: an album page row carries
// tracks_from_here (Tracks in albums: "Play from here", ...), a playlist page row from_playlistitem (Tracks in playlists
// and mixes); a queue row and the now-playing track have no play menu in Roon (empty list).
Json LiveSource2::itemPlayButtons(const std::string &kind, const RoonObject *x, const Json &hint) const
{
    const std::string context = jstr(hint, "context");
    if (context == "queue" || context == "nowPlaying" || kind == "queue" || kind == "queueAll")
        return Json::array();
    PlayFacts p;
    p.kind = kind == "recording" ? std::string("performance") : kind;
    p.count = 1;
    if (kind == "track" && context == "albumTrack") {
        p.fromHere = true;
        p.fromHereCategory = "tracks_in_album";
    } else if (kind == "track" && context == "playlistItem") {
        p.fromHere = true;
        p.fromHereCategory = "tracks_in_playlist";
    }
    if (x) {
        p.firstIsShow = x->field("IsShow").toBool();
        if (kind == "artist" || kind == "composer") {
            // add_menu / play_button_logic: source != 'Local' (Source 1 is the library).
            const Value source = x->field("Source");
            p.anyNonLocalPerformer = source.isValid() && source.toInt() != 1;
        }
        if (kind == "genre") {
            const Value albums = x->field("AlbumCount");
            p.nonLibraryGenres = albums.isValid() && albums.toInt() == 0 ? 1 : 0;
        }
    }
    return playButtons(m_roon.playActionLists(), p);
}

} // namespace loom::daemon2
