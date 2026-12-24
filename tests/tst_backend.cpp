// Which daemon a Qt frontend accepts and what it learns from the hello (docs/arc-ipc.md): RemoteSource against a socket
// that answers as loomd, as arcd, or as the wrong one of the two.
#include "RemoteSource.h"
#include "RoonController.h"

#include "base/ApiLevel.h"
#include "base/Backend.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace loom;

namespace {
struct FakeDaemon {
    QTemporaryDir dir;
    QLocalServer server;
    QLocalSocket *peer = nullptr;
    QList<QJsonObject> got;

    FakeDaemon()
    {
        server.listen(path());
        QObject::connect(&server, &QLocalServer::newConnection, &server, [this] {
            peer = server.nextPendingConnection();
            QObject::connect(peer, &QLocalSocket::readyRead, &server, [this] {
                while (peer->canReadLine())
                    got.append(QJsonDocument::fromJson(peer->readLine()).object());
            });
        });
    }
    QString path() const { return dir.filePath(QStringLiteral("d.sock")); }
    void send(const QJsonObject &o) { peer->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'); }
    void hello(const QJsonObject &extra = {})
    {
        QJsonObject o{{"event", "hello"}, {"version", "1"}, {"protocol", 1}, {"apiLevel", loom::kApiLevel}};
        for (auto it = extra.begin(); it != extra.end(); ++it)
            o.insert(it.key(), it.value());
        send(o);
    }
    QStringList methods() const
    {
        QStringList out;
        for (const QJsonObject &o : got)
            out << (o.contains("method") ? o.value("method").toString() : o.value("cmd").toString());
        return out;
    }
};

struct App {
    RoonController roon{nullptr};
    RemoteSource remote{&roon, QStringLiteral("test")};
    App(const FakeDaemon &d, bool arc)
    {
        remote.setAutoSpawn(false);
        remote.setArcMode(arc);
        remote.setSocketName(d.path());
        remote.start();
    }
};

const QJsonObject kArcHello{{"backend", "arc"}, {"features", QJsonArray{"arcAccount", "arcMuse"}}};
} // namespace

class TstBackend : public QObject {
    Q_OBJECT
    QTemporaryDir m_config;
private slots:
    void initTestCase() { qputenv("XDG_CONFIG_HOME", m_config.path().toUtf8()); }   // no settings of the user's

    void loomdHasEverythingOfItsOwn()
    {
        FakeDaemon d;
        App a(d, false);
        QVERIFY(!a.roon.arcMode() && a.roon.features().value("zones").toBool() && !a.roon.features().value("arcMuse").toBool());
        QTRY_COMPARE(d.methods(), QStringList{"hello"});
        QSignalSpy up(&a.remote, &RemoteSource::connected);
        QSignalSpy changed(&a.roon, &RoonController::featuresChanged);
        d.hello();
        QTRY_COMPARE(up.size(), 1);
        QCOMPARE(changed.size(), 0);   // what was assumed is what is there
        for (const char *f : backend::kLoomFeatures)
            QVERIFY2(a.roon.features().value(f).toBool(), f);
        for (const char *f : backend::kArcFeatures)
            QVERIFY2(!a.roon.features().value(f).toBool(), f);
        QVERIFY(a.roon.wrongDaemon().isEmpty() && a.roon.daemonOutdated().isEmpty());
    }

    void arcdHasWhatItLists()
    {
        FakeDaemon d;
        App a(d, true);
        QVERIFY(a.roon.arcMode() && !a.roon.features().value("zones").toBool() && a.roon.features().value("arcOutputs").toBool());
        QTRY_VERIFY(d.peer);
        d.hello(kArcHello);
        QTRY_VERIFY(!a.roon.features().value("arcOutputs").toBool());
        QVERIFY(a.roon.features().value("arcMuse").toBool() && !a.roon.features().value("zones").toBool());
        QVERIFY(a.roon.features().contains("playUndo"));
    }

    void theOtherDaemonIsLeftAlone_data()
    {
        QTest::addColumn<bool>("arc");
        QTest::newRow("loomd in ARC mode") << true;
        QTest::newRow("arcd in the normal mode") << false;
    }
    void theOtherDaemonIsLeftAlone()
    {
        QFETCH(bool, arc);
        FakeDaemon d;
        App a(d, arc);
        QSignalSpy up(&a.remote, &RemoteSource::connected);
        a.roon.loadHome();
        a.roon.setComposerCredits(QStringLiteral("x"));
        QTRY_VERIFY(d.peer);
        QSignalSpy gone(d.peer, &QLocalSocket::disconnected);
        d.hello(arc ? QJsonObject() : kArcHello);
        d.send({{"event", "snapshot"}, {"props", QJsonObject{{"coreName", "not mine"}}}});
        QTRY_COMPARE(gone.size(), 1);
        QCOMPARE(d.methods(), QStringList{"hello"});   // nothing the app asked for got there
        QVERIFY(!a.roon.wrongDaemon().isEmpty() && a.roon.coreName() != QLatin1String("not mine"));
        QCOMPARE(up.size(), 0);
        d.peer = nullptr;
        QTest::qWait(1300);
        QVERIFY(!d.peer);   // and it isn't tried again every second
    }

    void whatWasAskedBeforeTheHelloGoesOutAfterIt()
    {
        FakeDaemon d;
        App a(d, false);
        a.roon.loadHome();
        a.roon.reconnect();
        QTRY_COMPARE(d.methods(), QStringList{"hello"});
        d.hello();
        QTRY_COMPARE(d.methods(), (QStringList{"hello", "loadHome", "reconnect"}));
    }

    void requestsGetTheirAnswer()
    {
        FakeDaemon d;
        App a(d, true);
        QTRY_VERIFY(d.peer);
        d.hello(kArcHello);
        QSignalSpy replied(&a.roon, &RoonController::replied);
        const int one = a.roon.request("arc:opra", {{"query", "x"}}), two = a.roon.request("arc:login"), three = a.roon.request("arc:sync");
        QVERIFY(one != two && two != three);
        QTRY_COMPARE(d.got.size(), 4);
        QCOMPARE(d.got.at(1).value("id").toInt(), one);
        QCOMPARE(d.got.at(1).value("args").toObject().value("query").toString(), QString("x"));
        d.send({{"event", "result"}, {"id", two}, {"method", "arc:login"}, {"ok", false}, {"error", "no"}});
        d.send({{"event", "result"}, {"id", one}, {"method", "arc:opra"}, {"ok", true}, {"result", QJsonObject{{"n", 3}}}});
        d.send({{"event", "result"}, {"id", 999}, {"ok", true}, {"result", 1}});
        QTRY_COMPARE(replied.size(), 2);
        QCOMPARE(replied.at(0).mid(0, 2), (QVariantList{two, false}));
        QCOMPARE(replied.at(0).at(2).value<QVariant>().toString(), QString("no"));
        QCOMPARE(replied.at(1).at(2).value<QVariant>().toMap().value("n").toInt(), 3);
        d.peer->disconnectFromServer();
        QTRY_COMPARE(replied.size(), 3);   // nobody waits for an answer that can't come
        QCOMPARE(replied.at(2).mid(0, 2), (QVariantList{three, false}));
        QVERIFY(replied.at(2).at(2).value<QVariant>().toString().contains("arcd"));
        a.remote.stop();
        a.roon.request("arc:sync");
        QTRY_COMPARE(replied.size(), 4);
    }

    void arcPropsAndDownloads()
    {
        FakeDaemon d;
        App a(d, true);
        QTRY_VERIFY(d.peer);
        d.hello(kArcHello);
        QSignalSpy changed(&a.roon, &RoonController::arcChanged);
        const QJsonObject row{{"id", "a"}, {"title", "T"}, {"progress", 0.5}};
        d.send({{"event", "snapshot"}, {"props", QJsonObject{{"arc:session", QJsonObject{{"state", "ready"}}}, {"coreName", "Core"}}},
                {"models", QJsonObject{{"arc:downloads", QJsonObject{{"total", 1}, {"loading", false}, {"rows", QJsonArray{row}}}}}}});
        QTRY_COMPARE(a.roon.coreName(), QString("Core"));
        QCOMPARE(a.roon.arc().value("session").toMap().value("state").toString(), QString("ready"));
        QCOMPARE(a.roon.arcDownloads()->rowCount(), 1);
        QCOMPARE(a.roon.arcDownloads()->get(0).value("title").toString(), QString("T"));
        QCOMPARE(changed.size(), 1);
        d.send({{"event", "props"}, {"changes", QJsonObject{{"arc:session", QJsonObject{{"state", "ready"}}}, {"coreName", "Core 2"}}}});
        QTRY_COMPARE(a.roon.coreName(), QString("Core 2"));
        QCOMPARE(changed.size(), 1);   // the same value again is no change
    }

    // The package is upgraded while the window stays open: the old arcd is still running, and the settings of the new one
    // go nowhere. Coming back to the window replaces it, but not while it plays.
    void aDaemonUpgradedUnderAnOpenWindow()
    {
        QTemporaryDir dir;
        const QString arcd = dir.filePath("arcd"), sock = dir.filePath("arcd.sock"), started = dir.filePath("started");
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), arcd));
        QVERIFY(QDir(dir.path()).mkpath(".local/bin"));
        QFile installed(dir.filePath(".local/bin/arcd"));
        QVERIFY(installed.open(QIODevice::WriteOnly));
        installed.write("#!/bin/sh\necho \"$@\" >> '" + started.toUtf8() + "'\n");
        installed.close();
        installed.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray home = qgetenv("HOME");
        const auto restore = qScopeGuard([&] {
            qputenv("HOME", home);
            qunsetenv("ARC_DAEMON_SOCKET");
        });
        qputenv("HOME", dir.path().toUtf8());
        qputenv("ARC_DAEMON_SOCKET", sock.toUtf8());
        const auto starts = [&] {
            QFile f(started);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };

        QProcess old;
        old.start(arcd, {"--fake-daemon", sock});
        QTRY_VERIFY(QFile::exists(sock));
        RoonController roon(nullptr);
        RemoteSource remote(&roon, QStringLiteral("test"));
        remote.setArcMode(true);
        remote.start();
        const auto state = [&] { return roon.zones().isEmpty() ? QString() : roon.zones().first().toMap().value("state").toString(); };
        QTRY_COMPARE(state(), QString("playing"));
        remote.checkDaemon();
        QTest::qWait(200);
        QCOMPARE(starts(), QByteArray());   // it is the installed one

        QVERIFY(QFile::remove(arcd) && QFile::copy(QCoreApplication::applicationFilePath(), arcd));
        remote.checkDaemon();
        QTest::qWait(200);
        QCOMPARE(starts(), QByteArray());   // outdated, but it plays
        roon.loadHome();                    // the fake one pauses at any call
        QTRY_COMPARE(state(), QString("paused"));
        remote.checkDaemon();
        remote.checkDaemon();
        QTRY_COMPARE(starts(), QByteArray("--replace\n"));
        QTest::qWait(200);
        QCOMPARE(starts(), QByteArray("--replace\n"));   // once
        remote.stop();
        old.kill();
        old.waitForFinished();
    }

    void theCommandLine()
    {
        const auto arc = [](std::vector<const char *> v) { return backend::arcRequested(int(v.size()), const_cast<char *const *>(v.data())); };
        QVERIFY(arc({"loom", "--arc"}) && arc({"loom", "--mock", "--arc"}));
        QVERIFY(!arc({"loom"}) && !arc({"--arc"}) && !arc({"loom", "--", "--arc"}) && !arc({"loom", "--arcade"}));
        qputenv("ARC_DAEMON_SOCKET", " mine ");
        qunsetenv("LOOM_DAEMON_SOCKET");
        QCOMPARE(backend::defaultSocket(backend::Kind::Arcd), std::string("/tmp/mine"));
        QCOMPARE(backend::defaultSocket(backend::Kind::Loomd), "/tmp/codes.noa.Loomd-" + std::to_string(getuid()));
        qunsetenv("ARC_DAEMON_SOCKET");
        QCOMPARE(backend::defaultSocket(backend::Kind::Arcd), "/tmp/codes.noa.Arcd-" + std::to_string(getuid()));
    }
};

// An arcd of its own process, so that its program can be replaced: one zone, playing until the first call.
static int fakeDaemon(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QLocalServer server;
    if (!server.listen(QString::fromLocal8Bit(argv[2])))
        return 1;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&server] {
        QLocalSocket *c = server.nextPendingConnection();
        const auto send = [c](const QJsonObject &o) { c->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'); };
        const auto zones = [](const char *state) { return QJsonObject{{"zones", QJsonArray{QJsonObject{{"zone_id", "z"}, {"state", state}}}}}; };
        QObject::connect(c, &QLocalSocket::readyRead, c, [c, send, zones] {
            while (c->canReadLine()) {
                if (QJsonDocument::fromJson(c->readLine()).object().value("cmd") == "hello") {
                    send({{"event", "hello"}, {"version", "1"}, {"protocol", 1}, {"apiLevel", loom::kApiLevel}, {"backend", "arc"}, {"features", QJsonArray()}});
                    send({{"event", "snapshot"}, {"props", zones("playing")}});
                } else {
                    send({{"event", "props"}, {"changes", zones("paused")}});
                }
            }
        });
    });
    return app.exec();
}

int main(int argc, char **argv)
{
    if (argc == 3 && std::string_view(argv[1]) == "--fake-daemon")
        return fakeDaemon(argc, argv);
    QCoreApplication app(argc, argv);
    TstBackend t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_backend.moc"
