// Where the audio goes: PipeWire's sinks as they come and go (the registry, events only: no polling), the one the user
// picked, and what is kept per output (volume, mute). The sinks play; this decides on what.
//
// Prop `outputs`: {selected, id, available, volume {type, value, muted}, device {rate, format, bits, channels, softVolume}
// or null, rows [{id, name, icon, kind, isDefault, available, bitPerfect, exclusive}]}. `selected` is "default" (follow the
// system's output) or a row's id; `id` the device that means now; `device` how it really runs while a stream is open.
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
#include <vector>

namespace arc::player {

using loom::base::Json;

inline constexpr const char *kDefaultOutput = "default";

// What a sink is told to play on.
struct OutputTarget {
    std::string kind = "pipewire";
    std::string node;       // PipeWire's node.name; "": its default sink
    std::string name;       // for messages
    double volume = 1.0;    // linear amplitude
    bool muted = false;
    bool bitPerfect = false;    // MUSE, leveling and the stream's volume stay out of it
    bool exclusive = false;     // the device for this stream alone, at its rate
    bool integer = false;       // takes the source's integers
    bool operator==(const OutputTarget &) const = default;
    // The same way to play (all but the volume and the name).
    bool sameRoute(const OutputTarget &o) const
    {
        return kind == o.kind && node == o.node && bitPerfect == o.bitPerfect && exclusive == o.exclusive && integer == o.integer;
    }
};

// How the device runs, as it reports it: not what was asked for.
struct DeviceState {
    int rate = 0;               // 0: not known (yet)
    int channels = 0;
    int bits = 0;               // the samples' size; 32-bit float counts as 24
    std::string format;         // "S24LE"
    bool softVolume = false;    // a volume below 100 % (or mute) the sink applies to the samples itself
    bool operator==(const DeviceState &) const = default;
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
    // While a stream is open: follow what its device does (rate, format, its own volume).
    void setInUse(bool on);
    const DeviceState &device() const { return m_device; }
    // Other applications with a stream on the current output, for messages.
    std::vector<std::string> othersPlaying() const;
    // The slider as 0 to 1 (MPRIS); muted is 0.
    double fraction() const;
    void setFraction(double f);
    // The stream's volume was changed from outside (a mixer).
    void volumeSeen(double linear, bool muted);

    // The device in use: id, name, MUSE icon.
    std::function<void(const std::string &id, const std::string &name, const std::string &icon)> onDevice;
    loom::base::Signal<> targetChanged;    // another output, or another way to play on it
    loom::base::Signal<> deviceChanged;    // device()
    loom::base::Signal<> volumeChanged;    // from here
    loom::base::Signal<> lost;             // the picked output went away

    struct Impl;

private:
    struct Device {
        std::string id, node, name, icon;
        uint32_t global = 0;
        bool card = false;   // a sound card's sink
    };
    friend struct OutputsBridge;
    void connect();
    void disconnected();
    void devicesChanged();
    void publish();
    void checkTarget();
    void bindDevice();
    void setDevice(const DeviceState &d);
    bool bitPerfect(const std::string &id) const;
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
    std::map<uint32_t, std::string> m_streams;                    // playback streams: the application's name ("" = arcd)
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> m_links;    // output node, input node
    OutputTarget m_target;                 // as last announced
    DeviceState m_device;
    bool m_inUse = false;
    bool m_known = false;                  // the first list is complete
    bool m_wasAvailable = true;
    std::unique_ptr<Impl> m_impl;
    int m_inotify = -1;                    // the runtime directory: PipeWire's socket appears
    std::unique_ptr<loom::base::IoWatch> m_watch, m_socketWatch;
    loom::base::Timer m_retry;
    loom::base::Lifetime m_life;
};

} // namespace arc::player
