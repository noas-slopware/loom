// loom: DankMaterialShell M3E Qt Quick frontend for Loom.
// Connects to the headless loomd backend over Unix-socket IPC v1 (auto-spawning
// loomd on demand), or runs offline with --mock.
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <unistd.h>
#include <sys/resource.h>
#include <ctime>
#include "CacheLocation.h"
#include "base/Backend.h"
#include "base/TestIsolation.h"
#include "DmsLyrics.h"
#include "DmsTheme.h"
#include "duxfonts.h"
#include "IpcProtocol.h"
#include "RemoteSource.h"
#include "RoonController.h"

#include <QCommandLineParser>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickStyle>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QWheelEvent>
#include <cstdio>
#include <unistd.h>

// What QTest sends a key through (QtGui exports it without a header): true when a Shortcut took it.
Q_GUI_EXPORT bool qt_sendShortcutOverrideEvent(QObject *o, ulong timestamp, int k, Qt::KeyboardModifiers mods, const QString &text = QString(), bool autorep = false, ushort count = 1);

using namespace loom;

namespace {

// Roon's HTTP server (port 9330) mishandles HTTP/1.1 pipelining.
class CoreNam : public QNetworkAccessManager {
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &original, QIODevice *data) override
    {
        QNetworkRequest req(original);
        req.setAttribute(QNetworkRequest::HttpPipeliningAllowedAttribute, false);
        return QNetworkAccessManager::createRequest(op, req, data);
    }
};

class ArtNamFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override
    {
        auto *nam = new CoreNam(parent);
        if (QThread::currentThread() != QCoreApplication::instance()->thread()) {
            auto *cache = new QNetworkDiskCache(nam);
            cache->setCacheDirectory(cacheDir());
            cache->setMaximumCacheSize(512ll * 1024 * 1024);
            nam->setCache(cache);
        }
        return nam;
    }
    static QString cacheDir() { return loom::cacheLocation() + QStringLiteral("/art-v2"); }
    static void dropPoisonedCache()
    {
        QDir old(loom::cacheLocation() + QStringLiteral("/art"));
        if (old.exists())
            old.removeRecursively();
    }
};

// DM Serif Display from the start, for the headings of the first frame; the library loads its other fonts, icons too, itself.
void loadFonts()
{
    const QString serif = duxFontsDir() + QStringLiteral("/dm-serif-display/DMSerifDisplay-Regular.ttf");
    if (QFontDatabase::addApplicationFont(serif) < 0)
        qWarning("loom: %s not found", qPrintable(serif));
}

QString findDaemonBinary(backend::Kind kind)
{
    const QString name = QString::fromLatin1(backend::daemonName(kind));
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + QStringLiteral("/") + name,
        appDir + QStringLiteral("/../../%1/%2").arg(kind == backend::Kind::Arcd ? QStringLiteral("arcd") : QStringLiteral("daemon"), name),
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

// DMS-only lyrics bridge: queries DMS's local lyrics engine when a track changes,
// falling back to Roon's own lyrics pushed by loomd.
class DmsLyricsCoordinator : public QObject {
public:
    DmsLyricsCoordinator(RoonController *roon, RemoteSource *remote, QObject *parent = nullptr)
        : QObject(parent)
        , m_roon(roon)
    {
        m_roon->setDmsLyricsInfo(!DmsLyrics::socketPath().isEmpty(), DmsLyrics::enabledProviders());
        if (remote) {
            remote->setHandlesLyricsExternally(true);
            connect(remote, &RemoteSource::daemonLyricsReceived, this, [this](const QString &lrc, const QString &plain, const QString &source) {
                m_roonLrc = lrc;
                m_roonPlain = plain;
                m_roonSource = source;
                if (!m_dmsWon)
                    applyRoonFallback();
            });
        }
        connect(m_roon, &RoonController::nowPlayingChanged, this, &DmsLyricsCoordinator::onTrackChanged);
        connect(m_roon, &RoonController::prefsChanged, this, &DmsLyricsCoordinator::reapply);
    }

private:
    void onTrackChanged()
    {
        const QVariantMap np = m_roon->nowPlaying();
        const QString title = np.value(QStringLiteral("title")).toString();
        const QString artist = np.value(QStringLiteral("artist")).toString();
        const QString album = np.value(QStringLiteral("album")).toString();
        const int duration = qRound(np.value(QStringLiteral("length")).toDouble());
        const QString key = title + QLatin1Char('\n') + artist + QLatin1Char('\n') + QString::number(duration);
        if (key == m_lastTrackKey)
            return;
        m_lastTrackKey = key;
        m_roonLrc.clear();
        m_roonPlain.clear();
        m_roonSource.clear();
        m_dmsWon = false;
        if (title.isEmpty()) {
            m_roon->clearLyricsData();
            return;
        }
        reapply();
    }

    void reapply()
    {
        const QVariantMap np = m_roon->nowPlaying();
        const QString title = np.value(QStringLiteral("title")).toString();
        if (title.isEmpty())
            return;
        const int seq = ++m_seq;
        m_dmsWon = false;
        if (!m_roon->lyricsFromDms() || DmsLyrics::socketPath().isEmpty()) {
            applyRoonFallback();
            return;
        }
        m_roon->lyrics()->setLoading();
        DmsLyrics::Query q;
        q.title = title;
        q.artist = np.value(QStringLiteral("artist")).toString();
        q.album = np.value(QStringLiteral("album")).toString();
        q.durationSeconds = qRound(np.value(QStringLiteral("length")).toDouble());
        m_dms.lookup(q, [this, seq](const QJsonObject &r) {
            if (seq != m_seq)
                return;
            if (!r.isEmpty()) {
                m_dmsWon = true;
                m_roon->lyrics()->setDms(r);
            } else {
                applyRoonFallback();
            }
        });
    }

    void applyRoonFallback()
    {
        if (!m_roon->lyricsRoonFallback() || (m_roonLrc.isEmpty() && m_roonPlain.isEmpty())) {
            m_roon->clearLyricsData();
            return;
        }
        m_roon->setLyricsData(m_roonLrc, m_roonPlain, m_roonSource.isEmpty() ? QStringLiteral("Roon") : m_roonSource);
    }

    RoonController *m_roon;
    DmsLyrics m_dms;
    QString m_lastTrackKey;
    QString m_roonLrc, m_roonPlain, m_roonSource;
    bool m_dmsWon = false;
    int m_seq = 0;
};

} // namespace


int main(int argc, char **argv)
{
    // Qt 6.12's incremental GC can free the JavaScript side of the library's SpringMotion while its component is still being
    // created (QTBUG-152344), so collections run in one go. dux-music does the same.
    if (!qEnvironmentVariableIsSet("QV4_GC_TIMELIMIT"))
        qputenv("QV4_GC_TIMELIMIT", "0");
    loom::isolateTestRun(argc, argv);   // base/TestIsolation.h: test runs never touch the user's config, cache or data
    // Loom ARC: the same app on arcd instead of loomd, with settings of its own (docs/arc-ipc.md, "Starting and stopping").
    const bool arcMode = backend::arcRequested(argc, argv);
    const backend::Kind kind = arcMode ? backend::Kind::Arcd : backend::Kind::Loomd;
    // Qt.labs.platform's tray menu is a QMenu under KDE's platform theme, and a QMenu needs a QApplication.
    QApplication app(argc, argv);
    QGuiApplication::setApplicationName(QString::fromLatin1(backend::applicationName(kind)));
    QGuiApplication::setOrganizationDomain(QStringLiteral("noa.codes"));
    QGuiApplication::setApplicationDisplayName(QString::fromLatin1(backend::displayName(kind)));
    QGuiApplication::setDesktopFileName(arcMode ? QStringLiteral("codes.noa.Loom.Arc") : QStringLiteral("codes.noa.Loom"));
    QGuiApplication::setApplicationVersion(QStringLiteral(LOOM_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/loom/icons/codes.noa.Loom.svg")));

    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({QStringLiteral("arc"), QStringLiteral("Loom ARC: use arcd (your Core over ROON ARC, away from home too) instead of loomd.")});
    p.addOption({QStringLiteral("mock"), QStringLiteral("Show mock data instead of connecting to loomd (LOOM_MOCK=<json>).")});
    p.addOption({QStringLiteral("screenshot"), QStringLiteral("Render <page> to <png> and quit."), QStringLiteral("page:png")});
    p.addOption({QStringLiteral("zone"), QStringLiteral("Control this Roon zone."), QStringLiteral("zone_id")});
    p.addOption({QStringLiteral("page"), QStringLiteral("Open a specific page (nowplaying, lyrics, queue, settings, home, albums...)."), QStringLiteral("name")});
    p.addOption({QStringLiteral("search"), QStringLiteral("Open search for this query."), QStringLiteral("query")});
    p.addOption({QStringLiteral("daemon"), QStringLiteral("Start the headless loomd backend daemon and exit.")});
    p.addOption({QStringLiteral("quit"), QStringLiteral("Stop the running Loom frontend and loomd daemon.")});
    p.addOption({QStringLiteral("toggle-fullscreen"), QStringLiteral("Toggle fullscreen mode of the running window (Roon's taskbar action), then exit.")});
    p.addOption({QStringLiteral("socket"), QStringLiteral("Connect to a custom loomd socket name."), QStringLiteral("name")});
    p.addOption({QStringLiteral("then"), QStringLiteral("Screenshot hook: switch to <page> 90 ms before the grab."), QStringLiteral("page")});
    p.addOption({QStringLiteral("album"), QStringLiteral("Open album key."), QStringLiteral("key")});
    p.addOption({QStringLiteral("artist"), QStringLiteral("Open artist key."), QStringLiteral("key")});
    p.addOption({QStringLiteral("work"), QStringLiteral("Open composition (WorkId)."), QStringLiteral("key")});
    p.addOption({QStringLiteral("tag"), QStringLiteral("Screenshot hook: TagId (hex) for --screenshot tagpage."), QStringLiteral("id")});
    p.addOption({QStringLiteral("terms"), QStringLiteral("Screenshot hook: query for --screenshot search."), QStringLiteral("text")});
    p.addOption({QStringLiteral("section"), QStringLiteral("Screenshot hook: search section view-all page."), QStringLiteral("id")});
    p.addOption({QStringLiteral("open"), QStringLiteral("Screenshot hook: open search result <section>:<n>."), QStringLiteral("spec")});
    p.addOption({QStringLiteral("library-only"), QStringLiteral("Screenshot hook: turn on Library only.")});
    p.addOption({QStringLiteral("genre"), QStringLiteral("Screenshot hook: genre name."), QStringLiteral("name")});
    p.addOption({QStringLiteral("folder"), QStringLiteral("Screenshot hook: folder path."), QStringLiteral("path")});
    p.addOption({QStringLiteral("folder-filter"), QStringLiteral("Screenshot hook: Filter text."), QStringLiteral("text")});
    p.addOption({QStringLiteral("folder-gear"), QStringLiteral("Screenshot hook: open folder table column menu.")});
    p.addOption({QStringLiteral("folder-sort"), QStringLiteral("Screenshot hook: folder table sort headers."), QStringLiteral("ords")});
    p.addOption({QStringLiteral("folder-heart"), QStringLiteral("Screenshot hook (--mock only): heart storage root.")});
    p.addOption({QStringLiteral("instance-name"), QStringLiteral("Test hook: single-instance UI socket name."), QStringLiteral("name")});
    p.addOption({QStringLiteral("shot-sorts"), QStringLiteral("Screenshot hook: pick sorts first."), QStringLiteral("list")});
    p.addOption({QStringLiteral("shot-focus"), QStringLiteral("Screenshot hook: Focus values to apply."), QStringLiteral("list")});
    p.addOption({QStringLiteral("delay"), QStringLiteral("Milliseconds to wait before the screenshot."), QStringLiteral("ms"), QStringLiteral("2500")});
    p.addOption({QStringLiteral("size"), QStringLiteral("Window size for screenshots."), QStringLiteral("WxH"), QStringLiteral("1440x900")});
    p.addOption({QStringLiteral("check-qml"), QStringLiteral("Test hook: compile every QML file of Loom, print what fails and exit.")});
    p.addOption({QStringLiteral("dry-run"), QStringLiteral("Test hook: pass --dry-run when spawning loomd.")});
    p.addOption({QStringLiteral("scroll"), QStringLiteral("Screenshot hook: scroll page to <y> 1 s before grab."), QStringLiteral("y")});
    p.addOption({QStringLiteral("hover"), QStringLiteral("Screenshot hook: move pointer to X,Y."), QStringLiteral("x,y")});
    p.addOption({QStringLiteral("touch-hook"), QStringLiteral("Screenshot hook: let a held mouse press act as a touch long-press.")});
    p.addOption({QStringLiteral("click"), QStringLiteral("Screenshot hook (needs --dry-run or --mock)."), QStringLiteral("spec")});
    p.addOption({QStringLiteral("key"), QStringLiteral("Screenshot hook (needs --dry-run or --mock): press <Key>@<ms>, e.g. Tab@3000, Return@3500, Space@4000, Backtab@4500."), QStringLiteral("spec")});
    p.addOption({QStringLiteral("perf-mark"), QStringLiteral("Perf hook: log resident memory and CPU time at <ms> (and at the shot)."), QStringLiteral("ms")});
    p.addOption({QStringLiteral("perf-scroll"), QStringLiteral("Perf hook: scroll the page from 0 to <y> over <duration> ms, one step per frame, from <start> ms."), QStringLiteral("start:duration:y")});
    p.addOption({QStringLiteral("perf-open"), QStringLiteral("Perf hook: open <page> (or album:<key>[:<performer>], queue, lyrics) at <ms>, logged."), QStringLiteral("what@ms")});
    p.addOption({QStringLiteral("perf-shots"), QStringLiteral("Perf hook: grab <count> frames every <interval> ms from <start> ms to <prefix>-NN.png."), QStringLiteral("start:interval:count:prefix")});
    p.addOption({QStringLiteral("wheel"), QStringLiteral("Screenshot hook (needs --dry-run or --mock): turn the wheel over <x>,<y> by <notches> (down is positive) at <ms>."), QStringLiteral("x,y,notches@ms")});
    p.addOption({QStringLiteral("press"), QStringLiteral("Screenshot hook (needs --dry-run or --mock): press the visible button or menu entry labelled <text>@<ms>."), QStringLiteral("spec")});
    p.process(app);

    if ((p.isSet(QStringLiteral("click")) || p.isSet(QStringLiteral("key")) || p.isSet(QStringLiteral("press")) || p.isSet(QStringLiteral("wheel"))) && !p.isSet(QStringLiteral("dry-run")) && !p.isSet(QStringLiteral("mock"))) {
        std::fprintf(stderr, "--click needs --dry-run or --mock: clicks must never reach the Core with a real action.\n");
        return 2;
    }

    const QString daemonSock = p.isSet(QStringLiteral("socket")) ? ipc::socketPath(p.value(QStringLiteral("socket")))
                                                                 : ipc::daemonSocketName(kind);

    // Compatibility: `loom --daemon` launches the headless `loomd` backend and returns immediately.
    if (p.isSet(QStringLiteral("daemon"))) {
        QStringList args;
        if (p.isSet(QStringLiteral("socket")))
            args << QStringLiteral("--socket") << daemonSock;
        if (p.isSet(QStringLiteral("dry-run")) && !arcMode)
            args << QStringLiteral("--dry-run");
        return QProcess::startDetached(findDaemonBinary(kind), args) ? 0 : 1;
    }

    const bool quitMode = p.isSet(QStringLiteral("quit"));
    const bool singleInstance = p.isSet(QStringLiteral("instance-name"))
        || (!p.isSet(QStringLiteral("screenshot")) && !p.isSet(QStringLiteral("mock")));
    const QString uiSocketName = p.isSet(QStringLiteral("instance-name")) ? p.value(QStringLiteral("instance-name"))
                                                                          : ipc::frontendSocketName(kind);

    QJsonObject launchRequest{{QStringLiteral("raise"), !quitMode}, {QStringLiteral("zone"), p.value(QStringLiteral("zone"))}};
    if (quitMode)
        launchRequest = QJsonObject{{QStringLiteral("cmd"), QStringLiteral("quit")}};
    if (p.isSet(QStringLiteral("toggle-fullscreen")))
        launchRequest = QJsonObject{{QStringLiteral("cmd"), QStringLiteral("toggle-fullscreen")}};
    if (p.isSet(QStringLiteral("page")))
        launchRequest.insert(QStringLiteral("page"), p.value(QStringLiteral("page")));
    if (p.isSet(QStringLiteral("search")))
        launchRequest.insert(QStringLiteral("search"), p.value(QStringLiteral("search")));
    // A Roon share link (roon://open/album?...): loomd translates it and opens the page (Roon's win_main).
    for (const QString &arg : p.positionalArguments())
        if (arg.startsWith(QLatin1String("roon://")))
            launchRequest.insert(QStringLiteral("shareLink"), arg);
    if (p.isSet(QStringLiteral("album")) && !p.isSet(QStringLiteral("screenshot")))
        launchRequest.insert(QStringLiteral("album"), p.value(QStringLiteral("album")));
    if (p.isSet(QStringLiteral("artist")) && !p.isSet(QStringLiteral("screenshot")))
        launchRequest.insert(QStringLiteral("artist"), p.value(QStringLiteral("artist")));
    if (p.isSet(QStringLiteral("work")) && !p.isSet(QStringLiteral("screenshot")))
        launchRequest.insert(QStringLiteral("work"), p.value(QStringLiteral("work")));

    if (quitMode) {
        for (const QString &sock : {uiSocketName, daemonSock}) {
            QLocalSocket probe;
            probe.connectToServer(sock);
            if (probe.waitForConnected(300)) {
                probe.write(ipc::encodeMessage(QJsonObject{{QStringLiteral("cmd"), QStringLiteral("quit")}}));
                probe.waitForBytesWritten(300);
            }
        }
        return 0;
    }

    if (singleInstance) {
        QLocalSocket probe;
        probe.connectToServer(uiSocketName);
        if (probe.waitForConnected(300)) {
            probe.write(ipc::encodeMessage(launchRequest));
            probe.waitForBytesWritten(300);
            return 0;
        }
        if (p.isSet(QStringLiteral("toggle-fullscreen")))
            return 0;   // nothing running to toggle
    }

    loadFonts();
    const auto dropStyleName = [] {
        QFont f = QGuiApplication::font();
        if (f.styleName().isEmpty())
            return;
        f.setStyleName(QString());
        QGuiApplication::setFont(f);
    };
    struct FontGuard : QObject {
        std::function<void()> fn;
        bool eventFilter(QObject *, QEvent *e) override
        {
            if (e->type() == QEvent::ApplicationFontChange)
                fn();
            return false;
        }
    } fontGuard;
    fontGuard.fn = dropStyleName;
    dropStyleName();
    app.installEventFilter(&fontGuard);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    if (!p.isSet(QStringLiteral("screenshot")))
        ArtNamFactory::dropPoisonedCache();

    RoonController controller(nullptr);
    RoonController *roon = &controller;
    controller.setArcMode(arcMode);
    std::unique_ptr<RemoteSource> remote;
    std::unique_ptr<DmsLyricsCoordinator> dmsLyrics;

    if (p.isSet(QStringLiteral("mock"))) {
        roon->setDmsLyricsInfo(!DmsLyrics::socketPath().isEmpty(), DmsLyrics::enabledProviders());
        roon->loadMock();
    } else {
        remote = std::make_unique<RemoteSource>(roon, QStringLiteral("loom-dms"));
        remote->setArcMode(arcMode);
        remote->setSocketName(daemonSock);
        if (p.isSet(QStringLiteral("dry-run"))) {
            if (arcMode)
                remote->setAutoSpawn(false);   // arcd has no dry run
            else
                remote->setSpawnArgs({QStringLiteral("--dry-run")});
        }
        dmsLyrics = std::make_unique<DmsLyricsCoordinator>(roon, remote.get());
        remote->start();
    }

    DuxFontUrls fontUrls;   // outlives the engine
    QQmlApplicationEngine engine;
    engine.addUrlInterceptor(&fontUrls);
    engine.setNetworkAccessManagerFactory(new ArtNamFactory);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    // Pages and dialogs load when they are first opened, so a wrong property name in one would only show then.
    if (p.isSet(QStringLiteral("check-qml"))) {
        int failed = 0, files = 0;
        QDirIterator it(QStringLiteral(":/qt/qml/Loom/qml"), {QStringLiteral("*.qml")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QQmlComponent c(&engine, QUrl(QStringLiteral("qrc") + it.next()));
            ++files;
            if (!c.isError())
                continue;
            ++failed;
            fprintf(stderr, "%s", qPrintable(c.errorString()));
        }
        fprintf(stderr, "%d QML files, %d failed\n", files, failed);
        return failed || !files ? 1 : 0;
    }
    engine.loadFromModule("Loom", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    auto handleOpen = [win, roon, &app](const QVariantMap &req) {
        if (req.value(QStringLiteral("cmd")).toString() == QLatin1String("quit")) {
            app.quit();
            return;
        }
        if (req.value(QStringLiteral("cmd")).toString() == QLatin1String("toggle-fullscreen")) {
            QMetaObject::invokeMethod(win, "toggleFullScreen");
            win->show();
            win->raise();
            return;
        }
        const QString zone = req.value(QStringLiteral("zone")).toString();
        if (!zone.isEmpty())
            roon->setCurrentZoneId(zone);
        const bool hasLink = req.contains(QStringLiteral("page")) || req.contains(QStringLiteral("search"))
                          || req.contains(QStringLiteral("album")) || req.contains(QStringLiteral("artist"))
                          || req.contains(QStringLiteral("playlist")) || req.contains(QStringLiteral("work"));
        if (hasLink)
            QMetaObject::invokeMethod(win, "openDeepLink", Q_ARG(QVariant, req));
        if (req.contains(QStringLiteral("shareLink")))
            QMetaObject::invokeMethod(win, "openShareLink", Q_ARG(QVariant, req.value(QStringLiteral("shareLink"))));
        if (req.value(QStringLiteral("raise")).toBool() || req.value(QStringLiteral("cmd")).toString() == QLatin1String("open") || hasLink) {
            win->show();
            win->raise();
            win->requestActivate();
        }
    };

    if (remote) {
        QObject::connect(remote.get(), &RemoteSource::openRequested, &app, handleOpen);
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, remote.get(), [r = remote.get()](Qt::ApplicationState s) {
            if (s == Qt::ApplicationActive)
                r->checkDaemon();
        });
    }

    QLocalServer uiServer;
    if (singleInstance) {
        QLocalServer::removeServer(uiSocketName);
        uiServer.setSocketOptions(QLocalServer::UserAccessOption);
        uiServer.listen(uiSocketName);
        QObject::connect(&uiServer, &QLocalServer::newConnection, &uiServer, [&uiServer, handleOpen] {
            while (QLocalSocket *s = uiServer.nextPendingConnection()) {
                QObject::connect(s, &QLocalSocket::readyRead, s, [s, handleOpen] {
                    while (s->canReadLine())
                        handleOpen(QJsonDocument::fromJson(s->readLine()).object().toVariantMap());
                });
                QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        if (!launchRequest.value(QStringLiteral("zone")).toString().isEmpty()
            || launchRequest.contains(QStringLiteral("page")) || launchRequest.contains(QStringLiteral("search"))
            || launchRequest.contains(QStringLiteral("album")) || launchRequest.contains(QStringLiteral("artist"))
            || launchRequest.contains(QStringLiteral("work"))) {
            QTimer::singleShot(300, &uiServer, [handleOpen, launchRequest] { handleOpen(launchRequest.toVariantMap()); });
        }
    }

    if (p.isSet(QStringLiteral("screenshot"))) {
        const QStringList parts = p.value(QStringLiteral("screenshot")).split(QLatin1Char(':'));
        const QStringList wh = p.value(QStringLiteral("size")).split(QLatin1Char('x'));
        win->resize(wh.value(0).toInt(), wh.value(1).toInt());
        QTimer::singleShot(p.isSet(QStringLiteral("mock")) ? 0 : p.value(QStringLiteral("delay")).toInt() / 2, win,
                           [win, page = parts.value(0)] {
                               if (page != QLatin1String("-"))   // "-": stay where the perf hooks go
                                   QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
                           });
        if (p.isSet(QStringLiteral("then")))
            QTimer::singleShot(p.value(QStringLiteral("delay")).toInt() - 90, win, [win, page = p.value(QStringLiteral("then"))] {
                QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
            });
        if (p.isSet(QStringLiteral("scroll")))
            QTimer::singleShot(qMax(0, p.value(QStringLiteral("delay")).toInt() - 1000), win, [win, y = p.value(QStringLiteral("scroll")).toInt()] {
                QMetaObject::invokeMethod(win, "scrollPage", Q_ARG(QVariant, y));
            });
        // Perf hooks: --perf-mark logs the resident memory (now and peak) and the CPU time used so far; --perf-scroll
        // scrolls the page in steps of one frame (the render loop's timing log then shows each frame).
        auto perfLine = [](const QString &what) {
            QFile f(QStringLiteral("/proc/self/status"));
            QByteArray rss, hwm;
            if (f.open(QIODevice::ReadOnly))
                for (const QByteArray &l : f.readAll().split('\n')) {
                    if (l.startsWith("VmRSS:")) rss = l.mid(6).simplified();
                    if (l.startsWith("VmHWM:")) hwm = l.mid(6).simplified();
                }
            rusage ru{};
            getrusage(RUSAGE_SELF, &ru);
            const double cpu = (ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000.0 + (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000.0;
            qWarning("loom: perf %s rss=%s hwm=%s cpu=%.0f ms", qPrintable(what), rss.constData(), hwm.constData(), cpu);
        };
        if (p.isSet(QStringLiteral("perf-mark"))) {
            // Cold start: the first frame on screen, counted from the process's start (/proc/self/stat, clock ticks).
            auto *first = new QMetaObject::Connection;
            *first = QObject::connect(win, &QQuickWindow::frameSwapped, win, [first] {
                QObject::disconnect(*first);
                delete first;
                QFile st(QStringLiteral("/proc/self/stat"));
                if (!st.open(QIODevice::ReadOnly))
                    return;
                const QByteArray all = st.readAll();
                const QList<QByteArray> f = all.mid(all.lastIndexOf(')') + 2).split(' ');
                timespec now{};
                clock_gettime(CLOCK_BOOTTIME, &now);
                const double startMs = f.value(19).toDouble() * 1000.0 / sysconf(_SC_CLK_TCK);
                qWarning("loom: perf first-frame %.0f ms after process start", now.tv_sec * 1000.0 + now.tv_nsec / 1e6 - startMs);
            }, Qt::DirectConnection);
        }
        for (const QString &m : p.values(QStringLiteral("perf-mark")))
            QTimer::singleShot(m.toInt(), win, [perfLine, m] { perfLine(QStringLiteral("t=") + m); });
        if (p.isSet(QStringLiteral("perf-scroll"))) {
            const QStringList ps = p.value(QStringLiteral("perf-scroll")).split(QLatin1Char(':'));
            const int dur = qMax(1, ps.value(1).toInt());
            const double toY = ps.value(2).toDouble();
            QTimer::singleShot(ps.value(0).toInt(), win, [win, dur, toY] {
                qWarning("loom: press \"perf-scroll\" starts");
                auto *clock = new QElapsedTimer;
                clock->start();
                auto *conn = new QMetaObject::Connection;
                auto step = [win, dur, toY, clock, conn] {
                    const double t = qMin(1.0, clock->elapsed() / double(dur));
                    QMetaObject::invokeMethod(win, "scrollPage", Q_ARG(QVariant, toY * t));
                    if (t >= 1.0) {
                        QObject::disconnect(*conn);
                        delete conn;
                        delete clock;
                        qWarning("loom: press \"perf-scroll\" -> done");
                        return;
                    }
                    win->update();
                };
                *conn = QObject::connect(win, &QQuickWindow::frameSwapped, win, step, Qt::QueuedConnection);
                step();
            });
        }
        if (p.isSet(QStringLiteral("perf-shots"))) {
            const QStringList ps = p.value(QStringLiteral("perf-shots")).split(QLatin1Char(':'));
            const int start = ps.value(0).toInt(), every = qMax(1, ps.value(1).toInt()), count = ps.value(2).toInt();
            for (int i = 0; i < count; ++i)
                QTimer::singleShot(start + i * every, win, [win, i, prefix = ps.mid(3).join(QLatin1Char(':'))] {
                    win->grabWindow().save(QStringLiteral("%1-%2.png").arg(prefix).arg(i, 2, 10, QLatin1Char('0')));
                    qWarning("loom: perf shot %d", i);
                });
        }
        for (const QString &o : p.values(QStringLiteral("perf-open"))) {
            const int cut = o.lastIndexOf(QLatin1Char('@'));
            QTimer::singleShot(o.mid(cut + 1).toInt(), win, [win, what = o.left(cut)] {
                qWarning("loom: press \"%s\" starts", qPrintable(what));
                if (what.startsWith(QLatin1String("settings:")))   // a deep link into a Settings tab
                {
                    const QVariantMap args{{QStringLiteral("tab"), what.mid(9)}};
                    QMetaObject::invokeMethod(win, "navigate", Q_ARG(QVariant, QStringLiteral("settings")), Q_ARG(QVariant, args));
                }
                else if (what.startsWith(QLatin1String("album:")))
                    QMetaObject::invokeMethod(win, "openAlbum", Q_ARG(QVariant, what.section(QLatin1Char(':'), 1, 1)), Q_ARG(QVariant, what.section(QLatin1Char(':'), 2)));   // album:<key>[:<performer>]
                else if (what == QLatin1String("queue") || what == QLatin1String("lyrics"))
                    QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, what));
                else
                    QMetaObject::invokeMethod(win, "navigate", Q_ARG(QVariant, what), Q_ARG(QVariant, QVariantMap()));
                qWarning("loom: press \"%s\" -> done", qPrintable(what));
            });
        }
        auto pointAt = [](const QString &xy) {
            const QStringList c = xy.split(QLatin1Char(','));
            return QPointF(c.value(0).toDouble(), c.value(1).toDouble());
        };
        // The mini player's window while it is open (Main.qml shotWindow), or the main one.
        auto shown = [win] {
            auto *w = qobject_cast<QQuickWindow *>(win->property("shotWindow").value<QObject *>());
            return w ? w : win;
        };
        auto send = [shown](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons buttons) {
            QQuickWindow *w = shown();
            QMouseEvent ev(type, at, at, w->mapToGlobal(at), button, buttons, Qt::NoModifier);
            QCoreApplication::sendEvent(w, &ev);
        };
        if (p.isSet(QStringLiteral("hover")))
            QTimer::singleShot(qMax(0, p.value(QStringLiteral("delay")).toInt() - 1200), win, [send, at = pointAt(p.value(QStringLiteral("hover")))] {
                send(QEvent::MouseMove, at, Qt::NoButton, Qt::NoButton);
            });
        for (const QString &c : p.values(QStringLiteral("click"))) {
            if (c.contains(QLatin1Char('@'))) {
                // "x,y@ms" left click; "R:x,y@ms" right click; "H:x,y@ms" left press held 900 ms (a long
                // press: add --touch-hook so the shell's touch long-press handlers answer a mouse).
                const QStringList at = c.split(QLatin1Char('@'));
                QString xy = at.value(0);
                QChar how = QLatin1Char('L');
                if (xy.size() > 2 && xy.at(1) == QLatin1Char(':')) {
                    how = xy.at(0);
                    xy = xy.mid(2);
                }
                const QPointF pt = pointAt(xy);
                QTimer::singleShot(at.value(1).toInt(), win, [=] {
                    qWarning("loom: click %c %.0f,%.0f", how.toLatin1(), pt.x(), pt.y());
                    const Qt::MouseButton b = how == QLatin1Char('R') ? Qt::RightButton : Qt::LeftButton;
                    send(QEvent::MouseMove, pt, Qt::NoButton, Qt::NoButton);
                    send(QEvent::MouseButtonPress, pt, b, b);
                    if (how == QLatin1Char('H'))
                        QTimer::singleShot(900, win, [=] { send(QEvent::MouseButtonRelease, pt, b, Qt::NoButton); });
                    else
                        send(QEvent::MouseButtonRelease, pt, b, Qt::NoButton);
                });
            } else {
                const QStringList points = c.split(QLatin1Char('+'), Qt::SkipEmptyParts);
                for (int i = 0; i < points.size(); ++i) {
                    const QStringList ends = points[i].split(QLatin1Char('~'));
                    const QPointF from = pointAt(ends.value(0)), to = ends.size() > 1 ? pointAt(ends[1]) : from;
                    QTimer::singleShot(2500 + i * 600, win, [send, win, from, to, i] {
                        send(QEvent::MouseMove, from, Qt::NoButton, Qt::NoButton);
                        send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
                        if (from == to) {
                            send(QEvent::MouseButtonRelease, from, Qt::LeftButton, Qt::NoButton);
                        } else {
                            for (int k = 1; k <= 12; ++k)
                                QTimer::singleShot(k * 16, win, [send, at = from + (to - from) * (k / 12.0)] { send(QEvent::MouseMove, at, Qt::NoButton, Qt::LeftButton); });
                            QTimer::singleShot(13 * 16, win, [send, to] { send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton); });
                        }
                        qWarning("pointer %d: %g,%g -> %g,%g", i, from.x(), from.y(), to.x(), to.y());
                    });
                }
            }
        }
        for (const QString &w : p.values(QStringLiteral("wheel"))) {
            const QStringList at = w.split(QLatin1Char('@'));
            const QPointF pt = pointAt(at.value(0));
            const int notches = at.value(0).split(QLatin1Char(',')).value(2).toInt();
            for (int i = 0; i < qAbs(notches); ++i)
                QTimer::singleShot(at.value(1).toInt() + i * 40, win, [shown, pt, notches] {
                    QQuickWindow *to = shown();
                    QWheelEvent ev(pt, to->mapToGlobal(pt), QPoint(), QPoint(0, notches > 0 ? -120 : 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                    QCoreApplication::sendEvent(to, &ev);
                });
        }
        for (const QString &pr : p.values(QStringLiteral("press"))) {
            const int cut = pr.lastIndexOf(QLatin1Char('@'));
            QTimer::singleShot(pr.mid(cut + 1).toInt(), win, [win, text = pr.left(cut)] {
                qWarning("loom: press \"%s\" starts", qPrintable(text));
                QVariant ok;
                QMetaObject::invokeMethod(win, "pressText", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, text));
                qWarning("loom: press \"%s\" -> %s", qPrintable(text), ok.toBool() ? "done" : "no such control");
            });
        }
        for (const QString &k : p.values(QStringLiteral("key"))) {
            QStringList at = k.split(QLatin1Char('@'));
            const bool ctrl = at[0].startsWith(QLatin1String("Ctrl+"));
            if (ctrl)
                at[0].remove(0, 5);
            static const QHash<QString, int> keys{{QStringLiteral("Tab"), Qt::Key_Tab}, {QStringLiteral("Backtab"), Qt::Key_Backtab}, {QStringLiteral("Return"), Qt::Key_Return},
                                                  {QStringLiteral("Space"), Qt::Key_Space}, {QStringLiteral("Escape"), Qt::Key_Escape}, {QStringLiteral("Down"), Qt::Key_Down}, {QStringLiteral("Up"), Qt::Key_Up},
                                                  {QStringLiteral("Left"), Qt::Key_Left}, {QStringLiteral("Right"), Qt::Key_Right}};
            int key = keys.value(at.value(0));
            // A single letter types it (type to jump on the browsers).
            const bool letter = at.value(0).size() == 1 && at.value(0).at(0).isLetter();
            if (letter)
                key = Qt::Key_A + (at.value(0).at(0).toUpper().unicode() - 'A');
            if (!key)
                continue;
            // Shortcuts only fire in the focused window, and a bare X server gives none.
            QTimer::singleShot(qMax(0, at.value(1).toInt() - 1500), win, [win] { if (QGuiApplication::focusWindow() != win) win->requestActivate(); });
            QTimer::singleShot(at.value(1).toInt(), win, [win, key, ctrl, name = k.section(QLatin1Char('@'), 0, 0)] {
                qWarning("loom: key %s%s", qPrintable(name), QGuiApplication::focusWindow() ? "" : " (window has no focus)");
                const Qt::KeyboardModifiers mod = ctrl ? Qt::ControlModifier : key == Qt::Key_Backtab ? Qt::ShiftModifier : Qt::NoModifier;
                const QString text = key == Qt::Key_Space ? QStringLiteral(" ") : (key >= Qt::Key_A && key <= Qt::Key_Z) ? QString(QChar(char16_t(u'a' + (key - Qt::Key_A)))) : QString();
                if (!win->activeFocusItem()) {   // an off-screen window may never have been activated: do what the compositor would
                    QFocusEvent in(QEvent::FocusIn, Qt::ActiveWindowFocusReason);
                    QCoreApplication::sendEvent(win, &in);
                }
                // Shortcuts first, as for a key from the compositor.
                if (qt_sendShortcutOverrideEvent(win->focusObject() ? win->focusObject() : win, 0, key, mod, text))
                    return;
                QKeyEvent press(QEvent::KeyPress, key, mod, text);
                QKeyEvent release(QEvent::KeyRelease, key, mod, text);
                QCoreApplication::sendEvent(win, &press);
                QCoreApplication::sendEvent(win, &release);
                // Proof for the keyboard checks: what holds the focus now (its type, text or accessible name).
                if (QQuickItem *f = win->activeFocusItem())
                    qWarning("loom: focus -> %s \"%s\" at %.0f,%.0f", f->metaObject()->className(),
                             qPrintable(f->property("text").toString().isEmpty() ? f->property("tooltip").toString() : f->property("text").toString()),
                             f->mapToScene(QPointF(0, 0)).x(), f->mapToScene(QPointF(0, 0)).y());
                else
                    qWarning("loom: focus -> none");
            });
        }
        // The shot waits past --delay while a hook is still working (Main.qml hookPending, set by hooks that open a dialog
        // once their page is up) or a popup is still fading in, checked on every rendered frame; 3 x --delay at most.
        // A fixed moment alone shot dialogs half open or not yet open on a loaded machine.
        auto grab = [win, shown, out = parts.value(1), perfLine, perf = p.isSet(QStringLiteral("perf-mark")) || p.isSet(QStringLiteral("perf-open")) || p.isSet(QStringLiteral("perf-scroll"))] {
            if (perf)
                perfLine(QStringLiteral("shot"));
            // For the layout measurer: every open popup's surface in scene pixels (dialogs, menus, sheets), topmost last.
            for (QQuickItem *o : win->contentItem()->childItems()) {
                if (!o->inherits("QQuickOverlay"))
                    continue;
                for (QQuickItem *pi : o->childItems()) {
                    if (!pi->isVisible() || !pi->inherits("QQuickPopupItem") || pi->opacity() < 0.99)
                        continue;
                    const QRectF r = pi->mapRectToScene(QRectF(0, 0, pi->width(), pi->height()));
                    const QObject *popup = pi->parent();
                    qWarning("loom: popup %s %.0f %.0f %.0f %.0f pad %.0f", popup ? popup->metaObject()->className() : "?", r.x(), r.y(), r.width(),
                             r.height(), pi->property("leftPadding").toDouble());
                }
            }
            const QImage img = shown()->grabWindow();
            QCoreApplication::exit(img.save(out) ? 0 : 2);
        };
        auto settled = [win] {
            if (win->property("hookPending").toBool())
                return false;
            for (QQuickItem *o : win->contentItem()->childItems())
                if (o->inherits("QQuickOverlay"))
                    for (QQuickItem *pi : o->childItems())
                        if (pi->isVisible() && pi->inherits("QQuickPopupItem") && pi->opacity() < 0.99)
                            return false;
            return true;
        };
        const int delay = p.value(QStringLiteral("delay")).toInt();
        QTimer::singleShot(delay, win, [win, grab, settled] {
            if (settled()) {
                grab();
                return;
            }
            auto *conn = new QMetaObject::Connection;
            *conn = QObject::connect(win, &QQuickWindow::frameSwapped, win, [win, grab, settled, conn] {
                if (!settled())
                    return;
                QObject::disconnect(*conn);
                delete conn;
                QTimer::singleShot(0, win, grab);   // grabbing inside frameSwapped would re-enter the render loop
            });
            win->update();
        });
        QTimer::singleShot(delay * 3, win, [win, grab] {
            qWarning("loom: shot taken at 3 x --delay: hook still pending or a popup still fading");
            grab();
        });
    }
    return app.exec();
}
