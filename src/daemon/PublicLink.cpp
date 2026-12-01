#include "PublicLink.h"
#include "RoonController.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>

namespace loom {

namespace {
constexpr int kRetryMs[] = {1000, 2000, 5000, 15000, 60000};
const QString kTransport = QStringLiteral("com.roonlabs.transport:2");
} // namespace

PublicLink::PublicLink(RoonController *roon, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &PublicLink::start);
    connect(roon, &RoonController::commandRequested, this, &PublicLink::handleCommand);
    connect(roon, &RoonController::currentZoneChanged, this, [this] { publishPlayback(false); });
}

void PublicLink::connectTo(const CoreInfo &core)
{
    const bool same = m_haveCore && core.uniqueId == m_core.uniqueId;
    m_core = core;
    m_haveCore = true;
    if (same && m_moo && m_moo->state() != moo::MooClient::State::Closed)
        return;
    start();
}

void PublicLink::shutdown()
{
    m_retry.stop();
    m_haveCore = false;
    if (m_moo) {
        m_moo->disconnect(this);
        delete m_moo;
        m_moo = nullptr;
    }
}

void PublicLink::forgetPairing()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::StateLocation) + QStringLiteral("/pairing.json");
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        QJsonObject tokens = root.value(QStringLiteral("tokens")).toObject();
        tokens.remove(m_core.uniqueId);
        root.insert(QStringLiteral("tokens"), tokens);
        QSaveFile out(path);
        if (out.open(QIODevice::WriteOnly)) {
            out.write(QJsonDocument(root).toJson());
            out.commit();
        }
    }
    if (m_haveCore)
        start();
}

QString PublicLink::extensionId()
{
    QString host = QSysInfo::machineHostName().toLower();
    host.replace(QRegularExpression(QStringLiteral("[^a-z0-9-]")), QStringLiteral("-"));
    host.truncate(32);
    while (host.endsWith(QLatin1Char('-')))
        host.chop(1);
    QString id = host.isEmpty() ? QStringLiteral("codes.noa.loom") : QStringLiteral("codes.noa.loom.") + host;
    // LOOM_INSTANCE: a second loomd on the same machine (tests) registers as its own extension,
    // so it doesn't knock the user's loomd off the Core.
    QString inst = qEnvironmentVariable("LOOM_INSTANCE").toLower();
    inst.replace(QRegularExpression(QStringLiteral("[^a-z0-9-]")), QStringLiteral("-"));
    if (!inst.isEmpty())
        id += QLatin1Char('.') + inst;
    return id;
}

QString PublicLink::displayName()
{
    const QString host = QSysInfo::machineHostName().trimmed();
    const QString inst = qEnvironmentVariable("LOOM_INSTANCE").trimmed();
    QString where = host;
    if (!inst.isEmpty())
        where = where.isEmpty() ? inst : where + QStringLiteral(", ") + inst;
    return where.isEmpty() ? QStringLiteral("Loom") : QStringLiteral("Loom (%1)").arg(where);
}

void PublicLink::start()
{
    if (m_moo)
        m_moo->deleteLater();
    m_zones.clear();
    m_order.clear();
    m_moo = new moo::MooClient(
        {extensionId(), displayName(), QCoreApplication::applicationVersion(),
         QStringLiteral("noas-slopware"), QString(), QString(),
         QStringLiteral("Native Linux Roon remote.")},
        QStandardPaths::writableLocation(QStandardPaths::StateLocation) + QStringLiteral("/pairing.json"), this);
    connect(m_moo, &moo::MooClient::stateChanged, this, [this](moo::MooClient::State s) {
        switch (s) {
        case moo::MooClient::State::Connecting: m_roon->setPublicLink(QStringLiteral("connecting")); break;
        // Roon lists Loom under Settings > Extensions until the user enables it.
        case moo::MooClient::State::WaitingForApproval: m_roon->setPublicLink(QStringLiteral("pairing")); break;
        case moo::MooClient::State::Registered: m_roon->setPublicLink(QStringLiteral("connected")); break;
        default: break;
        }
    });
    connect(m_moo, &moo::MooClient::registered, this, &PublicLink::onRegistered);
    connect(m_moo, &moo::MooClient::closed, this, [this](const QString &reason) {
        qWarning("loom: public link closed: %s", qPrintable(reason));
        m_roon->setPublicLink(QStringLiteral("offline"));
        m_zones.clear();
        m_order.clear();
        publishZones();
        m_retry.start(kRetryMs[qMin(m_attempt, int(std::size(kRetryMs)) - 1)]);
        ++m_attempt;
    });
    m_moo->open(m_core.host.toString(), m_core.httpPort);
}

void PublicLink::onRegistered()
{
    m_attempt = 0;
    m_moo->setStatus(QStringLiteral("Connected"), false);
    m_moo->request(kTransport + QStringLiteral("/subscribe_zones"), {{QStringLiteral("subscription_key"), 1}},
                   [this](const moo::Message &m) { onZones(m); });
}

void PublicLink::onZones(const moo::Message &m)
{
    const QJsonObject &b = m.body;
    auto put = [this](const QJsonValue &v) {
        const QJsonObject z = v.toObject();
        const QString id = z.value(QStringLiteral("zone_id")).toString();
        if (!m_order.contains(id))
            m_order.append(id);
        // Changed zones can arrive without now_playing while it's unchanged; keep the last one.
        QJsonObject merged = z;
        if (!z.contains(QStringLiteral("now_playing")) && m_zones.contains(id) && z.value(QStringLiteral("state")).toString() != QLatin1String("stopped"))
            merged.insert(QStringLiteral("now_playing"), m_zones.value(id).value(QStringLiteral("now_playing")));
        m_zones.insert(id, merged);
    };
    bool structural = false;
    if (m.name == QLatin1String("Subscribed")) {
        m_zones.clear();
        m_order.clear();
        for (const QJsonValue &v : b.value(QStringLiteral("zones")).toArray())
            put(v);
        structural = true;
    } else if (m.name == QLatin1String("Changed")) {
        for (const QJsonValue &v : b.value(QStringLiteral("zones_removed")).toArray()) {
            m_zones.remove(v.toString());
            m_order.removeAll(v.toString());
            structural = true;
        }
        const QString curZone = m_roon->currentZoneId();
        bool curSeekChanged = false;
        for (const char *key : {"zones_added", "zones_changed"})
            for (const QJsonValue &v : b.value(QString::fromLatin1(key)).toArray()) {
                put(v);
                structural = true;
            }
        // Seek ticks (about once a second while playing): position only.
        for (const QJsonValue &v : b.value(QStringLiteral("zones_seek_changed")).toArray()) {
            const QJsonObject s = v.toObject();
            const QString zid = s.value(QStringLiteral("zone_id")).toString();
            if (zid == curZone)
                curSeekChanged = true;
            auto it = m_zones.find(zid);
            if (it == m_zones.end())
                continue;
            QJsonObject np = it->value(QStringLiteral("now_playing")).toObject();
            np.insert(QStringLiteral("seek_position"), s.value(QStringLiteral("seek_position")));
            it->insert(QStringLiteral("now_playing"), np);
            it->insert(QStringLiteral("queue_time_remaining"), s.value(QStringLiteral("queue_time_remaining")));
        }
        if (structural)
            publishZones();
        else if (curSeekChanged)
            publishPlayback(true);
        return;
    }
    if (structural)
        publishZones();
    else
        publishPlayback(false);
}

QVariantMap PublicLink::toUi(const QJsonObject &z) const
{
    QVariantList outputs;
    for (const QJsonValue &ov : z.value(QStringLiteral("outputs")).toArray()) {
        const QJsonObject o = ov.toObject();
        const QJsonObject vol = o.value(QStringLiteral("volume")).toObject();
        QVariantMap out{
            {QStringLiteral("id"), o.value(QStringLiteral("output_id")).toString()},
            {QStringLiteral("name"), o.value(QStringLiteral("display_name")).toString()},
            {QStringLiteral("hasVolume"), !vol.isEmpty() && vol.contains(QStringLiteral("value"))},
            {QStringLiteral("volumeType"), vol.value(QStringLiteral("type")).toString()},
            {QStringLiteral("volume"), vol.value(QStringLiteral("value")).toDouble()},
            {QStringLiteral("min"), vol.value(QStringLiteral("min")).toDouble()},
            {QStringLiteral("max"), vol.value(QStringLiteral("max")).toDouble(100)},
            {QStringLiteral("step"), vol.value(QStringLiteral("step")).toDouble(1)},
            {QStringLiteral("muted"), vol.value(QStringLiteral("is_muted")).toBool()},
        };
        outputs.append(out);
    }
    const QJsonObject settings = z.value(QStringLiteral("settings")).toObject();
    const QJsonObject npj = z.value(QStringLiteral("now_playing")).toObject();
    QVariantMap np;
    if (!npj.isEmpty()) {
        const QJsonObject three = npj.value(QStringLiteral("three_line")).toObject();
        const QString key = npj.value(QStringLiteral("image_key")).toString();
        np = {
            {QStringLiteral("title"), three.value(QStringLiteral("line1")).toString()},
            {QStringLiteral("artist"), three.value(QStringLiteral("line2")).toString()},
            {QStringLiteral("album"), three.value(QStringLiteral("line3")).toString()},
            // Public image keys are served at /api/image/<key>.
            {QStringLiteral("image"), key.isEmpty() ? QString() : QStringLiteral("api:") + key},
            {QStringLiteral("length"), npj.value(QStringLiteral("length")).toInt()},
            {QStringLiteral("position"), npj.value(QStringLiteral("seek_position")).toDouble()},
        };
    }
    return {
        {QStringLiteral("id"), z.value(QStringLiteral("zone_id")).toString()},
        {QStringLiteral("name"), z.value(QStringLiteral("display_name")).toString()},
        {QStringLiteral("state"), z.value(QStringLiteral("state")).toString()},
        {QStringLiteral("device"), QStringLiteral("speaker")},
        {QStringLiteral("loop"), settings.value(QStringLiteral("loop")).toString()},
        {QStringLiteral("shuffle"), settings.value(QStringLiteral("shuffle")).toBool()},
        {QStringLiteral("radio"), settings.value(QStringLiteral("auto_radio")).toBool()},
        {QStringLiteral("canSeek"), z.value(QStringLiteral("is_seek_allowed")).toBool()},
        {QStringLiteral("canNext"), z.value(QStringLiteral("is_next_allowed")).toBool()},
        {QStringLiteral("canPrevious"), z.value(QStringLiteral("is_previous_allowed")).toBool()},
        {QStringLiteral("outputs"), outputs},
        {QStringLiteral("nowPlaying"), np},
    };
}

void PublicLink::publishZones()
{
    QVariantList zones;
    for (const QString &id : std::as_const(m_order))
        if (m_zones.contains(id))
            zones.append(toUi(m_zones.value(id)));
    m_roon->setZones(zones);
    publishPlayback();
}

void PublicLink::publishPlayback(bool exactTick)
{
    const QJsonObject z = m_zones.value(m_roon->currentZoneId());
    const QJsonObject np = z.value(QStringLiteral("now_playing")).toObject();
    m_roon->setPlayback(np.value(QStringLiteral("seek_position")).toDouble(), z.value(QStringLiteral("state")).toString() == QLatin1String("playing"), exactTick);
}

QJsonObject PublicLink::outputOf(const QString &outputId) const
{
    for (const QJsonObject &z : m_zones)
        for (const QJsonValue &ov : z.value(QStringLiteral("outputs")).toArray())
            if (ov.toObject().value(QStringLiteral("output_id")).toString() == outputId)
                return ov.toObject();
    return {};
}

void PublicLink::handleCommand(const QString &command, const QVariantMap &args)
{
    if (!m_moo || m_moo->state() != moo::MooClient::State::Registered)
        return;
    // Transport commands may name a zone (the zone picker's per-zone play/pause); else the selected one.
    const QString given = args.value(QStringLiteral("zone")).toString();
    const QString zone = given.isEmpty() ? m_roon->currentZoneId() : given;
    if (zone.isEmpty())
        return;
    static const QHash<QString, QString> controls = {
        {QStringLiteral("playpause"), QStringLiteral("playpause")}, {QStringLiteral("next"), QStringLiteral("next")},
        {QStringLiteral("previous"), QStringLiteral("previous")}, {QStringLiteral("stop"), QStringLiteral("stop")},
    };
    if (controls.contains(command)) {
        m_moo->request(kTransport + QStringLiteral("/control"),
                       {{QStringLiteral("zone_or_output_id"), zone}, {QStringLiteral("control"), controls.value(command)}});
    } else if (command == QLatin1String("transfer")) {
        m_moo->request(kTransport + QStringLiteral("/transfer_zone"),
                       {{QStringLiteral("from_zone_or_output_id"), zone}, {QStringLiteral("to_zone_or_output_id"), args.value(QStringLiteral("to")).toString()}},
                       [this](const moo::Message &m) {
                           if (m.verb == QLatin1String("COMPLETE") && m.name != QLatin1String("Success"))
                               m_roon->notify(QStringLiteral("Roon refused the transfer (%1).").arg(m.name));
                       });
    } else if (command == QLatin1String("group") || command == QLatin1String("ungroup")) {
        QJsonArray outputs;
        if (command == QLatin1String("group")) {
            for (const QString &id : args.value(QStringLiteral("outputs")).toStringList())
                outputs.append(id);
        } else {
            for (const QJsonValue &o : m_zones.value(zone).value(QStringLiteral("outputs")).toArray())
                outputs.append(o.toObject().value(QStringLiteral("output_id")));
        }
        m_moo->request(kTransport + (command == QLatin1String("group") ? QStringLiteral("/group_outputs") : QStringLiteral("/ungroup_outputs")),
                       {{QStringLiteral("output_ids"), outputs}}, [this, command](const moo::Message &m) {
                           if (m.verb == QLatin1String("COMPLETE") && m.name != QLatin1String("Success"))
                               m_roon->notify(QStringLiteral("Roon refused to %1 (%2).").arg(command, m.name));
                       });
    } else if (command == QLatin1String("seek")) {
        m_moo->request(kTransport + QStringLiteral("/seek"),
                       {{QStringLiteral("zone_or_output_id"), zone}, {QStringLiteral("how"), QStringLiteral("absolute")},
                        {QStringLiteral("seconds"), qRound(args.value(QStringLiteral("seconds")).toDouble())}});
    } else if (command == QLatin1String("volume")) {
        m_moo->request(kTransport + QStringLiteral("/change_volume"),
                       {{QStringLiteral("output_id"), args.value(QStringLiteral("output")).toString()}, {QStringLiteral("how"), QStringLiteral("absolute")},
                        {QStringLiteral("value"), args.value(QStringLiteral("value")).toDouble()}});
    } else if (command == QLatin1String("mute")) {
        const QString out = args.value(QStringLiteral("output")).toString();
        const bool muted = outputOf(out).value(QStringLiteral("volume")).toObject().value(QStringLiteral("is_muted")).toBool();
        m_moo->request(kTransport + QStringLiteral("/mute"),
                       {{QStringLiteral("output_id"), out}, {QStringLiteral("how"), muted ? QStringLiteral("unmute") : QStringLiteral("mute")}});
    } else if (command == QLatin1String("loop") || command == QLatin1String("shuffle") || command == QLatin1String("radio")) {
        QJsonObject body{{QStringLiteral("zone_or_output_id"), zone}};
        if (command == QLatin1String("loop"))
            body.insert(QStringLiteral("loop"), args.value(QStringLiteral("mode")).toString());
        else if (command == QLatin1String("shuffle"))
            body.insert(QStringLiteral("shuffle"), args.value(QStringLiteral("on")).toBool());
        else
            body.insert(QStringLiteral("auto_radio"), args.value(QStringLiteral("on")).toBool());
        m_moo->request(kTransport + QStringLiteral("/change_settings"), body);
    }
}

} // namespace loom
