// Roon's "rnet" JSON link (Sooloos.RnetJsonClient, RoonBase): what Roon's client speaks to a Roon Bridge
// on its SOOD tcp_port (RoonBridge.cs, RoonBridgeUpdates.cs). Messages are
//   u32 BE total length (header included) | u32 BE type | body
// with type 0x80000001 a request (i32 BE request id, -1 for "no answer wanted", then UTF-8 JSON) and
// 0x80000002 a response (i32 BE request id, a flags byte with bit 0 = final, then UTF-8 JSON).
// 0x80000003 is a keepalive, 0x80000004 asks the other side for keepalives; the server only times a
// client out after it asked, and loomd doesn't ask (no idle traffic: a dead peer shows as a TCP close).
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace loom::roon2 {

class RnetJsonClient {
public:
    using Callback = std::function<void(const loom::base::Json &body, bool isFinal)>;

    explicit RnetJsonClient(loom::base::Loop &loop = loom::base::Loop::instance());
    ~RnetJsonClient();
    RnetJsonClient(const RnetJsonClient &) = delete;
    RnetJsonClient &operator=(const RnetJsonClient &) = delete;

    void connectTo(const std::string &host, uint16_t port, int timeoutMs = 10000);
    bool isConnected() const { return m_connected; }
    // A request; with a callback the response(s) come back to it (a subscription answers many times).
    void request(const loom::base::Json &body, Callback cb = {});
    void close();

    static loom::base::Bytes frame(uint32_t type, const loom::base::Bytes &body);

    loom::base::Signal<> connected;
    loom::base::Signal<const std::string &> disconnected;   // also a failed connect

private:
    void onData(const loom::base::Bytes &b);

    loom::base::Loop &m_loop;
    std::unique_ptr<loom::base::TcpClient> m_sock;
    bool m_connected = false;
    loom::base::Bytes m_in;
    int32_t m_nextRid = 0;
    std::map<int32_t, Callback> m_pending;
    loom::base::Lifetime m_life;
};

} // namespace loom::roon2
