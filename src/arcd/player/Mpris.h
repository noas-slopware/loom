// MPRIS2 on the session bus (sd-bus on the same sd-event loop): org.mpris.MediaPlayer2.Arc at
// /org/mpris/MediaPlayer2 with the root and Player interfaces.
#pragma once

#include "Player.h"

#include "base/Signal.h"

#include <string>

typedef struct sd_bus sd_bus;
typedef struct sd_bus_slot sd_bus_slot;

namespace arc::player {

class Mpris {
public:
    explicit Mpris(Player &player);
    ~Mpris();
    bool start();   // false when there is no session bus
    bool active() const { return m_bus != nullptr; }

    Player &player() { return m_player; }

private:
    void emitChanges();

    Player &m_player;
    sd_bus *m_bus = nullptr;
    sd_bus_slot *m_rootSlot = nullptr, *m_playerSlot = nullptr;
    std::string m_lastStatus, m_lastMeta, m_lastLoop;
    bool m_lastShuffle = false;
    double m_lastVolume = 1.0;
    loom::base::Lifetime m_life;
};

} // namespace arc::player
