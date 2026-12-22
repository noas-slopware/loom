// loomd's Folders: the storage roots and favourite folders, one folder at a time, its heart, and "Go to folder".
#pragma once

#include "IdModel.h"
#include "Lists.h"
#include "LoomApi.h"
#include "Markers.h"

#include <map>
#include <string>

namespace arc::loomapi {

class Folders {
public:
    Folders(LoomApi &api, Lists &lists, Markers &markers);

    // The open folder as POST /folder/tracks wants it, in the order the page shows; {} while none is open.
    Json query() const;

private:
    void renderTop();
    void open(const std::string &location, const std::string &path, const std::string &filter, Reply reply);
    void render();
    Json header() const;
    void heart(bool favorite, bool banned, Reply reply);
    void goTo(const Json &args, Reply reply);
    std::pair<std::string, bool> order() const;   // the Core's key ("" when it has none for the column), descending

    LoomApi &m_api;
    Markers &m_markers;
    IdModel m_items;
    Json m_rows = Json::object();   // by row id: the page carries them all, the frontends ask for what they show
    std::string m_location, m_path, m_filter;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
