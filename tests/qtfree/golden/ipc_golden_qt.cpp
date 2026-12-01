// The oracle for tst_daemon2's golden transcript: runs tests/qtfree/data/ipc-golden-script.jsonl
// against the Qt DaemonServer (src/daemon) with a bare RoonController as its stub source, and
// records what every IPC client received after each step, plus the commands the server put on the
// controller's bus. This is the one Qt binary under tests/qtfree.
//
//   ipc_golden_qt <script.jsonl> <out.jsonl> <parent dir>
//
// A fresh work dir under <parent dir> gets the private config (XDG_CONFIG_HOME), the socket, and bin/loom-dms: a stand-in
// frontend that only appends a line to its launches.log, so open requests can start "it".
// Nothing here talks to a Core, the session bus or the user's loomd.
#include "DaemonServer.h"
#include "IpcProtocol.h"
#include "ListModels.h"
#include "RoonController.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>

using namespace loom;

namespace {

struct Client {
    std::unique_ptr<QLocalSocket> sock;
    QByteArray buf;
    QJsonArray lines;   // raw text of each line, this step
};

} // namespace

int main(int argc, char **argv)
{
    if (argc != 4) {
        std::fprintf(stderr, "usage: ipc_golden_qt <script.jsonl> <out.jsonl> <parent dir for a fresh work dir>\n");
        return 2;
    }
    const QString scriptPath = QString::fromLocal8Bit(argv[1]);
    const QString outPath = QString::fromLocal8Bit(argv[2]);
    QTemporaryDir workDir(QString::fromLocal8Bit(argv[3]) + QStringLiteral("/loom2tst-qt-XXXXXX"));
    if (!workDir.isValid()) {
        std::fprintf(stderr, "cannot create a work dir\n");
        return 1;
    }
    const QString work = workDir.path();
    QDir().mkpath(work + QStringLiteral("/config"));
    QDir().mkpath(work + QStringLiteral("/bin"));
    {
        QFile fake(work + QStringLiteral("/bin/loom-dms"));
        if (!fake.open(QIODevice::WriteOnly))
            return 1;
        fake.write("#!/bin/sh\necho launched >> \"$LOOM_GOLDEN_LAUNCH_LOG\"\n");
        fake.close();
        fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    qputenv("XDG_CONFIG_HOME", (work + QStringLiteral("/config")).toLocal8Bit());
    qputenv("PATH", (work + QStringLiteral("/bin")).toLocal8Bit());
    qputenv("XDG_CURRENT_DESKTOP", "");
    qputenv("LOOM_GOLDEN_LAUNCH_LOG", (work + QStringLiteral("/launches.log")).toLocal8Bit());
    qunsetenv("LOOM_CORE_HOST");
    qunsetenv("DUXROON_CORE_HOST");

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Loom"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("noa.codes"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    RoonController ctrl(nullptr);
    DaemonServer server(&ctrl);
    QJsonArray commands;
    QObject::connect(&ctrl, &RoonController::commandRequested, [&](const QString &name, const QVariantMap &args) {
        commands.append(QJsonArray{name, QJsonObject::fromVariantMap(args)});
    });
    QObject::connect(&server, &DaemonServer::quitRequested, [&] { commands.append(QJsonArray{QStringLiteral("<quitRequested>"), QJsonObject()}); });
    const QString sockPath = work + QStringLiteral("/qt.sock");
    if (!server.listen(sockPath)) {
        std::fprintf(stderr, "listen failed\n");
        return 1;
    }

    QFile script(scriptPath);
    QFile out(outPath);
    if (!script.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::fprintf(stderr, "cannot open script or output\n");
        return 1;
    }
    auto record = [&](const QJsonObject &o) { out.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'); };
    record({{QStringLiteral("initialProps"), QJsonObject::fromVariantMap(ctrl.exportProperties())}});

    std::map<QString, Client> clients;
    std::map<QString, RemotePagedModel *> paged;
    // At least `ms`, then until nothing new arrived for 60 ms (a loaded machine must not move a line
    // into the next step), at most 5 s.
    auto settle = [&](int ms) {
        QElapsedTimer t, quiet;
        t.start();
        quiet.start();
        while (t.elapsed() < 5000 && (t.elapsed() < ms || quiet.elapsed() < 60)) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            for (auto &[name, c] : clients) {
                if (!c.sock)
                    continue;
                const QByteArray got = c.sock->readAll();
                if (!got.isEmpty())
                    quiet.start();
                c.buf += got;
                int nl;
                while ((nl = c.buf.indexOf('\n')) >= 0) {
                    c.lines.append(QString::fromUtf8(c.buf.left(nl)));
                    c.buf.remove(0, nl + 1);
                }
            }
        }
    };

    int step = 0;
    while (!script.atEnd()) {
        const QByteArray raw = script.readLine().trimmed();
        if (raw.isEmpty())
            continue;
        ++step;
        const QJsonObject op = QJsonDocument::fromJson(raw).object();
        const QString kind = op.value(QStringLiteral("op")).toString();
        const QString cname = op.value(QStringLiteral("client")).toString();
        if (kind == QLatin1String("connect")) {
            Client &c = clients[cname];
            c.sock = std::make_unique<QLocalSocket>();
            c.sock->connectToServer(sockPath);
            c.sock->waitForConnected(2000);
        } else if (kind == QLatin1String("send")) {
            clients[cname].sock->write(QJsonDocument(op.value(QStringLiteral("msg")).toObject()).toJson(QJsonDocument::Compact) + '\n');
            clients[cname].sock->flush();
        } else if (kind == QLatin1String("sendRaw")) {
            clients[cname].sock->write(op.value(QStringLiteral("text")).toString().toUtf8());
            clients[cname].sock->flush();
        } else if (kind == QLatin1String("close")) {
            clients[cname].sock->disconnectFromServer();
        } else if (kind == QLatin1String("prop")) {
            ctrl.applyRemoteProperty(op.value(QStringLiteral("name")).toString(), op.value(QStringLiteral("value")).toVariant());
        } else if (kind == QLatin1String("rows") || kind == QLatin1String("total") || kind == QLatin1String("loading")) {
            const QString id = op.value(QStringLiteral("model")).toString();
            RowModel *m = nullptr;
            if (id.startsWith(QLatin1String("list:")))
                m = ctrl.listModel(id.mid(5));
            else if (id.startsWith(QLatin1String("shelf:")))
                m = ctrl.shelfModel(id.mid(6));
            else
                m = qobject_cast<RowModel *>(ctrl.modelById(id));
            if (kind == QLatin1String("rows"))
                m->setRows(op.value(QStringLiteral("rows")).toArray().toVariantList());
            else if (kind == QLatin1String("total"))
                m->setTotal(op.value(QStringLiteral("total")).toInt());
            else
                m->setLoading(op.value(QStringLiteral("on")).toBool());
        } else if (kind == QLatin1String("rowsN")) {
            const QString id = op.value(QStringLiteral("model")).toString();
            RowModel *m = id.startsWith(QLatin1String("list:")) ? ctrl.listModel(id.mid(5)) : ctrl.shelfModel(id.mid(6));
            QVariantList rows;
            for (int i = 0; i < op.value(QStringLiteral("n")).toInt(); ++i)
                rows.append(QVariantMap{{QStringLiteral("key"), QStringLiteral("k%1").arg(i)}, {QStringLiteral("title"), QStringLiteral("Row %1").arg(i)}});
            m->setRows(rows);
        } else if (kind == QLatin1String("paged")) {
            // The daemon's paged models (PagedQuery) behave like RemotePagedModel towards DaemonServer.
            const QString id = op.value(QStringLiteral("model")).toString();
            QStringList roles;
            for (const QJsonValue &r : op.value(QStringLiteral("roles")).toArray())
                roles << r.toString();
            auto *m = new RemotePagedModel(id, roles, &ctrl);
            paged[id] = m;
            if (id == QLatin1String("albums"))
                ctrl.setAlbumsModel(m);
            else
                ctrl.setLibraryModel(id.mid(8), m);
        } else if (kind == QLatin1String("pagedMeta")) {
            paged[op.value(QStringLiteral("model")).toString()]->applyMeta(op.value(QStringLiteral("total")).toInt(),
                                                                           op.value(QStringLiteral("loading")).toBool());
        } else if (kind == QLatin1String("pagedRows")) {
            paged[op.value(QStringLiteral("model")).toString()]->applyRows(op.value(QStringLiteral("start")).toInt(),
                                                                           op.value(QStringLiteral("rows")).toArray().toVariantList());
        } else if (kind == QLatin1String("playback")) {
            ctrl.setPlayback(op.value(QStringLiteral("sec")).toDouble(), op.value(QStringLiteral("playing")).toBool(),
                             op.value(QStringLiteral("exact")).toBool());
        } else if (kind == QLatin1String("lyrics")) {
            ctrl.setLyricsData(op.value(QStringLiteral("lrc")).toString(), op.value(QStringLiteral("plain")).toString(),
                               op.value(QStringLiteral("source")).toString());
        } else if (kind == QLatin1String("message")) {
            ctrl.notify(op.value(QStringLiteral("text")).toString());
        } else if (kind == QLatin1String("playlistDeleted")) {
            emit ctrl.playlistDeleted(op.value(QStringLiteral("oid")).toString());
        } else if (kind == QLatin1String("folderResolved")) {
            ctrl.emitFolderResolved(op.value(QStringLiteral("location")).toString(), op.value(QStringLiteral("path")).toString());
        } else {
            std::fprintf(stderr, "unknown op %s\n", qPrintable(kind));
            return 1;
        }
        settle(op.value(QStringLiteral("wait")).toInt(60));
        for (auto &[name, c] : clients) {
            if (!c.lines.isEmpty())
                record({{QStringLiteral("step"), step}, {QStringLiteral("client"), name}, {QStringLiteral("lines"), c.lines}});
            c.lines = {};
        }
        if (!commands.isEmpty())
            record({{QStringLiteral("step"), step}, {QStringLiteral("commands"), commands}});
        commands = {};
        QFile log(work + QStringLiteral("/launches.log"));
        if (log.open(QIODevice::ReadOnly)) {
            const int n = int(log.readAll().count('\n'));
            log.close();
            log.remove();
            if (n > 0)
                record({{QStringLiteral("step"), step}, {QStringLiteral("launches"), n}});
        }
    }
    record({{QStringLiteral("steps"), step}});
    return 0;
}
