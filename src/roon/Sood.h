// SOOD: Roon's UDP discovery (port 9003, multicast 239.255.90.90 + broadcast).
// Packet layout from deep-roon-mcp's src/core/discover.ts (Apache-2.0) and
// rust-roon-api's sood.rs (MIT).
#pragma once

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>
#include <QVariantMap>
#include <optional>

namespace loom {

struct CoreInfo {
    QString uniqueId;        // == registry core_id
    QString name;
    QString version;
    QHostAddress host;
    quint16 httpPort = 9330;
    QVariantMap props;       // everything the Core said
};

class Sood : public QObject {
    Q_OBJECT
public:
    explicit Sood(QObject *parent = nullptr);

    // Send one query (multicast + broadcast + optional unicast IPs/hostnames) and collect replies for windowMs.
    void query(int windowMs = 2500, const QStringList &unicastHosts = {});
    QList<CoreInfo> cores() const { return m_cores; }

    static QByteArray buildQuery(const QString &tid);
    static std::optional<QVariantMap> parseReply(const QByteArray &datagram);

signals:
    void coreFound(const CoreInfo &core);
    void finished();

private:
    void onReadyRead();

    QUdpSocket m_socket;
    QTimer m_window;
    QList<CoreInfo> m_cores;
};

} // namespace loom
