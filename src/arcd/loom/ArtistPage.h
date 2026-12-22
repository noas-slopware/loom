// loomd's `artist` prop from ARC's artist page, with the Discography, Recordings and Compositions tabs from /browse/artist.
#pragma once

#include "BrowseTab.h"
#include "LoomApi.h"
#include "Markers.h"

namespace arc::loomapi {

class ArtistPage {
public:
    ArtistPage(LoomApi &api, Library &library, Markers &markers);

private:
    void open(const std::string &id, Reply reply);
    void loadDiscography();
    void loadRecordings();
    void loadWorks();
    void render();
    Json overview(const Json &page) const;
    void addDiscography(Json &a) const;
    void addRecordings(Json &a) const;
    void addWorks(Json &a) const;

    LoomApi &m_api;
    Markers &m_markers;
    std::string m_id;
    BrowseTab m_discography, m_recordings, m_works;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
