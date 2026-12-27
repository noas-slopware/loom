// Non-blocking sockets on the Loop: TCP client, Unix stream server/connection, UDP.
// Semantics follow the Qt classes they replace (QTcpSocket, QLocalServer/QLocalSocket, QUdpSocket):
// reads arrive as whole chunks (readyRead + readAll), writes are buffered and flushed as the fd
// allows, a remote close reports "The remote host closed the connection" and then disconnected.
// Any of these objects may be destroyed from inside its own callbacks.
#pragma once

#ifdef LOOM_OS9
#include "os9/Socket.h"   // the same classes for Mac OS 9
#else

#include "Bytes.h"
#include "Loop.h"
#include "Signal.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::base {

// A connected stream fd with buffered writes. Base of TcpClient and UnixConnection.
class StreamSocket {
public:
    virtual ~StreamSocket();
    StreamSocket(const StreamSocket &) = delete;
    StreamSocket &operator=(const StreamSocket &) = delete;

    bool isConnected() const { return m_fd >= 0 && m_connected; }
    int fd() const { return m_fd; }
    // Queue bytes; false when not connected.
    bool write(std::string_view data);
    size_t bytesToWrite() const { return m_out.size() - m_outPos; }
    // Flush what's queued, then close and report disconnected (QAbstractSocket::disconnectFromHost).
    void close();
    // Close now, drop the queue, no callbacks (QAbstractSocket::abort after disconnecting signals).
    void abort();
    std::string errorString() const { return m_error; }

    std::function<void(const Bytes &)> onData;
    std::function<void(const std::string &)> onError;
    std::function<void()> onDisconnected;

protected:
    explicit StreamSocket(Loop &loop);
    void attach(int fd);          // a connected fd: start reading
    void fail(const std::string &error);
    void closeFd();
    Loop &m_loop;
    int m_fd = -1;
    bool m_connected = false;
    std::unique_ptr<IoWatch> m_watch;
    std::string m_error;
    Lifetime m_life;

private:
    void onIo(uint32_t revents);
    void flush();
    void updateEvents();
    void finishClose();

    std::string m_out;
    size_t m_outPos = 0;
    bool m_closing = false;
};

class TcpClient : public StreamSocket {
public:
    enum class State { Unconnected, HostLookup, Connecting, Connected, Closed };

    explicit TcpClient(Loop &loop = Loop::instance());
    ~TcpClient() override;

    // Host name or IPv4/IPv6 literal. Names resolve on a worker thread; the loop never blocks.
    // timeoutMs 0 = the kernel's own connect timeout.
    void connectToHost(const std::string &host, uint16_t port, int timeoutMs = 0);
    State state() const { return m_state; }
    void setNoDelay(bool on) { m_noDelay = on; }       // TCP_NODELAY (QAbstractSocket::LowDelayOption)
    void setKeepAlive(bool on) { m_keepAlive = on; }   // SO_KEEPALIVE
    std::string peerAddress() const { return m_peer; }

    std::function<void()> onConnected;

private:
    void tryNext();
    void onConnectIo(uint32_t revents);
    void connectFailed(const std::string &error);

    State m_state = State::Unconnected;
    uint16_t m_port = 0;
    std::vector<std::string> m_candidates;   // numeric addresses still to try
    std::string m_lastError;
    std::string m_peer;
    bool m_noDelay = false;
    bool m_keepAlive = false;
    Timer m_timeout;
    Lifetime m_tcpLife;
};

class UnixConnection : public StreamSocket {
public:
    explicit UnixConnection(Loop &loop = Loop::instance());
    UnixConnection(int connectedFd, Loop &loop);   // takes ownership (accepted by UnixServer)
    // Client side (QLocalSocket::connectToServer); synchronous connect on a Unix socket.
    bool connectToPath(const std::string &path);
    // SO_PEERCRED uid of the peer, -1 when unknown.
    int peerUid() const;
};

// A connection accepted by TcpServer.
class TcpConnection : public StreamSocket {
public:
    TcpConnection(int connectedFd, Loop &loop);   // takes ownership
};

// A TCP listener on 127.0.0.1, for this machine only.
class TcpServer {
public:
    explicit TcpServer(Loop &loop = Loop::instance());
    ~TcpServer();
    TcpServer(const TcpServer &) = delete;
    TcpServer &operator=(const TcpServer &) = delete;

    bool listenLoopback(uint16_t port = 0);   // 0 = any free port
    uint16_t port() const { return m_port; }
    std::string errorString() const { return m_error; }
    std::function<void(std::unique_ptr<TcpConnection>)> onNewConnection;

private:
    Loop &m_loop;
    int m_fd = -1;
    uint16_t m_port = 0;
    std::string m_error;
    std::unique_ptr<IoWatch> m_watch;
    Lifetime m_life;
};

class UnixServer {
public:
    explicit UnixServer(Loop &loop = Loop::instance());
    ~UnixServer();   // closes and removes the socket file, like QLocalServer::close()
    UnixServer(const UnixServer &) = delete;
    UnixServer &operator=(const UnixServer &) = delete;

    // Bind and listen on `path` with `mode` (0700: QLocalServer::UserAccessOption). The socket is
    // created under a private temporary name, chmod'ed, then renamed into place, so it never
    // exists with wider permissions. A socket file nobody accepts on (a crashed daemon's) is
    // removed; one a live server accepts on makes listen() fail ("address in use").
    bool listen(const std::string &path, mode_t mode = 0700);
    void close();
    bool isListening() const { return m_fd >= 0; }
    std::string path() const { return m_path; }
    std::string errorString() const { return m_error; }
    // QLocalServer::removeServer(): unlink the file, whoever owns it.
    static bool removeServer(const std::string &path);

    std::function<void(std::unique_ptr<UnixConnection>)> onNewConnection;

private:
    Loop &m_loop;
    int m_fd = -1;
    std::string m_path;
    std::string m_error;
    std::unique_ptr<IoWatch> m_watch;
    Lifetime m_life;
};

class UdpSocket {
public:
    explicit UdpSocket(Loop &loop = Loop::instance());
    ~UdpSocket();
    UdpSocket(const UdpSocket &) = delete;
    UdpSocket &operator=(const UdpSocket &) = delete;

    // IPv4 any-address; SO_REUSEADDR (QUdpSocket::ShareAddress) and SO_BROADCAST (Qt sets it too).
    bool bind(uint16_t port = 0);
    bool isBound() const { return m_fd >= 0; }
    void close();
    void setMulticastTtl(int ttl);
    bool writeDatagram(std::string_view data, const std::string &ipv4, uint16_t port);
    uint16_t localPort() const;

    std::function<void(const Bytes &data, const std::string &senderIpv4, uint16_t senderPort)> onDatagram;

private:
    Loop &m_loop;
    int m_fd = -1;
    std::unique_ptr<IoWatch> m_watch;
    Lifetime m_life;
};

// Numeric IPv4 literal check.
bool isIpv4Literal(const std::string &host);
// Every up, non-loopback interface's IPv4 directed broadcast address (QNetworkInterface walk).
std::vector<std::string> ipv4BroadcastAddresses();
// getaddrinfo on a worker thread; cb runs on `loop`'s thread with numeric addresses (IPv4 first
// when ipv4Only is false) or an error string. Skipped when guard is set and expired.
void resolveHost(const std::string &host, bool ipv4Only,
                 std::function<void(std::vector<std::string> addresses, std::string error)> cb, Guard guard = {},
                 Loop &loop = Loop::instance());

} // namespace loom::base

#endif // LOOM_OS9
