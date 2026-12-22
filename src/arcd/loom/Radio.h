// loomd's Live Radio: the front page's lists, a category, a station and My Live Radio.
#pragma once

#include "Lists.h"
#include "LoomApi.h"

#include <string>
#include <vector>

namespace arc::loomapi {

// loomd's row of a station (the Core's Channel).
Json stationRow(const Json &station);

class Radio {
public:
    Radio(LoomApi &api, Lists &lists);

private:
    // What the lists of a page ask for; the Core sends all of them in one answer.
    struct Want {
        std::string category;   // "" on the front page
        std::vector<std::string> languages;
        int distance = 0;       // 0: the Core's own
    };
    Json requestOf(const Want &want) const;
    void ask(Want &want);
    void renderPage();
    void renderStation();
    void renderLibrary();
    void failed(const std::vector<std::string> &lists, const Json &page);   // prop modelStatus

    LoomApi &m_api;
    Want m_front, m_category;
    Want *m_asked = nullptr;
    bool m_scheduled = false;
    std::string m_station;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
