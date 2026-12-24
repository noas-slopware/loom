#include "base/ApiLevel.h"
#include "RemoteSource.h"

#include "base/PeerExe.h"

#include "IpcProtocol.h"
#include "ListModels.h"
#include "RoonController.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>

#include <utility>

namespace loom {

namespace {
QString findDaemonBinary(backend::Kind kind)
{
    const QString name = QString::fromLatin1(backend::daemonName(kind));
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QLatin1Char('/') + name,
        appDir + (kind == backend::Kind::Arcd ? QStringLiteral("/../../arcd/") : QStringLiteral("/../../daemon/")) + name,
        QDir::homePath() + QStringLiteral("/.local/bin/") + name,
        QStringLiteral("/usr/local/bin/") + name,
        QStringLiteral("/usr/bin/") + name,
    };
    for (const QString &c : candidates) {
        const QFileInfo fi(c);
        if (fi.exists() && fi.isExecutable())
            return fi.canonicalFilePath();
    }
    return name;
}

QStringList toStringList(const QJsonArray &arr)
{
    QStringList out;
    out.reserve(arr.size());
    for (const QJsonValue &v : arr)
        out.append(v.toString());
    return out;
}
} // namespace

RemoteSource::RemoteSource(RoonController *roon, const QString &clientName, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
    , m_clientName(clientName)
    , m_socketName(ipc::daemonSocketName())
{
    m_roon->setRemoteMode(true);

    m_retryTimer.setSingleShot(true);
    connect(&m_retryTimer, &QTimer::timeout, this, &RemoteSource::connectToDaemon);

    connect(&m_sock, &QLocalSocket::connected, this, &RemoteSource::onConnected);
    connect(&m_sock, &QLocalSocket::readyRead, this, &RemoteSource::onReadyRead);
    connect(&m_sock, &QLocalSocket::disconnected, this, &RemoteSource::onDisconnected);
    connect(&m_sock, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        if (!m_started || m_connected)
            return;
        // Only the user's own daemon is started on demand. A named socket is a test, a mock or another instance: a
        // loomd started for it would use the user's Core identity (her config and token) and fight her loomd.
        if (m_autoSpawn && isDefaultSocket() && !m_spawnedOnce && trySpawnDaemon()) {
            m_spawnedOnce = true;
            m_retryTimer.start(250);
            return;
        }
        m_retryTimer.start(1000);
    });

    connect(m_roon, &RoonController::commandRequested, this, [this](const QString &cmd, const QVariantMap &args) {
        sendRaw(QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("call")},
            {QStringLiteral("method"), cmd},
            {QStringLiteral("args"), QJsonObject::fromVariantMap(args)},
        });
    });

    connect(m_roon, &RoonController::requestMade, this, [this](int id, const QString &method, const QVariantMap &args) {
        m_requests.insert(id);
        if (!m_connected) {
            QMetaObject::invokeMethod(this, &RemoteSource::failRequests, Qt::QueuedConnection);
            return;
        }
        sendRaw(QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("call")},
            {QStringLiteral("id"), id},
            {QStringLiteral("method"), method},
            {QStringLiteral("args"), QJsonObject::fromVariantMap(args)},
        });
    });

    connect(m_roon, &RoonController::remotePropertyRequested, this, [this](const QString &name, const QVariant &value) {
        sendRaw(QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("setProp")},
            {QStringLiteral("name"), name},
            {QStringLiteral("value"), QJsonValue::fromVariant(value)},
        });
    });
}

void RemoteSource::setArcMode(bool on)
{
    m_kind = on ? backend::Kind::Arcd : backend::Kind::Loomd;
    m_socketName = ipc::daemonSocketName(m_kind);
    m_roon->setArcMode(on);
}

bool RemoteSource::isDefaultSocket() const { return m_socketName == ipc::daemonSocketName(m_kind); }

void RemoteSource::setSocketName(const QString &name)
{
    m_socketName = ipc::socketPath(name);
}

RemoteSource::~RemoteSource()
{
    stop();
    // m_sock outlives m_buf during member destruction; its destructor would emit disconnected()
    // into onDisconnected() and touch the already freed buffer.
    m_sock.disconnect(this);
    m_retryTimer.disconnect(this);
}

void RemoteSource::start()
{
    if (m_started)
        return;
    m_started = true;
    m_spawnedOnce = false;
    connectToDaemon();
}

void RemoteSource::stop()
{
    m_started = false;
    m_retryTimer.stop();
    if (m_sock.state() != QLocalSocket::UnconnectedState)
        m_sock.disconnectFromServer();
}

void RemoteSource::sendRaw(const QJsonObject &obj)
{
    if (m_connected && !m_accepted)
        m_waiting.append(obj);
    else
        write(obj);
}

// Requests whose answer can't come any more.
void RemoteSource::failRequests()
{
    const QSet<int> gone = std::exchange(m_requests, {});
    for (const int id : gone)
        emit m_roon->replied(id, false, QStringLiteral("%1 is not running").arg(QLatin1String(backend::daemonName(m_kind))));
}

void RemoteSource::write(const QJsonObject &obj)
{
    if (!m_connected || m_sock.state() != QLocalSocket::ConnectedState)
        return;
    m_sock.write(ipc::encodeMessage(obj));
}

void RemoteSource::connectToDaemon()
{
    if (!m_started || m_sock.state() != QLocalSocket::UnconnectedState)
        return;
    m_sock.connectToServer(m_socketName);
}

bool RemoteSource::trySpawnDaemon(bool replace)
{
    const QString bin = findDaemonBinary(m_kind);
    QStringList args = m_spawnArgs;
    if (!isDefaultSocket())
        args << QStringLiteral("--socket") << m_socketName;
    if (replace)
        args << QStringLiteral("--replace");
    const bool ok = QProcess::startDetached(bin, args);
    if (!ok)
        qWarning("loom: failed to spawn daemon %s", qPrintable(bin));
    return ok;
}

// The user's own daemon running a program that was replaced on disk (a package upgrade; base/PeerExe.h): start the
// installed one with --replace, which stops this one and takes over; the retry after the drop reconnects to it.
void RemoteSource::replaceOutdatedDaemon()
{
    if (m_replacing || !m_autoSpawn || !isDefaultSocket() || !loom::base::peerExecutableReplaced(int(m_sock.socketDescriptor())))
        return;
    qInfo("loom: %s runs a program that was replaced on disk; starting the installed one", backend::daemonName(m_kind));
    m_replacing = trySpawnDaemon(true);
}

void RemoteSource::checkDaemon()
{
    if (!m_accepted)
        return;
    for (const QVariant &z : m_roon->zones())
        if (const QString s = z.toMap().value(QStringLiteral("state")).toString(); s == QLatin1String("playing") || s == QLatin1String("loading"))
            return;   // never under the music: the next time
    replaceOutdatedDaemon();
}

void RemoteSource::onConnected()
{
    m_connected = true;
    m_replacing = false;
    m_roon->setRemoteLive(true);
    m_spawnedOnce = false;
    m_buf.clear();
    m_accepted = false;
    m_waiting.clear();
    write(QJsonObject{
        {QStringLiteral("v"), ipc::kProtocolVersion},
        {QStringLiteral("cmd"), QStringLiteral("hello")},
        {QStringLiteral("client"), m_clientName},
        {QStringLiteral("role"), QStringLiteral("ui")},
        {QStringLiteral("subscribe"), QStringLiteral("full")},
    });
}

void RemoteSource::onDisconnected()
{
    const bool was = m_connected;
    const bool wasAccepted = std::exchange(m_accepted, false);
    m_connected = false;
    m_waiting.clear();
    m_roon->setRemoteLive(false);
    m_buf.clear();
    if (was) {
        m_roon->setConnection(m_roon->coreName(), QStringLiteral("offline"), QStringLiteral("offline"));
        if (wasAccepted)
            emit disconnected();
        failRequests();
    }
    if (m_started)
        m_retryTimer.start(1000);
}

void RemoteSource::onReadyRead()
{
    m_buf.append(m_sock.readAll());
    int nl;
    while ((nl = m_buf.indexOf('\n')) >= 0) {
        const QByteArray line = m_buf.left(nl).trimmed();
        m_buf.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
            handleMessage(doc.object());
    }
}

void RemoteSource::handleMessage(const QJsonObject &msg)
{
    const QString ev = msg.value(QStringLiteral("event")).toString();

    if (ev == QLatin1String("hello")) {
        // Before anything else: the other mode's daemon is left alone, never replaced or stopped (docs/arc-ipc.md).
        if (!backend::matches(m_kind, msg.value(QStringLiteral("backend")).toString().toStdString())) {
            const QString why = QString::fromStdString(backend::wrongDaemonText(m_kind));
            qWarning("loom: %s", qPrintable(why));
            m_roon->setWrongDaemon(why);
            stop();
            return;
        }
        m_roon->setWrongDaemon({});
        m_accepted = true;
        replaceOutdatedDaemon();
        const bool listed = msg.contains(QStringLiteral("features"));
        std::vector<std::string> names;
        for (const QJsonValue &v : msg.value(QStringLiteral("features")).toArray())
            names.push_back(v.toString().toStdString());
        QVariantMap features;
        for (const auto &[name, on] : backend::features(listed ? &names : nullptr))
            features.insert(QString::fromStdString(name), on);
        m_roon->setFeatures(features);
        // A loomd without apiLevel predates it: level 1.
        const int daemonLevel = msg.value(QStringLiteral("apiLevel")).toInt(1);
        m_roon->setDaemonOutdated(daemonLevel < loom::kApiLevel
                                      ? QVariantMap{{QStringLiteral("outdated"), true}, {QStringLiteral("daemonLevel"), daemonLevel},
                                                    {QStringLiteral("appLevel"), loom::kApiLevel},
                                                    {QStringLiteral("text"), QString::fromUtf8(loom::kOutdatedDaemonText)}}
                                      : QVariantMap());
        for (const QJsonObject &o : std::exchange(m_waiting, {}))
            write(o);
        emit connected();
        return;
    }
    if (!m_accepted)
        return;
    if (ev == QLatin1String("result")) {
        const int id = msg.value(QStringLiteral("id")).toInt();
        const bool ok = msg.value(QStringLiteral("ok")).toBool();
        if (m_requests.remove(id))
            emit m_roon->replied(id, ok, msg.value(ok ? QStringLiteral("result") : QStringLiteral("error")).toVariant());
        return;
    }
    if (ev == QLatin1String("snapshot")) {
        const QVariantMap props = msg.value(QStringLiteral("props")).toObject().toVariantMap();
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            m_roon->applyRemoteProperty(it.key(), it.value());
        const QJsonObject models = msg.value(QStringLiteral("models")).toObject();
        for (auto it = models.constBegin(); it != models.constEnd(); ++it)
            applyModelPayload(it.key(), it.value().toObject(), true);
        const QJsonObject pos = msg.value(QStringLiteral("position")).toObject();
        if (!pos.isEmpty())
            m_roon->setPlayback(pos.value(QStringLiteral("sec")).toDouble(), pos.value(QStringLiteral("playing")).toBool(), false);
        const QJsonObject lyr = msg.value(QStringLiteral("lyrics")).toObject();
        if (!lyr.isEmpty()) {
            const QString lrc = lyr.value(QStringLiteral("lrc")).toString();
            const QString plain = lyr.value(QStringLiteral("plain")).toString();
            const QString source = lyr.value(QStringLiteral("source")).toString();
            emit daemonLyricsReceived(lrc, plain, source);
            if (!m_externalLyrics) {
                if (lrc.isEmpty() && plain.isEmpty())
                    m_roon->clearLyricsData();
                else
                    m_roon->setLyricsData(lrc, plain, source);
            }
        }
        return;
    }

    if (ev == QLatin1String("props")) {
        const QVariantMap changes = msg.value(QStringLiteral("changes")).toObject().toVariantMap();
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            m_roon->applyRemoteProperty(it.key(), it.value());
        return;
    }

    if (ev == QLatin1String("position")) {
        m_roon->setPlayback(msg.value(QStringLiteral("sec")).toDouble(),
                            msg.value(QStringLiteral("playing")).toBool(),
                            msg.value(QStringLiteral("exact")).toBool());
        return;
    }

    if (ev == QLatin1String("lyrics")) {
        const QString lrc = msg.value(QStringLiteral("lrc")).toString();
        const QString plain = msg.value(QStringLiteral("plain")).toString();
        const QString source = msg.value(QStringLiteral("source")).toString();
        emit daemonLyricsReceived(lrc, plain, source);
        if (!m_externalLyrics) {
            if (lrc.isEmpty() && plain.isEmpty())
                m_roon->clearLyricsData();
            else
                m_roon->setLyricsData(lrc, plain, source);
        }
        return;
    }

    if (ev == QLatin1String("modelReset") || ev == QLatin1String("modelMeta")) {
        applyModelPayload(msg.value(QStringLiteral("id")).toString(), msg,
                          ev == QLatin1String("modelReset") || msg.value(QStringLiteral("reset")).toBool());
        return;
    }

    if (ev == QLatin1String("modelRows")) {
        const QString id = msg.value(QStringLiteral("id")).toString();
        const int start = msg.value(QStringLiteral("start")).toInt();
        const QVariantList rows = msg.value(QStringLiteral("rows")).toArray().toVariantList();
        if (RemotePagedModel *rm = m_remoteModels.value(id, nullptr)) {
            rm->applyRows(start, rows);
            return;
        }
        RowModel *row = rowModelFor(id);
        if (!row)
            return;
        auto fill = m_rowFills.find(id);
        if (fill != m_rowFills.end()) {
            for (int i = 0; i < rows.size(); ++i) {
                const int at = start + i;
                if (at < 0 || at >= fill->rows.size())
                    continue;
                if (fill->rows.at(at).isNull())
                    ++fill->received;
                fill->rows[at] = rows.at(i);
            }
            if (fill->received >= fill->total) {
                const QVariantList all = std::move(fill->rows);
                m_rowFills.erase(fill);
                row->setRows(all);
            }
            return;
        }
        // In-place update of an already filled row model (dataChanged ranges).
        QVariantList cur;
        cur.reserve(row->rows().size());
        for (const QVariantMap &r : row->rows())
            cur.append(r);
        for (int i = 0; i < rows.size(); ++i) {
            const int at = start + i;
            if (at >= 0 && at < cur.size())
                cur[at] = rows.at(i);
        }
        row->setRows(cur);
        return;
    }

    if (ev == QLatin1String("message")) {
        m_roon->notify(msg.value(QStringLiteral("text")).toString());
        return;
    }

    if (ev == QLatin1String("playlistDeleted")) {
        emit m_roon->playlistDeleted(msg.value(QStringLiteral("oid")).toString());
        return;
    }

    if (ev == QLatin1String("folderResolved")) {
        m_roon->emitFolderResolved(msg.value(QStringLiteral("location")).toString(),
                                   msg.value(QStringLiteral("path")).toString());
        return;
    }

    if (ev == QLatin1String("open")) {
        emit openRequested(msg.value(QStringLiteral("req")).toObject().toVariantMap());
        return;
    }
}

void RemoteSource::applyModelPayload(const QString &id, const QJsonObject &obj, bool isReset)
{
    if (id.isEmpty() || id == QLatin1String("playlists") || id == QLatin1String("railPlaylists"))
        return; // derived locally from playlistRows so local sort/filter stays instant

    const int total = obj.value(QStringLiteral("total")).toInt();
    const bool loading = obj.value(QStringLiteral("loading")).toBool();
    const bool hasRows = obj.contains(QStringLiteral("rows"));
    const QStringList roles = toStringList(obj.value(QStringLiteral("roles")).toArray());

    // Small RowModels that belong directly to RoonController (queue, recent, dailyPicks, list:*, shelf:*).
    if (RowModel *rm = rowModelFor(id)) {
        rm->setTotal(total);
        rm->setLoading(loading);
        if (hasRows) {
            m_rowFills.remove(id);
            rm->setRows(obj.value(QStringLiteral("rows")).toArray().toVariantList());
        } else if (isReset || rm->rowCount() != total) {
            // Too big to inline: pull every row in chunks, then swap them in at once.
            if (total <= 0) {
                m_rowFills.remove(id);
                rm->setRows({});
            } else if (isReset || !m_rowFills.contains(id) || m_rowFills.value(id).total != total) {
                requestRowFill(id, total);
            }
        }
        return;
    }

    // Virtual paged models (albums, artists, library:*).
    RemotePagedModel *pm = ensureRemoteModel(id, roles);
    if (!pm)
        return;
    if (hasRows)
        pm->applyReset(total, loading, obj.value(QStringLiteral("rows")).toArray().toVariantList());
    else
        pm->applyMeta(total, loading, isReset);
}

RowModel *RemoteSource::rowModelFor(const QString &id) const
{
    if (id == QLatin1String("queue")) return m_roon->rowQueue();
    if (id == QLatin1String("recent")) return m_roon->rowRecent();
    if (id == QLatin1String("dailyPicks")) return m_roon->rowDailyPicks();
    if (id == QLatin1String("arc:downloads")) return m_roon->arcDownloadsModel();
    if (id.startsWith(QLatin1String("list:"))) return m_roon->listModel(id.mid(5));
    if (id.startsWith(QLatin1String("shelf:"))) return m_roon->shelfModel(id.mid(6));
    return nullptr;
}

void RemoteSource::requestRowFill(const QString &id, int total)
{
    RowFill f;
    f.total = total;
    f.rows = QVariantList(total);
    m_rowFills.insert(id, std::move(f));
    constexpr int kChunk = 250; // daemon caps fetchRows at 250
    for (int start = 0; start < total; start += kChunk) {
        sendRaw(QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("fetchRows")},
            {QStringLiteral("id"), id},
            {QStringLiteral("start"), start},
            {QStringLiteral("count"), qMin(kChunk, total - start)},
        });
    }
}

RemotePagedModel *RemoteSource::ensureRemoteModel(const QString &id, const QStringList &roles)
{
    if (auto *existing = m_remoteModels.value(id, nullptr)) {
        existing->setRoles(roles);
        return existing;
    }
    auto *pm = new RemotePagedModel(id, roles, this);
    m_remoteModels.insert(id, pm);
    connect(pm, &RemotePagedModel::rangeRequested, this, [this](const QString &modelId, int start, int count) {
        sendRaw(QJsonObject{
            {QStringLiteral("cmd"), QStringLiteral("fetchRows")},
            {QStringLiteral("id"), modelId},
            {QStringLiteral("start"), start},
            {QStringLiteral("count"), count},
        });
    });

    if (id == QLatin1String("albums"))
        m_roon->setAlbumsModel(pm);
    else if (id == QLatin1String("artists"))
        m_roon->setArtistsModel(pm);
    else if (id.startsWith(QLatin1String("library:")))
        m_roon->setLibraryModel(id.mid(8), pm);
    return pm;
}

} // namespace loom
