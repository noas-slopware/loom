// The Focus panel of loomd's library pages (docs/arc-ipc.md) from the Core's QueryInfo, and the applied values as its
// focusCriteria (docs/arc-protocol.md 5.1).
#pragma once

#include "Browsers.h"
#include "LoomApi.h"

#include <optional>
#include <string>

namespace arc::loomapi {

class Focus {
public:
    Focus(LoomApi &api, Browsers &browsers);

    // A page's view {focus, modes} as focusCriteria; only what differs from the defaults.
    static Json criteria(const std::string &page, const Json &view);

private:
    void watch(const std::string &page, bool on, Reply reply);
    void query();
    void show();
    void more(const Json &args, Reply reply);
    void genreTree(const std::string &name, Reply reply);
    Json columns() const;
    Json tags(const std::string &filter, const std::string &profile, const std::optional<bool> &shared) const;
    Json view() const;

    LoomApi &m_api;
    Browsers &m_browsers;
    std::string m_page = "albums";
    bool m_on = false;
    Json m_info;           // the Core's QueryInfo of m_page's view, null until it is here
    Json m_asked;          // what it was asked with
    uint64_t m_seq = 0, m_moreSeq = 0;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
