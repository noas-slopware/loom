#include "RaatEndpointManager2.h"

#include "base/IniSettings.h"
#include "base/Log.h"
#include "base/Paths.h"
#ifdef LOOM_OS9
#include "base/Socket.h"
#endif
#include "base/Strings.h"
#include "base/System.h"

#include <unistd.h>

#ifdef LOOM_HAS_RAAT_ENDPOINT
#include <raat_endpoint.h>
#endif

namespace loom::daemon2 {

using namespace loom::base;

namespace {
#ifdef LOOM_HAS_RAAT_ENDPOINT
void raatLogCallback(int level, const char *msg, void *userdata)
{
    if (msg && userdata)
        static_cast<RaatEndpointManager2 *>(userdata)->logFromLibrary(level, msg);
}
#endif

// The library has its own thread where there are threads; elsewhere it lives on Loom's loop (raat-os9/).
#ifdef LOOM_OS9
constexpr const char *kModel = "Loom Legacy";
#ifdef LOOM_HAS_RAAT_ENDPOINT
int startEndpoint(const raat_endpoint_config_t &cfg) { return raat_endpoint_init(&cfg); }
void stopEndpoint() { raat_endpoint_shutdown(); }
#endif
#else
constexpr const char *kModel = "Loom Desktop";
#ifdef LOOM_HAS_RAAT_ENDPOINT
int startEndpoint(const raat_endpoint_config_t &cfg) { return raat_endpoint_start(&cfg); }
void stopEndpoint() { raat_endpoint_stop(); }   // joins the endpoint thread: no log callback after this
#endif
#endif

bool hasPipeWire()
{
#ifdef LOOM_HAS_RAAT_ENDPOINT
    return raat_endpoint_has_pipewire() != 0;
#else
    return false;
#endif
}

// QSettings::setValue, or remove when the text is empty.
void storeOrRemove(IniSettings &s, const char *key, const std::string &v)
{
    if (v.empty())
        s.remove(key);
    else
        s.setValue(key, v);
}
} // namespace

void RaatEndpointManager2::logFromLibrary(int level, const char *msg)
{
#ifdef LOOM_HAS_RAAT_ENDPOINT
    if (level >= RAAT_LOG_WARN)
        logWarning("loomd[raat]: {}", msg);
    if (level >= RAAT_LOG_ERROR)
        m_loop.post([text = std::string(msg)] { logWarning("loomd[raat-err]: {}", text); });
#else
    (void)level;
    (void)msg;
#endif
}

std::string RaatEndpointManager2::defaultName()
{
    char buf[256] = {};
    gethostname(buf, sizeof buf - 1);
    const std::string host = trimmed(buf);
    return host.empty() ? "Loom" : "Loom (" + host + ")";
}

RaatEndpointManager2::RaatEndpointManager2(DaemonState &state)
    : m_state(state)
    , m_loop(state.loop())
{
    const IniSettings s(m_state.settingsFile());
    m_enabled = s.boolValue("raat/enabled", false);
    const bool pw = hasPipeWire();
    m_backend = s.stringValue("raat/backend", pw ? "pipewire" : "alsa");
    if (m_backend != "pipewire" && m_backend != "alsa")
        m_backend = pw ? "pipewire" : "alsa";
    m_name = trimmed(s.stringValue("raat/name"));
    m_raatflectorServer = trimmed(s.stringValue("raat/raatflectorServer"));
    m_raatflectorToken = trimmed(s.stringValue("raat/raatflectorToken"));

    m_conns.push_back(m_state.commandRequested.scoped([this](const std::string &cmd, const Json &args) {
        if (cmd == "setRaatEndpoint")
            configure(args);
    }));
#ifdef LOOM_OS9
    m_conns.push_back(networkReloaded().scoped([this] {
        if (m_running || !m_error.empty())
            applyState();
    }));
#endif
    publish();
}

RaatEndpointManager2::~RaatEndpointManager2()
{
    m_conns.clear();
    stop();
}

void RaatEndpointManager2::startIfEnabled()
{
    if (envInt("LOOM_DRY_RUN") == 1 || envInt("DUXROON_DRY_RUN") == 1) {
        publish();
        return;
    }
    if (m_enabled)
        applyState();
    else
        publish();
}

void RaatEndpointManager2::stop()
{
#ifdef LOOM_HAS_RAAT_ENDPOINT
    if (m_running) {
        stopEndpoint();
        m_running = false;
        m_managerPort = 0;
        m_soodPort = 0;
        m_uniqueId.clear();
    }
#endif
}

void RaatEndpointManager2::configure(const Json &patch)
{
    IniSettings s(m_state.settingsFile());
    if (jhas(patch, "enabled")) {
        m_enabled = jbool(patch, "enabled");
        s.setValue("raat/enabled", m_enabled);
    }
    if (jhas(patch, "backend")) {
        const std::string b = toLowerAscii(trimmed(jstr(patch, "backend")));
        if (b == "pipewire" || b == "alsa") {
            m_backend = b;
            s.setValue("raat/backend", m_backend);
        }
    }
    if (jhas(patch, "name")) {
        m_name = trimmed(jstr(patch, "name"));
        storeOrRemove(s, "raat/name", m_name);
    }
    if (jhas(patch, "raatflectorServer")) {
        m_raatflectorServer = trimmed(jstr(patch, "raatflectorServer"));
        storeOrRemove(s, "raat/raatflectorServer", m_raatflectorServer);
    }
    if (jhas(patch, "raatflectorToken")) {
        m_raatflectorToken = trimmed(jstr(patch, "raatflectorToken"));
        storeOrRemove(s, "raat/raatflectorToken", m_raatflectorToken);
    }
    s.sync();
    applyState();
}

void RaatEndpointManager2::applyState()
{
    m_error.clear();
    stop();

#ifndef LOOM_HAS_RAAT_ENDPOINT
    if (m_enabled)
        m_error = "Built without libraat-endpoint.so support.";
    publish();
#else
    if (!m_enabled) {
        publish();
        return;
    }
    const std::string dataDir = paths::dataDir() + "/raat-endpoint";
    mkpath(dataDir);
    const std::string name = m_name.empty() ? defaultName() : m_name;

    raat_endpoint_config_t cfg;
    raat_endpoint_config_init(&cfg);
    cfg.data_dir = dataDir.c_str();
    cfg.name = name.c_str();
    cfg.vendor = "Loom";
    cfg.model = kModel;
    cfg.backend = (m_backend == "pipewire" && raat_endpoint_has_pipewire()) ? RAAT_BACKEND_PIPEWIRE : RAAT_BACKEND_ALSA;
    if (envInt("LOOM_DRY_RUN") == 1)   // it plays for who knows its port, and no Server hears of it
        cfg.no_sood = cfg.no_multicast = true;
    cfg.log_level = RAAT_LOG_WARN;
    cfg.log_cb = &raatLogCallback;
    cfg.log_ud = this;
    if (!m_raatflectorServer.empty() && raat_endpoint_has_raatflector()) {
        cfg.raatflector_server = m_raatflectorServer.c_str();
        if (!m_raatflectorToken.empty())
            cfg.raatflector_token = m_raatflectorToken.c_str();
    }

    // The strings are copied before it returns.
    const int rc = startEndpoint(cfg);
    if (rc != 0) {
        m_running = false;
        m_error = std::format("Failed to start RAAT endpoint (code {}).", rc);
    } else {
        m_running = true;
        m_managerPort = raat_endpoint_manager_port();
        m_soodPort = raat_endpoint_sood_port();
        const char *uid = raat_endpoint_unique_id();
        m_uniqueId = uid ? std::string(uid) : std::string();
    }
    publish();
#endif
}

Json RaatEndpointManager2::state() const
{
#ifdef LOOM_HAS_RAAT_ENDPOINT
    const bool compiled = true;
    const bool hasPw = raat_endpoint_has_pipewire() != 0;
    const bool hasRf = raat_endpoint_has_raatflector() != 0;
#else
    const bool compiled = false;
    const bool hasPw = false;
    const bool hasRf = false;
#endif
    return Json{
        {"compiled", compiled},
        {"hasPipeWire", hasPw},
        {"hasRaatflector", hasRf},
        {"enabled", m_enabled},
        {"running", m_running},
        {"backend", m_backend},
        {"name", m_name},
        {"effectiveName", m_name.empty() ? defaultName() : m_name},
        {"raatflectorServer", m_raatflectorServer},
        {"raatflectorToken", m_raatflectorToken},
        {"managerPort", m_managerPort},
        {"soodPort", m_soodPort},
        {"uniqueId", m_uniqueId},
        {"error", m_error},
    };
}

void RaatEndpointManager2::publish()
{
    m_state.setRaatEndpoint(state());
}

} // namespace loom::daemon2
