#include "HttpFetch2.h"

#include "Http1.h"
#include "base/Loop.h"

#include <cerrno>
#include <cstring>
#include <memory>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

namespace loom::daemon2::net {

namespace {

int connectTo(const Url &u, int timeoutMs)
{
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (::getaddrinfo(u.host.c_str(), u.port.c_str(), &hints, &res) != 0 || !res)
        return -1;
    int fd = -1;
    for (addrinfo *a = res; a && fd < 0; a = a->ai_next) {
        fd = ::socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, a->ai_protocol);
        if (fd < 0)
            continue;
        if (::connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            pollfd p{fd, POLLOUT, 0};
            int err = 0;
            socklen_t len = sizeof err;
            if (errno != EINPROGRESS || ::poll(&p, 1, timeoutMs) != 1 || ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) {
                ::close(fd);
                fd = -1;
            }
        }
    }
    ::freeaddrinfo(res);
    return fd;
}

// One connection, plain or TLS, with a deadline on every wait.
class Conn {
public:
    Conn(int fd, int timeoutMs) : m_fd(fd), m_timeout(timeoutMs) {}
    ~Conn()
    {
        if (m_ssl) {
            SSL_shutdown(m_ssl);
            SSL_free(m_ssl);
        }
        if (m_ctx)
            SSL_CTX_free(m_ctx);
        if (m_fd >= 0)
            ::close(m_fd);
    }
    bool startTls(const std::string &host)
    {
        m_ctx = SSL_CTX_new(TLS_client_method());
        if (!m_ctx)
            return false;
        SSL_CTX_set_default_verify_paths(m_ctx);
        SSL_CTX_set_verify(m_ctx, SSL_VERIFY_PEER, nullptr);
        m_ssl = SSL_new(m_ctx);
        if (!m_ssl)
            return false;
        SSL_set_tlsext_host_name(m_ssl, host.c_str());
        SSL_set1_host(m_ssl, host.c_str());
        SSL_set_fd(m_ssl, m_fd);
        for (;;) {
            const int r = SSL_connect(m_ssl);
            if (r == 1)
                return true;
            const int e = SSL_get_error(m_ssl, r);
            if ((e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) || !wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT))
                return false;
        }
    }
    bool sendAll(std::string_view d)
    {
        while (!d.empty()) {
            ssize_t w;
            if (m_ssl) {
                const int r = SSL_write(m_ssl, d.data(), int(d.size()));
                if (r <= 0) {
                    const int e = SSL_get_error(m_ssl, r);
                    if ((e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) || !wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT))
                        return false;
                    continue;
                }
                w = r;
            } else {
                w = ::send(m_fd, d.data(), d.size(), MSG_NOSIGNAL);
                if (w < 0) {
                    if ((errno != EAGAIN && errno != EWOULDBLOCK) || !wait(POLLOUT))
                        return false;
                    continue;
                }
            }
            d.remove_prefix(size_t(w));
        }
        return true;
    }
    // Some bytes into `out`: > 0 read, 0 the peer closed, < 0 a timeout or an error.
    int readSome(std::string &out)
    {
        char buf[16384];
        for (;;) {
            if (m_ssl) {
                const int r = SSL_read(m_ssl, buf, sizeof buf);
                if (r > 0) {
                    out.append(buf, size_t(r));
                    return r;
                }
                const int e = SSL_get_error(m_ssl, r);
                if (e == SSL_ERROR_ZERO_RETURN)
                    return 0;
                if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) {
                    if (!wait(e == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT))
                        return -1;
                    continue;
                }
                return 0;   // closed without close_notify: what came is what there is
            }
            const ssize_t r = ::recv(m_fd, buf, sizeof buf, 0);
            if (r > 0) {
                out.append(buf, size_t(r));
                return int(r);
            }
            if (r == 0)
                return 0;
            if ((errno != EAGAIN && errno != EWOULDBLOCK) || !wait(POLLIN))
                return -1;
        }
    }

private:
    bool wait(short events)
    {
        pollfd p{m_fd, events, 0};
        return ::poll(&p, 1, m_timeout) == 1;
    }
    int m_fd;
    int m_timeout;
    SSL_CTX *m_ctx = nullptr;
    SSL *m_ssl = nullptr;
};

} // namespace

std::optional<HttpResponse> httpFetch(const std::string &method, const std::string &url,
                                      const std::vector<std::pair<std::string, std::string>> &headers, const std::string &body, int timeoutMs)
{
    const auto u = parseUrl(url);
    if (!u)
        return std::nullopt;
    const int fd = connectTo(*u, timeoutMs);
    if (fd < 0)
        return std::nullopt;
    Conn c(fd, timeoutMs);
    if (u->tls && !c.startTls(u->host))
        return std::nullopt;
    if (!c.sendAll(requestText(method, *u, headers, body)))
        return std::nullopt;
    ResponseReader answer(method);
    std::string in;
    for (;;) {
        in.clear();
        const int r = c.readSome(in);
        if (r < 0)
            return std::nullopt;
        if (r == 0 || answer.add(in))
            return answer.take();
    }
}

void httpFetchAsync(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done)
{
    std::thread([&loop, request = std::move(request), done = std::move(done)]() mutable {
        auto r = httpFetch(request.method, request.url, request.headers, request.body, request.timeoutMs);
        loop.post([r = std::move(r), done = std::move(done)]() mutable { done(std::move(r)); });
    }).detach();
}

} // namespace loom::daemon2::net
