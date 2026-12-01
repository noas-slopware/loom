// loomd: headless Roon backend daemon for Loom frontends (DMS, Kirigami, GTK4, CLI).
#include "DaemonServer.h"
#include "IpcProtocol.h"
#include "LiveSource.h"
#include "MprisService.h"
#include "RaatEndpointManager.h"
#include "RoonController.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <csignal>
#include <cstdio>

using namespace loom;

namespace {

void migrateFromDuxRoon()
{
    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                         + QStringLiteral("/noa.codes");
    const QString oldCfg = cfgDir + QStringLiteral("/DuxRoon.conf");
    const QString newCfg = cfgDir + QStringLiteral("/Loom.conf");
    if (QFile::exists(oldCfg) && !QFile::exists(newCfg)) {
        QDir().mkpath(cfgDir);
        QFile::copy(oldCfg, newCfg);
    }

    // The extension link keeps pairing.json in StateLocation (~/.local/state/<app>), so DuxRoon's
    // lives in ~/.local/state/DuxRoon and Loom's in ~/.local/state/Loom.
    const QString stateBase = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation);
    const QString oldPairing = stateBase + QStringLiteral("/DuxRoon/pairing.json");
    const QString newStateDir = stateBase + QStringLiteral("/Loom");
    const QString newPairing = newStateDir + QStringLiteral("/pairing.json");
    if (QFile::exists(oldPairing) && !QFile::exists(newPairing)) {
        QDir().mkpath(newStateDir);
        QFile::copy(oldPairing, newPairing);
    }
}

void handleSignal(int)
{
    QCoreApplication::quit();
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Loom"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("noa.codes"));
    QCoreApplication::setApplicationVersion(QStringLiteral(LOOM_VERSION));
    migrateFromDuxRoon();

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Loom headless Roon backend daemon."));
    p.addHelpOption();
    p.addVersionOption();
    p.addOption({QStringLiteral("socket"), QStringLiteral("IPC socket name (default: codes.noa.Loomd-<uid>)."), QStringLiteral("name")});
    p.addOption({QStringLiteral("dry-run"), QStringLiteral("Read-only mode: log mutating Core calls instead of sending them.")});
    p.addOption({QStringLiteral("quit"), QStringLiteral("Stop a running loomd instance.")});
    p.process(app);

    if (p.isSet(QStringLiteral("dry-run"))) {
        qputenv("LOOM_DRY_RUN", "1");
        qputenv("LOOM_NO_PUBLIC", "1");
    }

    const QString sockName = p.isSet(QStringLiteral("socket")) ? ipc::socketPath(p.value(QStringLiteral("socket")))
                                                               : ipc::daemonSocketName();

    // Single instance per socket. The lock closes the race where several frontends spawn loomd at
    // once (each probe fails, each would take the socket over and they'd fight over the Roon
    // extension identity); the probe handles --quit and an instance that predates the lock.
    QLockFile instanceLock(sockName + QStringLiteral(".lock"));
    instanceLock.setStaleLockTime(0);
    const bool haveLock = instanceLock.tryLock(0);
    {
        QLocalSocket probe;
        probe.connectToServer(sockName);
        if (probe.waitForConnected(300)) {
            if (p.isSet(QStringLiteral("quit"))) {
                probe.write(ipc::encodeMessage(QJsonObject{{QStringLiteral("cmd"), QStringLiteral("quit")}}));
                probe.waitForBytesWritten(300);
            }
            return 0;
        }
        if (p.isSet(QStringLiteral("quit")) || !haveLock)
            return 0;
    }

    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    RoonController controller(nullptr);
    LiveSource live(&controller);
    RaatEndpointManager raat(&controller);
    MprisService mpris(&controller);
    DaemonServer server(&controller);

    if (!server.listen(sockName)) {
        std::fprintf(stderr, "loomd: failed to listen on %s\n", qPrintable(sockName));
        return 1;
    }

    QObject::connect(&server, &DaemonServer::quitRequested, &app, &QCoreApplication::quit);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &live, [&live, &raat] {
        raat.stop();
        live.shutdown();
    });

    raat.startIfEnabled();
    live.start();
    return app.exec();
}
