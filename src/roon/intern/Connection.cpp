#include "Connection.h"

#include <QRandomGenerator>

namespace loom::intern {

namespace {

constexpr char kMagic[] = "ROON";
constexpr int kAckRecordLen = 6;        // ROON 01 80
constexpr int kSessionRecordLen = 22;   // ROON 01 82 + 16-byte session id
constexpr int kHandshakeTimeoutMs = 10000;

// Sooloos.Msg.DistributedBroker.ConnectRequest as a SENDMSG frame; the X run is
// replaced by our client broker id.
// clang-format off
constexpr char kConnectRequestTemplate[] = "470181670000000100012c536f6f6c6f6f732e4d73672e446973747269627574656442726f6b65722e436f6e6e6563745265717565737424840e436c69656e7442726f6b65724964XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX228110436c69656e7442726f6b65724e616d650000000848512d30303435321b810f50726f746f636f6c56657273696f6e0000000232383e810c50726f746f636f6c48617368000000286161656464323265326536653435323233316537346464333039666662396432376139373531656420810c436c69656e744272616e63680000000a70726f64756374696f6e05030503";
// clang-format on

QByteArray connectRequest(const QByteArray &clientBrokerId)
{
    QByteArray hex(kConnectRequestTemplate);
    hex.replace(QByteArray(32, 'X'), clientBrokerId.toHex());
    return QByteArray::fromHex(hex);
}

} // namespace

Connection::Connection(QObject *parent)
    : QObject(parent)
{
    m_handshakeTimer.setSingleShot(true);
    connect(&m_handshakeTimer, &QTimer::timeout, this, [this] { fail(QStringLiteral("handshake timed out")); });
}

Connection::~Connection()
{
    // ~QTcpSocket emits disconnected/errorOccurred; nobody may hear that now.
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
    }
    m_handshakeTimer.stop();
}

QByteArray Connection::brokerIdFromCoreId(const QString &coreId)
{
    const QByteArray b = QByteArray::fromHex(coreId.toLatin1().replace('-', ""));
    if (b.size() != 16)
        return {};
    QByteArray out;
    out.reserve(16);
    for (int i = 3; i >= 0; --i) out.append(b[i]);
    for (int i = 5; i >= 4; --i) out.append(b[i]);
    for (int i = 7; i >= 6; --i) out.append(b[i]);
    out.append(b.mid(8));
    return out;
}

void Connection::open(const QString &host, quint16 port, const QByteArray &serverBrokerId)
{
    Q_ASSERT(m_state == State::Idle);   // one Connection per session; reconnect = new object
    m_serverBrokerId = serverBrokerId;
    m_clientBrokerId.resize(16);
    QRandomGenerator::system()->generate(reinterpret_cast<quint32 *>(m_clientBrokerId.data()),
                                         reinterpret_cast<quint32 *>(m_clientBrokerId.data() + 16));

    m_socket = new QTcpSocket(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connect(m_socket, &QTcpSocket::connected, this, &Connection::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &Connection::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this] { fail(m_socket->errorString()); });
    connect(m_socket, &QTcpSocket::disconnected, this, [this] { fail(QStringLiteral("Core closed the connection")); });

    m_state = State::Connecting;
    m_handshakeTimer.start(kHandshakeTimeoutMs);
    m_socket->connectToHost(host, port);
}

void Connection::close()
{
    if (m_state == State::Closed || m_state == State::Idle)
        return;
    fail(QStringLiteral("closed by client"));
}

void Connection::send(const QByteArray &bytes)
{
    if (m_state != State::Established || !m_socket)
        return;
    m_socket->write(bytes);
    emit bytesSent(bytes);
}

void Connection::onConnected()
{
    m_state = State::Handshaking;
    m_step = 1;
    QByteArray hello(kMagic, 4);
    hello.append(char(0x01)).append(char(0x04)).append(m_serverBrokerId).append(m_clientBrokerId);
    m_socket->write(hello);
    emit bytesSent(hello);
}

void Connection::onReadyRead()
{
    const QByteArray chunk = m_socket->readAll();
    if (m_state == State::Established) {
        emit dataReceived(chunk);
        return;
    }
    m_pending.append(chunk);

    // Handshake replies are fixed-length records, but TCP doesn't keep record
    // boundaries: consume whole records, hand any remainder to remoting.
    for (;;) {
        if (m_step == 1 || m_step == 2) {
            if (m_pending.size() < kAckRecordLen)
                return;
            if (!m_pending.startsWith(kMagic)) {
                fail(QStringLiteral("non-ROON bytes during handshake (step %1)").arg(m_step));
                return;
            }
            const quint8 code = quint8(m_pending[5]);
            if (m_step == 1 && code == 0x80) {
                m_pending.remove(0, kAckRecordLen);
                m_step = 2;
                QByteArray next(kMagic, 4);
                next.append(char(0x01)).append(char(0x02));
                m_socket->write(next);
                emit bytesSent(next);
                continue;
            }
            if (m_step == 2 && code == 0x82) {
                if (m_pending.size() < kSessionRecordLen)
                    return;
                m_sessionId = m_pending.mid(6, 16);
                m_pending.remove(0, kSessionRecordLen);
                m_step = 3;
                const QByteArray cr = connectRequest(m_clientBrokerId);
                m_socket->write(cr);
                emit bytesSent(cr);
                continue;
            }
            fail(QStringLiteral("unexpected handshake reply 0x%1 at step %2").arg(code, 2, 16, QLatin1Char('0')).arg(m_step));
            return;
        }
        if (m_step == 3) {
            // The first bytes after our ConnectRequest are the ConnectResponse:
            // from here on everything is remoting.
            if (m_pending.isEmpty())
                return;
            m_handshakeTimer.stop();
            m_state = State::Established;
            const QByteArray rest = std::exchange(m_pending, {});
            emit established();
            emit dataReceived(rest);
            return;
        }
        return;
    }
}

void Connection::fail(const QString &reason)
{
    if (m_state == State::Closed)
        return;
    m_state = State::Closed;
    m_handshakeTimer.stop();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    emit closed(reason);
}

} // namespace loom::intern
