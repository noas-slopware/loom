#include "Outputs.h"

#include "Alsa.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/debug/types.h>
#include <spa/param/audio/dsd-utils.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/audio/type-info.h>
#include <spa/param/props.h>
#include <spa/pod/iter.h>
#include <spa/utils/result.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <unistd.h>

namespace arc::player {

using namespace loom::base;

// PipeWire on the main loop: its own loop's descriptor is watched and run when it has something.
struct Outputs::Impl {
    Outputs *owner = nullptr;
    pw_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_registry *registry = nullptr;
    pw_metadata *metadata = nullptr;
    spa_hook coreListener {}, registryListener {}, metadataListener {};
    int firstSync = 0;
    // The sink in use, bound to hear its Format and Props.
    pw_node *node = nullptr;
    uint32_t nodeId = SPA_ID_INVALID;
    bool nodeIsCard = false;
    spa_hook nodeListener {};
    DeviceState device;
    // Another look at a sink, for what it takes; over when the server has answered.
    pw_node *asked = nullptr;
    uint32_t askedId = SPA_ID_INVALID;
    spa_hook askedListener {};
    int askedSync = 0, askedDsd = 0;

    void endAsking()
    {
        if (asked) {
            spa_hook_remove(&askedListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy *>(asked));
        }
        asked = nullptr;
        askedId = SPA_ID_INVALID;
    }
    void unbind()
    {
        if (node) {
            spa_hook_remove(&nodeListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy *>(node));
        }
        node = nullptr;
        nodeId = SPA_ID_INVALID;
        device = {};
    }
    bool dead = false;      // the connection is gone: taken down after the callback that found out

    ~Impl()
    {
        pw_loop_enter(loop);
        unbind();
        endAsking();
        if (metadata) {
            spa_hook_remove(&metadataListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy *>(metadata));
        }
        if (registry) {
            spa_hook_remove(&registryListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy *>(registry));
        }
        if (core) {
            spa_hook_remove(&coreListener);
            pw_core_disconnect(core);
        }
        if (context)
            pw_context_destroy(context);
        pw_loop_leave(loop);
        pw_loop_destroy(loop);
    }
};

struct OutputsBridge {
    static void added(Outputs *o, uint32_t id, const spa_dict *props);
    static void removed(Outputs *o, uint32_t id);
    static void defaultNode(Outputs *o, const char *value);
    static void link(Outputs *o, uint32_t id, uint32_t from, uint32_t to) { o->m_links[id] = {from, to}; }
    static void device(Outputs *o, const DeviceState &d) { o->setDevice(d); }
    static void dsd(Outputs *o, uint32_t id, int rate)
    {
        const auto it = o->m_devices.find(id);
        if (it == o->m_devices.end())
            return;
        it->second.dsdRate = rate;
        const OutputTarget now = o->target();
        if (now.dsdRate != std::exchange(o->m_target.dsdRate, now.dsdRate))
            o->dsdChanged.emit();
    }
    static void complete(Outputs *o)
    {
        o->m_known = true;
        o->devicesChanged();
    }
};

namespace {

// MUSE's device icon for a PipeWire sink [impl]: Bluetooth, USB, headphones by name, else a speaker.
std::string iconFor(const std::string &name, const std::string &desc)
{
    const auto has = [](const std::string &s, const char *x) { return s.find(x) != std::string::npos; };
    if (name.starts_with("bluez_output."))
        return "genericBluetooth";
    if (has(name, ".usb-"))
        return "usbDAC";
    if (has(desc, "Headphone") || has(desc, "Headset") || has(name, "headphone"))
        return "headphones";
    if (has(name, "hdmi") || has(desc, "HDMI"))
        return "hdmi";
    return "speaker";
}

// A slider's 0 to 100 as PipeWire's and PulseAudio's mixers show it: cubic.
double linearOf(double percent) { return std::pow(std::clamp(percent, 0.0, 100.0) / 100.0, 3); }
double percentOf(double linear) { return std::round(std::cbrt(std::clamp(linear, 0.0, 1.0)) * 100.0); }

const pw_metadata_events kMetadataEvents = [] {
    pw_metadata_events e {};
    e.version = PW_VERSION_METADATA_EVENTS;
    e.property = [](void *data, uint32_t subject, const char *key, const char *, const char *value) {
        if (subject == PW_ID_CORE && (!key || std::strcmp(key, "default.audio.sink") == 0))   // no key: all of them are gone
            OutputsBridge::defaultNode(static_cast<Outputs::Impl *>(data)->owner, key ? value : nullptr);
        return 0;
    };
    return e;
}();

const pw_registry_events kRegistryEvents = [] {
    pw_registry_events e {};
    e.version = PW_VERSION_REGISTRY_EVENTS;
    e.global = [](void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props) {
        auto *impl = static_cast<Outputs::Impl *>(data);
        if (!props)
            return;
        if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
            OutputsBridge::added(impl->owner, id, props);
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0 && !impl->metadata) {
            const char *name = spa_dict_lookup(props, "metadata.name");
            if (!name || std::strcmp(name, "default") != 0)
                return;
            impl->metadata = static_cast<pw_metadata *>(pw_registry_bind(impl->registry, id, type, PW_VERSION_METADATA, 0));
            if (impl->metadata)
                pw_metadata_add_listener(impl->metadata, &impl->metadataListener, &kMetadataEvents, impl);
            impl->firstSync = pw_core_sync(impl->core, PW_ID_CORE, impl->firstSync);   // its values are part of the first list
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Link) == 0) {
            const char *from = spa_dict_lookup(props, PW_KEY_LINK_OUTPUT_NODE), *to = spa_dict_lookup(props, PW_KEY_LINK_INPUT_NODE);
            if (from && to)
                OutputsBridge::link(impl->owner, id, uint32_t(std::atoi(from)), uint32_t(std::atoi(to)));
        }
    };
    e.global_remove = [](void *data, uint32_t id) { OutputsBridge::removed(static_cast<Outputs::Impl *>(data)->owner, id); };
    return e;
}();

void onNodeParam(void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param)
{
    auto *impl = static_cast<Outputs::Impl *>(data);
    DeviceState &d = impl->device;
    if (id == SPA_PARAM_Format) {
        d.rate = d.channels = d.bits = 0;
        d.format.clear();
        uint32_t type = 0, subtype = 0;
        if (!param || spa_format_parse(param, &type, &subtype) < 0 || type != SPA_MEDIA_TYPE_audio) {
            // idle: no format
        } else if (subtype == SPA_MEDIA_SUBTYPE_raw) {
            spa_audio_info_raw info {};
            if (spa_format_audio_raw_parse(param, &info) >= 0) {
                d.rate = int(info.rate);
                d.channels = int(info.channels);
                if (const char *n = spa_debug_type_find_short_name(spa_type_audio_format, info.format))
                    d.format = n;
                const auto has = [&d](const char *x) { return d.format.find(x) != std::string::npos; };
                d.bits = has("F64") || has("S32") || has("U32") ? 32 : has("F32") || has("24") ? 24 : has("20") ? 20 : has("18") ? 18 : has("16") ? 16 : has("8") ? 8 : 0;
            }
        } else if (subtype == SPA_MEDIA_SUBTYPE_dsd) {
            spa_audio_info_dsd info {};
            if (spa_format_audio_dsd_parse(param, &info) >= 0) {
                d.rate = int(info.rate) * 8;   // bytes per second and channel
                d.channels = int(info.channels);
                d.bits = 1;
                d.format = "DSD";
            }
        }
    } else if (id == SPA_PARAM_Props && param) {
        // A sound card's sink (its profile's device) has the part of the volume its hardware can't do in softVolumes. Any
        // other sink applies channelVolumes itself and leaves softVolumes at 1.
        const auto level = [param](uint32_t key, bool *found) {
            float volumes[SPA_AUDIO_MAX_CHANNELS];
            const spa_pod_prop *p = spa_pod_find_prop(param, nullptr, key);
            const uint32_t n = p ? spa_pod_copy_array(&p->value, SPA_TYPE_Float, volumes, SPA_AUDIO_MAX_CHANNELS) : 0;
            *found = n > 0;
            return std::any_of(volumes, volumes + n, [](float v) { return std::abs(v - 1.0f) > 1e-6f; });
        };
        bool found = false, muted = false;
        const bool changed = level(impl->nodeIsCard ? SPA_PROP_softVolumes : SPA_PROP_channelVolumes, &found);
        if (!found)
            return;   // a Props object about something else (a sink has several)
        if (const spa_pod_prop *p = spa_pod_find_prop(param, nullptr, impl->nodeIsCard ? SPA_PROP_softMute : SPA_PROP_mute))
            spa_pod_get_bool(&p->value, &muted);
        d.softVolume = changed || muted;
    } else {
        return;
    }
    OutputsBridge::device(impl->owner, d);
}

const pw_node_events kNodeEvents = [] {
    pw_node_events e {};
    e.version = PW_VERSION_NODE_EVENTS;
    e.param = onNodeParam;
    e.info = [](void *data, const pw_node_info *info) {
        auto *impl = static_cast<Outputs::Impl *>(data);
        if (!info || !(info->change_mask & PW_NODE_CHANGE_MASK_PROPS) || !info->props)
            return;
        const char *api = spa_dict_lookup(info->props, PW_KEY_DEVICE_API);
        impl->device.card = api && std::strcmp(api, "alsa") == 0;
        OutputsBridge::device(impl->owner, impl->device);
    };
    return e;
}();

const pw_node_events kAskedEvents = [] {
    pw_node_events e {};
    e.version = PW_VERSION_NODE_EVENTS;
    e.param = [](void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param) {
        auto *impl = static_cast<Outputs::Impl *>(data);
        uint32_t type = 0, subtype = 0;
        if (id != SPA_PARAM_EnumFormat || !param || spa_format_parse(param, &type, &subtype) < 0 || subtype != SPA_MEDIA_SUBTYPE_dsd)
            return;
        const spa_pod_prop *rate = spa_pod_find_prop(param, nullptr, SPA_FORMAT_AUDIO_rate);
        if (!rate)
            return;
        uint32_t n = 0, choice = 0;
        const spa_pod *values = spa_pod_get_values(&rate->value, &n, &choice);
        if (SPA_POD_TYPE(values) != SPA_TYPE_Int)
            return;
        const auto *v = static_cast<const int32_t *>(SPA_POD_BODY_CONST(values));
        for (uint32_t i = 0; i < n; ++i)
            impl->askedDsd = std::max(impl->askedDsd, int(std::min<int64_t>(int64_t(v[i]) * 8, INT32_MAX)));   // bytes per second
    };
    return e;
}();

const pw_core_events kCoreEvents = [] {
    pw_core_events e {};
    e.version = PW_VERSION_CORE_EVENTS;
    e.done = [](void *data, uint32_t id, int seq) {
        auto *impl = static_cast<Outputs::Impl *>(data);
        if (id == PW_ID_CORE && seq == impl->firstSync)
            OutputsBridge::complete(impl->owner);
        if (id == PW_ID_CORE && impl->asked && seq == impl->askedSync) {
            const uint32_t node = impl->askedId;
            impl->endAsking();
            OutputsBridge::dsd(impl->owner, node, impl->askedDsd);
        }
    };
    e.error = [](void *data, uint32_t id, int, int res, const char *) {
        if (id == PW_ID_CORE && res == -EPIPE)
            static_cast<Outputs::Impl *>(data)->dead = true;
    };
    return e;
}();

std::string runtimeDir()
{
    for (const char *k : {"PIPEWIRE_RUNTIME_DIR", "XDG_RUNTIME_DIR"})
        if (const char *v = std::getenv(k); v && *v)
            return v;
    return {};
}

} // namespace

void OutputsBridge::added(Outputs *o, uint32_t id, const spa_dict *props)
{
    const char *cls = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS), *node = spa_dict_lookup(props, PW_KEY_NODE_NAME);
    if (cls && std::strcmp(cls, "Stream/Output/Audio") == 0) {
        const char *app = spa_dict_lookup(props, PW_KEY_APP_NAME);
        o->m_streams[id] = node && std::strcmp(node, "arcd") == 0 ? "" : app && *app ? app : node ? node : "another app";
        return;
    }
    if (!cls || !node || (std::strcmp(cls, "Audio/Sink") != 0 && std::strcmp(cls, "Audio/Duplex") != 0))
        return;
    const char *desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION), *nick = spa_dict_lookup(props, PW_KEY_NODE_NICK);
    const std::string name = desc && *desc ? desc : nick && *nick ? nick : node;
    o->m_devices[id] = {std::string("pipewire:") + node, node, name, iconFor(node, name), id,
                        spa_dict_lookup(props, "card.profile.device") != nullptr};
    o->refreshCards();   // a monitor's sound comes and goes without a change in /dev/snd
    o->devicesChanged();
}

void OutputsBridge::removed(Outputs *o, uint32_t id)
{
    o->m_streams.erase(id);
    o->m_links.erase(id);
    if (o->m_devices.erase(id))
        o->devicesChanged();
}

void OutputsBridge::defaultNode(Outputs *o, const char *value)
{
    std::string name;
    if (value)
        name = jstr(parseJson(value), "name");
    if (name == o->m_defaultNode)
        return;
    o->m_defaultNode = name;
    o->devicesChanged();
}

Outputs::Outputs(const std::string &spec, Store &store, ipc::PropStore &props) : m_spec(spec.empty() ? "pipewire" : spec), m_store(store), m_props(props)
{
    m_retry.setSingleShot(true);
    m_retry.setCallback([this] { connect(); });
}

Outputs::~Outputs()
{
    m_socketWatch.reset();
    if (m_inotify >= 0)
        ::close(m_inotify);
}

void Outputs::start()
{
    if (m_spec != "pipewire") {
        const std::string kind = m_spec.starts_with("file:") ? "file" : "null";
        m_devices[0] = {"arcd:" + kind, "", "Test output", "speaker"};
        m_known = true;
        m_target = target();
        return publish();
    }
    m_alsa = std::make_unique<AlsaCards>([this] { refreshCards(); });
    refreshCards();
    pw_init(nullptr, nullptr);
    // PipeWire may start later, or again: its socket appears.
    if (const std::string dir = runtimeDir(); !dir.empty())
        if (const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC); fd >= 0) {
            m_inotify = fd;
            if (inotify_add_watch(fd, dir.c_str(), IN_CREATE | IN_MOVED_TO) >= 0) {
                m_socketWatch = std::make_unique<IoWatch>(fd, EPOLLIN, [this, fd](uint32_t) {
                    alignas(inotify_event) char buf[4096];
                    bool socket = false;
                    for (ssize_t n; (n = ::read(fd, buf, sizeof buf)) > 0;)
                        for (ssize_t at = 0; at < n;) {
                            const auto *ev = reinterpret_cast<const inotify_event *>(buf + at);
                            socket |= ev->len && std::strcmp(ev->name, "pipewire-0") == 0;
                            at += ssize_t(sizeof(inotify_event) + ev->len);
                        }
                    if (socket && !m_impl)
                        m_retry.start(300);   // the file is there a moment before anyone listens on it
                });
            }
        }
    publish();
    connect();
}

void Outputs::connect()
{
    if (m_impl)
        return;
    auto impl = std::make_unique<Impl>();
    impl->owner = this;
    impl->loop = pw_loop_new(nullptr);
    pw_loop_enter(impl->loop);
    pw_properties *props = pw_properties_new(PW_KEY_APP_NAME, "Loom ARC", nullptr);
    impl->context = pw_context_new(impl->loop, nullptr, 0);
    impl->core = impl->context ? pw_context_connect(impl->context, props, 0) : nullptr;
    if (!impl->context)
        pw_properties_free(props);
    if (impl->core) {
        pw_core_add_listener(impl->core, &impl->coreListener, &kCoreEvents, impl.get());
        impl->registry = pw_core_get_registry(impl->core, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(impl->registry, &impl->registryListener, &kRegistryEvents, impl.get());
        impl->firstSync = pw_core_sync(impl->core, PW_ID_CORE, 0);
    }
    pw_loop_leave(impl->loop);
    if (!impl->core) {
        logInfo("arcd: PipeWire isn't there");
        m_known = true;
        return devicesChanged();
    }
    m_impl = std::move(impl);
    const auto run = [this] {
        Impl *i = m_impl.get();
        pw_loop_enter(i->loop);
        while (pw_loop_iterate(i->loop, 0) > 0 && !i->dead)
            ;
        pw_loop_leave(i->loop);
        if (i->dead)
            Loop::instance().invokeLater([this] { disconnected(); }, m_life.guard());
    };
    m_watch = std::make_unique<IoWatch>(pw_loop_get_fd(m_impl->loop), EPOLLIN, [run](uint32_t) { run(); });
    run();
}

void Outputs::disconnected()
{
    if (!m_impl || !m_impl->dead)
        return;
    logInfo("arcd: PipeWire is gone");
    m_watch.reset();
    m_impl.reset();
    m_devices.clear();
    m_streams.clear();
    m_links.clear();
    m_defaultNode.clear();
    m_device = {};
    devicesChanged();
    // A restart under systemd keeps the socket, so nothing new appears in the directory: ask once. Refused, the watch waits.
    m_retry.start(1000);
}

Json &Outputs::saved()
{
    Json &s = m_store["outputs"];
    if (!s.is_object())
        s = Json::object();
    return s;
}

const Json &Outputs::savedC() const { return jget(static_cast<const Store &>(m_store).data(), "outputs"); }

std::string Outputs::selected() const { return m_spec != "pipewire" ? kDefaultOutput : jstrOr(savedC(), "selected", kDefaultOutput); }

const Outputs::Device *Outputs::current() const
{
    if (m_spec != "pipewire")
        return m_devices.empty() ? nullptr : &m_devices.begin()->second;
    const std::string want = selected();
    for (const Device &d : m_cards)
        if (d.id == want)
            return &d;
    for (const auto &[id, d] : m_devices)
        if (want == kDefaultOutput ? d.node == m_defaultNode : d.id == want)
            return &d;
    return nullptr;
}

bool Outputs::available() const { return (!m_known && !selected().starts_with("alsa:")) || selected() == kDefaultOutput || current(); }

// Off until asked for on PipeWire, where it keeps other apps out; what ALSA is there for otherwise.
bool Outputs::bitPerfect(const std::string &id) const
{
    return jboolOr(jget(jget(savedC(), "byId"), id), "bitPerfect", id.starts_with("alsa:"));
}

Json Outputs::volume() const
{
    if (m_mixer && m_mixer->valid())
        return {{"value", int(m_mixer->percent())}, {"muted", m_mixer->muted()}};
    const Json &v = jget(jget(savedC(), "byId"), selected());
    return {{"value", jget(v, "volume").is_number() ? v["volume"] : Json(100)}, {"muted", jbool(v, "muted")}};
}

OutputTarget Outputs::target() const
{
    OutputTarget t;
    const std::string want = selected();
    if (want != kDefaultOutput)
        t.node = want.substr(want.find(':') + 1);
    const Device *d = current();
    t.name = d ? d->name : want == kDefaultOutput ? "" : jstrOr(savedC(), "name", t.node);
    const Json v = volume();
    t.volume = linearOf(jdouble(v, "value"));
    t.muted = jbool(v, "muted");
    if (m_spec != "pipewire")
        t.kind = d ? d->id.substr(d->id.find(':') + 1) : "file";
    else if (want.starts_with("alsa:")) {
        const Json &known = jget(jget(savedC(), "byId"), want);
        t.kind = "alsa";
        t.exclusive = t.integer = true;
        t.bitPerfect = bitPerfect(want);
        for (const Json &rate : jget(known, "rates"))
            if (rate.is_number_integer())
                t.rates.push_back(rate.get<int>());
        t.channels = jint(known, "channels");
        t.volume = 1.0;   // the card's own, or none
        t.muted = false;
        return t;
    }
    if (d && bitPerfect(d->id)) {
        t.bitPerfect = true;
        t.integer = t.kind != "pipewire";   // its graph is 32-bit float, which holds 24-bit samples exactly
        if (t.kind == "pipewire") {
            t.exclusive = true;
            t.node = d->node;   // this very one, also when it was only the system's choice
            t.dsdRate = std::max(0, d->dsdRate);
        }
        t.volume = 1.0;
        t.muted = false;
    }
    return t;
}

void Outputs::devicesChanged()
{
    if (!m_known && !selected().starts_with("alsa:"))
        return;
    openMixer();
    if (const Device *d = current(); d && onDevice)
        onDevice(d->id, d->name, d->icon);
    if (m_inUse)
        bindDevice();
    const bool there = available();
    publish();
    if (std::exchange(m_wasAvailable, there) && !there)
        return lost.emit();
    checkTarget();
}

// The volume control of the picked ALSA device, for as long as it is picked and there.
void Outputs::openMixer()
{
    const Device *d = current();
    const std::string want = d && d->id.starts_with("alsa:") ? d->node : std::string();
    if (want == m_mixerOf)
        return;
    m_mixerOf = want;
    m_mixer.reset();
    if (!want.empty())
        m_mixer = std::make_unique<AlsaMixer>(want, [this] {
            publish();
            volumeChanged.emit();
        });
}

void Outputs::refreshCards()
{
    if (!m_alsa)
        return;
    std::vector<Device> now;
    for (const AlsaDevice &a : m_alsa->list())
        now.push_back({"alsa:" + a.pcm, a.pcm, a.name, a.icon});
    const bool same = now.size() == m_cards.size() && std::equal(now.begin(), now.end(), m_cards.begin(), [](const Device &a, const Device &b) {
        return a.id == b.id && a.name == b.name;
    });
    if (same)
        return;
    m_cards = std::move(now);
    devicesChanged();
}

bool Outputs::setCapabilities(const std::string &id, const std::vector<int> &rates, int channels)
{
    Json &v = saved()["byId"][id];
    if (jget(v, "rates") == Json(rates) && jint(v, "channels") == channels)
        return false;
    v["rates"] = rates;
    v["channels"] = channels;
    m_store.save();
    m_target = target();
    return true;
}

// The system's output changed under "default", or an option did: play the new way.
void Outputs::checkTarget()
{
    askDsd();
    const OutputTarget now = target();
    if (now.sameRoute(std::exchange(m_target, now)))
        return;
    targetChanged.emit();
}

void Outputs::setInUse(bool on)
{
    if (m_inUse == on)
        return;
    m_inUse = on;
    m_turnedDown = false;   // a new stream starts at 100 %
    bindDevice();
}

// Whether the picked sink takes DSD, once it is to be played on bit-perfect.
void Outputs::askDsd()
{
    const Device *d = m_impl ? current() : nullptr;
    if (!d || !d->id.starts_with("pipewire:") || d->dsdRate >= 0 || !bitPerfect(d->id) || m_impl->askedId == d->global)
        return;
    pw_loop_enter(m_impl->loop);
    m_impl->endAsking();
    m_impl->askedDsd = 0;
    m_impl->asked = static_cast<pw_node *>(pw_registry_bind(m_impl->registry, d->global, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
    if (m_impl->asked) {
        m_impl->askedId = d->global;
        pw_node_add_listener(m_impl->asked, &m_impl->askedListener, &kAskedEvents, m_impl.get());
        pw_node_enum_params(m_impl->asked, 0, SPA_PARAM_EnumFormat, 0, UINT32_MAX, nullptr);
        m_impl->askedSync = pw_core_sync(m_impl->core, PW_ID_CORE, 0);
    }
    pw_loop_iterate(m_impl->loop, 0);   // sends it
    pw_loop_leave(m_impl->loop);
}

void Outputs::bindDevice()
{
    if (!m_impl)
        return;
    const Device *d = m_inUse ? current() : nullptr;
    if (d && !d->id.starts_with("pipewire:"))
        d = nullptr;
    const uint32_t want = d ? d->global : SPA_ID_INVALID;
    if (want == m_impl->nodeId)
        return;
    pw_loop_enter(m_impl->loop);
    m_impl->unbind();
    if (d) {
        m_impl->nodeId = want;
        m_impl->nodeIsCard = d->card;
        m_impl->node = static_cast<pw_node *>(pw_registry_bind(m_impl->registry, want, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        if (m_impl->node) {
            pw_node_add_listener(m_impl->node, &m_impl->nodeListener, &kNodeEvents, m_impl.get());
            uint32_t ids[] = {SPA_PARAM_Format, SPA_PARAM_Props};
            pw_node_subscribe_params(m_impl->node, ids, 2);
        }
    }
    pw_loop_iterate(m_impl->loop, 0);   // sends it: nothing else runs this loop until something arrives
    pw_loop_leave(m_impl->loop);
    setDevice({});
}

void Outputs::setDevice(const DeviceState &d)
{
    if (d == m_device)
        return;
    m_device = d;
    publish();
    deviceChanged.emit();
}

std::vector<std::string> Outputs::othersPlaying() const
{
    std::vector<std::string> out;
    const Device *d = current();
    for (const auto &[id, link] : m_links)
        if (const auto s = m_streams.find(link.first); d && link.second == d->global && s != m_streams.end() && !s->second.empty()
            && std::find(out.begin(), out.end(), s->second) == out.end())
            out.push_back(s->second);
    return out;
}

void Outputs::publish()
{
    const std::string want = selected();
    const Device *now = current();
    Json rows = Json::array();
    std::vector<const Device *> sorted;
    for (const auto &[id, d] : m_devices)
        sorted.push_back(&d);
    for (const Device &d : m_cards)
        sorted.push_back(&d);
    std::sort(sorted.begin(), sorted.end(), [](const Device *a, const Device *b) { 
        const bool x = a->id.starts_with("alsa:"), y = b->id.starts_with("alsa:");   // PipeWire's first
        return std::tie(x, a->name, a->id) < std::tie(y, b->name, b->id);
    });
    for (const Device *d : sorted)
        rows.push_back({{"id", d->id}, {"name", d->name}, {"icon", d->icon}, {"kind", d->id.substr(0, d->id.find(':'))},
                        {"isDefault", m_spec != "pipewire" || (d->id.starts_with("pipewire:") && d->node == m_defaultNode)}, {"available", true},
                        {"bitPerfect", bitPerfect(d->id)}, {"exclusive", m_spec == "pipewire" && (d->id.starts_with("alsa:") || bitPerfect(d->id))}});
    if (want != kDefaultOutput && !now)   // picked, and unplugged: still in the list
        rows.push_back({{"id", want}, {"name", jstrOr(savedC(), "name", want)}, {"icon", jstrOr(savedC(), "icon", "speaker")}, {"kind", want.substr(0, want.find(':'))},
                        {"isDefault", false}, {"available", false}, {"bitPerfect", bitPerfect(want)}, {"exclusive", want.starts_with("alsa:") || bitPerfect(want)}});
    Json v = volume();
    v["type"] = volumeType();
    Json device;
    if (m_device.rate > 0)
        device = {{"rate", m_device.rate}, {"format", m_device.format}, {"bits", m_device.bits}, {"channels", m_device.channels}, {"softVolume", m_device.softVolume}};
    m_props.set("outputs", {{"selected", want}, {"id", now ? now->id : want == kDefaultOutput ? std::string() : want}, {"available", available()}, {"volume", v}, {"device", device}, {"rows", rows}});
}

// "stream" (PipeWire's), "hardware" (the card's own) or "none": fixed.
std::string Outputs::volumeType() const
{
    if (selected().starts_with("alsa:"))
        return m_mixer && m_mixer->valid() ? "hardware" : "none";
    return m_spec == "pipewire" && !target().bitPerfect ? "stream" : "none";
}

void Outputs::setVolume(double percent, bool muted, int direction)
{
    if (m_mixer && m_mixer->valid()) {
        m_mixer->set(percent, muted, direction);
        return publish();
    }
    Json &v = saved()["byId"][selected()];
    v["volume"] = int(std::lround(std::clamp(percent, 0.0, 100.0)));
    v["muted"] = muted;
    m_store.save();
    publish();
}

void Outputs::volumeSeen(double linear, bool muted)
{
    if (volumeType() != "stream") {
        if (const bool down = muted || std::abs(linear - 1.0) > 1e-4; std::exchange(m_turnedDown, down) != down)
            deviceChanged.emit();
        return;
    }
    const Json now = volume();
    if (percentOf(linear) != jdouble(now, "value") || muted != jbool(now, "muted"))
        setVolume(percentOf(linear), muted);
}

double Outputs::fraction() const
{
    if (volumeType() == "none")
        return 1.0;
    const Json v = volume();
    return jbool(v, "muted") ? 0 : jdouble(v, "value") / 100.0;
}

void Outputs::setFraction(double f)
{
    if (volumeType() == "none")
        return;
    setVolume(f * 100.0, false);
    volumeChanged.emit();
}

void Outputs::registerCalls(ipc::Server &server)
{
    server.addCall("setOutput", [this](const Json &a, ipc::Reply reply) {
        const std::string id = jstrOr(a, "id", kDefaultOutput);
        if (m_spec != "pipewire")
            return reply(false, "this output is fixed");
        if (id == selected())
            return reply(true, Json::object());
        const Device *at = nullptr;
        for (const auto &[global, d] : m_devices)
            at = d.id == id ? &d : at;
        for (const Device &d : m_cards)
            at = d.id == id ? &d : at;
        if (id != kDefaultOutput && !at)
            return reply(false, "That output isn't connected.");
        saved()["selected"] = id;
        saved()["name"] = at ? at->name : "";
        saved()["icon"] = at ? at->icon : "";
        m_store.save();
        m_wasAvailable = true;
        devicesChanged();
        reply(true, Json::object());
    });
    // {id?, bitPerfect}: without an id, the output in use.
    server.addCall("setOutputOptions", [this](const Json &a, ipc::Reply reply) {
        const Device *now = current();
        const std::string id = jstrOr(a, "id", now ? now->id : "");
        if (id.empty() || id == kDefaultOutput)
            return reply(false, "which output?");
        if (jhas(a, "bitPerfect"))
            saved()["byId"][id]["bitPerfect"] = jbool(a, "bitPerfect");
        m_store.save();
        publish();
        checkTarget();
        reply(true, Json::object());
    });
    // {value} 0 to 100, or {step}; {muted}. Changing the volume unmutes, as in Roon.
    server.addCall("setVolume", [this](const Json &a, ipc::Reply reply) {
        if (volumeType() == "none")
            return reply(false, "this output has no volume");
        const Json now = volume();
        double value = jdouble(now, "value");
        bool muted = jbool(now, "muted");
        if (jget(a, "value").is_number())
            value = jdouble(a, "value");
        if (jget(a, "step").is_number())
            value += jdouble(a, "step");
        if (jhas(a, "value") || jhas(a, "step"))
            muted = false;
        if (jhas(a, "muted"))
            muted = jbool(a, "muted");
        const double step = jdouble(a, "step");
        setVolume(value, muted, step > 0 ? 1 : step < 0 ? -1 : 0);
        volumeChanged.emit();
        reply(true, Json::object());
    });
}

} // namespace arc::player
