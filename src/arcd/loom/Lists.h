// loomd's lists that come from /sync (playlists and their folders, tags, Listen Later) and the pages behind them: a playlist,
// a tag, a Daily Mix, a genre and the list of genres. Other groups add their own loadList names.
#pragma once

#include "LoomApi.h"
#include "Markers.h"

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
    // Reads the objects of ids that aren't known yet, then runs `then`. False: some are on their way.
    bool have(const std::vector<std::string> &ids, std::function<void()> then);

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::map<std::string, std::function<void(const Json &)>> m_lists;
    std::string m_playlist, m_extras, m_tag, m_mix, m_genre;
    bool m_onlyDuplicates = false;
    std::map<std::string, Json> m_objects;   // of tags and Listen Later; null: the Core doesn't know it
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
