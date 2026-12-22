// loomd's `album` prop from ARC's album page (docs/arc-ipc.md, "Where page fields come from").
#pragma once

#include "LoomApi.h"
#include "Markers.h"

namespace arc::loomapi {

class AlbumPage {
public:
    AlbumPage(LoomApi &api, Markers &markers);

private:
    void open(const std::string &id, Reply reply);
    void render();
    Json build(const Json &page, const std::string &id) const;
    Json trackRows(const Json &page, const std::string &id) const;

    LoomApi &m_api;
    Markers &m_markers;
    std::string m_id;
    loom::base::Lifetime m_life;
};

// The rows of a list of {albumId}, {artistId}, {trackId} or {compositionId} (or bare ids) from a page's objects.
Json rowsOf(const Json &list, const Json &objects, const Markers &markers, const Json &prefs);
// `status` and `statusText` of a page prop, with Roon's texts; `error` is arcd's.
void addStatus(Json &prop, const std::string &kind, const Json &page);

} // namespace arc::loomapi
