// org.freedesktop.ReserveDevice1: the desktop's agreement on who has a sound card. Whoever holds the name is asked to
// let go, and may refuse; nothing is ever taken. Used from one thread (the ALSA output's), with a bus connection of its own.
#pragma once

#include <string>

typedef struct sd_bus sd_bus;
typedef struct sd_bus_slot sd_bus_slot;

namespace arc::player {

class Reservation {
public:
    Reservation() = default;
    ~Reservation() { release(); }
    Reservation(const Reservation &) = delete;
    Reservation &operator=(const Reservation &) = delete;

    // False: somebody keeps it; `holder` is their name. True as well without a session bus: there is nobody to ask, and
    // opening the device tells whether it is free.
    bool acquire(int card, const std::string &deviceName, std::string *holder);
    void release();   // after the device is closed

    // For the thread's poll().
    int fd() const;
    short events() const;
    void process();

    struct Vtable;

private:
    std::string m_name, m_deviceName;
    sd_bus *m_bus = nullptr;
    sd_bus_slot *m_slot = nullptr;
};

} // namespace arc::player
