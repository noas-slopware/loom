#include "Socket.h"

#include "Log.h"
#include "System.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <ifaddrs.h>
#include <algorithm>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace loom::base {

namespace {

std::string errnoString(int e)
{
    switch (e) {
    case ECONNREFUSED: return "Connection refused";
    case ETIMEDOUT: return "Network operation timed out";
    case EHOSTUNREACH: return "No route to host";
    case ENETUNREACH: return "Network unreachable";
    case ECONNRESET: return "The remote host closed the connection";
    case EPIPE: return "The remote host closed the connection";
    default: return std::strerror(e);
    }
}

bool fillSockaddr(const std::string &host, uint16_t port, sockaddr_storage &ss, socklen_t &len)
{
    std::memset(&ss, 0, sizeof ss);
    auto *v4 = reinterpret_cast<sockaddr_in *>(&ss);
    if (inet_pton(AF_INET, host.c_str(), &v4->sin_addr) == 1) {
        v4->sin_family = AF_INET;
        v4->sin_port = htons(port);
        len = sizeof(sockaddr_in);
        return true;
    }
    auto *v6 = reinterpret_cast<sockaddr_in6 *>(&ss);
    std::string h = host;
    if (h.size() > 2 && h.front() == '[' && h.back() == ']')
        h = h.substr(1, h.size() - 2);
    if (inet_pton(AF_INET6, h.c_str(), &v6->sin6_addr) == 1) {
        v6->sin6_family = AF_INET6;
        v6->sin6_port = htons(port);
        len = sizeof(sockaddr_in6);
        return true;
    }
    return false;
}

bool fillUnixAddr(const std::string &path, sockaddr_un &addr, socklen_t &len)
{
    std::memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    if (path.empty() || path.size() >= sizeof addr.sun_path)
        return false;   // never truncate a path: that would be another socket
    std::memcpy(addr.sun_path, path.data(), path.size());
    len = socklen_t(offsetof(sockaddr_un, sun_path) + path.size() + 1);
    return true;
}

} // namespace

// ---- StreamSocket --------------------------------------------------------------------------------

StreamSocket::StreamSocket(Loop &loop) : m_loop(loop) {}

StreamSocket::~StreamSocket()
{
    m_life.reset();
    m_watch.reset();
    if (m_fd >= 0)
        ::close(m_fd);
}

void StreamSocket::attach(int fd)
{
    m_fd = fd;
    m_connected = true;
    m_closing = false;
    m_watch = std::make_unique<IoWatch>(fd, EPOLLIN | EPOLLRDHUP, [this](uint32_t ev) { onIo(ev); }, m_loop);
    updateEvents();
}

void StreamSocket::closeFd()
{
    m_watch.reset();
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_connected = false;
    m_out.clear();
    m_outPos = 0;
}

void StreamSocket::abort()
{
    m_closing = false;
    closeFd();
}

void StreamSocket::fail(const std::string &error)
{
    m_error = error;
    const bool wasConnected = m_connected;
    closeFd();
    const Guard g = m_life.guard();
    if (onError) {
        const auto cb = onError;
        cb(error);
    }
    if (!g)
        return;
    if (wasConnected && onDisconnected) {
        const auto cb = onDisconnected;
        cb();
    }
}

void StreamSocket::finishClose()
{
    ::shutdown(m_fd, SHUT_WR);
    closeFd();
    m_closing = false;
    if (onDisconnected) {
        const auto cb = onDisconnected;
        cb();
    }
}

bool StreamSocket::write(std::string_view data)
{
    if (!isConnected() || m_closing)
        return false;
    if (data.empty())
        return true;
    if (m_outPos > 0 && m_outPos >= m_out.size() / 2) {
        m_out.erase(0, m_outPos);
        m_outPos = 0;
    }
    m_out.append(data);
    flush();
    return true;
}

void StreamSocket::flush()
{
    while (m_fd >= 0 && m_outPos < m_out.size()) {
        const ssize_t n = ::send(m_fd, m_out.data() + m_outPos, m_out.size() - m_outPos, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            // Report from the loop: write() may be called from inside a caller that can't take
            // being destroyed right now.
            const std::string err = errnoString(errno);
            m_loop.invokeLater([this, err] { if (m_fd >= 0) fail(err); }, m_life.guard());
            m_out.clear();
            m_outPos = 0;
            break;
        }
        m_outPos += size_t(n);
    }
    if (m_outPos >= m_out.size()) {
        m_out.clear();
        m_outPos = 0;
    }
    updateEvents();
}

void StreamSocket::updateEvents()
{
    if (!m_watch)
        return;
    uint32_t ev = EPOLLIN | EPOLLRDHUP;
    if (m_outPos < m_out.size())
        ev |= EPOLLOUT;   // only while something waits: a writable socket would spin the loop
    m_watch->setEvents(ev);
}

void StreamSocket::close()
{
    if (m_fd < 0)
        return;
    if (bytesToWrite() == 0) {
        finishClose();
        return;
    }
    m_closing = true;   // finishes in onIo once the queue drains
}

void StreamSocket::onIo(uint32_t revents)
{
    const Guard g = m_life.guard();
    if (revents & EPOLLOUT) {
        flush();
        if (m_closing && bytesToWrite() == 0) {
            finishClose();
            return;
        }
    }
    if (revents & (EPOLLIN | EPOLLRDHUP | EPOLLHUP | EPOLLERR)) {
        Bytes chunk;
        bool eof = false;
        int err = 0;
        char buf[65536];
        for (;;) {
            const ssize_t n = ::recv(m_fd, buf, sizeof buf, 0);
            if (n > 0) {
                chunk.append(buf, size_t(n));
                continue;
            }
            if (n == 0) {
                eof = true;
                break;
            }
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                err = errno;
            break;
        }
        if (!chunk.empty() && onData) {
            const auto cb = onData;
            cb(chunk);
            if (!g || m_fd < 0)
                return;
        }
        if (err) {
            fail(errnoString(err));
            return;
        }
        if (eof) {
            fail("The remote host closed the connection");
            return;
        }
        if (revents & EPOLLERR) {
            int soerr = 0;
            socklen_t l = sizeof soerr;
            getsockopt(m_fd, SOL_SOCKET, SO_ERROR, &soerr, &l);
            fail(errnoString(soerr ? soerr : EIO));
            return;
        }
    }
}

// ---- TcpClient -----------------------------------------------------------------------------------

TcpClient::TcpClient(Loop &loop) : StreamSocket(loop), m_timeout(loop)
{
    m_timeout.setSingleShot(true);
    m_timeout.setCallback([this] {
        if (m_state == State::Connecting || m_state == State::HostLookup)
            connectFailed("Network operation timed out");
    });
}

TcpClient::~TcpClient()
{
    m_tcpLife.reset();
}

void TcpClient::connectToHost(const std::string &host, uint16_t port, int timeoutMs)
{
    abort();
    m_port = port;
    m_candidates.clear();
    m_lastError.clear();
    if (timeoutMs > 0)
        m_timeout.start(timeoutMs);
    sockaddr_storage ss;
    socklen_t len;
    if (fillSockaddr(host, port, ss, len)) {
        m_candidates.push_back(host);
        m_state = State::Connecting;
        // Connect from the loop, so every outcome reaches the caller asynchronously, like Qt.
        m_loop.invokeLater([this] { tryNext(); }, m_tcpLife.guard());
        return;
    }
    m_state = State::HostLookup;
    resolveHost(
        host, false,
        [this](std::vector<std::string> addrs, std::string error) {
            if (m_state != State::HostLookup)
                return;
            if (addrs.empty()) {
                connectFailed(error.empty() ? "Host not found" : error);
                return;
            }
            m_candidates = std::move(addrs);
            m_state = State::Connecting;
            tryNext();
        },
        m_tcpLife.guard(), m_loop);
}

void TcpClient::tryNext()
{
    if (m_state != State::Connecting)
        return;
    while (!m_candidates.empty()) {
        const std::string addr = m_candidates.front();
        m_candidates.erase(m_candidates.begin());
        sockaddr_storage ss;
        socklen_t len;
        if (!fillSockaddr(addr, m_port, ss, len))
            continue;
        const int fd = ::socket(ss.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            m_lastError = errnoString(errno);
            continue;
        }
        const int one = 1;
        if (m_noDelay)
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        if (m_keepAlive)
            setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);
        const int r = ::connect(fd, reinterpret_cast<sockaddr *>(&ss), len);
        if (r < 0 && errno != EINPROGRESS) {
            m_lastError = errnoString(errno);
            ::close(fd);
            continue;
        }
        m_fd = fd;
        m_peer = addr;
        m_watch = std::make_unique<IoWatch>(fd, EPOLLOUT, [this](uint32_t ev) { onConnectIo(ev); }, m_loop);
        return;
    }
    connectFailed(m_lastError.empty() ? "Connection refused" : m_lastError);
}

void TcpClient::onConnectIo(uint32_t)
{
    int soerr = 0;
    socklen_t l = sizeof soerr;
    if (getsockopt(m_fd, SOL_SOCKET, SO_ERROR, &soerr, &l) < 0)
        soerr = errno;
    if (soerr != 0) {
        m_lastError = errnoString(soerr);
        m_watch.reset();   // inside its own callback: allowed
        ::close(m_fd);
        m_fd = -1;
        tryNext();
        return;
    }
    m_timeout.stop();
    m_state = State::Connected;
    const int fd = m_fd;
    m_watch.reset();
    attach(fd);
    if (onConnected) {
        const auto cb = onConnected;
        cb();
    }
}

void TcpClient::connectFailed(const std::string &error)
{
    m_timeout.stop();
    m_state = State::Closed;
    m_candidates.clear();
    m_watch.reset();
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
    m_error = error;
    if (onError) {
        const auto cb = onError;
        cb(error);
    }
}

// ---- UnixConnection ------------------------------------------------------------------------------

UnixConnection::UnixConnection(Loop &loop) : StreamSocket(loop) {}

UnixConnection::UnixConnection(int connectedFd, Loop &loop) : StreamSocket(loop)
{
    attach(connectedFd);
}

bool UnixConnection::connectToPath(const std::string &path)
{
    abort();
    sockaddr_un addr;
    socklen_t len;
    if (!fillUnixAddr(path, addr, len)) {
        m_error = "socket path too long";
        return false;
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        m_error = errnoString(errno);
        return false;
    }
    if (::connect(fd, reinterpret_cast<sockaddr *>(&addr), len) < 0) {
        m_error = errnoString(errno);
        ::close(fd);
        return false;
    }
    const int flags = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    attach(fd);
    return true;
}

int UnixConnection::peerUid() const
{
    ucred cred{};
    socklen_t l = sizeof cred;
    if (m_fd < 0 || getsockopt(m_fd, SOL_SOCKET, SO_PEERCRED, &cred, &l) < 0)
        return -1;
    return int(cred.uid);
}

// ---- UnixServer ----------------------------------------------------------------------------------

UnixServer::UnixServer(Loop &loop) : m_loop(loop) {}

UnixServer::~UnixServer()
{
    m_life.reset();
    close();
}

bool UnixServer::removeServer(const std::string &path)
{
    return ::unlink(path.c_str()) == 0 || errno == ENOENT;
}

bool UnixServer::listen(const std::string &path, mode_t mode)
{
    close();
    sockaddr_un addr;
    socklen_t len;
    if (!fillUnixAddr(path, addr, len)) {
        m_error = "socket path too long";
        return false;
    }
    struct stat st {};
    if (::lstat(path.c_str(), &st) == 0) {
        if (!S_ISSOCK(st.st_mode)) {
            m_error = "address in use (not a socket)";
            return false;
        }
        // Somebody listening? A refused connect means a stale file from a dead server.
        const int probe = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        const bool live = probe >= 0 && ::connect(probe, reinterpret_cast<sockaddr *>(&addr), len) == 0;
        if (probe >= 0)
            ::close(probe);
        if (live) {
            m_error = "address in use";
            return false;
        }
        ::unlink(path.c_str());
    }

    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        m_error = errnoString(errno);
        return false;
    }
    // Bind under a private name in a 0700 directory, chmod, then rename into place.
    std::string tmpDir = dirName(path) + "/.lsXXXXXX";
    std::string bindPath;
    bool viaTemp = false;
    if (mkdtemp(tmpDir.data())) {
        bindPath = tmpDir + "/s";
        sockaddr_un tmpAddr;
        socklen_t tmpLen;
        if (fillUnixAddr(bindPath, tmpAddr, tmpLen) && ::bind(fd, reinterpret_cast<sockaddr *>(&tmpAddr), tmpLen) == 0) {
            viaTemp = true;
        } else {
            ::rmdir(tmpDir.c_str());
        }
    }
    if (viaTemp) {
        if (::chmod(bindPath.c_str(), mode) < 0 || ::rename(bindPath.c_str(), path.c_str()) < 0) {
            m_error = errnoString(errno);
            ::unlink(bindPath.c_str());
            ::rmdir(tmpDir.c_str());
            ::close(fd);
            return false;
        }
        ::rmdir(tmpDir.c_str());
    } else {
        // The private name would not fit sun_path: bind in place and chmod right away.
        if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), len) < 0) {
            m_error = errnoString(errno);
            ::close(fd);
            return false;
        }
        ::chmod(path.c_str(), mode);
    }
    if (::listen(fd, 50) < 0) {
        m_error = errnoString(errno);
        ::close(fd);
        ::unlink(path.c_str());
        return false;
    }
    m_fd = fd;
    m_path = path;
    m_watch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) {
        const Guard g = m_life.guard();
        for (;;) {
            const int c = ::accept4(m_fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (c < 0) {
                if (errno == EINTR)
                    continue;
                return;
            }
            auto conn = std::make_unique<UnixConnection>(c, m_loop);
            if (onNewConnection) {
                const auto cb = onNewConnection;
                cb(std::move(conn));
            }
            if (!g || m_fd < 0)
                return;
        }
    }, m_loop);
    return true;
}

void UnixServer::close()
{
    m_watch.reset();
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
        if (!m_path.empty())
            ::unlink(m_path.c_str());
    }
}

// ---- TcpServer -----------------------------------------------------------------------------------

TcpConnection::TcpConnection(int connectedFd, Loop &loop) : StreamSocket(loop) { attach(connectedFd); }

TcpServer::TcpServer(Loop &loop) : m_loop(loop) {}

TcpServer::~TcpServer()
{
    m_watch.reset();
    if (m_fd >= 0)
        ::close(m_fd);
}

bool TcpServer::listenLoopback(uint16_t port)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    socklen_t len = sizeof addr;
    if (fd < 0 || ::bind(fd, reinterpret_cast<sockaddr *>(&addr), len) < 0 || ::listen(fd, 50) < 0
        || ::getsockname(fd, reinterpret_cast<sockaddr *>(&addr), &len) < 0) {
        m_error = errnoString(errno);
        if (fd >= 0)
            ::close(fd);
        return false;
    }
    m_fd = fd;
    m_port = ntohs(addr.sin_port);
    m_watch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) {
        const Guard g = m_life.guard();
        while (g) {
            const int c = ::accept4(m_fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (c < 0) {
                if (errno == EINTR)
                    continue;
                return;
            }
            auto conn = std::make_unique<TcpConnection>(c, m_loop);
            if (onNewConnection)
                onNewConnection(std::move(conn));
        }
    }, m_loop);
    return true;
}

// ---- UdpSocket -----------------------------------------------------------------------------------

UdpSocket::UdpSocket(Loop &loop) : m_loop(loop) {}

UdpSocket::~UdpSocket()
{
    m_life.reset();
    close();
}

bool UdpSocket::bind(uint16_t port)
{
    close();
    const int fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return false;
    const int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0) {
        ::close(fd);
        return false;
    }
    m_fd = fd;
    m_watch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) {
        const Guard g = m_life.guard();
        char buf[65536];
        for (;;) {
            sockaddr_in from{};
            socklen_t fl = sizeof from;
            const ssize_t n = ::recvfrom(m_fd, buf, sizeof buf, 0, reinterpret_cast<sockaddr *>(&from), &fl);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                return;
            }
            char ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            if (onDatagram) {
                const auto cb = onDatagram;
                cb(Bytes(buf, size_t(n)), ip, ntohs(from.sin_port));
            }
            if (!g || m_fd < 0)
                return;
        }
    }, m_loop);
    return true;
}

void UdpSocket::close()
{
    m_watch.reset();
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

void UdpSocket::setMulticastTtl(int ttl)
{
    if (m_fd < 0)
        return;
    const unsigned char t = static_cast<unsigned char>(ttl);
    setsockopt(m_fd, IPPROTO_IP, IP_MULTICAST_TTL, &t, sizeof t);
}

bool UdpSocket::writeDatagram(std::string_view data, const std::string &ipv4, uint16_t port)
{
    if (m_fd < 0)
        return false;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, ipv4.c_str(), &a.sin_addr) != 1)
        return false;
    return ::sendto(m_fd, data.data(), data.size(), MSG_NOSIGNAL, reinterpret_cast<sockaddr *>(&a), sizeof a)
        == ssize_t(data.size());
}

uint16_t UdpSocket::localPort() const
{
    sockaddr_in a{};
    socklen_t l = sizeof a;
    if (m_fd < 0 || getsockname(m_fd, reinterpret_cast<sockaddr *>(&a), &l) < 0)
        return 0;
    return ntohs(a.sin_port);
}

// ---- helpers -------------------------------------------------------------------------------------

bool isIpv4Literal(const std::string &host)
{
    in_addr a{};
    return inet_pton(AF_INET, host.c_str(), &a) == 1;
}

std::vector<std::string> ipv4BroadcastAddresses()
{
    std::vector<std::string> out;
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) < 0)
        return out;
    for (ifaddrs *i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET)
            continue;
        if (!(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_BROADCAST))
            continue;
        if (!i->ifa_broadaddr)
            continue;
        char ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_broadaddr)->sin_addr, ip, sizeof ip);
        out.emplace_back(ip);
    }
    freeifaddrs(list);
    return out;
}

void resolveHost(const std::string &host, bool ipv4Only,
                 std::function<void(std::vector<std::string>, std::string)> cb, Guard guard, Loop &loop)
{
    const bool guarded = guard.isSet();
    std::thread([host, ipv4Only, cb = std::move(cb), guard, guarded, &loop]() mutable {
        addrinfo hints{};
        hints.ai_family = ipv4Only ? AF_INET : AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_flags = AI_ADDRCONFIG;
        addrinfo *res = nullptr;
        const int r = getaddrinfo(host.c_str(), nullptr, &hints, &res);
        std::vector<std::string> v4, v6;
        std::string error;
        if (r != 0) {
            error = r == EAI_NONAME || r == EAI_NODATA ? "Host not found" : gai_strerror(r);
        } else {
            for (addrinfo *a = res; a; a = a->ai_next) {
                char ip[INET6_ADDRSTRLEN] = {};
                if (a->ai_family == AF_INET) {
                    inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(a->ai_addr)->sin_addr, ip, sizeof ip);
                    if (std::find(v4.begin(), v4.end(), ip) == v4.end())
                        v4.emplace_back(ip);
                } else if (a->ai_family == AF_INET6) {
                    inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6 *>(a->ai_addr)->sin6_addr, ip, sizeof ip);
                    if (std::find(v6.begin(), v6.end(), ip) == v6.end())
                        v6.emplace_back(ip);
                }
            }
            freeaddrinfo(res);
        }
        v4.insert(v4.end(), v6.begin(), v6.end());
        loop.post([cb = std::move(cb), guard, guarded, addrs = std::move(v4), error = std::move(error)]() mutable {
            if (guarded && !guard)
                return;
            cb(std::move(addrs), std::move(error));
        });
    }).detach();
}

} // namespace loom::base
