// End-to-end IPC v1 tests: DaemonServer <-> RemoteSource over a real Unix socket.
#include "IpcProtocol.h"
#include "DaemonServer.h"
#include "ListModels.h"
#include "RemoteSource.h"
#include "RoonController.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <unistd.h>

using namespace loom;

namespace {
// A client that speaks raw IPC, like the GTK frontend.
struct RawClient {
    QLocalSocket sock;
    QByteArray buf;

    bool open(const QString &name)
    {
        sock.connectToServer(loom::ipc::socketPath(name));
        QElapsedTimer t;
        t.start();
        while (sock.state() != QLocalSocket::ConnectedState && t.elapsed() < 2000)
            QTest::qWait(10);
        if (sock.state() != QLocalSocket::ConnectedState)
            return false;
        send({{"v", 1}, {"cmd", "hello"}, {"client", "raw"}, {"role", "ui"}, {"subscribe", "full"}});
        return true;
    }
    void send(const QJsonObject &o) { sock.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'); sock.flush(); }
    // The next event named `ev` (others are skipped); empty when none arrives.
    QJsonObject next(const QString &ev, int ms = 2000)
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < ms) {
            int nl;
            while ((nl = buf.indexOf('\n')) >= 0) {
                const QJsonObject o = QJsonDocument::fromJson(buf.left(nl)).object();
                buf.remove(0, nl + 1);
                if (o.value("event").toString() == ev)
                    return o;
            }
            QTest::qWait(10);   // the daemon runs on this thread: let it work
            buf += sock.readAll();
        }
        return {};
    }
};
} // namespace

class TestIpc : public QObject {
    Q_OBJECT

    QTemporaryDir m_config;

private slots:
    void initTestCase()
    {
        // The settings tests write QSettings: keep them away from the user's real config.
        QVERIFY(m_config.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_config.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_config.path());
    }

    void snapshotAndLiveUpdates()
    {
        const QString sock = QStringLiteral("codes.noa.Loomd-tst-%1-1").arg(getpid());

        RoonController serverCtrl(nullptr);
        serverCtrl.setConnection(QStringLiteral("TestCore"), QStringLiteral("connected"), QStringLiteral("connected"));
        serverCtrl.setZones({
            QVariantMap{{QStringLiteral("id"), QStringLiteral("z1")},
                        {QStringLiteral("name"), QStringLiteral("Desk")},
                        {QStringLiteral("state"), QStringLiteral("playing")},
                        {QStringLiteral("nowPlaying"), QVariantMap{{QStringLiteral("title"), QStringLiteral("Song A")},
                                                                   {QStringLiteral("artist"), QStringLiteral("Artist A")},
                                                                   {QStringLiteral("length"), 200.0}}}},
        });
        serverCtrl.setCurrentZoneId(QStringLiteral("z1"));
        serverCtrl.setPlayback(42.5, true, true);
        serverCtrl.setLyricsData(QStringLiteral("[00:10.00]Line 1\n[00:40.00]Line 2\n"), QString(), QStringLiteral("Roon"));
        serverCtrl.rowQueue()->setRows({
            QVariantMap{{QStringLiteral("id"), QStringLiteral("q1")}, {QStringLiteral("title"), QStringLiteral("Song A")}},
            QVariantMap{{QStringLiteral("id"), QStringLiteral("q2")}, {QStringLiteral("title"), QStringLiteral("Song B")}},
        });

        DaemonServer server(&serverCtrl);
        QVERIFY(server.listen(sock));

        RoonController clientCtrl(nullptr);
        RemoteSource client(&clientCtrl, QStringLiteral("tst-client"));
        client.setSocketName(sock);
        client.setAutoSpawn(false);
        QSignalSpy connSpy(&client, &RemoteSource::connected);
        client.start();
        QVERIFY(client.isConnected() || connSpy.wait(2000));

        // Wait for initial snapshot to populate properties, queue, lyrics, position.
        QTRY_COMPARE(clientCtrl.coreName(), QStringLiteral("TestCore"));
        QCOMPARE(clientCtrl.publicLink(), QStringLiteral("connected"));
        QCOMPARE(clientCtrl.currentZoneId(), QStringLiteral("z1"));
        QCOMPARE(clientCtrl.nowPlaying().value(QStringLiteral("title")).toString(), QStringLiteral("Song A"));
        QTRY_COMPARE(clientCtrl.queue()->count(), 2);
        QCOMPARE(clientCtrl.queue()->get(1).value(QStringLiteral("title")).toString(), QStringLiteral("Song B"));
        QVERIFY(clientCtrl.lyrics()->available());
        QVERIFY(clientCtrl.lyrics()->synced());
        QVERIFY(clientCtrl.position() >= 42.0);

        // Live property diff from daemon -> client.
        serverCtrl.setCoreName(QStringLiteral("UpdatedCore"));
        QTRY_COMPARE(clientCtrl.coreName(), QStringLiteral("UpdatedCore"));

        // Command from client -> daemon.
        QSignalSpy cmdSpy(&serverCtrl, &RoonController::commandRequested);
        clientCtrl.seekMs(95250);
        QVERIFY(cmdSpy.wait(1000));
        QCOMPARE(cmdSpy.first().at(0).toString(), QStringLiteral("seek"));
        QVERIFY(qAbs(cmdSpy.first().at(1).toMap().value(QStringLiteral("seconds")).toDouble() - 95.25) < 0.01);

        // Exact position tick from daemon -> client.
        serverCtrl.setPlayback(95.25, true, true);
        QTRY_VERIFY(qAbs(clientCtrl.position() - 95.25) < 0.5);

        // Snackbar message & open forwarding.
        QSignalSpy msgSpy(&clientCtrl, &RoonController::message);
        serverCtrl.notify(QStringLiteral("Hello from loomd"));
        QVERIFY(msgSpy.wait(1000));
        QCOMPARE(msgSpy.first().at(0).toString(), QStringLiteral("Hello from loomd"));
    }

    void lazyPagedModelFetch()
    {
        const QString sock = QStringLiteral("codes.noa.Loomd-tst-%1-2").arg(getpid());

        RoonController serverCtrl(nullptr);
        // Simulate a large model (> 200 rows) so DaemonServer serves it via modelMeta + fetchRows.
        QVariantList bigRows;
        bigRows.reserve(350);
        for (int i = 0; i < 350; ++i) {
            bigRows.append(QVariantMap{
                {QStringLiteral("key"), QString::number(i)},
                {QStringLiteral("title"), QStringLiteral("Album %1").arg(i)},
            });
        }
        serverCtrl.rowAlbums()->setRows(bigRows);

        DaemonServer server(&serverCtrl);
        QVERIFY(server.listen(sock));

        RoonController clientCtrl(nullptr);
        RemoteSource client(&clientCtrl, QStringLiteral("tst-paged"));
        client.setSocketName(sock);
        client.setAutoSpawn(false);
        client.start();

        QTRY_COMPARE(clientCtrl.albums()->count(), 350);
        // Access row 250 -> triggers lazy fetchRows for page 2 (200..299).
        (void)clientCtrl.albums()->get(250);
        QTRY_COMPARE(clientCtrl.albums()->get(250).value(QStringLiteral("title")).toString(), QStringLiteral("Album 250"));
    }

    void settingsRoundTrip()
    {
        const QString sock = QStringLiteral("codes.noa.Loomd-tst-%1-3").arg(getpid());

        RoonController serverCtrl(nullptr);
        DaemonServer server(&serverCtrl);
        QVERIFY(server.listen(sock));

        RoonController clientCtrl(nullptr);
        RemoteSource client(&clientCtrl, QStringLiteral("tst-settings"));
        client.setSocketName(sock);
        client.setAutoSpawn(false);
        client.start();
        QTRY_VERIFY(client.isConnected());
        QTRY_COMPARE(clientCtrl.prefs(), serverCtrl.prefs());
        QCOMPARE(clientCtrl.showTrackNumbers(), false);
        QCOMPARE(clientCtrl.composersClassicalOnly(), true);

        QSignalSpy serverCmds(&serverCtrl, &RoonController::commandRequested);
        QSignalSpy clientCmds(&clientCtrl, &RoonController::commandRequested);

        // Client setter -> daemon persists it -> every client sees it.
        clientCtrl.setShowTrackNumbers(true);
        QVERIFY(clientCtrl.showTrackNumbers());   // optimistic
        QTRY_VERIFY(serverCtrl.showTrackNumbers());
        QVERIFY(QSettings().value(QStringLiteral("ui/trackNumbers")).toBool());
        QCOMPARE(serverCtrl.exportProperties().value(QStringLiteral("showTrackNumbers")), QVariant(true));

        // A second client (raw IPC) gets the diff and can set things itself.
        RawClient raw;
        QVERIFY(raw.open(sock));
        const QJsonObject snap = raw.next(QStringLiteral("snapshot")).value("props").toObject();
        QVERIFY(!snap.isEmpty());
        QCOMPARE(snap.value("showTrackNumbers").toBool(), true);
        QCOMPARE(snap.value("composerCredits").toString(), serverCtrl.composerCredits());
        QVERIFY(snap.value("nowPlayingPages").isArray());
        QVERIFY(snap.value("prefs").isObject());
        QVERIFY(snap.value("sortOptionsAll").toObject().value("albums").toArray().size() > 3);
        QCOMPARE(snap.value("sortOptionsAll").toObject().keys(), serverCtrl.sortOptionsAll().keys());

        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "showTagLinks"}, {"value", true}}}});
        QJsonObject diff = raw.next(QStringLiteral("props"));
        QCOMPARE(diff.value("changes").toObject().value("showTagLinks").toBool(), true);
        QTRY_VERIFY(clientCtrl.showTagLinks());   // the Qt client follows without sending anything back
        QVERIFY(serverCtrl.showTagLinks());

        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "composerCredits"}, {"value", "always"}}}});
        QTRY_COMPARE(clientCtrl.composerCredits(), QStringLiteral("always"));
        QCOMPARE(QSettings().value(QStringLiteral("ui/composerCredits")).toString(), QStringLiteral("always"));

        // Wrong type / unknown key / bad enum: rejected, nothing changes.
        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "showTrackNumbers"}, {"value", "yes"}}}});
        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "nope"}, {"value", true}}}});
        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "composerCredits"}, {"value", "lots"}}}});
        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "prefs.nope"}, {"value", true}}}});
        raw.send({{"cmd", "call"}, {"method", "setSetting"}, {"args", QJsonObject{{"key", "prefs.showHidden"}, {"value", "yes"}}}});
        QTest::qWait(100);
        QVERIFY(serverCtrl.showTrackNumbers());
        QCOMPARE(serverCtrl.composerCredits(), QStringLiteral("always"));
        QVERIFY(!serverCtrl.prefs().value(QStringLiteral("showHidden")).toBool());

        // prefs map entries, lists and maps.
        clientCtrl.setPref(QStringLiteral("showHidden"), true);
        QTRY_VERIFY(serverCtrl.prefs().value(QStringLiteral("showHidden")).toBool());
        QTRY_COMPARE(clientCtrl.prefs(), serverCtrl.prefs());
        QCOMPARE(QSettings().value(QStringLiteral("prefs/showHidden")).toString(), QStringLiteral("true"));

        clientCtrl.setSubgenreOrder(QStringLiteral("name"), true);
        QTRY_COMPARE(serverCtrl.subgenreOrder().value(QStringLiteral("order")).toString(), QStringLiteral("name"));
        QCOMPARE(serverCtrl.subgenreOrder().value(QStringLiteral("ascending")).toBool(), true);

        clientCtrl.setNameLanguages({QVariantMap{{QStringLiteral("tag"), QStringLiteral("ko")}, {QStringLiteral("native"), QStringLiteral("한국어")},
                                                 {QStringLiteral("enabled"), true}}});
        QTRY_COMPARE(serverCtrl.enabledNameLanguages(), QStringList{QStringLiteral("ko")});
        QTRY_COMPARE(clientCtrl.nameLanguages(), serverCtrl.nameLanguages());

        clientCtrl.sortPlaylists(QStringLiteral("page"), QStringLiteral("name"));
        QTRY_COMPARE(serverCtrl.playlistsSort().value(QStringLiteral("key")).toString(), QStringLiteral("name"));
        QCOMPARE(serverCtrl.playlistsSort().value(QStringLiteral("ascending")).toBool(), true);
        QCOMPARE(serverCtrl.railPlaylistsSort().value(QStringLiteral("key")).toString(), QStringLiteral("modified"));
        QTRY_COMPARE(clientCtrl.playlistsSort(), serverCtrl.playlistsSort());
        clientCtrl.sortPlaylists(QStringLiteral("page"), QStringLiteral("name"));   // same key again flips
        QTRY_COMPARE(serverCtrl.playlistsSort().value(QStringLiteral("ascending")).toBool(), false);

        clientCtrl.setFolderView({{QStringLiteral("sort"), 5}, {QStringLiteral("columns"), QStringList{QStringLiteral("Name"), QStringLiteral("Size")}}});
        QTRY_COMPARE(serverCtrl.folderView().value(QStringLiteral("sort")).toInt(), 5);
        QCOMPARE(serverCtrl.folderView().value(QStringLiteral("columns")).toStringList(), (QStringList{QStringLiteral("Name"), QStringLiteral("Size")}));
        QTRY_COMPARE(clientCtrl.folderView().value(QStringLiteral("sort")).toInt(), 5);

        // The setters' side effects run once, in the daemon: never on the client, which only forwards.
        clientCtrl.setComposersClassicalOnly(false);
        QTRY_VERIFY(!serverCtrl.composersClassicalOnly());
        clientCtrl.setHomeStatsPeriod(QStringLiteral("month"));
        QTRY_COMPARE(serverCtrl.homeStatsPeriod(), QStringLiteral("month"));
        QTRY_COMPARE(clientCtrl.homeStatsPeriod(), QStringLiteral("month"));
        const auto countCmd = [](const QSignalSpy &spy, const QString &name) {
            int n = 0;
            for (const auto &a : spy)
                n += a.at(0).toString() == name;
            return n;
        };
        QCOMPARE(countCmd(serverCmds, QStringLiteral("composersView")), 1);
        QCOMPARE(countCmd(serverCmds, QStringLiteral("homeStatsPeriod")), 1);
        QCOMPARE(countCmd(clientCmds, QStringLiteral("composersView")), 0);
        QCOMPARE(countCmd(clientCmds, QStringLiteral("homeStatsPeriod")), 0);

        // Daemon-side change reaches the client without an echo back (no setSetting leaves the client).
        const int sent = countCmd(clientCmds, QStringLiteral("setSetting"));
        serverCtrl.setRailStartsExpanded(false);
        QTRY_VERIFY(!clientCtrl.railStartsExpanded());
        QTest::qWait(50);
        QCOMPARE(countCmd(clientCmds, QStringLiteral("setSetting")), sent);
    }

    // Round 3: the other browsers' views and the new maps travel like albumsView: the call lands on the daemon's controller (which tells
    // loomd's LiveSource), the prop comes back to every client, and a daemon-side map reaches a client that never asked.
    void browserViewsAndMaps()
    {
        const QString sock = QStringLiteral("codes.noa.Loomd-tst-%1-5").arg(getpid());
        RoonController serverCtrl(nullptr);
        DaemonServer server(&serverCtrl);
        QVERIFY(server.listen(sock));
        QSignalSpy serverCmds(&serverCtrl, &RoonController::commandRequested);

        RoonController clientCtrl(nullptr);
        RemoteSource client(&clientCtrl, QStringLiteral("tst-views"));
        client.setSocketName(sock);
        client.setAutoSpawn(false);
        client.start();
        QTRY_VERIFY(client.isConnected());

        const QVariantMap view{{QStringLiteral("filter"), QStringLiteral("yuru")}, {QStringLiteral("favorites"), true},
                               {QStringLiteral("focus"), QVariantList{QVariantMap{{QStringLiteral("column"), QStringLiteral("genres")}, {QStringLiteral("id"), QStringLiteral("Jazz")}}}}};
        clientCtrl.setBrowserView(QStringLiteral("tracks"), view);
        QTRY_COMPARE(serverCtrl.browserView(QStringLiteral("tracks")).value(QStringLiteral("filter")).toString(), QStringLiteral("yuru"));
        QTRY_COMPARE(clientCtrl.browserViews(), serverCtrl.browserViews());
        int browserViewCmds = 0;
        for (const auto &a : serverCmds)
            browserViewCmds += a.at(0).toString() == QLatin1String("browserView");
        QCOMPARE(browserViewCmds, 1);   // once, in the daemon: loomd's LiveSource reruns the tracks query
        // Play everything in view is a plain forwarded command.
        QSignalSpy cmds(&serverCtrl, &RoonController::commandRequested);
        clientCtrl.playBrowserView(QStringLiteral("works"), QStringLiteral("shuffle"));
        QTRY_VERIFY(!cmds.isEmpty());
        QCOMPARE(cmds.last().at(0).toString(), QStringLiteral("playBrowserView"));
        QCOMPARE(cmds.last().at(1).toMap().value(QStringLiteral("how")).toString(), QStringLiteral("shuffle"));

        serverCtrl.setFocusPage(QStringLiteral("works"));
        QTRY_COMPARE(clientCtrl.focusPage(), QStringLiteral("works"));
        serverCtrl.setAlerts({{QStringLiteral("count"), 1}, {QStringLiteral("items"), QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("backup-1")}}}}});
        QTRY_COMPARE(clientCtrl.alerts().value(QStringLiteral("count")).toInt(), 1);
        serverCtrl.setDiscover({{QStringLiteral("loading"), true}});
        serverCtrl.setHomeStatsMore({{QStringLiteral("kind"), QStringLiteral("genres")}});
        serverCtrl.setExportInfo({{QStringLiteral("scope"), QStringLiteral("all")}});
        serverCtrl.setShareLink({{QStringLiteral("url"), QStringLiteral("https://example.com/x")}});
        QTRY_COMPARE(clientCtrl.shareLink().value(QStringLiteral("url")).toString(), QStringLiteral("https://example.com/x"));
        QCOMPARE(clientCtrl.discover().value(QStringLiteral("loading")).toBool(), true);
        QCOMPARE(clientCtrl.homeStatsMore().value(QStringLiteral("kind")).toString(), QStringLiteral("genres"));
        QCOMPARE(clientCtrl.exportInfo().value(QStringLiteral("scope")).toString(), QStringLiteral("all"));
    }

    void sortsAndSheets()
    {
        const QString sock = QStringLiteral("codes.noa.Loomd-tst-%1-4").arg(getpid());

        RoonController serverCtrl(nullptr);
        DaemonServer server(&serverCtrl);
        QVERIFY(server.listen(sock));

        RoonController clientCtrl(nullptr);
        RemoteSource client(&clientCtrl, QStringLiteral("tst-sorts"));
        client.setSocketName(sock);
        client.setAutoSpawn(false);
        client.start();
        QTRY_VERIFY(client.isConnected());
        QTRY_COMPARE(clientCtrl.sorts(), serverCtrl.sorts());

        // chooseSort from a client: loomd owns the selection and flips it.
        clientCtrl.chooseSort(QStringLiteral("albums"), QStringLiteral("title"));
        QTRY_COMPARE(serverCtrl.sortFor(QStringLiteral("albums")).value(QStringLiteral("key")).toString(), QStringLiteral("title"));
        QTRY_COMPARE(clientCtrl.sortFor(QStringLiteral("albums")), serverCtrl.sortFor(QStringLiteral("albums")));

        // Opening the same sheet twice: the daemon copy is cleared when the client closes it.
        RawClient raw;
        QVERIFY(raw.open(sock));
        QVERIFY(!raw.next(QStringLiteral("snapshot")).isEmpty());
        const QVariantMap sheet{{QStringLiteral("kind"), QStringLiteral("lyrics")}, {QStringLiteral("title"), QStringLiteral("T")}};
        serverCtrl.setTrackSheet(sheet);
        QVERIFY(raw.next(QStringLiteral("props")).value("changes").toObject().contains("trackSheet"));
        QTRY_COMPARE(clientCtrl.trackSheet(), sheet);
        clientCtrl.setTrackSheet({});
        QTRY_VERIFY(serverCtrl.trackSheet().isEmpty());
        QVERIFY(raw.next(QStringLiteral("props")).value("changes").toObject().contains("trackSheet"));
        serverCtrl.setTrackSheet(sheet);
        QVERIFY(raw.next(QStringLiteral("props")).value("changes").toObject().contains("trackSheet"));
        raw.send({{"cmd", "call"}, {"method", "clearTrackSheet"}});
        QTRY_VERIFY(serverCtrl.trackSheet().isEmpty());
        QTRY_VERIFY(clientCtrl.trackSheet().isEmpty());

        serverCtrl.setDeletePreview({{QStringLiteral("title"), QStringLiteral("X")}});
        QTRY_VERIFY(!clientCtrl.deletePreview().isEmpty());
        clientCtrl.clearDeletePreview();
        QTRY_VERIFY(serverCtrl.deletePreview().isEmpty());
        serverCtrl.setDeletePreview({{QStringLiteral("title"), QStringLiteral("X")}});
        raw.send({{"cmd", "call"}, {"method", "clearDeletePreview"}});
        QTRY_VERIFY(serverCtrl.deletePreview().isEmpty());
        QTRY_VERIFY(clientCtrl.deletePreview().isEmpty());
    }
};

QTEST_MAIN(TestIpc)
#include "tst_ipc.moc"
