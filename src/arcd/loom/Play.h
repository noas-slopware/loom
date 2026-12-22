// loomd's play calls (docs/arc-ipc.md, "Playback"): any object, or a selection of them, played, queued, shuffled or used as a
// Roon Radio seed on arcd's own zone.
#pragma once

#include "Folders.h"
#include "LoomApi.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace arc::loomapi {

class Play {
public:
    using Item = std::pair<std::string, std::string>;   // kind, id
    using Tracks = std::function<void(bool ok, const Json &tracksOrError)>;

    Play(LoomApi &api, Folders &folders);

    // how: now (""), next, queue, shuffle, radio
    void play(const std::string &kind, const std::vector<std::string> &ids, const std::string &how, Reply reply);
    // Every track of these objects, in order: albums, playlists, mixes, tags, compositions (their first recording), tracks.
    void tracksOf(std::vector<Item> items, Tracks done);

private:
    // `ids` with `index` clicked; the ...FromHere kinds of `how` count from there.
    void playList(const Json &tracks, int index, const std::string &how, const Json &context, Reply reply);
    void container(const std::string &type, const std::string &id, const std::string &how, int index, Reply reply);
    void radio(const std::string &type, const std::string &id, Reply reply);
    void next(std::shared_ptr<std::vector<Item>> items, size_t at, std::shared_ptr<Json> tracks, Tracks done);

    LoomApi &m_api;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
