#include "DmsLyrics.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardPaths>
#include <unistd.h>

namespace loom {

DmsLyrics::DmsLyrics(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &DmsLyrics::onReadyRead);
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
        m_helloSeen = false;
        const auto pending = std::exchange(m_pending, {});
        for (const auto &cb : pending)
            cb({});
    });
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this] {
        const auto queued = std::exchange(m_queued, {});
        for (const auto &[params, cb] : queued)
            cb({});
    });
}

DmsLyrics::~DmsLyrics()
{
    // ~QLocalSocket disconnects and emits `disconnected`; by then m_pending and
    // m_queued are already destroyed (members go in reverse order). Unhook first,
    // and drop the callbacks without calling them: their owners are going away too.
    m_socket.disconnect(this);
    m_pending.clear();
    m_queued.clear();
    m_socket.abort();
}

QString DmsLyrics::socketPath()
{
    const QString env = qEnvironmentVariable("DMS_SOCKET");
    if (!env.isEmpty() && QFileInfo::exists(env))
        return env;
    // The daemon writes dms-<pid>.sock (+ .pid) into the runtime dir; take one whose process lives.
    const QDir run(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation));
    for (const QFileInfo &fi : run.entryInfoList({QStringLiteral("dms-*.sock")}, QDir::System, QDir::Time)) {
        const QString pid = fi.completeBaseName().mid(4);
        if (QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid)))
            return fi.absoluteFilePath();
    }
    return {};
}

QStringList DmsLyrics::enabledProviders()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/dms/settings.json"));
    QStringList out;
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QJsonArray providers = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("mediaLyricsProviders")).toArray();
    for (const QJsonValue &v : providers)
        if (v.toObject().value(QStringLiteral("enabled")).toBool())
            out.append(v.toObject().value(QStringLiteral("id")).toString());
    return out;
}

void DmsLyrics::connectSocket()
{
    if (m_socket.state() != QLocalSocket::UnconnectedState)
        return;
    const QString path = socketPath();
    if (path.isEmpty()) {
        const auto queued = std::exchange(m_queued, {});
        for (const auto &[params, cb] : queued)
            cb({});
        return;
    }
    m_socket.connectToServer(path);
}

void DmsLyrics::send(const QJsonObject &params, std::function<void(const QJsonObject &)> cb)
{
    if (!m_helloSeen) {
        // The daemon greets first; requests wait for that.
        m_queued.append({params, std::move(cb)});
        connectSocket();
        return;
    }
    const int id = m_nextId++;
    m_pending.insert(id, std::move(cb));
    const QJsonObject req{{QStringLiteral("id"), id}, {QStringLiteral("method"), QStringLiteral("lyrics.get")},
                          {QStringLiteral("params"), params}};
    m_socket.write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
}

void DmsLyrics::onReadyRead()
{
    m_buffer.append(m_socket.readAll());
    for (qsizetype nl = m_buffer.indexOf('\n'); nl >= 0; nl = m_buffer.indexOf('\n')) {
        const QByteArray line = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        const QJsonObject msg = QJsonDocument::fromJson(line).object();
        if (!m_helloSeen) {
            m_helloSeen = true;
            if (!msg.value(QStringLiteral("capabilities")).toArray().contains(QStringLiteral("lyrics"))) {
                // A shell without the lyrics engine: answer everything "not found".
                const auto queued = std::exchange(m_queued, {});
                for (const auto &[params, cb] : queued)
                    cb({});
                return;
            }
            const auto queued = std::exchange(m_queued, {});
            for (const auto &[params, cb] : queued)
                send(params, cb);
            continue;
        }
        const int id = msg.value(QStringLiteral("id")).toInt(-1);
        auto cb = m_pending.take(id);
        if (cb)
            cb(msg.value(QStringLiteral("error")).isUndefined() ? msg.value(QStringLiteral("result")).toObject() : QJsonObject());
    }
}

void DmsLyrics::lookup(const Query &q, std::function<void(const QJsonObject &)> cb)
{
    const QStringList providers = enabledProviders();
    QJsonObject params{
        {QStringLiteral("title"), q.title},
        {QStringLiteral("artist"), q.artist},
        {QStringLiteral("album"), q.album},
        {QStringLiteral("duration"), q.durationSeconds},
        {QStringLiteral("fileUrl"), QString()},
        {QStringLiteral("providers"), QJsonArray::fromStringList(providers)},
        {QStringLiteral("allowNetwork"), false},
    };
    auto found = [](const QJsonObject &r) {
        return r.value(QStringLiteral("found")).toBool()
            && (r.value(QStringLiteral("instrumental")).toBool() || !r.value(QStringLiteral("synced")).toArray().isEmpty()
                || !r.value(QStringLiteral("plain")).toString().trimmed().isEmpty());
    };
    QPointer<DmsLyrics> self(this);
    send(params, [self, params, cb, found, providers](const QJsonObject &cached) {
        if (found(cached) || !self || providers.isEmpty()) {
            cb(found(cached) ? cached : QJsonObject());
            return;
        }
        QJsonObject net = params;
        net.insert(QStringLiteral("allowNetwork"), true);
        self->send(net, [cb, found](const QJsonObject &r) { cb(found(r) ? r : QJsonObject()); });
    });
}

} // namespace loom
