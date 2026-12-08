#include "MprisService.h"
#include "RoonController.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QSettings>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace loom {

namespace {
constexpr auto kServiceName = "org.mpris.MediaPlayer2.loom";
constexpr auto kDmsRoonService = "org.mpris.MediaPlayer2.roon";
constexpr auto kObjectPath = "/org/mpris/MediaPlayer2";
constexpr auto kPlayerIface = "org.mpris.MediaPlayer2.Player";
constexpr auto kPropsIface = "org.freedesktop.DBus.Properties";

QString sanitizeTrackId(const QString &raw)
{
    if (raw.isEmpty())
        return QStringLiteral("/codes/noa/Loom/track/0");
    QString out = QStringLiteral("/codes/noa/Loom/track/");
    for (const QChar ch : raw) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_'))
            out.append(ch);
        else
            out.append(QLatin1Char('_'));
    }
    return out;
}
} // namespace

// --- MprisRootAdaptor ---

MprisRootAdaptor::MprisRootAdaptor(MprisService *parent)
    : QDBusAbstractAdaptor(parent)
{
}

// --- MprisPlayerAdaptor ---

MprisPlayerAdaptor::MprisPlayerAdaptor(MprisService *parent)
    : QDBusAbstractAdaptor(parent)
    , m_svc(parent)
{
}

QString MprisPlayerAdaptor::playbackStatus() const { return m_svc->playbackStatus(); }
QString MprisPlayerAdaptor::loopStatus() const { return m_svc->loopStatus(); }
void MprisPlayerAdaptor::setLoopStatus(const QString &s) { m_svc->setLoopStatus(s); }
bool MprisPlayerAdaptor::shuffle() const { return m_svc->shuffle(); }
void MprisPlayerAdaptor::setShuffle(bool on) { m_svc->setShuffle(on); }
QVariantMap MprisPlayerAdaptor::metadata() const { return m_svc->metadata(); }
double MprisPlayerAdaptor::volume() const { return m_svc->volume(); }
void MprisPlayerAdaptor::setVolume(double v) { m_svc->setVolume(v); }
qlonglong MprisPlayerAdaptor::position() const { return m_svc->positionUs(); }

void MprisPlayerAdaptor::Next() { m_svc->next(); }
void MprisPlayerAdaptor::Previous() { m_svc->previous(); }
void MprisPlayerAdaptor::Pause() { m_svc->pause(); }
void MprisPlayerAdaptor::PlayPause() { m_svc->playPause(); }
void MprisPlayerAdaptor::Stop() { m_svc->stop(); }
void MprisPlayerAdaptor::Play() { m_svc->play(); }
void MprisPlayerAdaptor::Seek(qlonglong offsetUs) { m_svc->seekOffsetUs(offsetUs); }
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &, qlonglong posUs) { m_svc->setPositionUs(posUs); }

// --- MprisService ---

MprisService::MprisService(RoonController *roon, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
    , m_dryRun(qEnvironmentVariableIsSet("LOOM_DRY_RUN"))
{
    m_enabled = QSettings().value(QStringLiteral("mpris/enabled"), true).toBool();

    m_rootAdaptor = new MprisRootAdaptor(this);
    m_playerAdaptor = new MprisPlayerAdaptor(this);

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        m_watcher = new QDBusServiceWatcher(
            QString::fromLatin1(kDmsRoonService),
            bus,
            QDBusServiceWatcher::WatchForRegistration | QDBusServiceWatcher::WatchForUnregistration,
            this);
        connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this](const QString &) {
            m_dmsDetected = true;
            updateRegistration();
            publishStatus();
        });
        connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &) {
            m_dmsDetected = false;
            updateRegistration();
            publishStatus();
        });
        checkDmsService();
    }

    connect(m_roon, &RoonController::nowPlayingChanged, this, &MprisService::syncPlaybackState);
    connect(m_roon, &RoonController::currentZoneChanged, this, &MprisService::syncPlaybackState);
    connect(m_roon, &RoonController::artBaseChanged, this, &MprisService::syncPlaybackState);
    connect(m_roon, &RoonController::nowPlayingInfoChanged, this, &MprisService::syncPlaybackState);
    connect(m_roon, &RoonController::positionChanged, this, [this] {
        if (m_registered && m_playerAdaptor)
            emit m_playerAdaptor->Seeked(positionUs());
    });
    connect(m_roon, &RoonController::commandRequested, this, [this](const QString &cmd, const QVariantMap &args) {
        if (cmd == QLatin1String("setMprisEnabled"))
            setEnabled(args.value(QStringLiteral("enabled"), true).toBool());
    });

    updateRegistration();
    publishStatus();
}

MprisService::~MprisService()
{
    if (m_registered) {
        auto bus = QDBusConnection::sessionBus();
        bus.unregisterObject(QString::fromLatin1(kObjectPath));
        bus.unregisterService(QString::fromLatin1(kServiceName));
        m_registered = false;
    }
}

void MprisService::checkDmsService()
{
    auto bus = QDBusConnection::sessionBus();
    if (auto *iface = bus.interface())
        m_dmsDetected = iface->isServiceRegistered(QString::fromLatin1(kDmsRoonService));
}

void MprisService::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    QSettings().setValue(QStringLiteral("mpris/enabled"), m_enabled);
    updateRegistration();
    publishStatus();
}

void MprisService::updateRegistration()
{
    const bool want = m_enabled && !m_dmsDetected && !m_dryRun;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        m_registered = false;
        return;
    }

    if (want && !m_registered) {
        if (bus.registerObject(QString::fromLatin1(kObjectPath), this)
            && bus.registerService(QString::fromLatin1(kServiceName))) {
            m_registered = true;
            m_lastStatus.clear();
            m_lastMetadata.clear();
            syncPlaybackState();
        } else {
            bus.unregisterObject(QString::fromLatin1(kObjectPath));
            m_registered = false;
        }
    } else if (!want && m_registered) {
        bus.unregisterObject(QString::fromLatin1(kObjectPath));
        bus.unregisterService(QString::fromLatin1(kServiceName));
        m_registered = false;
    }
}

QVariantMap MprisService::status() const
{
    return {
        {QStringLiteral("enabled"), m_enabled},
        {QStringLiteral("active"), m_registered},
        {QStringLiteral("dmsDetected"), m_dmsDetected},
        {QStringLiteral("autoDisabled"), m_enabled && m_dmsDetected},
        {QStringLiteral("serviceName"), QString::fromLatin1(kServiceName)},
    };
}

void MprisService::publishStatus()
{
    m_roon->setMprisStatus(status());
}

QString MprisService::playbackStatus() const
{
    const QVariantMap np = m_roon->nowPlaying();
    const QString st = np.value(QStringLiteral("state")).toString().toLower();
    if (st == QLatin1String("playing") || m_roon->playing())
        return QStringLiteral("Playing");
    if (st == QLatin1String("paused") || !np.value(QStringLiteral("title")).toString().isEmpty())
        return QStringLiteral("Paused");
    return QStringLiteral("Stopped");
}

QString MprisService::loopStatus() const
{
    const QVariantMap z = m_roon->currentZone();
    const QString loop = z.value(QStringLiteral("loop")).toString().toLower();
    if (loop == QLatin1String("loop_one"))
        return QStringLiteral("Track");
    if (loop == QLatin1String("loop"))
        return QStringLiteral("Playlist");
    return QStringLiteral("None");
}

bool MprisService::shuffle() const
{
    return m_roon->currentZone().value(QStringLiteral("shuffle")).toBool();
}

QVariantMap MprisService::metadata() const
{
    const QVariantMap np = m_roon->nowPlaying();
    const QString title = np.value(QStringLiteral("title")).toString();
    if (title.isEmpty())
        return {};

    QVariantMap md;
    const QString oid = m_roon->nowPlayingInfo().value(QStringLiteral("oid")).toString();
    const QString trackKey = !oid.isEmpty() ? oid : title;
    md.insert(QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(sanitizeTrackId(trackKey))));

    const double lenSec = np.value(QStringLiteral("length")).toDouble();
    if (lenSec > 0.0)
        md.insert(QStringLiteral("mpris:length"), static_cast<qlonglong>(std::llround(lenSec * 1'000'000.0)));

    const QString img = np.value(QStringLiteral("image")).toString();
    if (!img.isEmpty()) {
        const QUrl u = m_roon->artUrl(img, 600);
        if (u.isValid() && !u.isEmpty())
            md.insert(QStringLiteral("mpris:artUrl"), u.toString());
    }

    md.insert(QStringLiteral("xesam:title"), title);
    // Roon's names in the user's name language, one entry per performer; the API's joined string until
    // nowPlayingInfo has arrived (as MprisService2).
    const QVariantMap info = m_roon->nowPlayingInfo();
    QVariantList perfs = info.value(QStringLiteral("mainPerformers")).toList();
    if (perfs.isEmpty())
        perfs = info.value(QStringLiteral("performedBy")).toList();
    QStringList artists;
    for (const QVariant &p : std::as_const(perfs)) {
        const QString name = p.toMap().value(QStringLiteral("name")).toString();
        if (!name.isEmpty())
            artists << name;
    }
    if (artists.isEmpty()) {
        const QString artist = np.value(QStringLiteral("artist")).toString();
        if (!artist.isEmpty())
            artists << artist;
    }
    if (!artists.isEmpty())
        md.insert(QStringLiteral("xesam:artist"), artists);
    QString album = info.value(QStringLiteral("albumTitle")).toString();
    if (album.isEmpty())
        album = np.value(QStringLiteral("album")).toString();
    if (!album.isEmpty())
        md.insert(QStringLiteral("xesam:album"), album);
    return md;
}

double MprisService::volume() const
{
    const QVariantList outs = m_roon->currentZone().value(QStringLiteral("outputs")).toList();
    for (const QVariant &v : outs) {
        const QVariantMap o = v.toMap();
        // Zone outputs carry a flat volume: volume, min, max, hasVolume (see docs/ipc-protocol.md).
        if (o.value(QStringLiteral("hasVolume")).toBool()) {
            const double mn = o.value(QStringLiteral("min"), 0.0).toDouble();
            const double mx = o.value(QStringLiteral("max"), 100.0).toDouble();
            const double cur = o.value(QStringLiteral("volume")).toDouble();
            if (mx > mn)
                return std::clamp((cur - mn) / (mx - mn), 0.0, 1.0);
        }
    }
    return 1.0;
}

qlonglong MprisService::positionUs() const
{
    return static_cast<qlonglong>(std::llround(std::max(0.0, m_roon->position()) * 1'000'000.0));
}

void MprisService::setLoopStatus(const QString &status)
{
    QString mode = QStringLiteral("disabled");
    if (status == QLatin1String("Track"))
        mode = QStringLiteral("loop_one");
    else if (status == QLatin1String("Playlist"))
        mode = QStringLiteral("loop");
    m_roon->setLoop(mode);
}

void MprisService::setShuffle(bool on)
{
    m_roon->setShuffle(on);
}

void MprisService::setVolume(double v)
{
    const double clamped = std::clamp(v, 0.0, 1.0);
    const QVariantList outs = m_roon->currentZone().value(QStringLiteral("outputs")).toList();
    for (const QVariant &ov : outs) {
        const QVariantMap o = ov.toMap();
        const QString oid = o.value(QStringLiteral("id")).toString();
        if (!oid.isEmpty() && o.value(QStringLiteral("hasVolume")).toBool()) {
            const double mn = o.value(QStringLiteral("min"), 0.0).toDouble();
            const double mx = o.value(QStringLiteral("max"), 100.0).toDouble();
            if (mx > mn) {
                m_roon->setVolume(oid, static_cast<int>(std::llround(mn + clamped * (mx - mn))));
                return;
            }
        }
    }
}

void MprisService::play()
{
    if (!m_roon->playing())
        m_roon->playPause();
}

void MprisService::pause()
{
    if (m_roon->playing())
        m_roon->playPause();
}

void MprisService::playPause() { m_roon->playPause(); }
void MprisService::stop() { m_roon->stop(); }
void MprisService::next() { m_roon->next(); }
void MprisService::previous() { m_roon->previous(); }

void MprisService::seekOffsetUs(qlonglong offsetUs)
{
    const double targetSec = std::max(0.0, m_roon->position() + static_cast<double>(offsetUs) / 1'000'000.0);
    m_roon->seekMs(static_cast<qint64>(std::llround(targetSec * 1000.0)));
}

void MprisService::setPositionUs(qlonglong positionUs)
{
    m_roon->seekMs(std::max<qint64>(0, positionUs / 1000));
}

void MprisService::notifyPropertiesChanged(const QVariantMap &changed)
{
    if (!m_registered || changed.isEmpty())
        return;
    QDBusMessage sig = QDBusMessage::createSignal(
        QString::fromLatin1(kObjectPath),
        QString::fromLatin1(kPropsIface),
        QStringLiteral("PropertiesChanged"));
    sig << QString::fromLatin1(kPlayerIface) << changed << QStringList{};
    QDBusConnection::sessionBus().send(sig);
}

void MprisService::syncPlaybackState()
{
    if (!m_registered)
        return;
    QVariantMap changed;
    const QString st = playbackStatus();
    if (st != m_lastStatus) {
        m_lastStatus = st;
        changed.insert(QStringLiteral("PlaybackStatus"), st);
    }
    const QVariantMap md = metadata();
    if (md != m_lastMetadata) {
        m_lastMetadata = md;
        changed.insert(QStringLiteral("Metadata"), md);
    }
    const QString lp = loopStatus();
    if (lp != m_lastLoop) {
        m_lastLoop = lp;
        changed.insert(QStringLiteral("LoopStatus"), lp);
    }
    const bool sh = shuffle();
    if (sh != m_lastShuffle) {
        m_lastShuffle = sh;
        changed.insert(QStringLiteral("Shuffle"), sh);
    }
    const double vol = volume();
    if (std::abs(vol - m_lastVolume) > 0.005) {
        m_lastVolume = vol;
        changed.insert(QStringLiteral("Volume"), vol);
    }
    notifyPropertiesChanged(changed);
}

} // namespace loom
