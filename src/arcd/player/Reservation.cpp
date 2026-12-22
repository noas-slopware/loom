#include "Reservation.h"

#include "base/Log.h"

#include <systemd/sd-bus.h>

#include <cerrno>
#include <cstring>
#include <poll.h>

namespace arc::player {

using namespace loom::base;

namespace {
constexpr const char *kInterface = "org.freedesktop.ReserveDevice1";
constexpr int32_t kPriority = 0;   // an ordinary application: sound servers hold theirs below that
} // namespace

struct Reservation::Vtable {
    static int requestRelease(sd_bus_message *m, void *, sd_bus_error *)
    {
        return sd_bus_reply_method_return(m, "b", 0);   // it plays; it lets go by itself when it stops
    }
    static int property(sd_bus *, const char *, const char *, const char *name, sd_bus_message *reply, void *userdata, sd_bus_error *)
    {
        const auto *self = static_cast<const Reservation *>(userdata);
        if (std::strcmp(name, "Priority") == 0)
            return sd_bus_message_append(reply, "i", kPriority);
        return sd_bus_message_append(reply, "s", std::strcmp(name, "ApplicationName") == 0 ? "Loom ARC" : self->m_deviceName.c_str());
    }
    static const sd_bus_vtable table[];
};

const sd_bus_vtable Reservation::Vtable::table[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("RequestRelease", "i", "b", &Vtable::requestRelease, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("Priority", "i", &Vtable::property, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("ApplicationName", "s", &Vtable::property, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("ApplicationDeviceName", "s", &Vtable::property, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_VTABLE_END,
};

bool Reservation::acquire(int card, const std::string &deviceName, std::string *holder)
{
    release();
    if (card < 0)
        return true;
    if (sd_bus_open_user(&m_bus) < 0) {
        m_bus = nullptr;
        logInfo("arcd: no session bus: the sound card isn't reserved");
        return true;
    }
    sd_bus_set_method_call_timeout(m_bus, 5'000'000);
    m_deviceName = deviceName;
    m_name = "org.freedesktop.ReserveDevice1.Audio" + std::to_string(card);
    const std::string path = "/org/freedesktop/ReserveDevice1/Audio" + std::to_string(card);
    sd_bus_add_object_vtable(m_bus, &m_slot, path.c_str(), kInterface, Vtable::table, this);
    int r = sd_bus_request_name(m_bus, m_name.c_str(), 0);
    if (r == -EEXIST) {
        sd_bus_error error = SD_BUS_ERROR_NULL;
        sd_bus_message *reply = nullptr;
        int granted = 0;
        r = sd_bus_call_method(m_bus, m_name.c_str(), path.c_str(), kInterface, "RequestRelease", &error, &reply, "i", kPriority);
        if (r >= 0)
            r = sd_bus_message_read(reply, "b", &granted);
        sd_bus_message_unref(reply);
        // An owner that went away meanwhile doesn't answer, and the name is free.
        const bool gone = r < 0 && sd_bus_error_has_name(&error, SD_BUS_ERROR_SERVICE_UNKNOWN);
        sd_bus_error_free(&error);
        r = granted || gone ? sd_bus_request_name(m_bus, m_name.c_str(), SD_BUS_NAME_REPLACE_EXISTING) : -EBUSY;
        if (r < 0) {
            char *app = nullptr;
            if (sd_bus_get_property_string(m_bus, m_name.c_str(), path.c_str(), kInterface, "ApplicationName", nullptr, &app) >= 0 && holder)
                *holder = app;
            std::free(app);
            m_name.clear();
            release();
            return false;
        }
    } else if (r < 0) {
        logWarning("arcd: the sound card can't be reserved: {}", std::strerror(-r));
        m_name.clear();
        release();
        return true;
    }
    return true;
}

void Reservation::release()
{
    if (!m_bus)
        return;
    if (!m_name.empty())
        sd_bus_release_name(m_bus, m_name.c_str());
    m_name.clear();
    sd_bus_slot_unref(m_slot);
    m_slot = nullptr;
    sd_bus_flush_close_unref(m_bus);
    m_bus = nullptr;
}

int Reservation::fd() const { return m_bus ? sd_bus_get_fd(m_bus) : -1; }

short Reservation::events() const
{
    const int e = m_bus ? sd_bus_get_events(m_bus) : 0;
    return short(e > 0 ? e : 0);
}

void Reservation::process()
{
    int r = 0;
    while (m_bus && (r = sd_bus_process(m_bus, nullptr)) > 0)
        ;
    if (r < 0) {   // the bus is gone: nobody left to reserve it from
        m_name.clear();
        release();
    }
}

} // namespace arc::player
