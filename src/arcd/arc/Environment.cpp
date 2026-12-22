#include "Environment.h"

#include "base/Log.h"
#include "base/Loop.h"

#include <systemd/sd-bus.h>

#include <cstring>

namespace arc {

using namespace loom::base;

namespace {
constexpr const char *kNm = "org.freedesktop.NetworkManager";
constexpr const char *kNmPath = "/org/freedesktop/NetworkManager";
constexpr const char *kUp = "org.freedesktop.UPower";
constexpr const char *kUpPath = "/org/freedesktop/UPower";
constexpr const char *kUpDev = "org.freedesktop.UPower.Device";
constexpr const char *kUpDevPath = "/org/freedesktop/UPower/devices/DisplayDevice";
} // namespace

struct Environment::Ctx {
    Environment *self;
    std::string iface;
};

Environment::Environment(ipc::PropStore &props) : m_props(props)
{
    m_value = {{"metered", nullptr}, {"connectivity", nullptr}, {"network", "unknown"}, {"onBattery", nullptr},
               {"batteryPercent", nullptr}, {"charging", nullptr}};
    publish();
}

Environment::~Environment()
{
    for (sd_bus_slot *s : m_slots)
        sd_bus_slot_unref(s);
    if (m_bus) {
        sd_bus_detach_event(m_bus);
        sd_bus_flush_close_unref(m_bus);
    }
}

void Environment::start()
{
    // The system bus ($DBUS_SYSTEM_BUS_ADDRESS honoured). Without one everything stays unknown.
    if (sd_bus_open_system(&m_bus) < 0) {
        m_bus = nullptr;
        logInfo("arcd: no system bus: network and battery state unknown");
        return;
    }
    if (sd_bus_attach_event(m_bus, Loop::instance().event(), 0) < 0) {
        sd_bus_unref(m_bus);
        m_bus = nullptr;
        return;
    }
    auto match = [this](const std::string &rule, const std::string &iface) {
        auto ctx = std::make_unique<Ctx>(Ctx {this, iface});
        sd_bus_slot *slot = nullptr;
        if (sd_bus_add_match_async(m_bus, &slot, rule.c_str(), &Environment::onSignal, nullptr, ctx.get()) >= 0)
            m_slots.push_back(slot);
        m_ctx.push_back(std::move(ctx));
    };
    for (const auto &[svc, path] : {std::pair {kNm, kNmPath}, std::pair {kUp, kUpPath}, std::pair {kUp, kUpDevPath}})
        match(std::string("type='signal',sender='") + svc + "',path='" + path
                  + "',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged'",
              "");
    for (const char *svc : {kNm, kUp})
        match(std::string("type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='")
                  + svc + "'",
              std::string("owner:") + svc);
    readAll(kNm, kNmPath, kNm);
    readAll(kUp, kUpPath, kUp);
    readAll(kUp, kUpDevPath, kUpDev);
}

void Environment::readAll(const char *service, const char *path, const char *iface)
{
    if (!m_bus)
        return;
    auto ctx = std::make_unique<Ctx>(Ctx {this, iface});
    sd_bus_slot *slot = nullptr;
    if (sd_bus_call_method_async(m_bus, &slot, service, path, "org.freedesktop.DBus.Properties", "GetAll",
                                 &Environment::onGetAll, ctx.get(), "s", iface) >= 0)
        m_slots.push_back(slot);
    m_ctx.push_back(std::move(ctx));
}

int Environment::onGetAll(sd_bus_message *m, void *userdata, sd_bus_error *)
{
    auto *ctx = static_cast<Ctx *>(userdata);
    if (sd_bus_message_is_method_error(m, nullptr))
        return 0;   // the service is not there: stays unknown
    ctx->self->apply(ctx->iface, m);
    return 0;
}

int Environment::onSignal(sd_bus_message *m, void *userdata, sd_bus_error *)
{
    auto *ctx = static_cast<Ctx *>(userdata);
    Environment *self = ctx->self;
    if (ctx->iface.starts_with("owner:")) {
        const char *name = nullptr, *oldOwner = nullptr, *newOwner = nullptr;
        if (sd_bus_message_read(m, "sss", &name, &oldOwner, &newOwner) < 0)
            return 0;
        const bool nm = std::strcmp(name, kNm) == 0;
        if (newOwner && *newOwner) {
            if (nm) {
                self->readAll(kNm, kNmPath, kNm);
            } else {
                self->readAll(kUp, kUpPath, kUp);
                self->readAll(kUp, kUpDevPath, kUpDev);
            }
        } else {
            // Gone: unknown again.
            for (const char *k : nm ? std::initializer_list<const char *> {"metered", "connectivity"}
                                    : std::initializer_list<const char *> {"onBattery", "batteryPercent", "charging"})
                self->m_value[k] = nullptr;
            self->publish();
        }
        return 0;
    }
    const char *iface = nullptr;
    if (sd_bus_message_read(m, "s", &iface) < 0)
        return 0;
    self->apply(iface, m);
    return 0;
}

void Environment::apply(const std::string &iface, sd_bus_message *m)
{
    if (sd_bus_message_enter_container(m, 'a', "{sv}") <= 0)
        return;
    while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
        const char *key = nullptr;
        if (sd_bus_message_read(m, "s", &key) < 0)
            break;
        char type = 0;
        const char *contents = nullptr;
        if (sd_bus_message_peek_type(m, &type, &contents) < 0 || type != 'v' || !contents) {
            sd_bus_message_skip(m, "v");
            sd_bus_message_exit_container(m);
            continue;
        }
        const std::string k = key;
        Json v;
        if (sd_bus_message_enter_container(m, 'v', contents) > 0) {
            if (std::strcmp(contents, "u") == 0) {
                uint32_t u = 0;
                sd_bus_message_read(m, "u", &u);
                v = u;
            } else if (std::strcmp(contents, "b") == 0) {
                int b = 0;
                sd_bus_message_read(m, "b", &b);
                v = bool(b);
            } else if (std::strcmp(contents, "d") == 0) {
                double d = 0;
                sd_bus_message_read(m, "d", &d);
                v = d;
            } else {
                sd_bus_message_skip(m, contents);
            }
            sd_bus_message_exit_container(m);
        }
        sd_bus_message_exit_container(m);
        if (iface == kNm) {
            // Metered: 0 unknown, 1 yes, 2 no, 3 guess-yes, 4 guess-no. Connectivity: 0 unknown, 1 none, 2 portal, 3 limited, 4 full.
            if (k == "Metered" && v.is_number())
                m_value["metered"] = v.get<uint32_t>() == 1 || v.get<uint32_t>() == 3 ? Json(true)
                    : v.get<uint32_t>() == 0                                          ? Json()
                                                                                      : Json(false);
            else if (k == "Connectivity" && v.is_number())
                m_value["connectivity"] = v.get<uint32_t>() == 0 ? Json() : Json(v.get<uint32_t>());
        } else if (iface == kUp) {
            if (k == "OnBattery" && v.is_boolean())
                m_value["onBattery"] = v;
        } else if (iface == kUpDev) {
            // State: 1 charging, 2 discharging, 3 empty, 4 fully charged, 5 pending charge, 6 pending discharge.
            if (k == "Percentage" && v.is_number())
                m_value["batteryPercent"] = v;
            else if (k == "State" && v.is_number()) {
                const uint32_t s = v.get<uint32_t>();
                m_value["charging"] = s == 0 ? Json() : Json(s == 1 || s == 4 || s == 5);
            } else if (k == "IsPresent" && v.is_boolean() && !v.get<bool>()) {
                m_value["batteryPercent"] = nullptr;
                m_value["charging"] = nullptr;
            }
        }
    }
    sd_bus_message_exit_container(m);
    publish();
}

bool Environment::cellular() const { return jbool(m_value, "metered"); }

bool Environment::online() const
{
    const Json &c = jget(m_value, "connectivity");
    return !c.is_number() || c.get<int>() != 1;
}

bool Environment::batteryOk(double minFraction) const
{
    if (jget(m_value, "onBattery").is_boolean() && !jbool(m_value, "onBattery"))
        return true;
    if (jget(m_value, "charging").is_boolean() && jbool(m_value, "charging"))
        return true;
    const Json &p = jget(m_value, "batteryPercent");
    return !p.is_number() || p.get<double>() >= minFraction * 100.0;
}

void Environment::publish()
{
    m_value["network"] = !online() ? "none" : jget(m_value, "metered").is_null() ? (jget(m_value, "connectivity").is_null() ? "unknown" : "wifi")
                                     : cellular() ? "cellular" : "wifi";
    m_props.set("environment", m_value);
    changed.emit();
}

} // namespace arc
