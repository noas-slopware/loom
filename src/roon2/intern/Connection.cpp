#include "Connection.h"

#include "FseMessage.h"
#include "Frame.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <format>

namespace loom::intern2 {

using namespace loom::base;

namespace {

constexpr char kMagic[] = "ROON";
constexpr size_t kAckRecordLen = 6;        // ROON 01 80
constexpr size_t kSessionRecordLen = 22;   // ROON 01 82 + 16-byte session id
constexpr int kHandshakeTimeoutMs = 10000;

// Sooloos.Msg.DistributedBroker.ConnectRequest as a SENDMSG frame; the X run is
// replaced by our client broker id.
// clang-format off
constexpr char kConnectRequestTemplate[] = "470181670000000100012c536f6f6c6f6f732e4d73672e446973747269627574656442726f6b65722e436f6e6e6563745265717565737424840e436c69656e7442726f6b65724964XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX228110436c69656e7442726f6b65724e616d650000000848512d30303435321b810f50726f746f636f6c56657273696f6e0000000232383e810c50726f746f636f6c48617368000000286161656464323265326536653435323233316537346464333039666662396432376139373531656420810c436c69656e744272616e63680000000a70726f64756374696f6e05030503";
// clang-format on

Bytes connectRequest(const Bytes &clientBrokerId)
{
    return fromHex(replaceAll(kConnectRequestTemplate, std::string(32, 'X'), toHex(clientBrokerId)));
}

} // namespace

Json Connection::ourConnectRequest()
{
    FrameParser parser;
    const std::vector<Frame> frames = parser.push(connectRequest(Bytes(16, '\0')));
    if (frames.empty())
        return Json::object();
    return decodeFseMessage(frames.front().body).value_or(Json::object());
}

Connection::Connection(Loop &loop) : m_loop(loop), m_handshakeTimer(loop)
{
    m_handshakeTimer.setSingleShot(true);
    m_handshakeTimer.setCallback([this] { fail("handshake timed out"); });
}

Connection::~Connection()
{
    // The socket must not call back into a half-destroyed Connection.
    m_life.reset();
    if (m_socket) {
        m_socket->onConnected = nullptr;
        m_socket->onData = nullptr;
        m_socket->onError = nullptr;
        m_socket->onDisconnected = nullptr;
        m_socket->abort();
    }
    m_handshakeTimer.stop();
}

Bytes Connection::brokerIdFromCoreId(const std::string &coreId)
{
    const Bytes b = fromHex(replaceAll(coreId, "-", ""));
    if (b.size() != 16)
        return {};
    Bytes out;
    out.reserve(16);
    for (int i = 3; i >= 0; --i) out += b[size_t(i)];
    for (int i = 5; i >= 4; --i) out += b[size_t(i)];
    for (int i = 7; i >= 6; --i) out += b[size_t(i)];
    out.append(b.substr(8));
    return out;
}

void Connection::open(const std::string &host, uint16_t port, const Bytes &serverBrokerId)
{
    if (m_state != State::Idle) {   // one Connection per session; reconnect = new object
        logWarning("loom: Connection::open on a used connection");
        return;
    }
    m_serverBrokerId = serverBrokerId;
    m_clientBrokerId = randomBytes(16);

    m_socket = std::make_unique<TcpClient>(m_loop);
    m_socket->setNoDelay(true);
    m_socket->setKeepAlive(true);
    m_socket->onConnected = [this] { onConnected(); };
    m_socket->onData = [this](const Bytes &chunk) { onReadyRead(chunk); };
    m_socket->onError = [this](const std::string &e) { fail(e); };
    m_socket->onDisconnected = [this] { fail("Core closed the connection"); };

    m_state = State::Connecting;
    m_handshakeTimer.start(kHandshakeTimeoutMs);
    m_socket->connectToHost(host, port);
}

void Connection::close()
{
    if (m_state == State::Closed || m_state == State::Idle)
        return;
    fail("closed by client");
}

void Connection::write(const Bytes &bytes)
{
    m_socket->write(bytes);
    bytesSent.emit(bytes);
}

void Connection::send(const Bytes &bytes)
{
    if (m_state != State::Established || !m_socket)
        return;
    write(bytes);
}

void Connection::onConnected()
{
    m_state = State::Handshaking;
    m_step = 1;
    Bytes hello(kMagic, 4);
    hello += char(0x01);
    hello += char(0x04);
    hello += m_serverBrokerId;
    hello += m_clientBrokerId;
    write(hello);
}

void Connection::onReadyRead(const Bytes &chunk)
{
    if (m_state == State::Established) {
        dataReceived.emit(chunk);
        return;
    }
    m_pending += chunk;

    // Handshake replies are fixed-length records, but TCP doesn't keep record
    // boundaries: consume whole records, hand any remainder to remoting.
    const Guard alive = m_life.guard();
    for (;;) {
        if (m_step == 1 || m_step == 2) {
            if (m_pending.size() < kAckRecordLen)
                return;
            if (!m_pending.starts_with(kMagic)) {
                fail(std::format("non-ROON bytes during handshake (step {})", m_step));
                return;
            }
            const uint8_t code = uint8_t(m_pending[5]);
            if (m_step == 1 && code == 0x80) {
                m_pending.erase(0, kAckRecordLen);
                m_step = 2;
                Bytes next(kMagic, 4);
                next += char(0x01);
                next += char(0x02);
                write(next);
                if (!alive)
                    return;
                continue;
            }
            if (m_step == 2 && code == 0x82) {
                if (m_pending.size() < kSessionRecordLen)
                    return;
                m_sessionId = m_pending.mid(6, 16);
                m_pending.erase(0, kSessionRecordLen);
                m_step = 3;
                write(connectRequest(m_clientBrokerId));
                if (!alive)
                    return;
                continue;
            }
            fail(std::format("unexpected handshake reply 0x{:02x} at step {}", code, m_step));
            return;
        }
        if (m_step == 3) {
            // The first bytes after our ConnectRequest are the ConnectResponse:
            // from here on everything is remoting.
            if (m_pending.empty())
                return;
            m_handshakeTimer.stop();
            m_state = State::Established;
            const Bytes rest = std::exchange(m_pending, {});
            established.emit();
            if (!alive)
                return;
            dataReceived.emit(rest);
            return;
        }
        return;
    }
}

void Connection::fail(const std::string &reason)
{
    if (m_state == State::Closed)
        return;
    m_state = State::Closed;
    m_handshakeTimer.stop();
    if (m_socket) {
        m_socket->onConnected = nullptr;
        m_socket->onData = nullptr;
        m_socket->onError = nullptr;
        m_socket->onDisconnected = nullptr;
        m_socket->abort();
        m_loop.deleteLater(std::move(m_socket));   // we may be inside its callback
    }
    closed.emit(reason);
}

} // namespace loom::intern2
