// Artwork cache: Core image URLs need the pinned TLS, which frontends do not have, so arcd fetches
// them and hands out file paths under $XDG_CACHE_HOME/arc/images/.
#pragma once

#include "Session.h"

#include "ipc/Server.h"

#include <map>
#include <string>
#include <vector>

namespace arc {

class Images {
public:
    Images(Session &session, const Config &config);
    void registerCalls(ipc::Server &server);
    // uri: "api:image/..." or a full Core URL (token or scale already in); scale e.g. "300sq".
    void get(const std::string &uri, const std::string &scale, std::function<void(bool ok, const std::string &pathOrError)> done);
    // The cached file for uri+scale when it is there, else "".
    std::string cached(const std::string &uri, const std::string &scale) const;
    // Where downloads keep their covers: used when the Core cannot be asked (offline) or the fetch fails.
    void addFallbackDir(const std::string &dir);

private:
    std::string fileFor(const std::string &uri, const std::string &scale) const;
    std::string fallbackFor(const std::string &uri) const;
    std::vector<std::string> m_fallback;

    Session &m_session;
    std::string m_dir;
    std::map<std::string, std::vector<std::function<void(bool, const std::string &)>>> m_waiting;
};

} // namespace arc
