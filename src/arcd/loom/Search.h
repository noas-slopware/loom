// loomd's search (docs/arc-ipc.md): `searchView` from ARC's search page, `searchSuggest` from its instant search, and
// `recentSearches` from the synced recents.
#pragma once

#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

#include <string>

namespace arc::loomapi {

class Search {
public:
    Search(LoomApi &api, Library &library, Markers &markers);

private:
    void search(const std::string &terms, Reply reply);
    void render();
    void suggest(const std::string &terms, Reply reply);
    void renderSuggestions();
    void recents();
    // Offline, a search that isn't in the page cache: the downloads whose title or artist has the words.
    void downloads();
    // The rows of a list of the search page; `library`: the ids of the list's library half.
    Json rows(const Json &list, const Json &library, const Json &objects) const;

    LoomApi &m_api;
    Markers &m_markers;
    std::string m_terms, m_suggest;
    std::string m_state;   // searching, done, error, downloads
    uint64_t m_seq = 0, m_suggestSeq = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
