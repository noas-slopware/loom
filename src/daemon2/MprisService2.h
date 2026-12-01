// MPRIS2 for loomd on sd-bus (src/daemon/MprisService.cpp without Qt): org.mpris.MediaPlayer2.loom
// at /org/mpris/MediaPlayer2 with the org.mpris.MediaPlayer2 and .Player interfaces, the same
// properties, methods, Seeked signal and hand-made PropertiesChanged batches. It steps aside
// (unregisters) while the DMS Roon extension owns org.mpris.MediaPlayer2.roon on the bus, and
// never registers in --dry-run (LOOM_DRY_RUN set). Settings: mpris/enabled; status prop mprisStatus;
// command setMprisEnabled {enabled}.
#pragma once

#include "DaemonState.h"

#include "base/Json.h"
#include "base/Signal.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

typedef struct sd_bus sd_bus;
typedef struct sd_bus_slot sd_bus_slot;
typedef struct sd_bus_message sd_bus_message;
typedef struct sd_bus_error sd_bus_error;

namespace loom::daemon2 {

class MprisService2 {
public:
    // busAddress: "" = the session bus (DBUS_SESSION_BUS_ADDRESS, else $XDG_RUNTIME_DIR/bus, like
    // QDBusConnection::sessionBus()); tests pass a private bus.
    explicit MprisService2(DaemonState &state, const std::string &busAddress = {});
    ~MprisService2();
    MprisService2(const MprisService2 &) = delete;
    MprisService2 &operator=(const MprisService2 &) = delete;

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }
    bool isActive() const { return m_registered; }
    bool isDmsDetected() const { return m_dmsDetected; }
    Json status() const;

    // What the properties read (public for tests).
    std::string playbackStatus() const;
    std::string loopStatus() const;
    bool shuffle() const;
    double volume() const;
    int64_t positionUs() const;

    static constexpr const char *kServiceName = "org.mpris.MediaPlayer2.loom";
    static constexpr const char *kDmsRoonService = "org.mpris.MediaPlayer2.roon";
    static constexpr const char *kObjectPath = "/org/mpris/MediaPlayer2";

private:
    // Metadata entries as D-Bus a{sv}: key -> (signature, value).
    struct MetaValue {
        char type = 's';         // 'o', 'x', 's', 'a' (as)
        std::string s;
        int64_t x = 0;
        std::vector<std::string> list;
        bool operator==(const MetaValue &) const = default;
        static MetaValue text(char type, std::string s) { MetaValue v; v.type = type; v.s = std::move(s); return v; }
        static MetaValue number(int64_t x) { MetaValue v; v.type = 'x'; v.x = x; return v; }
        static MetaValue strings(std::vector<std::string> l) { MetaValue v; v.type = 'a'; v.list = std::move(l); return v; }
    };
    using Metadata = std::map<std::string, MetaValue>;
    Metadata metadata() const;
    static int appendMetadata(sd_bus_message *m, const Metadata &md);

    void checkDmsService();
    void updateRegistration();
    void publishStatus();
    void syncPlaybackState();
    void emitSeeked();

    void setLoopStatus(const std::string &status);
    void setShuffle(bool on);
    void setVolume(double v);
    void seekOffsetUs(int64_t offsetUs);
    void setPositionUs(int64_t positionUs);

    // sd-bus vtable callbacks.
    static int onMethod(sd_bus_message *m, void *userdata, sd_bus_error *err);
    static int onGetProperty(sd_bus *bus, const char *path, const char *iface, const char *prop, sd_bus_message *reply,
                             void *userdata, sd_bus_error *err);
    static int onSetProperty(sd_bus *bus, const char *path, const char *iface, const char *prop, sd_bus_message *value,
                             void *userdata, sd_bus_error *err);
    static int onNameOwnerChanged(sd_bus_message *m, void *userdata, sd_bus_error *err);

    DaemonState &m_state;
    sd_bus *m_bus = nullptr;
    sd_bus_slot *m_rootSlot = nullptr;
    sd_bus_slot *m_playerSlot = nullptr;
    sd_bus_slot *m_watchSlot = nullptr;

    bool m_enabled = true;
    bool m_dmsDetected = false;
    bool m_registered = false;
    bool m_dryRun = false;

    std::string m_lastStatus;
    Metadata m_lastMetadata;
    std::string m_lastLoop;
    bool m_lastShuffle = false;
    double m_lastVolume = -1.0;

    std::vector<loom::base::ScopedConnection> m_conns;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
