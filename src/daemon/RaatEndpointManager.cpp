#include "RaatEndpointManager.h"

#include "RoonController.h"

#include <QDir>
#include <QMetaObject>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

#ifdef LOOM_HAS_RAAT_ENDPOINT
#include <raat_endpoint.h>
#endif

namespace loom {

namespace {
#ifdef LOOM_HAS_RAAT_ENDPOINT
void raatLogCallback(int level, const char *msg, void *userdata)
{
    if (!msg)
        return;
    if (level >= RAAT_LOG_WARN)
        qWarning("loomd[raat]: %s", msg);
    if (level >= RAAT_LOG_ERROR && userdata) {
        auto *mgr = static_cast<RaatEndpointManager *>(userdata);
        const QString text = QString::fromUtf8(msg);
        QMetaObject::invokeMethod(mgr, [mgr, text] {
            Q_UNUSED(mgr);
            qWarning("loomd[raat-err]: %s", qPrintable(text));
        }, Qt::QueuedConnection);
    }
}
#endif
} // namespace

QString RaatEndpointManager::defaultName()
{
    const QString host = QSysInfo::machineHostName().trimmed();
    return host.isEmpty() ? QStringLiteral("Loom") : QStringLiteral("Loom (%1)").arg(host);
}

RaatEndpointManager::RaatEndpointManager(RoonController *roon, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
{
    QSettings s;
    m_enabled = s.value(QStringLiteral("raat/enabled"), false).toBool();
    const bool hasPw =
#ifdef LOOM_HAS_RAAT_ENDPOINT
        raat_endpoint_has_pipewire() != 0;
#else
        false;
#endif
    m_backend = s.value(QStringLiteral("raat/backend"), hasPw ? QStringLiteral("pipewire") : QStringLiteral("alsa")).toString();
    if (m_backend != QLatin1String("pipewire") && m_backend != QLatin1String("alsa"))
        m_backend = hasPw ? QStringLiteral("pipewire") : QStringLiteral("alsa");
    m_name = s.value(QStringLiteral("raat/name")).toString().trimmed();
    m_raatflectorServer = s.value(QStringLiteral("raat/raatflectorServer")).toString().trimmed();
    m_raatflectorToken = s.value(QStringLiteral("raat/raatflectorToken")).toString().trimmed();

    connect(m_roon, &RoonController::commandRequested, this, [this](const QString &cmd, const QVariantMap &args) {
        if (cmd == QLatin1String("setRaatEndpoint"))
            configure(args);
    });

    publish();
}

RaatEndpointManager::~RaatEndpointManager()
{
    stop();
}

void RaatEndpointManager::startIfEnabled()
{
    if (qEnvironmentVariableIntValue("LOOM_DRY_RUN") == 1 || qEnvironmentVariableIntValue("DUXROON_DRY_RUN") == 1) {
        publish();
        return;
    }
    if (m_enabled)
        applyState();
    else
        publish();
}

void RaatEndpointManager::stop()
{
#ifdef LOOM_HAS_RAAT_ENDPOINT
    if (m_running) {
        raat_endpoint_stop();
        m_running = false;
        m_managerPort = 0;
        m_soodPort = 0;
        m_uniqueId.clear();
    }
#endif
}

void RaatEndpointManager::configure(const QVariantMap &patch)
{
    QSettings s;
    if (patch.contains(QStringLiteral("enabled"))) {
        m_enabled = patch.value(QStringLiteral("enabled")).toBool();
        s.setValue(QStringLiteral("raat/enabled"), m_enabled);
    }
    if (patch.contains(QStringLiteral("backend"))) {
        const QString b = patch.value(QStringLiteral("backend")).toString().trimmed().toLower();
        if (b == QLatin1String("pipewire") || b == QLatin1String("alsa")) {
            m_backend = b;
            s.setValue(QStringLiteral("raat/backend"), m_backend);
        }
    }
    if (patch.contains(QStringLiteral("name"))) {
        m_name = patch.value(QStringLiteral("name")).toString().trimmed();
        if (m_name.isEmpty())
            s.remove(QStringLiteral("raat/name"));
        else
            s.setValue(QStringLiteral("raat/name"), m_name);
    }
    if (patch.contains(QStringLiteral("raatflectorServer"))) {
        m_raatflectorServer = patch.value(QStringLiteral("raatflectorServer")).toString().trimmed();
        if (m_raatflectorServer.isEmpty())
            s.remove(QStringLiteral("raat/raatflectorServer"));
        else
            s.setValue(QStringLiteral("raat/raatflectorServer"), m_raatflectorServer);
    }
    if (patch.contains(QStringLiteral("raatflectorToken"))) {
        m_raatflectorToken = patch.value(QStringLiteral("raatflectorToken")).toString().trimmed();
        if (m_raatflectorToken.isEmpty())
            s.remove(QStringLiteral("raat/raatflectorToken"));
        else
            s.setValue(QStringLiteral("raat/raatflectorToken"), m_raatflectorToken);
    }
    applyState();
}

void RaatEndpointManager::applyState()
{
    m_error.clear();
    stop();

#ifndef LOOM_HAS_RAAT_ENDPOINT
    if (m_enabled)
        m_error = QStringLiteral("Built without libraat-endpoint.so support.");
    publish();
    return;
#else
    if (!m_enabled) {
        publish();
        return;
    }

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                          + QStringLiteral("/loom/raat-endpoint");
    QDir().mkpath(dataDir);

    const QByteArray dataDirUtf8 = dataDir.toUtf8();
    const QByteArray nameUtf8 = (m_name.isEmpty() ? defaultName() : m_name).toUtf8();
    const QByteArray rfServerUtf8 = m_raatflectorServer.toUtf8();
    const QByteArray rfTokenUtf8 = m_raatflectorToken.toUtf8();

    raat_endpoint_config_t cfg;
    raat_endpoint_config_init(&cfg);
    cfg.data_dir = dataDirUtf8.constData();
    cfg.name = nameUtf8.constData();
    cfg.vendor = "Loom";
    cfg.model = "Loom Desktop";
    cfg.backend = (m_backend == QLatin1String("pipewire") && raat_endpoint_has_pipewire())
        ? RAAT_BACKEND_PIPEWIRE
        : RAAT_BACKEND_ALSA;
    cfg.log_level = RAAT_LOG_WARN;
    cfg.log_cb = &raatLogCallback;
    cfg.log_ud = this;

    if (!rfServerUtf8.isEmpty() && raat_endpoint_has_raatflector()) {
        cfg.raatflector_server = rfServerUtf8.constData();
        if (!rfTokenUtf8.isEmpty())
            cfg.raatflector_token = rfTokenUtf8.constData();
    }

    const int rc = raat_endpoint_start(&cfg);
    if (rc != 0) {
        m_running = false;
        m_error = QStringLiteral("Failed to start RAAT endpoint (code %1).").arg(rc);
    } else {
        m_running = true;
        m_managerPort = raat_endpoint_manager_port();
        m_soodPort = raat_endpoint_sood_port();
        const char *uid = raat_endpoint_unique_id();
        m_uniqueId = uid ? QString::fromUtf8(uid) : QString();
    }
    publish();
#endif
}

QVariantMap RaatEndpointManager::state() const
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
    return {
        {QStringLiteral("compiled"), compiled},
        {QStringLiteral("hasPipeWire"), hasPw},
        {QStringLiteral("hasRaatflector"), hasRf},
        {QStringLiteral("enabled"), m_enabled},
        {QStringLiteral("running"), m_running},
        {QStringLiteral("backend"), m_backend},
        {QStringLiteral("name"), m_name},
        {QStringLiteral("effectiveName"), m_name.isEmpty() ? defaultName() : m_name},
        {QStringLiteral("raatflectorServer"), m_raatflectorServer},
        {QStringLiteral("raatflectorToken"), m_raatflectorToken},
        {QStringLiteral("managerPort"), m_managerPort},
        {QStringLiteral("soodPort"), m_soodPort},
        {QStringLiteral("uniqueId"), m_uniqueId},
        {QStringLiteral("error"), m_error},
    };
}

void RaatEndpointManager::publish()
{
    if (m_roon)
        m_roon->setRaatEndpoint(state());
}

} // namespace loom
