// arc-fake-system-bus: NetworkManager and UPower stand-ins on a private bus ($DBUS_SYSTEM_BUS_ADDRESS), for the
// download and Smart Downloads tests. It owns org.freedesktop.NetworkManager and org.freedesktop.UPower, serves their
// properties (GetAll, Get) and emits PropertiesChanged when a stdin line changes one:
//   metered <0..4>          NetworkManager Metered (1 yes, 2 no, 3 guess-yes, 4 guess-no)
//   connectivity <0..4>     NetworkManager Connectivity
//   battery <percent> <state>   DisplayDevice Percentage and State (1 charging, 2 discharging, 4 full)
//   onbattery <0|1>         UPower OnBattery
// Prints "ready" once both names are owned and "ok" after each change. Exits at end of stdin.
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/epoll.h>
#include <unistd.h>

namespace {

struct State {
    uint32_t metered = 2;
    uint32_t connectivity = 4;
    int onBattery = 0;
    double percentage = 80;
    uint32_t state = 4;
    int isPresent = 1;
    sd_bus *bus = nullptr;
    std::string line;
} g;

const sd_bus_vtable kNm[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("Metered", "u", nullptr, offsetof(State, metered), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("Connectivity", "u", nullptr, offsetof(State, connectivity), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_VTABLE_END};
const sd_bus_vtable kUp[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("OnBattery", "b", nullptr, offsetof(State, onBattery), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_VTABLE_END};
const sd_bus_vtable kDev[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("Percentage", "d", nullptr, offsetof(State, percentage), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("State", "u", nullptr, offsetof(State, state), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("IsPresent", "b", nullptr, offsetof(State, isPresent), SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_VTABLE_END};

void command(const std::string &l)
{
    char what[32] = {};
    double a = 0, b = 0;
    const int n = std::sscanf(l.c_str(), "%31s %lf %lf", what, &a, &b);
    if (n < 2)
        return;
    const std::string w = what;
    if (w == "metered") {
        g.metered = uint32_t(a);
        sd_bus_emit_properties_changed(g.bus, "/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", "Metered", nullptr);
    } else if (w == "connectivity") {
        g.connectivity = uint32_t(a);
        sd_bus_emit_properties_changed(g.bus, "/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", "Connectivity", nullptr);
    } else if (w == "battery" && n == 3) {
        g.percentage = a;
        g.state = uint32_t(b);
        sd_bus_emit_properties_changed(g.bus, "/org/freedesktop/UPower/devices/DisplayDevice", "org.freedesktop.UPower.Device",
                                       "Percentage", "State", nullptr);
    } else if (w == "onbattery") {
        g.onBattery = a != 0;
        sd_bus_emit_properties_changed(g.bus, "/org/freedesktop/UPower", "org.freedesktop.UPower", "OnBattery", nullptr);
    } else {
        return;
    }
    sd_bus_flush(g.bus);
    std::printf("ok\n");
    std::fflush(stdout);
}

int onStdin(sd_event_source *s, int fd, uint32_t, void *)
{
    char buf[4096];
    const ssize_t r = ::read(fd, buf, sizeof buf);
    if (r <= 0) {
        sd_event_exit(sd_event_source_get_event(s), 0);
        return 0;
    }
    g.line.append(buf, size_t(r));
    size_t nl;
    while ((nl = g.line.find('\n')) != std::string::npos) {
        command(g.line.substr(0, nl));
        g.line.erase(0, nl + 1);
    }
    return 0;
}

} // namespace

int main()
{
    sd_event *ev = nullptr;
    if (sd_event_default(&ev) < 0 || sd_bus_open_system(&g.bus) < 0) {
        std::fprintf(stderr, "fake-system-bus: no bus\n");
        return 1;
    }
    sd_bus_add_object_vtable(g.bus, nullptr, "/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", kNm, &g);
    sd_bus_add_object_vtable(g.bus, nullptr, "/org/freedesktop/UPower", "org.freedesktop.UPower", kUp, &g);
    sd_bus_add_object_vtable(g.bus, nullptr, "/org/freedesktop/UPower/devices/DisplayDevice", "org.freedesktop.UPower.Device", kDev, &g);
    if (sd_bus_request_name(g.bus, "org.freedesktop.NetworkManager", 0) < 0 || sd_bus_request_name(g.bus, "org.freedesktop.UPower", 0) < 0) {
        std::fprintf(stderr, "fake-system-bus: names taken\n");
        return 1;
    }
    sd_bus_attach_event(g.bus, ev, 0);
    sd_event_add_io(ev, nullptr, 0, EPOLLIN, onStdin, nullptr);
    std::printf("ready\n");
    std::fflush(stdout);
    sd_event_loop(ev);
    sd_bus_flush_close_unref(g.bus);
    sd_event_unref(ev);
    return 0;
}
