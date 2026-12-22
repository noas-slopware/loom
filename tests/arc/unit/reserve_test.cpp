// arcd's side of org.freedesktop.ReserveDevice1 against holders that let go, refuse or are gone. Run on a bus of its own
// (dbus-run-session), for a card number no machine has. "hold <0|1>": is such a holder until its input ends.
#include "player/Reservation.h"

#include <systemd/sd-bus.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <string>
#include <thread>

using arc::player::Reservation;

namespace {

constexpr int kCard = 97;
const char *kName = "org.freedesktop.ReserveDevice1.Audio97";
const char *kPath = "/org/freedesktop/ReserveDevice1/Audio97";
const char *kInterface = "org.freedesktop.ReserveDevice1";

void check(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    if (!ok)
        std::exit(1);
}

// Another program with the card.
struct Holder {
    bool grants;
    std::atomic<int> askedWith {-1000};
    std::atomic<bool> quit {false}, ready {false};
    std::thread thread;

    static int release(sd_bus_message *m, void *data, sd_bus_error *)
    {
        auto *self = static_cast<Holder *>(data);
        int32_t priority = 0;
        sd_bus_message_read(m, "i", &priority);
        self->askedWith = priority;
        return sd_bus_reply_method_return(m, "b", int(self->grants));
    }
    static int name(sd_bus *, const char *, const char *, const char *, sd_bus_message *reply, void *, sd_bus_error *)
    {
        return sd_bus_message_append(reply, "s", "Other Player");
    }
    explicit Holder(bool grants) : grants(grants), thread([this] {
        static const sd_bus_vtable table[] = {
            SD_BUS_VTABLE_START(0),
            SD_BUS_METHOD("RequestRelease", "i", "b", &Holder::release, SD_BUS_VTABLE_UNPRIVILEGED),
            SD_BUS_PROPERTY("ApplicationName", "s", &Holder::name, 0, 0),
            SD_BUS_VTABLE_END,
        };
        sd_bus *bus = nullptr;
        check(sd_bus_open_user(&bus) >= 0, "holder: bus");
        sd_bus_add_object_vtable(bus, nullptr, kPath, kInterface, table, this);
        check(sd_bus_request_name(bus, kName, SD_BUS_NAME_ALLOW_REPLACEMENT) >= 0, "holder: name");
        ready = true;
        while (!quit) {
            while (sd_bus_process(bus, nullptr) > 0)
                ;
            sd_bus_wait(bus, 50'000);
        }
        sd_bus_flush_close_unref(bus);
    }) {
        while (!ready)
            std::this_thread::yield();
    }
    ~Holder()
    {
        quit = true;
        thread.join();
    }
};

std::string owner(sd_bus *bus)
{
    sd_bus_creds *creds = nullptr;
    const char *unique = nullptr;
    std::string out;
    if (sd_bus_get_name_creds(bus, kName, SD_BUS_CREDS_UNIQUE_NAME, &creds) >= 0 && sd_bus_creds_get_unique_name(creds, &unique) >= 0)
        out = unique;
    sd_bus_creds_unref(creds);
    return out;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc == 3 && std::string(argv[1]) == "hold") {
        Holder h(std::string(argv[2]) == "1");
        std::puts("holding");
        std::fflush(stdout);
        while (std::getchar() != EOF)
            ;
        return 0;
    }
    sd_bus *bus = nullptr;
    check(sd_bus_open_user(&bus) >= 0, "bus");
    std::string who;
    {
        Reservation r;
        check(r.acquire(kCard, "DAC", &who) && !owner(bus).empty(), "a free card");
        // Someone asks for it: they are answered, and told no.
        std::atomic<bool> quit {false};
        std::thread serve([&] {
            while (!quit) {
                pollfd p {r.fd(), r.events(), 0};
                poll(&p, 1, 20);
                r.process();
            }
        });
        sd_bus_message *reply = nullptr;
        int granted = 1;
        check(sd_bus_call_method(bus, kName, kPath, kInterface, "RequestRelease", nullptr, &reply, "i", 10) >= 0
                  && sd_bus_message_read(reply, "b", &granted) >= 0 && !granted, "it isn't given away while it plays");
        sd_bus_message_unref(reply);
        char *app = nullptr;
        check(sd_bus_get_property_string(bus, kName, kPath, kInterface, "ApplicationName", nullptr, &app) >= 0 && std::string(app) == "Loom ARC", "it says who has it");
        std::free(app);
        quit = true;
        serve.join();
        r.release();
        check(owner(bus).empty(), "released");
    }
    {
        Holder h(true);
        const std::string before = owner(bus);
        Reservation r;
        check(r.acquire(kCard, "DAC", &who) && owner(bus) != before && h.askedWith == 0, "a holder that lets go");
    }
    {
        Holder h(false);
        const std::string before = owner(bus);
        Reservation r;
        check(!r.acquire(kCard, "DAC", &who) && who == "Other Player" && owner(bus) == before, "a holder that keeps it: named, and left alone");
        check(r.fd() < 0, "nothing is held then");
    }
    sd_bus_flush_close_unref(bus);
    return 0;
}
