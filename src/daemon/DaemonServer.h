// Headless IPC v1 Unix-domain-socket server for loomd.
// Serves full-state UI frontends (DMS M3E, Kirigami, GTK4) and lightweight
// bridge clients (dms-plugin-roon) simultaneously.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

namespace loom {

class RoonController;
class ListModelBase;

class DaemonServer : public QObject {
    Q_OBJECT
public:
    explicit DaemonServer(RoonController *roon, QObject *parent = nullptr);
    ~DaemonServer() override;

    bool listen(const QString &socketName);
    QString socketName() const { return m_socketName; }
    int clientCount() const { return int(m_clients.size()); }

signals:
    void quitRequested();

private:
    enum class SubMode { None, Mini, Full };
    struct Client {
        QPointer<QLocalSocket> sock;
        SubMode mode = SubMode::None;
        QString name;
        QString role; // "ui", "bridge", "cli"
        QByteArray buf;
    };

    void onNewConnection();
    void onClientReadyRead(QLocalSocket *sock);
    void onClientDisconnected(QLocalSocket *sock);
    void handleMessage(Client &c, const QJsonObject &req);

    void schedulePropDiff();
    void flushPropDiff();
    void sendSnapshot(QLocalSocket *sock);
    void sendMiniState(QLocalSocket *sock);
    QJsonObject buildMiniState() const;
    void broadcastFull(const QJsonObject &obj);
    void broadcastMini(const QJsonObject &obj);

    void watchModels();
    void watchModel(const QString &id, ListModelBase *m);
    void scheduleModelSync(const QString &id, bool reset);
    void flushModelSync();
    QJsonObject buildModelPayload(const QString &id, ListModelBase *m, bool includeRows) const;
    QString frontendToLaunch() const;

    RoonController *m_roon;
    QLocalServer m_server;
    QString m_socketName;
    QHash<QLocalSocket *, Client> m_clients;
    QList<std::pair<QPointer<QLocalSocket>, QJsonValue>> m_pendingSearches;
    // An open request made while no UI frontend was connected: loomd starts one and hands
    // the request over when it says hello (frontends take no deep-link arguments).
    QJsonObject m_pendingOpen;
    QElapsedTimer m_pendingOpenAge;

    QVariantMap m_lastProps;
    QTimer m_propTimer;

    QHash<QString, QPointer<ListModelBase>> m_watchedModels;
    QSet<QString> m_dirtyModelMeta;
    QSet<QString> m_dirtyModelReset;
    QTimer m_modelTimer;
};

} // namespace loom
