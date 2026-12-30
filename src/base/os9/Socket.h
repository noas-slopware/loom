// TCP, UDP and DNS on Open Transport: base/Socket.h without the Unix sockets and the local server. Same semantics: whole chunks in,
// buffered writes out, every outcome from the loop, and any object may be destroyed from inside its own callback.
#pragma once

#include "../Bytes.h"
#include "../Loop.h"
#include "../Signal.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class TEndpoint;

namespace loom::base {

class TcpClient {
public:
    enum class State { Unconnected, HostLookup, Connecting, Connected, Closed };

    explicit TcpClient(Loop &loop = Loop::instance());
    ~TcpClient();
    TcpClient(const TcpClient &) = delete;
    TcpClient &operator=(const TcpClient &) = delete;

    void connectToHost(const std::string &host, uint16_t port, int timeoutMs = 0);
    State state() const { return m_state; }
    bool isConnected() const { return m_ep && m_state == State::Connected; }
    void setNoDelay(bool on) { m_noDelay = on; }
    void setKeepAlive(bool on) { m_keepAlive = on; }
    std::string peerAddress() const { return m_peer; }
    std::string errorString() const { return m_error; }

    bool write(std::string_view data);
    size_t bytesToWrite() const { return m_out.size() - m_outPos; }
    void close();   // flush, then close and report disconnected
    void finishWriting();       // tells the other side that nothing more comes; onData goes on. Call it with nothing queued.
    void setReading(bool on);   // off: nothing is taken from the network, and the other side has to wait
    void abort();   // close now, no callbacks

    std::function<void()> onConnected;
    std::function<void(const Bytes &)> onData;
    std::function<void(const std::string &)> onError;
    std::function<void()> onDisconnected;
    std::function<void()> onWritten;   // everything that was queued is on its way

private:
    void tryNext();
    void connectFailed(const std::string &error);
    void established();
    void onEvent();
    void receive();
    bool deliver();
    void flush();
    void finishClose();
    void fail(const std::string &error);
    void drop();

    Loop &m_loop;
    State m_state = State::Unconnected;
    TEndpoint *m_ep = nullptr;
    std::unique_ptr<Loop::Source> m_source;   // outlives m_ep: the notifier calls it
    uint16_t m_port = 0;
    std::vector<std::string> m_candidates;
    std::string m_peer, m_error, m_out;
    size_t m_outPos = 0;
    Bytes m_in;   // received, not handed over yet
    size_t m_inPos = 0;
    std::string m_ended;   // why nothing comes after m_in
    bool m_noDelay = false, m_keepAlive = false, m_closing = false, m_paused = false;
    Timer m_timeout;
    Lifetime m_life;
};

class UdpSocket {
public:
    explicit UdpSocket(Loop &loop = Loop::instance()) : m_loop(loop) {}
    ~UdpSocket();
    UdpSocket(const UdpSocket &) = delete;
    UdpSocket &operator=(const UdpSocket &) = delete;

    bool bind(uint16_t port = 0);
    bool isBound() const { return m_ep != nullptr; }
    void close();
    void setMulticastTtl(int ttl);
    bool writeDatagram(std::string_view data, const std::string &ipv4, uint16_t port);
    uint16_t localPort() const { return m_port; }

    std::function<void(const Bytes &data, const std::string &senderIpv4, uint16_t senderPort)> onDatagram;

private:
    void receive();

    Loop &m_loop;
    TEndpoint *m_ep = nullptr;
    std::unique_ptr<Loop::Source> m_source;
    uint16_t m_port = 0;
    Lifetime m_life;
};

// Opens Open Transport for this application, once; 0 or its error. For code that calls it directly.
long startOpenTransport();
// TCP/IP was taken away and is back, maybe with another address. What was open before is closed for good.
Signal<> &networkReloaded();
bool isIpv4Literal(const std::string &host);
// The broadcast address of every interface that is up.
std::vector<std::string> ipv4BroadcastAddresses();
// Through the system's own resolver (the TCP/IP control panel's name servers), IPv4 only.
void resolveHost(const std::string &host, bool ipv4Only,
                 std::function<void(std::vector<std::string> addresses, std::string error)> cb, Guard guard = {},
                 Loop &loop = Loop::instance());

} // namespace loom::base
