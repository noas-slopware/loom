// What the device says about its network and power, read-only from the system bus: NetworkManager's Metered and
// Connectivity (a metered connection counts as "cellular" for ARC's Wi-Fi-only and quality rules) and UPower's
// OnBattery and DisplayDevice (Smart Downloads' battery rule). Values arrive with GetAll and then only through
// PropertiesChanged / NameOwnerChanged signals: nothing polls. Never calls a method that changes anything.
//
// Prop: environment {metered, connectivity, network ("wifi"|"cellular"|"none"|"unknown"), onBattery, batteryPercent,
// charging}. Unknown values are null (no NetworkManager or UPower: the device counts as on Wi-Fi and charging).
#pragma once

#include "base/Json.h"
#include "base/Signal.h"
#include "ipc/PropStore.h"

#include <memory>

typedef struct sd_bus sd_bus;
typedef struct sd_bus_slot sd_bus_slot;
typedef struct sd_bus_message sd_bus_message;
typedef struct sd_bus_error sd_bus_error;

namespace arc {

using loom::base::Json;

class Environment {
public:
    explicit Environment(ipc::PropStore &props);
    ~Environment();
    void start();

    // Metered (NetworkManager Metered yes / guess-yes): ARC's "cellular".
    bool cellular() const;
    bool online() const;              // Connectivity is not "none" (unknown counts as online)
    bool batteryOk(double minFraction = 0.2) const;   // charging, on AC, or at least that much charge
    const Json &value() const { return m_value; }

    loom::base::Signal<> changed;

private:
    static int onSignal(sd_bus_message *m, void *userdata, sd_bus_error *err);
    static int onGetAll(sd_bus_message *m, void *userdata, sd_bus_error *err);
    void readAll(const char *service, const char *path, const char *iface);
    void apply(const std::string &iface, sd_bus_message *m);
    void publish();

    ipc::PropStore &m_props;
    sd_bus *m_bus = nullptr;
    std::vector<sd_bus_slot *> m_slots;
    Json m_value = Json::object();
    struct Ctx;
    std::vector<std::unique_ptr<Ctx>> m_ctx;
};

} // namespace arc
