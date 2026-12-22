#include "Outputs.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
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
    bool dead = false;      // the connection is gone: taken down after the callback that found out

    ~Impl()
    {
        pw_loop_enter(loop);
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
        }
    };
    e.global_remove = [](void *data, uint32_t id) { OutputsBridge::removed(static_cast<Outputs::Impl *>(data)->owner, id); };
    return e;
}();

const pw_core_events kCoreEvents = [] {
    pw_core_events e {};
    e.version = PW_VERSION_CORE_EVENTS;
    e.done = [](void *data, uint32_t id, int seq) {
        auto *impl = static_cast<Outputs::Impl *>(data);
        if (id == PW_ID_CORE && seq == impl->firstSync)
            OutputsBridge::complete(impl->owner);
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
    if (!cls || !node || (std::strcmp(cls, "Audio/Sink") != 0 && std::strcmp(cls, "Audio/Duplex") != 0))
        return;
    const char *desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION), *nick = spa_dict_lookup(props, PW_KEY_NODE_NICK);
    const std::string name = desc && *desc ? desc : nick && *nick ? nick : node;
    o->m_devices[id] = {std::string("pipewire:") + node, node, name, iconFor(node, name)};
    o->devicesChanged();
}

void OutputsBridge::removed(Outputs *o, uint32_t id)
{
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
        return publish();
    }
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
    m_defaultNode.clear();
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
    for (const auto &[id, d] : m_devices)
        if (want == kDefaultOutput ? d.node == m_defaultNode : d.id == want)
            return &d;
    return nullptr;
}

bool Outputs::available() const { return !m_known || selected() == kDefaultOutput || current(); }

Json Outputs::volume() const
{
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
    return t;
}

void Outputs::devicesChanged()
{
    if (!m_known)
        return;
    if (const Device *d = current(); d && onDevice)
        onDevice(d->id, d->name, d->icon);
    const bool there = available();
    publish();
    if (std::exchange(m_wasAvailable, there) && !there)
        lost.emit();
}

void Outputs::publish()
{
    const std::string want = selected();
    const Device *now = current();
    Json rows = Json::array();
    std::vector<const Device *> sorted;
    for (const auto &[id, d] : m_devices)
        sorted.push_back(&d);
    std::sort(sorted.begin(), sorted.end(), [](const Device *a, const Device *b) { return std::tie(a->name, a->id) < std::tie(b->name, b->id); });
    for (const Device *d : sorted)
        rows.push_back({{"id", d->id}, {"name", d->name}, {"icon", d->icon}, {"kind", d->id.substr(0, d->id.find(':'))},
                        {"isDefault", m_spec != "pipewire" || d->node == m_defaultNode}, {"available", true}});
    if (want != kDefaultOutput && !now)   // picked, and unplugged: still in the list
        rows.push_back({{"id", want}, {"name", jstrOr(savedC(), "name", want)}, {"icon", jstrOr(savedC(), "icon", "speaker")}, {"kind", want.substr(0, want.find(':'))},
                        {"isDefault", false}, {"available", false}});
    Json v = volume();
    v["type"] = m_spec == "pipewire" ? "stream" : "none";
    m_props.set("outputs", {{"selected", want}, {"id", now ? now->id : want == kDefaultOutput ? std::string() : want}, {"available", available()}, {"volume", v}, {"rows", rows}});
}

void Outputs::setVolume(double percent, bool muted)
{
    Json &v = saved()["byId"][selected()];
    v = {{"volume", int(std::lround(std::clamp(percent, 0.0, 100.0)))}, {"muted", muted}};
    m_store.save();
    publish();
}

void Outputs::volumeSeen(double linear, bool muted)
{
    const Json now = volume();
    if (percentOf(linear) != jdouble(now, "value") || muted != jbool(now, "muted"))
        setVolume(percentOf(linear), muted);
}

double Outputs::fraction() const
{
    const Json v = volume();
    return jbool(v, "muted") ? 0 : jdouble(v, "value") / 100.0;
}

void Outputs::setFraction(double f)
{
    if (m_spec != "pipewire")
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
        const auto at = std::find_if(m_devices.begin(), m_devices.end(), [&id](const auto &d) { return d.second.id == id; });
        if (id != kDefaultOutput && at == m_devices.end())
            return reply(false, "That output isn't connected.");
        saved()["selected"] = id;
        saved()["name"] = at == m_devices.end() ? "" : at->second.name;
        saved()["icon"] = at == m_devices.end() ? "" : at->second.icon;
        m_store.save();
        m_wasAvailable = true;
        devicesChanged();
        targetChanged.emit();
        reply(true, Json::object());
    });
    // {value} 0 to 100, or {step}; {muted}. Changing the volume unmutes, as in Roon.
    server.addCall("setVolume", [this](const Json &a, ipc::Reply reply) {
        if (m_spec != "pipewire")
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
        setVolume(value, muted);
        volumeChanged.emit();
        reply(true, Json::object());
    });
}

} // namespace arc::player
