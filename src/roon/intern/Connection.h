// TCP 9332 + the ROON-magic handshake + DistributedBroker ConnectRequest.
// Ported from roon-internal-api/src/proto/connection.ts (MIT); the
// ConnectRequest bytes are the official client's, captured by that project
// (ProtocolVersion 28, ProtocolHash aaedd22e..., branch production).
#pragma once

#include <QByteArray>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

namespace loom::intern {

class Connection : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Handshaking, Established, Closed };
    Q_ENUM(State)

    explicit Connection(QObject *parent = nullptr);
    ~Connection() override;

    // serverBrokerId: 16 bytes, see brokerIdFromCoreId().
    void open(const QString &host, quint16 port, const QByteArray &serverBrokerId);
    void close();
    void send(const QByteArray &bytes);

    State state() const { return m_state; }
    QByteArray clientBrokerId() const { return m_clientBrokerId; }
    QByteArray sessionId() const { return m_sessionId; }

    // core_id ("xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx") -> wire broker id:
    // the first three GUID groups are byte-reversed (.NET Guid.ToByteArray order).
    static QByteArray brokerIdFromCoreId(const QString &coreId);

signals:
    void established();
    void dataReceived(const QByteArray &bytes);   // remoting bytes, after the handshake
    void bytesSent(const QByteArray &bytes);      // everything we wrote (for recording)
    void closed(const QString &reason);

private:
    void onConnected();
    void onReadyRead();
    void fail(const QString &reason);

    QTcpSocket *m_socket = nullptr;
    QTimer m_handshakeTimer;
    State m_state = State::Idle;
    int m_step = 0;
    QByteArray m_pending;
    QByteArray m_serverBrokerId;
    QByteArray m_clientBrokerId;
    QByteArray m_sessionId;
};

} // namespace loom::intern
