// The objects a menu, a selection or an edit names (docs/arc-ipc.md, "Menus and edits"): loomd's kinds and ids as ARC's.
#pragma once

#include "Browsers.h"
#include "LoomApi.h"

#include "arc/Library.h"

#include <functional>
#include <string>
#include <vector>

namespace arc::loomapi {

struct Item {
    std::string kind;     // loomd's: album, track, artist, composer, work, performance, playlist, tag, genre, mix, station
    std::string type;     // ARC's object type: album, track, artist, composition, playlist, tag, genre; "" for the others
    std::string id;       // ARC's id; a queue row's or a recording's is its (first) track
    std::string row;      // a queue row's id
    std::vector<std::string> tracks;   // a recording's
    Json object;          // the Core's lite object, or a playlist's or tag's synced row

    std::string title() const;
};

class Items {
public:
    Items(LoomApi &api, Library &library, Browsers &browsers) : m_api(api), m_library(library), m_browsers(browsers) {}

    // The items of a call's {kind, oid | oids | all + page + except}; none named: the open page's own. `kind` "queueAll" takes {scope}.
    std::vector<Item> of(const Json &args) const;
    // The same with their objects read. An item that isn't there any more fails the whole call: nothing is done in part.
    void read(const Json &args, Reply failed, std::function<void(std::vector<Item>)> then);
    void read(std::vector<Item> items, Reply failed, std::function<void(std::vector<Item>)> then);

    // Local, tidal, qobuz... as in contentSource; "" for what has none.
    static std::string service(const Json &object);
    static bool local(const Json &object) { return service(object) == "local"; }

private:
    std::string open(const std::string &kind) const;
    Item item(const std::string &kind, const std::string &id) const;

    LoomApi &m_api;
    Library &m_library;
    Browsers &m_browsers;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
