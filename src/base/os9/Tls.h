// A TLS 1.2 or 1.3 client for one connection. It moves bytes only: what comes from the network goes into received(), what has
// to go out comes from onSend. All of mbedTLS runs in one Worker, because a handshake takes a G3 a good part of a second.
#pragma once

#include "base/Loop.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace loom::base {

class TlsClient {
public:
    // `host` is what the certificate has to be for.
    explicit TlsClient(const std::string &host);
    ~TlsClient();
    TlsClient(const TlsClient &) = delete;
    TlsClient &operator=(const TlsClient &) = delete;

    void start();                         // once onSend reaches the network
    void received(std::string_view sealed);
    void peerClosed();                    // the connection ended, with or without a goodbye
    void write(std::string_view plain);   // may be called before start()

    std::function<void(std::string_view)> onSend;   // to the network
    std::function<void(std::string_view)> onData;   // for the user
    // Once, and nothing after it: "" when the peer is done, else why it failed. The client may be destroyed in it.
    std::function<void(const std::string &error)> onEnd;

    struct State;

private:
    void pump();
    static void step(const std::shared_ptr<State> &state);

    std::shared_ptr<State> m_state;
    Timer m_wait;   // for randomness, on a first start
    Lifetime m_life;
};

// Root certificates: `count` entries of {2 bytes size, subject, 2 bytes size, certificate}, all DER. Compiled in
// (tools/os9-roots.py), or a test's own.
struct TlsRoots {
    const uint8_t *data;
    size_t size;
    int64_t made;   // when, in seconds since 1970: no clock can be right that shows less
};
extern const TlsRoots kTlsRoots;
void setTlsRoots(const TlsRoots &roots);   // before the first connection

void endTls();   // before the loop goes: stops the task. Clients that are left get nothing any more.

struct TlsMemory {
    size_t used, peak, size;
};
TlsMemory tlsMemory();   // as of the last message that came back

} // namespace loom::base
