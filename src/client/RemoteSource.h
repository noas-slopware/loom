// RemoteSource: Qt client that connects RoonController to a running loomd over IPC v1.
// Shared by all Qt frontends (DMS M3E, Kirigami Plasma + PlaMo).
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

namespace loom {

class RoonController;
class RemotePagedModel;
class RowModel;

class RemoteSource : public QObject {
    Q_OBJECT
public:
    explicit RemoteSource(RoonController *roon, const QString &clientName = QStringLiteral("loom-qt"), QObject *parent = nullptr);
    ~RemoteSource() override;

    void setSocketName(const QString &name);
    void setAutoSpawn(bool on) { m_autoSpawn = on; }
    void setSpawnArgs(const QStringList &args) { m_spawnArgs = args; }
    void setHandlesLyricsExternally(bool on) { m_externalLyrics = on; }

    void start();
    void stop();
    bool isConnected() const { return m_connected; }
    void sendRaw(const QJsonObject &obj);

signals:
    void connected();
    void disconnected();
    void openRequested(const QVariantMap &req);
    void daemonLyricsReceived(const QString &lrc, const QString &plain, const QString &source);

private:
    void connectToDaemon();
    bool trySpawnDaemon(bool replace = false);   // replace: `loomd --replace` (base/PeerExe.h)
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void handleMessage(const QJsonObject &msg);

    void applyModelPayload(const QString &id, const QJsonObject &obj, bool isReset);
    RemotePagedModel *ensureRemoteModel(const QString &id, const QStringList &roles);

    RoonController *m_roon;
    QString m_clientName;
    QString m_socketName;
    bool m_autoSpawn = true;
    bool m_externalLyrics = false;
    QStringList m_spawnArgs;

    QLocalSocket m_sock;
    QByteArray m_buf;
    QTimer m_retryTimer;
    bool m_started = false;
    bool m_connected = false;
    bool m_spawnedOnce = false;

    QHash<QString, RemotePagedModel *> m_remoteModels;
    // RowModels larger than the daemon's inline limit arrive as modelMeta only; their rows are
    // fetched in chunks and assembled here before they replace the model's rows in one go.
    struct RowFill {
        int total = 0;
        int received = 0;
        QVariantList rows;
    };
    QHash<QString, RowFill> m_rowFills;
    void requestRowFill(const QString &id, int total);
    RowModel *rowModelFor(const QString &id) const;
};

} // namespace loom
