// loomd's `artist` prop from ARC's artist page, with the Discography, Recordings and Compositions tabs from /browse/artist.
#pragma once

#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

namespace arc::loomapi {

class ArtistPage {
public:
    ArtistPage(LoomApi &api, Library &library, Markers &markers);

private:
    // One tab: the Core's groups of ids in its order, the objects read so far and how much of it shows.
    struct Tab {
        Json view = Json::object(), groups = Json::array(), info = Json::object();
        std::map<std::string, Json> objects;
        size_t limit = 0;      // recordings and compositions show this many
        uint64_t seq = 0;
        bool loading = false, loaded = false;
        std::string error;
    };
    void open(const std::string &id, Reply reply);
    void browse(Tab &tab, const std::string &list, const Json &args);
    void loadDiscography();
    void loadRecordings();
    void loadWorks();
    // Reads the objects of ids not read yet, then renders.
    void fetch(Tab &tab, const std::vector<std::string> &ids);
    void fetchShown(Tab &tab);
    Json object(const Tab &tab, const std::string &id) const;
    std::vector<Json> filtered(const Tab &tab, const std::string &type) const;   // the groups the view's text, Library and Favorites leave

    void render();
    Json overview(const Json &page) const;
    void addDiscography(Json &a) const;
    void addRecordings(Json &a) const;
    void addWorks(Json &a) const;
    Json recordingRow(const Json &group, const std::string &sort) const;

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::string m_id;
    Tab m_discography, m_recordings, m_works;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
