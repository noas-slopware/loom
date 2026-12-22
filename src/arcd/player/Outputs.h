// Where the audio goes: PipeWire's sinks as they come and go (the registry, events only: no polling), the one the user
// picked, and what is kept per output (volume, mute). The sinks play; this decides on what.
//
// Prop `outputs`: {selected, id, available, volume {type, value, muted}, rows [{id, name, icon, kind, isDefault, available}]}.
// `selected` is "default" (follow the system's output) or a row's id; `id` the device that means now.
#pragma once

#include "arc/Store.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <map>
#include <memory>
#include <string>

namespace arc::player {

using loom::base::Json;

inline constexpr const char *kDefaultOutput = "default";

// What a sink is told to play on.
struct OutputTarget {
    std::string node;       // PipeWire's node.name; "": its default sink
    std::string name;       // for messages
    double volume = 1.0;    // linear amplitude
    bool muted = false;
};

class Outputs {
public:
    // spec: the config's audioSink. Only "pipewire" has devices; the test sinks are one fixed output.
    Outputs(const std::string &spec, Store &store, ipc::PropStore &props);
    ~Outputs();
    void registerCalls(ipc::Server &server);
    void start();

    bool available() const;          // the picked output is there (the default always counts as there)
    OutputTarget target() const;
    // The slider as 0 to 1 (MPRIS); muted is 0.
    double fraction() const;
    void setFraction(double f);
    // The stream's volume was changed from outside (a mixer).
    void volumeSeen(double linear, bool muted);

    // The device in use: id, name, MUSE icon.
    std::function<void(const std::string &id, const std::string &name, const std::string &icon)> onDevice;
    loom::base::Signal<> targetChanged;    // another output was picked
    loom::base::Signal<> volumeChanged;    // from here
    loom::base::Signal<> lost;             // the picked output went away

    struct Impl;

private:
    struct Device {
        std::string id, node, name, icon;
    };
    friend struct OutputsBridge;
    void connect();
    void disconnected();
    void devicesChanged();
    void publish();
    void setVolume(double percent, bool muted);
    Json &saved();                         // {selected, name, icon, byId {id: {volume, muted}}}
    const Json &savedC() const;
    std::string selected() const;
    const Device *current() const;         // the device `selected` means, null when it isn't there
    Json volume() const;                   // {value, muted} of the picked output

    std::string m_spec;
    Store &m_store;
    ipc::PropStore &m_props;
    std::map<uint32_t, Device> m_devices;  // by PipeWire's global id
    std::string m_defaultNode;
    bool m_known = false;                  // the first list is complete
    bool m_wasAvailable = true;
    std::unique_ptr<Impl> m_impl;
    int m_inotify = -1;                    // the runtime directory: PipeWire's socket appears
    std::unique_ptr<loom::base::IoWatch> m_watch, m_socketWatch;
    loom::base::Timer m_retry;
    loom::base::Lifetime m_life;
};

} // namespace arc::player
