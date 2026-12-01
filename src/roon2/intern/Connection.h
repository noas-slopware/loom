// TCP 9332 + the ROON-magic handshake + DistributedBroker ConnectRequest.
// Ported from roon-internal-api/src/proto/connection.ts (MIT); the
// ConnectRequest bytes are the official client's, captured by that project
// (ProtocolVersion 28, ProtocolHash aaedd22e..., branch production).
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <memory>
#include <string>

namespace loom::intern2 {

using loom::base::Bytes;

class Connection {
public:
    enum class State { Idle, Connecting, Handshaking, Established, Closed };

    explicit Connection(loom::base::Loop &loop = loom::base::Loop::instance());
    ~Connection();
    Connection(const Connection &) = delete;
    Connection &operator=(const Connection &) = delete;

    // serverBrokerId: 16 bytes, see brokerIdFromCoreId().
    void open(const std::string &host, uint16_t port, const Bytes &serverBrokerId);
    void close();
    void send(const Bytes &bytes);

    State state() const { return m_state; }
    Bytes clientBrokerId() const { return m_clientBrokerId; }
    Bytes sessionId() const { return m_sessionId; }

    // core_id ("xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx") -> wire broker id:
    // the first three GUID groups are byte-reversed (.NET Guid.ToByteArray order).
    static Bytes brokerIdFromCoreId(const std::string &coreId);
    // The ConnectRequest we send, decoded (FseMessage.h): ProtocolVersion, ProtocolHash, ClientBranch, ...
    static loom::base::Json ourConnectRequest();

    loom::base::Signal<> established;
    loom::base::Signal<const Bytes &> dataReceived;   // remoting bytes, after the handshake
    loom::base::Signal<const Bytes &> bytesSent;      // everything we wrote (for recording)
    loom::base::Signal<const std::string &> closed;

private:
    void onConnected();
    void onReadyRead(const Bytes &chunk);
    void fail(const std::string &reason);
    void write(const Bytes &bytes);

    loom::base::Loop &m_loop;
    std::unique_ptr<loom::base::TcpClient> m_socket;
    loom::base::Timer m_handshakeTimer;
    State m_state = State::Idle;
    int m_step = 0;
    Bytes m_pending;
    Bytes m_serverBrokerId;
    Bytes m_clientBrokerId;
    Bytes m_sessionId;
    loom::base::Lifetime m_life;
};

} // namespace loom::intern2
