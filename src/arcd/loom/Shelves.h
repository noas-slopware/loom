// loomd's `shelf` calls (TIDAL, Qobuz, KKBOX, nugs): lists named by the Core's internal methods, from the Core's landing pages
// and their "view all" lists. Prop `services`: the ones the Core is signed in to.
#pragma once

#include "LoomApi.h"
#include "Markers.h"

#include "arc/Library.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arc::loomapi {

class Shelves {
public:
    Shelves(LoomApi &api, Library &library, Markers &markers);

private:
    using Done = std::function<void(bool ok, const Json &pageOrError)>;
    void loadServices();
    void load(const Json &args, Reply reply);
    void page(const std::string &name, const Json &args, Done done);   // one request for the shelves that ask at once
    void fill(const std::string &key, const std::string &member, const Json &items, const Json &objects);
    void fail(const std::string &key, const Json &args, const std::string &status);
    void homePlaylists();

    LoomApi &m_api;
    Library &m_library;
    Markers &m_markers;
    std::map<std::string, uint64_t> m_asked;   // the latest request of a shelf
    std::map<std::string, std::vector<Done>> m_pages;
    std::string m_homeShelf;   // the one Home shows from its own page
    std::string m_servicesFor;
    uint64_t m_seq = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
