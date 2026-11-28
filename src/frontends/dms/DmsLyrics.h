// Client for Dux Modular Shell's lyrics engine: the `dms` daemon's `lyrics.get`
// over its unix socket ($DMS_SOCKET, else /run/user/<uid>/dms-<pid>.sock), the same
// request the shell's LyricsController makes. One JSON object per line:
//   -> {"id": n, "method": "lyrics.get", "params": {title, artist, album, duration,
//       fileUrl, providers, allowNetwork}}
//   <- {"id": n, "result": {found, instrumental, synced: [{t, e, x, w: [{t, e, x}],
//       voice, background, group}], voices, plain, attribution: {name, url, text}}}
// Providers and their order come from the shell's settings (mediaLyricsProviders).
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <functional>

namespace loom {

class DmsLyrics : public QObject {
    Q_OBJECT
public:
    explicit DmsLyrics(QObject *parent = nullptr);
    ~DmsLyrics() override;

    struct Query {
        QString title, artist, album;
        int durationSeconds = 0;
    };
    // Cache first, then the network, like the shell. cb(result) gets the result
    // object, empty when nothing was found or the shell isn't running.
    void lookup(const Query &q, std::function<void(const QJsonObject &)> cb);

    static QString socketPath();
    static QStringList enabledProviders();

private:
    void send(const QJsonObject &params, std::function<void(const QJsonObject &)> cb);
    void connectSocket();
    void onReadyRead();

    QLocalSocket m_socket;
    QByteArray m_buffer;
    bool m_helloSeen = false;
    int m_nextId = 1;
    QHash<int, std::function<void(const QJsonObject &)>> m_pending;
    QList<std::pair<QJsonObject, std::function<void(const QJsonObject &)>>> m_queued;
};

} // namespace loom
