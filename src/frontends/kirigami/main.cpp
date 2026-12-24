// loom-kirigami: unified adaptive Kirigami frontend for KDE Plasma and Plasma Mobile.
// Connects to loomd over IPC v1; uses Roon lyrics only (no DMS lyrics engine).
// Respects the user's Plasma QStyle (Breeze, Materia, WhiteSur, Kvantum, etc.).
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <unistd.h>
#include "base/TestIsolation.h"
#include "ClientPrefs.h"
#include "IpcProtocol.h"
#include "RemoteSource.h"
#include "RoonController.h"
#include "UrlGuard.h"

#include <QCommandLineParser>
#include <QDesktopServices>
#include <QDir>
#include <QFont>
#include <KColorSchemeManager>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KIconTheme>
#ifdef LOOM_HAS_KSTYLEMANAGER
#include <KStyleManager>
#endif
#include <QApplication>
#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QKeyEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QKeySequence>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QQmlApplicationEngine>
#ifdef LOOM_HAS_KI18NQML
#include <KLocalizedQmlContext>
#endif
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickStyle>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTouchEvent>
#ifdef LOOM_TEST_INPUT
#include <qpa/qwindowsysteminterface.h>
#endif
#include <QStandardPaths>
#include <QQmlProperty>
#include <QQmlExpression>
#include <QQmlContext>
#ifdef LOOM_PERF
#include <QElapsedTimer>
#include <QQuickItem>
#include <QQuickPaintedItem>
#include <ctime>
#include <QMap>
#include <QQmlDebuggingEnabler>
#include <QRegularExpression>
#include <QMutex>
#include <QSet>
#include <functional>
#endif
#include <QThread>
#include <QTimer>
#include <memory>
#include <unistd.h>
#include "CacheLocation.h"

// QtGui's own hook for synthetic keys (what QTest uses): runs ShortcutOverride and the shortcut map like a real key.
Q_GUI_EXPORT bool qt_sendShortcutOverrideEvent(QObject *o, ulong timestamp, int k, Qt::KeyboardModifiers mods, const QString &text = QString(),
                                               bool autorep = false, ushort count = 1);

using namespace loom;

#ifdef LOOM_PERF
extern Q_CORE_EXPORT quintptr qtHookData[];
#endif

namespace {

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
            cache->setCacheDirectory(loom::cacheLocation() + QStringLiteral("/art-v2"));
            cache->setMaximumCacheSize(512ll * 1024 * 1024);
            nam->setCache(cache);
        }
        return nam;
    }
};

#ifdef LOOM_PERF
// Phone profiling (cmake -DLOOM_KIRIGAMI_PERF=ON; --perf page[,scrollpx]): opens the page, then scrolls it at a fixed
// speed and prints what it cost: page creation time, item counts, process CPU time while idle and while scrolling,
// frames. Meant to be read next to QSG_RENDER_TIMING=1 output.
double cpuMs()
{
    timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
QMap<QString, int> g_hist;
// Every live QObject (QHooks AddQObject / RemoveQObject), so the idle check can find the animation that never ends:
// the ones with a "running" property are not all reachable by walking the item tree.
QSet<QObject *> g_live;
QMutex g_liveLock;
void hookAdd(QObject *o) { QMutexLocker l(&g_liveLock); g_live.insert(o); }
void hookRemove(QObject *o) { QMutexLocker l(&g_liveLock); g_live.remove(o); }
void countItems(QQuickItem *it, int &all, int &visible, int &painted, int &text)
{
    all++;
    {
        QString n = QString::fromLatin1(it->metaObject()->className());
        n.remove(QRegularExpression(QStringLiteral("_QMLTYPE_\\d+.*$")));
        n.remove(QRegularExpression(QStringLiteral("_QML_\\d+.*$")));
        g_hist[n]++;
    }
    if (it->isVisible() && it->opacity() > 0)
        visible++;
    if (it->inherits("QQuickPaintedItem"))
        painted++;
    if (it->inherits("QQuickText"))
        text++;
    for (QQuickItem *c : it->childItems())
        countItems(c, all, visible, painted, text);
}
void runPerf(QQuickWindow *win, const QString &spec)
{
    const QStringList f = spec.split(QLatin1Char(','));
    const QString page = f.value(0);
    const double scrollTo = f.value(1).isEmpty() ? 6000 : f.value(1).toDouble();
    auto *st = new QElapsedTimer;
    struct State { double cpu0 = 0; double cpuIdle = 0; int frames = 0; double y = 0; qint64 last = 0; double maxGap = 0; double create = 0; } *s = new State;
    // "pre>page": open another page first (so "home" can be measured as a page being created).
    const QString pre = page.contains(QLatin1Char('>')) ? page.section(QLatin1Char('>'), 0, 0) : QString();
    const QString target = page.contains(QLatin1Char('>')) ? page.section(QLatin1Char('>'), 1) : page;
    if (!pre.isEmpty())
        QTimer::singleShot(2500, win, [=] { QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, pre), Q_ARG(QVariant, QString())); });
    QTimer::singleShot(pre.isEmpty() ? 3500 : 4500, win, [=] {
        const QString page = target;
        const double cpuA = cpuMs();
        st->start();
        if (page.contains(QLatin1Char('/'))) { // "settings/general": a page with args {section}
            QVariantMap args;
            args.insert(QStringLiteral("section"), page.section(QLatin1Char('/'), 1));
            QMetaObject::invokeMethod(win, "go", Q_ARG(QVariant, page.section(QLatin1Char('/'), 0, 0)), Q_ARG(QVariant, args));
        } else
            QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page), Q_ARG(QVariant, QString()));
        s->create = st->nsecsElapsed() / 1e6;
        const double createCpu = cpuMs() - cpuA;
        QTimer::singleShot(2500, win, [=] {
            int all = 0, vis = 0, painted = 0, text = 0;
            countItems(win->contentItem(), all, vis, painted, text);
            if (qEnvironmentVariableIsSet("LOOM_PERF_OBJ")) {
                QMap<QString, int> o;
                const auto all = win->findChildren<QObject *>();
                for (QObject *ob : all)
                    o[QString::fromLatin1(ob->metaObject()->className()).remove(QRegularExpression(QStringLiteral("_QMLTYPE_\\d+.*$")))]++;
                QList<QPair<int, QString>> v;
                for (auto it = o.cbegin(); it != o.cend(); ++it)
                    v.append({it.value(), it.key()});
                std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.first > b.first; });
                for (int i = 0; i < qMin<qsizetype>(400, v.size()); i++)
                    fprintf(stderr, "OBJ %5d %s\n", v[i].first, qPrintable(v[i].second));
            }
            if (qEnvironmentVariableIsSet("LOOM_PERF_RUNNING")) {
                // Everything that says it is running (animations, timers, busy indicators), with where it lives.
                QList<QObject *> objs;
                {
                    QMutexLocker l(&g_liveLock);
                    objs = g_live.values();
                }
                for (QObject *ob : std::as_const(objs)) {
                    const int pi = ob->metaObject()->indexOfProperty("running");
                    if (pi < 0 || !ob->metaObject()->property(pi).read(ob).toBool())
                        continue;
                    QString chain;
                    for (QObject *p = ob; p && chain.size() < 500; p = p->parent())
                        chain += QString::fromLatin1(p->metaObject()->className()).remove(QRegularExpression(QStringLiteral("_QMLTYPE_\\d+.*$"))) + QStringLiteral(" < ");
                    const QQuickItem *qi = qobject_cast<QQuickItem *>(ob);
                    fprintf(stderr, "RUNNING %s visible=%d : %s\n", qPrintable(QString::fromLatin1(ob->metaObject()->className())), qi ? qi->isVisible() : -1, qPrintable(chain));
                }
            }
            if (qEnvironmentVariableIsSet("LOOM_PERF_HIST")) {
                QList<QPair<int, QString>> v;
                for (auto it = g_hist.cbegin(); it != g_hist.cend(); ++it)
                    v.append({it.value(), it.key()});
                std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.first > b.first; });
                for (int i = 0; i < qMin<qsizetype>(25, v.size()); i++)
                    fprintf(stderr, "HIST %5d %s\n", v[i].first, qPrintable(v[i].second));
            }
            if (qEnvironmentVariableIsSet("LOOM_PERF_SHOT"))
                win->grabWindow().save(qEnvironmentVariable("LOOM_PERF_SHOT"));
            const double ch = QQmlProperty(win, QStringLiteral("pageStack.currentItem.flickable.contentHeight")).read().toDouble();
            const double cpuB = cpuMs();
            // 1.5 s with nothing moving: what the page costs just sitting there.
            QTimer::singleShot(1500, win, [=] {
                const double idleCpu = cpuMs() - cpuB;
                s->cpu0 = cpuMs();
                st->restart();
                s->last = 0;
                auto *conn = new QMetaObject::Connection;
                *conn = QObject::connect(win, &QQuickWindow::frameSwapped, win, [=] {
                    const double ms = st->nsecsElapsed() / 1e6;
                    if (s->last > 0)
                        s->maxGap = qMax(s->maxGap, ms - s->last);
                    s->last = ms;
                    s->frames++;
                    s->y = ms * 2.5; // 2500 px/s
                    const double limit = qMin(scrollTo, qMax(0.0, ch - win->height()));
                    QMetaObject::invokeMethod(win, "scrollPage", Q_ARG(QVariant, qMin(s->y, limit)));
                    if (ms > 3000) {
                        QObject::disconnect(*conn);
                        const double cpu = cpuMs() - s->cpu0;
                        fprintf(stderr, "PERF page=%s create=%.0fms createCpu=%.0fms items=%d visible=%d painted=%d text=%d contentHeight=%.0f idleCpu1.5s=%.0fms scrollCpu3s=%.0fms frames=%d maxGap=%.0fms\n",
                                qPrintable(page), s->create, createCpu, all, vis, painted, text, ch, idleCpu, cpu, s->frames, s->maxGap);
                        QCoreApplication::exit(0);
                    }
                    win->update();
                });
                win->update();
            });
        });
    });
}
#endif

} // namespace


int main(int argc, char **argv)
{
    loom::isolateTestRun(argc, argv);   // base/TestIsolation.h: test runs never touch the user's config, cache or data
#ifdef LOOM_PERF
    QQmlDebuggingEnabler::enableDebugging(true);   // qmlprofiler (-qmljsdebugger=...) works on a profiling build only
    if (qEnvironmentVariableIsSet("LOOM_PERF_RUNNING")) {
        qtHookData[3] = reinterpret_cast<quintptr>(&hookAdd);      // QHooks::AddQObject
        qtHookData[4] = reinterpret_cast<quintptr>(&hookRemove);   // QHooks::RemoveQObject
    }
#endif
    // Respect QT_QUICK_CONTROLS_STYLE if the user/desktop set one; otherwise default to
    // org.kde.desktop (Breeze / Materia / WhiteSur / Kvantum QStyle) with Breeze fallback.
    // Breeze icons as the fallback theme off Plasma (KDE convention for Kirigami apps).
    KIconTheme::initTheme();
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));

    // Loom ARC: the same app on arcd instead of loomd, with settings of its own (docs/arc-ipc.md, "Starting and stopping").
    const bool arcMode = loom::backend::arcRequested(argc, argv);
    const loom::backend::Kind kind = arcMode ? loom::backend::Kind::Arcd : loom::backend::Kind::Loomd;
    const QString appTitle = QString::fromLatin1(loom::backend::displayName(kind));

    // qqc2-desktop-style draws through QStyle, which needs a QApplication.
    QApplication app(argc, argv);
    // Names first: KColorSchemeManager reads the saved scheme from <applicationName>rc (Loomrc).
    QGuiApplication::setApplicationName(QString::fromLatin1(loom::backend::applicationName(kind)));
    QGuiApplication::setOrganizationDomain(QStringLiteral("noa.codes"));
    QGuiApplication::setApplicationDisplayName(appTitle);
    QGuiApplication::setDesktopFileName(arcMode ? QStringLiteral("codes.noa.LoomKirigami.Arc") : QStringLiteral("codes.noa.LoomKirigami"));
    QGuiApplication::setApplicationVersion(QStringLiteral(LOOM_VERSION));
    // Off Plasma: the user's configured widget style, else Breeze; and the KDE color scheme from kdeglobals.
#ifdef LOOM_HAS_KSTYLEMANAGER
    KStyleManager::initStyle();
#endif
    KColorSchemeManager::instance();
    // No platform theme at all (a bare compositor without QT_QPA_PLATFORMTHEME): Qt's generic
    // "Sans Serif 9". Use the KDE font from kdeglobals instead (Plasma's default, Noto Sans 10).
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME") && QApplication::font().family() == QLatin1String("Sans Serif")) {
        const KConfigGroup general(KSharedConfig::openConfig(QStringLiteral("kdeglobals")), QStringLiteral("General"));
        QApplication::setFont(general.readEntry("font", QFont(QStringLiteral("Noto Sans"), 10)));
    }
    app.setWindowIcon(QIcon(QStringLiteral(":/loom/icons/codes.noa.Loom.svg")));

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Loom for KDE Plasma and Plasma Mobile (Kirigami)."));
    p.addHelpOption();
    p.addVersionOption();
    p.addOption({QStringLiteral("mock"), QStringLiteral("Show mock data instead of connecting to loomd.")});
    p.addOption({QStringLiteral("socket"), QStringLiteral("Connect to a custom loomd socket name."), QStringLiteral("name")});
    p.addOption({QStringLiteral("arc"), QStringLiteral("Loom ARC: use arcd (your Core over ROON ARC, away from home too) instead of loomd.")});
    p.addOption({QStringLiteral("dry-run"), QStringLiteral("Pass --dry-run when spawning loomd.")});
    p.addOption({QStringLiteral("screenshot"), QStringLiteral("Render <page>:<png> and quit."), QStringLiteral("page:png")});
    p.addOption({QStringLiteral("page"),
                 QStringLiteral("Show <page> in the real window (no resize, no exit), then print \"loom-ready\" on stdout after --delay. For real-shell shots."),
                 QStringLiteral("page")});
    p.addOption({QStringLiteral("size"), QStringLiteral("Window size WxH for screenshots."), QStringLiteral("WxH"), QStringLiteral("1280x800")});
    p.addOption({QStringLiteral("delay"), QStringLiteral("Milliseconds to wait before screenshot."), QStringLiteral("ms"), QStringLiteral("1000")});
    p.addOption({QStringLiteral("scroll"), QStringLiteral("Vertical scroll offset in px before screenshot."), QStringLiteral("px"), QStringLiteral("0")});
    p.addOption({QStringLiteral("tap"),
                 QStringLiteral("Synthetic input before the screenshot: x,y,delayMs,kind (l = left click, r = right click, t = touch long press, "
                                "s = short touch tap). Repeatable."),
                 QStringLiteral("x,y,ms,kind")});
#ifdef LOOM_PERF
    p.addOption({QStringLiteral("perf"), QStringLiteral("Profile a page: <page>[,scrollTo]."), QStringLiteral("page")});
#endif
    p.addOption({QStringLiteral("key"), QStringLiteral("Optional album/artist/work key for screenshot."), QStringLiteral("key"), QString()});
    p.addOption({QStringLiteral("eval"),
                 QStringLiteral("Test hook for screenshot / page runs: evaluate a JS expression in the window's scope after ms and print "
                                "\"eval <ms>: <result>\" on stdout. Repeatable."),
                 QStringLiteral("ms;expr")});
    // The taskbar entries of codes.noa.LoomKirigami.desktop (Roon's hostlabel__taskbar_*): they talk to the running window.
    p.addOption({QStringLiteral("toggle-fullscreen"), QStringLiteral("Toggle fullscreen mode of the running window, then exit.")});
    p.addOption({QStringLiteral("quit"), QStringLiteral("Quit the running window, then exit.")});
    p.process(app);

    // One local channel per loomd socket name (and user), so a test run on its own socket never reaches another instance.
    const QString channelName = (arcMode ? QStringLiteral("loom-arc-kirigami-%1-%2") : QStringLiteral("loom-kirigami-%1-%2")).arg(QString::number(getuid()),
                                    p.isSet(QStringLiteral("socket")) ? p.value(QStringLiteral("socket")) : QStringLiteral("default"));
    if (p.isSet(QStringLiteral("quit")) || p.isSet(QStringLiteral("toggle-fullscreen"))) {
        QLocalSocket ch;
        ch.connectToServer(channelName);
        if (ch.waitForConnected(1000)) {
            ch.write(p.isSet(QStringLiteral("quit")) ? "quit\n" : "toggle-fullscreen\n");
            ch.waitForBytesWritten(1000);
        }
        return 0;
    }

    // Nothing leaves the sandbox: a screenshot, mock, dry or perf run never opens a URL or a file manager. Qt.openUrlExternally
    // goes through QDesktopServices, so one handler per scheme covers every call site; it only logs what would have opened.
    loom::UrlGuard urlGuard;
    if (p.isSet(QStringLiteral("screenshot")) || p.isSet(QStringLiteral("page")) || p.isSet(QStringLiteral("mock")) || p.isSet(QStringLiteral("dry-run"))
#ifdef LOOM_PERF
        || p.isSet(QStringLiteral("perf"))
#endif
    ) {
        for (const char *scheme : {"http", "https", "file", "mailto", "ftp", "tel", "sms"})
            QDesktopServices::setUrlHandler(QString::fromLatin1(scheme), &urlGuard, "blocked");
        loom::ClientPrefs::sandboxed = true;   // "Restart now" only quits
    } else if (!loom::base::appImageDir().empty()) {
        for (const char *scheme : {"http", "https", "file", "mailto", "ftp", "tel", "sms"})
            QDesktopServices::setUrlHandler(QString::fromLatin1(scheme), &urlGuard, "openOnHost");
    }

    RoonController controller(nullptr);
    controller.setArcMode(arcMode);
    std::unique_ptr<RemoteSource> remote;

    if (p.isSet(QStringLiteral("mock"))) {
        controller.loadMock();
    } else {
        remote = std::make_unique<RemoteSource>(&controller, QStringLiteral("loom-kirigami"));
        remote->setArcMode(arcMode);
        if (p.isSet(QStringLiteral("socket")))
            remote->setSocketName(p.value(QStringLiteral("socket")));
        if (p.isSet(QStringLiteral("dry-run"))) {
            if (arcMode)
                remote->setAutoSpawn(false);   // arcd has no dry run
            else
                remote->setSpawnArgs({QStringLiteral("--dry-run")});
        }
        remote->start();
    }

    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(new ArtNamFactory);
#ifdef LOOM_HAS_KI18NQML
    KLocalization::setupLocalizedContext(&engine);   // KI18n's context made up front (see CMakeLists.txt)
#endif
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.loadFromModule("LoomKirigami", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    // Saved client preferences (text size, hidden pointer) apply from the start, not when Settings first opens.
    engine.singletonInstance<QObject *>("LoomKirigami", "ClientPrefs");
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    // Roon's systray entry (hostlabel__pc_systray_*: "Show Roon", "Roon Server Settings", "Quit") with Loom's name. On
    // Plasma QSystemTrayIcon is a StatusNotifierItem (the KDE platform theme provides it); nothing when there is no tray
    // or for a screenshot / perf run.
    std::unique_ptr<QSystemTrayIcon> tray;
    std::unique_ptr<QMenu> trayMenu;
    if (win && !p.isSet(QStringLiteral("screenshot")) && QSystemTrayIcon::isSystemTrayAvailable()
#ifdef LOOM_PERF
        && !p.isSet(QStringLiteral("perf"))
#endif
    ) {
        trayMenu = std::make_unique<QMenu>();
        auto showWindow = [win] {
            win->show();
            win->raise();
            win->requestActivate();
        };
        QObject::connect(trayMenu->addAction(QIcon::fromTheme(QStringLiteral("window")), QStringLiteral("S&how %1").arg(appTitle)), &QAction::triggered, win, showWindow);
        QObject::connect(trayMenu->addAction(QIcon::fromTheme(QStringLiteral("configure")), arcMode ? QStringLiteral("&Settings") : QStringLiteral("Roon Server &Settings")),
                         &QAction::triggered, win, [win, showWindow, arcMode] {
                             showWindow();
                             const QVariantMap args = arcMode ? QVariantMap() : QVariantMap{{QStringLiteral("section"), QStringLiteral("server")}};
                             QMetaObject::invokeMethod(win, "go", Q_ARG(QVariant, QStringLiteral("settings")), Q_ARG(QVariant, args));
                         });
        trayMenu->addSeparator();
        QObject::connect(trayMenu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), QStringLiteral("&Quit")), &QAction::triggered, &app,
                         &QCoreApplication::quit);
        tray = std::make_unique<QSystemTrayIcon>(app.windowIcon());
        tray->setToolTip(appTitle);
        tray->setContextMenu(trayMenu.get());
        QObject::connect(tray.get(), &QSystemTrayIcon::activated, win, [showWindow](QSystemTrayIcon::ActivationReason r) {
            if (r == QSystemTrayIcon::Trigger)
                showWindow();
        });
        tray->show();
    }
    // The channel the taskbar entries use (a screenshot or perf run has no window to drive).
    std::unique_ptr<QLocalServer> channel;
    if (win && !p.isSet(QStringLiteral("screenshot"))
#ifdef LOOM_PERF
        && !p.isSet(QStringLiteral("perf"))
#endif
    ) {
        channel = std::make_unique<QLocalServer>();
        channel->setSocketOptions(QLocalServer::UserAccessOption);
        QLocalServer::removeServer(channelName);
        QLocalServer *server = channel.get();
        QObject::connect(server, &QLocalServer::newConnection, &app, [server, &app, win] {
            while (QLocalSocket *c = server->nextPendingConnection()) {
                QObject::connect(c, &QLocalSocket::readyRead, c, [c, &app, win] {
                    while (c->canReadLine()) {
                        const QByteArray cmd = c->readLine().trimmed();
                        if (cmd == "quit")
                            app.quit();
                        else if (cmd == "toggle-fullscreen")
                            QMetaObject::invokeMethod(win, "toggleFullScreen");
                    }
                });
                QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
            }
        });
        server->listen(channelName);
    }
    if (remote && win) {
        QObject::connect(&app, &QGuiApplication::applicationStateChanged, remote.get(), [r = remote.get()](Qt::ApplicationState s) {
            if (s == Qt::ApplicationActive)
                r->checkDaemon();
        });
        QObject::connect(remote.get(), &RemoteSource::openRequested, &app, [win](const QVariantMap &req) {
            QMetaObject::invokeMethod(win, "openDeepLink", Q_ARG(QVariant, req));
            win->show();
            win->raise();
            win->requestActivate();
        });
    }

#ifdef LOOM_PERF
    if (p.isSet(QStringLiteral("perf")) && win) {
        const QStringList wh = p.value(QStringLiteral("size")).split(QLatin1Char('x'));
        win->resize(wh.value(0).toInt(), wh.value(1).toInt());
        runPerf(win, p.value(QStringLiteral("perf")));
    }
#endif
    const bool stay = p.isSet(QStringLiteral("page"));   // real shell: show the page, keep running
    if ((p.isSet(QStringLiteral("screenshot")) || stay) && win) {
        const QStringList parts = (stay ? p.value(QStringLiteral("page")) : p.value(QStringLiteral("screenshot"))).split(QLatin1Char(':'));
        const QStringList wh = p.value(QStringLiteral("size")).split(QLatin1Char('x'));
        if (!stay)
            win->resize(wh.value(0).toInt(), wh.value(1).toInt());
        else if (qEnvironmentVariableIntValue("LOOM_TEST_MAXIMIZED") == 1)
            win->showMaximized();   // a real-shell shot of a maximized window (1920x1080 desktops)
        const int delayMs = p.value(QStringLiteral("delay")).toInt();
        const int scrollPx = p.value(QStringLiteral("scroll")).toInt();
        const QString itemKey = p.value(QStringLiteral("key"));
        QTimer::singleShot(p.isSet(QStringLiteral("mock")) ? 100 : delayMs / 2, win,
                           [win, page = parts.value(0), itemKey] {
                               QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page), Q_ARG(QVariant, itemKey));
                           });
        if (scrollPx > 0) {
            QTimer::singleShot(qMax(100, delayMs - 500), win,
                               [win, scrollPx] { QMetaObject::invokeMethod(win, "scrollPage", Q_ARG(QVariant, scrollPx)); });
        }
        // Synthetic pointer input for checking right click and long press without a display server's help.
        for (const QString &spec : p.values(QStringLiteral("tap"))) {
            const QStringList f = spec.split(QLatin1Char(','));
            if (f.size() < 4)
                continue;
            const QPointF pos(f.value(0).toDouble(), f.value(1).toDouble());
            const QString kind = f.value(3);
            // "x,y,ms,d,dx,dy": a left-button drag from (x,y) by (dx,dy) in ten moves (drag handles); "x,y,ms,k,Key":
            // one key press (QKeySequence text, e.g. Escape).
            const QPointF delta(f.value(4).toDouble(), f.value(5).toDouble());
            const QString keyName = f.value(4);
            QTimer::singleShot(f.value(2).toInt(), Qt::PreciseTimer, win, [win, pos, kind, delta, keyName] {
                if (kind == QLatin1String("d")) {
                    auto ev = [win](QEvent::Type t, QPointF at, Qt::MouseButton b, Qt::MouseButtons bs) {
                        QMouseEvent e(t, at, at, win->mapToGlobal(at), b, bs, Qt::NoModifier);
                        QCoreApplication::sendEvent(win, &e);
                    };
                    ev(QEvent::MouseMove, pos, Qt::NoButton, Qt::NoButton);
                    ev(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton);
                    for (int i = 1; i <= 10; ++i)
                        ev(QEvent::MouseMove, pos + delta * (i / 10.0), Qt::NoButton, Qt::LeftButton);
                    ev(QEvent::MouseButtonRelease, pos + delta, Qt::LeftButton, Qt::NoButton);
                    return;
                }
                if (kind == QLatin1String("k")) {
                    const QKeySequence seq(keyName);
                    if (seq.isEmpty())
                        return;
                    const QKeyCombination kc = seq[0];
                    // The way a real key press goes: the shortcut map first (a focused text field may claim the key with its
                    // ShortcutOverride), then the key events.
                    if (qt_sendShortcutOverrideEvent(win, 0, kc.key(), kc.keyboardModifiers()))
                        return;
                    QKeyEvent press(QEvent::KeyPress, kc.key(), kc.keyboardModifiers());
                    QCoreApplication::sendEvent(win, &press);
                    QKeyEvent rel(QEvent::KeyRelease, kc.key(), kc.keyboardModifiers());
                    QCoreApplication::sendEvent(win, &rel);
                    return;
                }
                if (kind == QLatin1String("l") || kind == QLatin1String("r")) {
                    const Qt::MouseButton b = kind == QLatin1String("r") ? Qt::RightButton : Qt::LeftButton;
                    QMouseEvent mv(QEvent::MouseMove, pos, pos, win->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(win, &mv);
                    QMouseEvent press(QEvent::MouseButtonPress, pos, pos, win->mapToGlobal(pos), b, b, Qt::NoModifier);
                    QCoreApplication::sendEvent(win, &press);
                    QMouseEvent rel(QEvent::MouseButtonRelease, pos, pos, win->mapToGlobal(pos), b, Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(win, &rel);
                    return;
                }
#ifdef LOOM_TEST_INPUT
                // Through QPA, the way a real touch screen reports: press now, release after the hold.
                static QPointingDevice *touch = [] {
                    auto *d = new QPointingDevice(QStringLiteral("synthetic touch"), 1, QInputDevice::DeviceType::TouchScreen,
                                                  QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 5, 0);
                    QWindowSystemInterface::registerInputDevice(d);
                    return d;
                }();
                auto point = [win](QEventPoint::State st, QPointF pos) {
                    QWindowSystemInterface::TouchPoint tp;
                    tp.id = 1;
                    tp.state = st;
                    tp.area = QRectF(win->mapToGlobal(pos) - QPointF(3, 3), QSizeF(6, 6));
                    tp.normalPosition = QPointF(pos.x() / win->width(), pos.y() / win->height());
                    tp.pressure = st == QEventPoint::State::Released ? 0 : 1;
                    return tp;
                };
                QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(win, touch, {point(QEventPoint::State::Pressed, pos)});
                // "x,y,ms,w,dx,dy": a finger's swipe from (x,y) by (dx,dy), ten moves a frame apart.
                if (kind == QLatin1String("w")) {
                    for (int i = 1; i <= 11; ++i) {
                        QTimer::singleShot(16 * i, win, [win, point, i, at = pos + delta * (qMin(i, 10) / 10.0)] {
                            QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
                                win, touch, {point(i > 10 ? QEventPoint::State::Released : QEventPoint::State::Updated, at)});
                        });
                    }
                    return;
                }
                const int holdMs = kind == QLatin1String("t") ? 1000 : 60;
                QTimer::singleShot(holdMs, win, [win, point, pos] {
                    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(win, touch, {point(QEventPoint::State::Released, pos)});
                });
#else
                qWarning() << "--tap kind t/s/w needs -DLOOM_KIRIGAMI_TEST_INPUT=ON";
#endif
            });
        }
        // Probes and scripted steps (test runs only): the expression runs with the window as its scope (root's ids and functions).
        for (const QString &spec : p.values(QStringLiteral("eval"))) {
            const int sep = spec.indexOf(QLatin1Char(';'));
            if (sep < 0)
                continue;
            const int at = spec.left(sep).toInt();
            const QString expr = spec.mid(sep + 1);
            QTimer::singleShot(at, Qt::PreciseTimer, win, [win, at, expr] {   // precise: steps keep their order
                QQmlExpression e(qmlContext(win), win, expr);
                const QVariant v = e.evaluate();
                const QString out = e.hasError() ? QStringLiteral("ERROR ") + e.error().toString()
                                                 : (v.canConvert<QJSValue>() ? v.value<QJSValue>().toString() : v.toString());
                std::printf("eval %d: %s\n", at, qPrintable(out));
                std::fflush(stdout);
            });
        }
        if (stay) {
            QTimer::singleShot(delayMs, win, [] { std::puts("loom-ready"); std::fflush(stdout); });
            return app.exec();
        }
        QTimer::singleShot(delayMs, win, [win, out = parts.value(1)] {
            const QImage img = win->grabWindow();
            QCoreApplication::exit(img.save(out) ? 0 : 2);
        });
    }

    return app.exec();
}
