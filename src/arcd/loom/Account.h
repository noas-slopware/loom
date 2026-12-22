// loomd's Core, profile, connection and language props from arcd's session (docs/arc-ipc.md, "Core, settings and state").
#pragma once

#include "LoomApi.h"

namespace arc::loomapi {

class Account {
public:
    explicit Account(LoomApi &api);

private:
    void publish();
    void sendLanguages();

    LoomApi &m_api;
};

} // namespace arc::loomapi
