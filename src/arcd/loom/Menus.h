// loomd's item menus and selection bar (docs/arc-ipc.md, "Menus and edits"): Roon's own menu, built by loomd's code from ARC's
// objects, without the entries ARC has no way to do.
#pragma once

#include "Items.h"
#include "LoomApi.h"
#include "Markers.h"

namespace arc::loomapi {

class Menus {
public:
    Menus(LoomApi &api, Items &items, Markers &markers);

private:
    void open(const Json &args, Reply reply);
    Json one(const Item &item, const Json &hint) const;
    Json download(const Item &item) const;
    Json several(const std::string &kind, const std::vector<Item> &items, const Json &hint) const;
    Json queue(const Json &hint) const;
    void bar(const Json &args, Reply reply);
    void publish(const Json &menu, Reply reply);
    bool streaming() const;

    LoomApi &m_api;
    Items &m_items;
    Markers &m_markers;
    uint64_t m_seq = 0;   // the newest menu wins
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
