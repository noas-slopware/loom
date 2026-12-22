// The profile's hearts, bans, library membership and Listen Later items (`/sync`), by object.
#pragma once

#include "LoomApi.h"

#include <set>

namespace arc::loomapi {

class Markers {
public:
    explicit Markers(LoomApi &api);
    // marker: favorite, banned, library, listenLater; type: album, track, artist, composition, folder...
    bool has(const std::string &marker, const std::string &type, const std::string &id) const;
    // favorite, banned, inLibrary and listenLater of a row.
    void mark(Json &row, const std::string &type, const std::string &id) const;

    loom::base::Signal<> changed;

private:
    void load();
    LoomApi &m_api;
    std::set<std::string> m_marks;   // "<marker> <type> <id>"
};

} // namespace arc::loomapi
