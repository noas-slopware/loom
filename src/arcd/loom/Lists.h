// loomd's lists that come from /sync (playlists and their folders, tags, Listen Later) and the pages behind them: a playlist,
// a tag, a Daily Mix, a genre and the list of genres. Other groups add their own loadList names.
#pragma once

#include "LoomApi.h"
#include "Markers.h"
#include "Objects.h"

#include "arc/Library.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arc::loomapi {

class Lists {
public:
    Lists(LoomApi &api, Library &library, Markers &markers);

    // loadList {name}: what fills list:<name>.
    void add(const std::string &name, std::function<void(const Json &args)> load) { m_lists[name] = std::move(load); }

    // What the tag picker is open for, [{objectType, objectId}]: `tags` ticks the tags these have. None: the open album.
    void setTagTarget(Json items);
    Json tagTarget() const;

private:
    void publishPlaylists();
    void publishTags();
    void publishListenLater();
    void openPlaylist(const Json &args, Reply reply);
    void renderPlaylist();
    Json syncedPlaylist(const std::string &id) const;
    void playlistExtras();
    void openTag(const std::string &id, Reply reply);
    void renderTag(bool ask);
    void openMix(const std::string &id, Reply reply);
    void renderMix();
    void openGenre(const std::string &name, Reply reply);
    void renderGenre();
    void renderGenres();
    void page(const Json &args, Reply reply);

    LoomApi &m_api;
    Markers &m_markers;
    std::map<std::string, std::function<void(const Json &)>> m_lists;
    std::string m_playlist, m_extras, m_tag, m_mix, m_genre;
    bool m_onlyDuplicates = false;
    Json m_tagTarget;
    Objects m_objects;   // of tags and Listen Later
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
