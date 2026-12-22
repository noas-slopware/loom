// loomd's `work` prop from ARC's composition page, with "All recordings" / Albums from /browse/composition.
#pragma once

#include "BrowseTab.h"
#include "LoomApi.h"
#include "Markers.h"

namespace arc::loomapi {

class WorkPage {
public:
    WorkPage(LoomApi &api, Library &library, Markers &markers);

private:
    void open(const std::string &id, Reply reply);
    void load();
    void render();
    Json overview(const Json &page) const;
    void addPerformances(Json &w) const;
    BrowseTab &tab() { return albums() ? m_albums : m_recordings; }
    bool albums() const { return loom::base::jstr(m_view, "view") == "albums"; }

    LoomApi &m_api;
    Markers &m_markers;
    std::string m_id;
    Json m_view = Json::object();
    int m_count = -1;   // "66 recordings": what the page's first list has
    BrowseTab m_recordings, m_albums;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
