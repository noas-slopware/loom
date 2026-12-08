#include "DaemonServer.h"

#include "IpcProtocol.h"
#include "ListModels.h"
#include "RoonController.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

namespace loom {

namespace {
constexpr int kInlineRowLimit = 200;
} // namespace

DaemonServer::DaemonServer(RoonController *roon, QObject *parent)
    : QObject(parent)
    , m_roon(roon)
{
    m_lastProps = m_roon->exportProperties();

    m_propTimer.setSingleShot(true);
    m_propTimer.setInterval(0);
    connect(&m_propTimer, &QTimer::timeout, this, &DaemonServer::flushPropDiff);

    m_modelTimer.setSingleShot(true);
    m_modelTimer.setInterval(0);
    connect(&m_modelTimer, &QTimer::timeout, this, &DaemonServer::flushModelSync);

    auto hookProp = [this](auto sig) {
        connect(m_roon, sig, this, &DaemonServer::schedulePropDiff);
    };
    hookProp(&RoonController::connectionChanged);
    hookProp(&RoonController::zonesChanged);
    hookProp(&RoonController::currentZoneChanged);
    hookProp(&RoonController::nowPlayingChanged);
    hookProp(&RoonController::albumChanged);
    hookProp(&RoonController::artistChanged);
    hookProp(&RoonController::workChanged);
    hookProp(&RoonController::genreChanged);
    hookProp(&RoonController::genreEditChanged);
    hookProp(&RoonController::composerCountsChanged);
    hookProp(&RoonController::trackMenuChanged);
    hookProp(&RoonController::tagsChanged);
    hookProp(&RoonController::tagsViewChanged);
    hookProp(&RoonController::tagInfoChanged);
    hookProp(&RoonController::albumsViewChanged);
    hookProp(&RoonController::browserViewsChanged);
    hookProp(&RoonController::sortsChanged);
    hookProp(&RoonController::focusChanged);
    hookProp(&RoonController::focusMoreChanged);
    hookProp(&RoonController::playlistInfoChanged);
    hookProp(&RoonController::playlistsChanged);
    hookProp(&RoonController::deletePreviewChanged);
    hookProp(&RoonController::folderInfoChanged);
    hookProp(&RoonController::foldersStatusChanged);
    hookProp(&RoonController::homeChanged);
    hookProp(&RoonController::searchViewChanged);
    hookProp(&RoonController::recentSearchesChanged);
    hookProp(&RoonController::zoneSettingsChanged);
    hookProp(&RoonController::corePrefsChanged);
    hookProp(&RoonController::listenLaterPrefsChanged);
    hookProp(&RoonController::displaysChanged);
    hookProp(&RoonController::zoneDspChanged);
    hookProp(&RoonController::signalPathChanged);
    hookProp(&RoonController::updatesChanged);
    hookProp(&RoonController::storageChanged);
    hookProp(&RoonController::storageBrowseChanged);
    hookProp(&RoonController::editInfoChanged);
    hookProp(&RoonController::serverSettingsChanged);
    hookProp(&RoonController::backupsChanged);
    hookProp(&RoonController::libraryMaintenanceChanged);
    hookProp(&RoonController::serviceLoginsChanged);
    hookProp(&RoonController::zoneSetupChanged);
    hookProp(&RoonController::searchSuggestChanged);
    hookProp(&RoonController::waveformChanged);
    hookProp(&RoonController::artistExtrasChanged);
    hookProp(&RoonController::alertsChanged);
    hookProp(&RoonController::discoverChanged);
    hookProp(&RoonController::homeStatsMoreChanged);
    hookProp(&RoonController::exportInfoChanged);
    hookProp(&RoonController::shareLinkChanged);
    hookProp(&RoonController::liveRadioChanged);
    hookProp(&RoonController::radioInfoChanged);
    hookProp(&RoonController::queueInfoChanged);
    hookProp(&RoonController::dspUploadResultChanged);
    hookProp(&RoonController::deleteResultChanged);
    hookProp(&RoonController::dspHeadphoneDbChanged);
    hookProp(&RoonController::raatEndpointChanged);
    hookProp(&RoonController::mprisStatusChanged);
    hookProp(&RoonController::audioDevicesChanged);
    hookProp(&RoonController::extensionsChanged);
    hookProp(&RoonController::nowPlayingInfoChanged);
    hookProp(&RoonController::nowPlayingArtistChanged);
    hookProp(&RoonController::trackSheetChanged);
    hookProp(&RoonController::artBaseChanged);
    hookProp(&RoonController::servicesChanged);
    hookProp(&RoonController::coresChanged);
    hookProp(&RoonController::profilesChanged);
    hookProp(&RoonController::prefsChanged);
    hookProp(&RoonController::folderViewChanged);

    // Mini-state subscribers (DMS bridge) follow these signals.
    auto pushMini = [this] { broadcastMini(buildMiniState()); };
    connect(m_roon, &RoonController::currentZoneChanged, this, pushMini);
    connect(m_roon, &RoonController::nowPlayingInfoChanged, this, pushMini);
    connect(m_roon, &RoonController::nowPlayingChanged, this, pushMini);
    connect(m_roon, &RoonController::zoneDspChanged, this, pushMini);
    connect(m_roon, &RoonController::signalPathChanged, this, pushMini);
    connect(m_roon, &RoonController::prefsChanged, this, pushMini);
    connect(m_roon, &RoonController::connectionChanged, this, pushMini);

    connect(m_roon, &RoonController::searchViewChanged, this, [this] {
        if (m_pendingSearches.isEmpty())
            return;
        const QVariantMap sv = m_roon->searchView();
        // searchView {terms, state: "searching" | "done" | "timeout" | "error", ...}: answer once it settled.
        if (sv.value(QStringLiteral("state")).toString() == QLatin1String("searching") || sv.value(QStringLiteral("loading")).toBool())
            return;
        const auto waiting = std::exchange(m_pendingSearches, {});
        for (const auto &[sock, id] : waiting) {
            if (!sock || sock->state() != QLocalSocket::ConnectedState)
                continue;
            const QJsonObject ev{
                {QStringLiteral("event"), QStringLiteral("searchResult")},
                {QStringLiteral("id"), id},
                {QStringLiteral("results"), QJsonValue::fromVariant(sv)},
            };
            sock->write(ipc::encodeMessage(ev));
        }
    });

    connect(m_roon, &RoonController::playbackUpdated, this, [this](double sec, bool playing, bool exactTick) {
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("position")},
            {QStringLiteral("sec"), sec},
            {QStringLiteral("playing"), playing},
            {QStringLiteral("exact"), exactTick},
        });
    });

    connect(m_roon, &RoonController::lyricsDataChanged, this, [this](const QString &lrc, const QString &plain, const QString &source) {
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("lyrics")},
            {QStringLiteral("lrc"), lrc},
            {QStringLiteral("plain"), plain},
            {QStringLiteral("source"), source},
        });
    });

    connect(m_roon, &RoonController::message, this, [this](const QString &text) {
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("message")},
            {QStringLiteral("text"), text},
        });
    });

    connect(m_roon, &RoonController::playlistDeleted, this, [this](const QString &oid) {
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("playlistDeleted")},
            {QStringLiteral("oid"), oid},
        });
    });

    connect(m_roon, &RoonController::folderResolved, this, [this](const QString &location, const QString &path) {
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("folderResolved")},
            {QStringLiteral("location"), location},
            {QStringLiteral("path"), path},
        });
    });

    connect(m_roon, &RoonController::modelsChanged, this, &DaemonServer::watchModels);
    watchModels();

    connect(&m_server, &QLocalServer::newConnection, this, &DaemonServer::onNewConnection);
}

DaemonServer::~DaemonServer()
{
    const auto socks = m_clients.keys();
    m_clients.clear();
    for (QLocalSocket *s : socks) {
        if (s) {
            s->disconnect(this);
            s->close();
        }
    }
    m_server.close();
}

bool DaemonServer::listen(const QString &socketName)
{
    m_socketName = ipc::socketPath(socketName);
    QLocalServer::removeServer(m_socketName);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    return m_server.listen(m_socketName);
}

void DaemonServer::onNewConnection()
{
    while (QLocalSocket *sock = m_server.nextPendingConnection()) {
        Client c;
        c.sock = sock;
        m_clients.insert(sock, c);
        connect(sock, &QLocalSocket::readyRead, this, [this, sock] { onClientReadyRead(sock); });
        connect(sock, &QLocalSocket::disconnected, this, [this, sock] { onClientDisconnected(sock); });
    }
}

void DaemonServer::onClientReadyRead(QLocalSocket *sock)
{
    auto it = m_clients.find(sock);
    if (it == m_clients.end())
        return;
    it->buf.append(sock->readAll());
    int nl;
    while ((nl = it->buf.indexOf('\n')) >= 0) {
        const QByteArray line = it->buf.left(nl).trimmed();
        it->buf.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject()) {
            handleMessage(*it, doc.object());
            it = m_clients.find(sock);
            if (it == m_clients.end())
                return;
        }
    }
}

void DaemonServer::onClientDisconnected(QLocalSocket *sock)
{
    m_clients.remove(sock);
    sock->deleteLater();
}

void DaemonServer::handleMessage(Client &c, const QJsonObject &req)
{
    const QString cmd = req.value(QStringLiteral("cmd")).toString();

    if (cmd == QLatin1String("quit")) {
        emit quitRequested();
        return;
    }

    if (cmd == QLatin1String("hello")) {
        c.name = req.value(QStringLiteral("client")).toString();
        c.role = req.value(QStringLiteral("role")).toString(QStringLiteral("ui"));
        const QString sub = req.value(QStringLiteral("subscribe")).toString(QStringLiteral("full"));
        c.mode = (sub == QLatin1String("mini")) ? SubMode::Mini : SubMode::Full;
        c.sock->write(ipc::encodeMessage(QJsonObject{
            {QStringLiteral("v"), ipc::kProtocolVersion},
            {QStringLiteral("event"), QStringLiteral("hello")},
            {QStringLiteral("version"), QCoreApplication::applicationVersion()},
            {QStringLiteral("protocol"), ipc::kProtocolVersion},
        }));
        if (c.mode == SubMode::Full)
            sendSnapshot(c.sock);
        else
            sendMiniState(c.sock);
        if (c.mode == SubMode::Full && c.role == QLatin1String("ui")) {
            if (!c.name.isEmpty())
                QSettings().setValue(QStringLiteral("daemon/lastFrontend"), c.name);
            if (!m_pendingOpen.isEmpty()) {
                if (m_pendingOpenAge.isValid() && m_pendingOpenAge.elapsed() < 60000)
                    c.sock->write(ipc::encodeMessage(QJsonObject{
                        {QStringLiteral("event"), QStringLiteral("open")},
                        {QStringLiteral("req"), m_pendingOpen},
                    }));
                m_pendingOpen = {};
                m_pendingOpenAge.invalidate();
            }
        }
        return;
    }

    if (cmd == QLatin1String("subscribe")) {
        c.mode = SubMode::Mini;
        c.role = QStringLiteral("bridge");
        sendMiniState(c.sock);
        return;
    }

    if (cmd == QLatin1String("call")) {
        const QString method = req.value(QStringLiteral("method")).toString();
        const QVariantMap args = req.value(QStringLiteral("args")).toObject().toVariantMap();
        if (method == QLatin1String("chooseSort")) {
            m_roon->chooseSort(args.value(QStringLiteral("page")).toString(),
                               args.value(QStringLiteral("key")).toString());
            return;
        }
        // View state the daemon's own queries read: apply it here so LiveSource sees it.
        if (method == QLatin1String("albumsView")) {
            m_roon->setAlbumsView(args);
            return;
        }
        if (method == QLatin1String("browserView")) {
            m_roon->setBrowserView(args.value(QStringLiteral("page")).toString(), args.value(QStringLiteral("view")).toMap());
            return;
        }
        if (method == QLatin1String("loadList") && args.value(QStringLiteral("name")).toString() == QLatin1String("tags")) {
            QVariantMap view = args;
            view.remove(QStringLiteral("name"));
            m_roon->setTagsView(view);
            return;
        }
        if (method == QLatin1String("refreshShelves")) {
            m_roon->refreshShelves();
            return;
        }
        if (method == QLatin1String("setPref")) {
            m_roon->setPref(args.value(QStringLiteral("key")).toString(),
                            args.value(QStringLiteral("value")));
            return;
        }
        if (method == QLatin1String("setSetting")) {
            const QString key = args.value(QStringLiteral("key")).toString();
            if (!m_roon->applySetting(key, args.value(QStringLiteral("value"))))
                qWarning("loomd: setSetting rejected: %s", qPrintable(key));
            // Re-send the prop even when nothing changed, so a client that guessed ahead is corrected.
            m_lastProps.remove(key.section(QLatin1Char('.'), 0, 0));
            schedulePropDiff();
            return;
        }
        // The sheet / preview maps live here too: a client that closes one clears this copy, or
        // opening the same one again would not change the prop and never reach the frontends.
        if (method == QLatin1String("clearTrackSheet")) {
            m_roon->setTrackSheet({});
            return;
        }
        if (method == QLatin1String("clearDeletePreview")) {
            m_roon->clearDeletePreview();
            emit m_roon->commandRequested(method, args);   // loomd drops the pending delete list too
            return;
        }
        if (!method.isEmpty())
            emit m_roon->commandRequested(method, args);
        return;
    }

    if (cmd == QLatin1String("setProp")) {
        const QString name = req.value(QStringLiteral("name")).toString();
        const QVariant val = req.value(QStringLiteral("value")).toVariant();
        if (name == QLatin1String("currentZoneId"))
            m_roon->setCurrentZoneId(val.toString());
        else if (name == QLatin1String("autoApproveExtensions"))
            m_roon->setAutoApproveExtensions(val.toBool());
        else if (name == QLatin1String("manualCoreHost"))
            m_roon->setManualCoreHost(val.toString());
        else if (name == QLatin1String("tagsView"))
            m_roon->setTagsView(val.toMap());
        else if (name == QLatin1String("albumsView"))
            m_roon->setAlbumsView(val.toMap());
        else if (name == QLatin1String("folderView"))
            m_roon->setFolderView(val.toMap());
        return;
    }

    if (cmd == QLatin1String("fetchRows")) {
        const QString id = req.value(QStringLiteral("id")).toString();
        const int start = qMax(0, req.value(QStringLiteral("start")).toInt());
        const int count = qBound(1, req.value(QStringLiteral("count")).toInt(100), 250);
        ListModelBase *m = m_roon->modelById(id);
        if (!m) {
            // Lists and shelves are created on demand by listModel() / shelfModel().
            if (id.startsWith(QLatin1String("list:")))
                m = m_roon->listModel(id.mid(5));
            else if (id.startsWith(QLatin1String("shelf:")))
                m = m_roon->shelfModel(id.mid(6));
            if (m)
                watchModel(id, m);
        }
        if (!m)
            return;
        m->ensureRange(start, count);
        const int end = qMin(start + count, m->rowCount());
        QJsonArray rows;
        bool anyLoaded = false;
        for (int i = start; i < end; ++i) {
            const QVariantMap r = m->get(i);
            if (!r.isEmpty())
                anyLoaded = true;
            rows.append(QJsonObject::fromVariantMap(r));
        }
        if (anyLoaded && c.sock) {
            c.sock->write(ipc::encodeMessage(QJsonObject{
                {QStringLiteral("event"), QStringLiteral("modelRows")},
                {QStringLiteral("id"), id},
                {QStringLiteral("start"), start},
                {QStringLiteral("rows"), rows},
            }));
        }
        return;
    }

    // --- Legacy DMS bridge commands (preserved 1:1) ---
    if (cmd == QLatin1String("setZone")) {
        const QString z = req.value(QStringLiteral("zoneId")).toString();
        if (!z.isEmpty())
            m_roon->setCurrentZoneId(z);
        return;
    }
    if (cmd == QLatin1String("toggleFavorite")) {
        const QVariantMap info = m_roon->nowPlayingInfo();
        const QString oid = info.value(QStringLiteral("oid")).toString();
        if (!oid.isEmpty())
            m_roon->trackAction(oid, info.value(QStringLiteral("favorite")).toBool() ? QStringLiteral("unfavorite") : QStringLiteral("favorite"));
        return;
    }
    if (cmd == QLatin1String("addListenLater")) {
        const QString oid = m_roon->nowPlayingInfo().value(QStringLiteral("oid")).toString();
        if (!oid.isEmpty())
            m_roon->trackAction(oid, QStringLiteral("listenLater"));
        return;
    }
    if (cmd == QLatin1String("loadDsp")) {
        m_roon->loadZoneDsp();
        return;
    }
    if (cmd == QLatin1String("setDspEnabled")) {
        m_roon->setDspEnabled(req.value(QStringLiteral("enabled")).toBool());
        return;
    }
    if (cmd == QLatin1String("loadDspPreset")) {
        const QString oid = req.value(QStringLiteral("oid")).toString();
        if (!oid.isEmpty())
            m_roon->loadDspPreset(oid);
        return;
    }
    if (cmd == QLatin1String("search")) {
        const QString q = req.value(QStringLiteral("query")).toString().trimmed();
        if (c.sock && !q.isEmpty()) {
            m_pendingSearches.append({c.sock, req.value(QStringLiteral("id"))});
            m_roon->search(q);
        }
        return;
    }

    // Open / deep-link request: update zone if requested, forward to connected UI frontend
    // or start one (frontendToLaunch) and hand it the request once it says hello.
    const QString zone = req.value(QStringLiteral("zone")).toString();
    if (!zone.isEmpty())
        m_roon->setCurrentZoneId(zone);
    const bool hasLink = req.contains(QStringLiteral("page")) || req.contains(QStringLiteral("search"))
                      || req.contains(QStringLiteral("album")) || req.contains(QStringLiteral("artist"))
                      || req.contains(QStringLiteral("playlist")) || req.contains(QStringLiteral("work"));
    const bool wantRaise = req.value(QStringLiteral("raise")).toBool() || cmd == QLatin1String("open");
    if (wantRaise || hasLink) {
        bool delivered = false;
        const QByteArray payload = ipc::encodeMessage(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("open")},
            {QStringLiteral("req"), req},
        });
        for (const Client &other : std::as_const(m_clients)) {
            if (other.mode == SubMode::Full && other.role == QLatin1String("ui")
                && other.sock && other.sock->state() == QLocalSocket::ConnectedState) {
                other.sock->write(payload);
                delivered = true;
            }
        }
        if (!delivered) {
            const QString bin = frontendToLaunch();
            if (bin.isEmpty()) {
                qWarning("loomd: open request, but no Loom frontend (loom-dms, loom-kirigami, loom-gtk) is installed");
                return;
            }
            const bool starting = !m_pendingOpen.isEmpty() && m_pendingOpenAge.isValid() && m_pendingOpenAge.elapsed() < 15000;
            m_pendingOpen = req;
            m_pendingOpenAge.start();
            if (!starting)
                QProcess::startDetached(bin, {});
        }
    }
}

// The frontend to start when none is connected: the one that connected last, else the one
// that fits the desktop, else whichever is installed.
QString DaemonServer::frontendToLaunch() const
{
    static const QHash<QString, QString> byClient{
        {QStringLiteral("loom-dms"), QStringLiteral("loom-dms")},
        {QStringLiteral("loom-kirigami"), QStringLiteral("loom-kirigami")},
        {QStringLiteral("loom-gtk"), QStringLiteral("loom-gtk")},
    };
    QStringList order;
    const QString last = byClient.value(QSettings().value(QStringLiteral("daemon/lastFrontend")).toString());
    if (!last.isEmpty())
        order << last;
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &d : desktops) {
        if (d.compare(QLatin1String("KDE"), Qt::CaseInsensitive) == 0)
            order << QStringLiteral("loom-kirigami");
        else if (d.compare(QLatin1String("GNOME"), Qt::CaseInsensitive) == 0)
            order << QStringLiteral("loom-gtk");
    }
    order << QStringLiteral("loom-dms") << QStringLiteral("loom-kirigami") << QStringLiteral("loom-gtk");
    const QString appDir = QCoreApplication::applicationDirPath();
    for (const QString &name : std::as_const(order)) {
        QString bin = QStandardPaths::findExecutable(name);
        if (bin.isEmpty())
            bin = QStandardPaths::findExecutable(name, {appDir});
        if (!bin.isEmpty())
            return bin;
    }
    return {};
}

void DaemonServer::schedulePropDiff()
{
    if (!m_propTimer.isActive())
        m_propTimer.start();
}

void DaemonServer::flushPropDiff()
{
    const QVariantMap cur = m_roon->exportProperties();
    QJsonObject changes;
    for (auto it = cur.cbegin(); it != cur.cend(); ++it) {
        if (m_lastProps.value(it.key()) != it.value())
            changes.insert(it.key(), QJsonValue::fromVariant(it.value()));
    }
    m_lastProps = cur;
    if (changes.isEmpty())
        return;
    broadcastFull(QJsonObject{
        {QStringLiteral("event"), QStringLiteral("props")},
        {QStringLiteral("changes"), changes},
    });
}

void DaemonServer::sendSnapshot(QLocalSocket *sock)
{
    if (!sock || sock->state() != QLocalSocket::ConnectedState)
        return;
    m_lastProps = m_roon->exportProperties();
    QJsonObject models;
    const auto all = m_roon->allModels();
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        if (!it.value())
            continue;
        const bool isRow = qobject_cast<RowModel *>(it.value()) != nullptr;
        models.insert(it.key(), buildModelPayload(it.key(), it.value(), isRow && it.value()->rowCount() <= kInlineRowLimit));
    }
    const QJsonObject snap{
        {QStringLiteral("event"), QStringLiteral("snapshot")},
        {QStringLiteral("props"), QJsonObject::fromVariantMap(m_lastProps)},
        {QStringLiteral("models"), models},
        {QStringLiteral("position"), QJsonObject{
            {QStringLiteral("sec"), m_roon->position()},
            {QStringLiteral("playing"), m_roon->playing()},
        }},
        {QStringLiteral("lyrics"), QJsonObject{
            {QStringLiteral("lrc"), m_roon->lastLyricsLrc()},
            {QStringLiteral("plain"), m_roon->lastLyricsPlain()},
            {QStringLiteral("source"), m_roon->lastLyricsSource()},
        }},
    };
    sock->write(ipc::encodeMessage(snap));
}

QJsonObject DaemonServer::buildMiniState() const
{
    const QVariantMap info = m_roon->nowPlayingInfo();
    const QVariantMap np = m_roon->nowPlaying();
    const QVariantList main = info.value(QStringLiteral("mainPerformers")).toList();
    const QVariantList perfs = main.isEmpty() ? info.value(QStringLiteral("performedBy")).toList() : main;
    const QString artistKey = perfs.isEmpty() ? QString() : perfs.first().toMap().value(QStringLiteral("key")).toString();
    const QJsonObject npObj{
        {QStringLiteral("oid"), info.value(QStringLiteral("oid")).toString()},
        {QStringLiteral("trackKey"), info.value(QStringLiteral("trackKey")).toString()},
        {QStringLiteral("albumKey"), info.value(QStringLiteral("albumKey")).toString()},
        {QStringLiteral("artistKey"), artistKey},
        {QStringLiteral("title"), np.value(QStringLiteral("title")).toString()},
        {QStringLiteral("artist"), np.value(QStringLiteral("artist")).toString()},
        {QStringLiteral("album"), np.value(QStringLiteral("album")).toString()},
        {QStringLiteral("format"), info.value(QStringLiteral("format")).toString()},
        {QStringLiteral("favorite"), info.value(QStringLiteral("favorite")).toBool()},
        {QStringLiteral("listenLater"), info.value(QStringLiteral("listenLater")).toBool()},
        // Roon's names in the user's name language, for the DMS plugin (as DaemonServer2).
        {QStringLiteral("mainPerformers"), QJsonArray::fromVariantList(perfs)},
        {QStringLiteral("albumTitle"), info.value(QStringLiteral("albumTitle")).toString()},
    };
    const QVariantMap dsp = m_roon->zoneDsp();
    return QJsonObject{
        {QStringLiteral("event"), QStringLiteral("state")},
        {QStringLiteral("zoneId"), m_roon->currentZoneId()},
        {QStringLiteral("manualCoreHost"), m_roon->manualCoreHost()},
        {QStringLiteral("internalLink"), m_roon->internalLink()},
        {QStringLiteral("nowPlaying"), npObj},
        {QStringLiteral("signalPath"), QJsonValue::fromVariant(m_roon->signalPath())},   // its own prop since the MUSE rework
        {QStringLiteral("dsp"), QJsonObject{
            {QStringLiteral("supported"), dsp.value(QStringLiteral("supported")).toBool()},
            {QStringLiteral("enabled"), dsp.value(QStringLiteral("enabled")).toBool()},
            {QStringLiteral("activePreset"), dsp.value(QStringLiteral("activePreset")).toString()},
            {QStringLiteral("presets"), QJsonValue::fromVariant(dsp.value(QStringLiteral("presets")))},
        }},
    };
}

void DaemonServer::sendMiniState(QLocalSocket *sock)
{
    if (sock && sock->state() == QLocalSocket::ConnectedState)
        sock->write(ipc::encodeMessage(buildMiniState()));
}

void DaemonServer::broadcastFull(const QJsonObject &obj)
{
    QByteArray line;
    for (const Client &c : std::as_const(m_clients)) {
        if (c.mode != SubMode::Full || !c.sock || c.sock->state() != QLocalSocket::ConnectedState)
            continue;
        if (line.isEmpty())
            line = ipc::encodeMessage(obj);
        c.sock->write(line);
    }
}

void DaemonServer::broadcastMini(const QJsonObject &obj)
{
    QByteArray line;
    for (const Client &c : std::as_const(m_clients)) {
        if (c.mode != SubMode::Mini || !c.sock || c.sock->state() != QLocalSocket::ConnectedState)
            continue;
        if (line.isEmpty())
            line = ipc::encodeMessage(obj);
        c.sock->write(line);
    }
}

void DaemonServer::watchModels()
{
    connect(m_roon, &RoonController::modelCreated, this, &DaemonServer::watchModel, Qt::UniqueConnection);
    const auto all = m_roon->allModels();
    for (auto it = all.cbegin(); it != all.cend(); ++it)
        watchModel(it.key(), it.value());
}

void DaemonServer::watchModel(const QString &id, ListModelBase *m)
{
    if (!m || m_watchedModels.value(id) == m)
        return;
    m_watchedModels.insert(id, m);
    QPointer<ListModelBase> mp(m);
    connect(m, &QAbstractItemModel::modelReset, this, [this, id, mp] {
        if (m_watchedModels.value(id) == mp)
            scheduleModelSync(id, true);
    });
    connect(m, &QAbstractItemModel::rowsInserted, this, [this, id, mp] {
        if (m_watchedModels.value(id) == mp)
            scheduleModelSync(id, true);
    });
    connect(m, &QAbstractItemModel::rowsRemoved, this, [this, id, mp] {
        if (m_watchedModels.value(id) == mp)
            scheduleModelSync(id, true);
    });
    connect(m, &ListModelBase::loadingChanged, this, [this, id, mp] {
        if (m_watchedModels.value(id) == mp)
            scheduleModelSync(id, false);
    });
    connect(m, &ListModelBase::totalChanged, this, [this, id, mp] {
        if (m_watchedModels.value(id) == mp)
            scheduleModelSync(id, false);
    });
    connect(m, &QAbstractItemModel::dataChanged, this, [this, id, mp](const QModelIndex &tl, const QModelIndex &br) {
        if (!mp || m_watchedModels.value(id) != mp)
            return;
        const int first = tl.row();
        const int last = br.row();
        if (first < 0 || last < first)
            return;
        QJsonArray rows;
        for (int i = first; i <= last; ++i)
            rows.append(QJsonObject::fromVariantMap(mp->get(i)));
        broadcastFull(QJsonObject{
            {QStringLiteral("event"), QStringLiteral("modelRows")},
            {QStringLiteral("id"), id},
            {QStringLiteral("start"), first},
            {QStringLiteral("rows"), rows},
        });
    });
    scheduleModelSync(id, true);
}

void DaemonServer::scheduleModelSync(const QString &id, bool reset)
{
    if (reset)
        m_dirtyModelReset.insert(id);
    else
        m_dirtyModelMeta.insert(id);
    if (!m_modelTimer.isActive())
        m_modelTimer.start();
}

QJsonObject DaemonServer::buildModelPayload(const QString &id, ListModelBase *m, bool includeRows) const
{
    QJsonArray roles;
    for (const QString &r : m->roleNameList())
        roles.append(r);
    QJsonObject obj{
        {QStringLiteral("id"), id},
        {QStringLiteral("roles"), roles},
        {QStringLiteral("total"), m->total()},
        {QStringLiteral("count"), m->rowCount()},
        {QStringLiteral("loading"), m->loading()},
    };
    if (includeRows) {
        QJsonArray rows;
        for (int i = 0; i < m->rowCount(); ++i)
            rows.append(QJsonObject::fromVariantMap(m->get(i)));
        obj.insert(QStringLiteral("rows"), rows);
    }
    return obj;
}

void DaemonServer::flushModelSync()
{
    const QSet<QString> resets = std::exchange(m_dirtyModelReset, {});
    QSet<QString> metas = std::exchange(m_dirtyModelMeta, {});
    metas.subtract(resets);

    for (const QString &id : resets) {
        ListModelBase *m = m_watchedModels.value(id);
        if (!m)
            continue;
        const bool isRow = qobject_cast<RowModel *>(m) != nullptr;
        const bool inlineRows = isRow && m->rowCount() <= kInlineRowLimit;
        QJsonObject obj = buildModelPayload(id, m, inlineRows);
        obj.insert(QStringLiteral("event"), inlineRows ? QStringLiteral("modelReset") : QStringLiteral("modelMeta"));
        obj.insert(QStringLiteral("reset"), true);
        broadcastFull(obj);
    }
    for (const QString &id : metas) {
        ListModelBase *m = m_watchedModels.value(id);
        if (!m)
            continue;
        QJsonObject obj = buildModelPayload(id, m, false);
        obj.insert(QStringLiteral("event"), QStringLiteral("modelMeta"));
        obj.insert(QStringLiteral("reset"), false);
        broadcastFull(obj);
    }
}

} // namespace loom
