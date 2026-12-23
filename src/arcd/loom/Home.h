// loomd's Home (docs/ipc-protocol.md, "Home") from the Core's /pages/home and the synced recents.
#pragma once

#include "Browsers.h"
#include "LoomApi.h"
#include "Markers.h"
#include "Objects.h"

#include "arc/Library.h"

#include "base/Loop.h"

#include <string>
#include <vector>

namespace arc::loomapi {

class Home {
public:
    Home(LoomApi &api, Library &library, Markers &markers, Browsers &browsers);

private:
    void load(Reply reply);
    void render();
    Json recents(const std::string &model);
    Json picks(const Json &fragment, const Json &objects) const;
    Json stats(const Json &fragment, const Json &objects) const;
    Json featured(const Json &fragments, const Json &objects) const;
    void statsMore(const std::string &kind, const std::string &period, Reply reply);
    Json statsRows(const Json &fragment, const Json &objects, const std::string &kind) const;

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    Browsers &m_browsers;
    Objects m_objects;
    std::string m_loadedFor;   // Core and profile Home was last fetched for by itself
    bool m_wanted = false;   // a frontend has asked for Home
    uint64_t m_statsSeq = 0;
    loom::base::Timer m_midnight;   // Daily Picks and mixes are a day's
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
