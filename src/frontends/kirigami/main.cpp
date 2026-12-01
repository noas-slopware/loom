// loom-kirigami: unified adaptive Kirigami frontend for KDE Plasma and Plasma Mobile.
// Connects to loomd over IPC v1; uses Roon lyrics only (no DMS lyrics engine).
// Respects the user's Plasma QStyle (Breeze, Materia, WhiteSur, Kvantum, etc.).
#include "IpcProtocol.h"
#include "RemoteSource.h"
#include "RoonController.h"

#include <QCommandLineParser>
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
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QQmlApplicationEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickStyle>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QTouchEvent>
#ifdef LOOM_TEST_INPUT
#include <qpa/qwindowsysteminterface.h>
#endif
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <memory>

using namespace loom;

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
            cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/art-v2"));
            cache->setMaximumCacheSize(512ll * 1024 * 1024);
            nam->setCache(cache);
        }
        return nam;
    }
};

} // namespace

int main(int argc, char **argv)
{
    // Respect QT_QUICK_CONTROLS_STYLE if the user/desktop set one; otherwise default to
    // org.kde.desktop (Breeze / Materia / WhiteSur / Kvantum QStyle) with Breeze fallback.
    // Breeze icons as the fallback theme off Plasma (KDE convention for Kirigami apps).
    KIconTheme::initTheme();
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));

    // qqc2-desktop-style draws through QStyle, which needs a QApplication.
    QApplication app(argc, argv);
    // Names first: KColorSchemeManager reads the saved scheme from <applicationName>rc (Loomrc).
    QGuiApplication::setApplicationName(QStringLiteral("Loom"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("noa.codes"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Loom"));
    QGuiApplication::setDesktopFileName(QStringLiteral("codes.noa.LoomKirigami"));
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
    p.addOption({QStringLiteral("dry-run"), QStringLiteral("Pass --dry-run when spawning loomd.")});
    p.addOption({QStringLiteral("screenshot"), QStringLiteral("Render <page>:<png> and quit."), QStringLiteral("page:png")});
    p.addOption({QStringLiteral("size"), QStringLiteral("Window size WxH for screenshots."), QStringLiteral("WxH"), QStringLiteral("1280x800")});
    p.addOption({QStringLiteral("delay"), QStringLiteral("Milliseconds to wait before screenshot."), QStringLiteral("ms"), QStringLiteral("1000")});
    p.addOption({QStringLiteral("scroll"), QStringLiteral("Vertical scroll offset in px before screenshot."), QStringLiteral("px"), QStringLiteral("0")});
    p.addOption({QStringLiteral("tap"),
                 QStringLiteral("Synthetic input before the screenshot: x,y,delayMs,kind (l = left click, r = right click, t = touch long press, "
                                "s = short touch tap). Repeatable."),
                 QStringLiteral("x,y,ms,kind")});
    p.addOption({QStringLiteral("key"), QStringLiteral("Optional album/artist/work key for screenshot."), QStringLiteral("key"), QString()});
    p.process(app);

    RoonController controller(nullptr);
    std::unique_ptr<RemoteSource> remote;

    if (p.isSet(QStringLiteral("mock"))) {
        controller.loadMock();
    } else {
        remote = std::make_unique<RemoteSource>(&controller, QStringLiteral("loom-kirigami"));
        if (p.isSet(QStringLiteral("socket")))
            remote->setSocketName(p.value(QStringLiteral("socket")));
        if (p.isSet(QStringLiteral("dry-run")))
            remote->setSpawnArgs({QStringLiteral("--dry-run")});
        remote->start();
    }

    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(new ArtNamFactory);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    engine.loadFromModule("LoomKirigami", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (remote && win) {
        QObject::connect(remote.get(), &RemoteSource::openRequested, &app, [win](const QVariantMap &req) {
            QMetaObject::invokeMethod(win, "openDeepLink", Q_ARG(QVariant, req));
            win->show();
            win->raise();
            win->requestActivate();
        });
    }

    if (p.isSet(QStringLiteral("screenshot")) && win) {
        const QStringList parts = p.value(QStringLiteral("screenshot")).split(QLatin1Char(':'));
        const QStringList wh = p.value(QStringLiteral("size")).split(QLatin1Char('x'));
        win->resize(wh.value(0).toInt(), wh.value(1).toInt());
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
            QTimer::singleShot(f.value(2).toInt(), win, [win, pos, kind] {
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
                auto point = [win, pos](QEventPoint::State st) {
                    QWindowSystemInterface::TouchPoint tp;
                    tp.id = 1;
                    tp.state = st;
                    tp.area = QRectF(win->mapToGlobal(pos) - QPointF(3, 3), QSizeF(6, 6));
                    tp.normalPosition = QPointF(pos.x() / win->width(), pos.y() / win->height());
                    tp.pressure = st == QEventPoint::State::Released ? 0 : 1;
                    return tp;
                };
                QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(win, touch, {point(QEventPoint::State::Pressed)});
                const int holdMs = kind == QLatin1String("t") ? 800 : 60;
                QTimer::singleShot(holdMs, win, [win, point] {
                    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(win, touch, {point(QEventPoint::State::Released)});
                });
#else
                qWarning() << "--tap kind t/s needs -DLOOM_KIRIGAMI_TEST_INPUT=ON";
#endif
            });
        }
        QTimer::singleShot(delayMs, win, [win, out = parts.value(1)] {
            const QImage img = win->grabWindow();
            QCoreApplication::exit(img.save(out) ? 0 : 2);
        });
    }

    return app.exec();
}
