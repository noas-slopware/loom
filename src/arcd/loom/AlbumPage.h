// loomd's `album` prop from ARC's album page (docs/arc-ipc.md, "Where page fields come from").
#pragma once

#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

namespace arc::loomapi {

class AlbumPage {
public:
    AlbumPage(LoomApi &api, Library &library, Markers &markers);
    // The prop of a page {fragments, objects}.
    Json build(const Json &page, const std::string &id) const;

private:
    void open(const std::string &id, Reply reply);
    void render();
    Json trackRows(const Json &page, const std::string &id) const;
    Json versionRows(const Json &page, const std::string &current) const;
    void loadDiscVersions(int disc, std::string album);

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::string m_id;
    Json m_discVersions;   // the dialog "Other versions" of one disc, null while closed
    uint64_t m_discSeq = 0;
    loom::base::Lifetime m_life;
};

// The rows of a list of {albumId}, {artistId}, {trackId} or {compositionId} (or bare ids) from a page's objects.
Json rowsOf(const Json &list, const Json &objects, const Markers &markers, const Json &prefs);
// `status` and `statusText` of a page prop, with Roon's texts; `error` is arcd's.
void addStatus(Json &prop, const std::string &kind, const Json &page);

} // namespace arc::loomapi
