#include "HttpFetch2.h"

#include <cerrno>
#include <cstring>
#include <format>
#include <memory>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

namespace loom::daemon2::net {

namespace {

struct Url {
    bool tls = false;
    std::string host, port, target, hostHeader;
};

std::optional<Url> parseUrl(const std::string &url)
{
    Url u;
    size_t at;
    if (url.starts_with("http://")) {
        at = 7;
    } else if (url.starts_with("https://")) {
        u.tls = true;
        at = 8;
    } else {
        return std::nullopt;
    }
    const size_t slash = url.find('/', at);
    u.hostHeader = url.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
    u.target = slash == std::string::npos ? "/" : url.substr(slash);
    std::string hp = u.hostHeader;
    if (hp.starts_with('[')) {   // [v6]:port
        const size_t close = hp.find(']');
        if (close == std::string::npos)
            return std::nullopt;
        u.host = hp.substr(1, close - 1);
        u.port = close + 1 < hp.size() && hp[close + 1] == ':' ? hp.substr(close + 2) : std::string();
    } else {
        const size_t colon = hp.rfind(':');
        u.host = colon == std::string::npos ? hp : hp.substr(0, colon);
        u.port = colon == std::string::npos ? std::string() : hp.substr(colon + 1);
    }
    if (u.port.empty())
        u.port = u.tls ? "443" : "80";
    if (u.host.empty())
        return std::nullopt;
    return u;
}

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

std::string lower(std::string s)
{
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}

std::optional<std::string> dechunk(std::string_view in)
{
    std::string out;
    for (;;) {
        const size_t eol = in.find("\r\n");
        if (eol == std::string_view::npos)
            return std::nullopt;
        size_t n = 0;
        try {
            n = std::stoul(std::string(in.substr(0, eol)), nullptr, 16);
        } catch (...) {
            return std::nullopt;
        }
        in.remove_prefix(eol + 2);
        if (n == 0)
            return out;
        if (in.size() < n + 2)
            return std::nullopt;
        out.append(in.substr(0, n));
        in.remove_prefix(n + 2);
    }
}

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
    std::string req = std::format("{} {} HTTP/1.1\r\nHost: {}\r\nConnection: close\r\n", method, u->target, u->hostHeader);
    for (const auto &[k, v] : headers)
        req += k + ": " + v + "\r\n";
    if (!body.empty() || method == "POST" || method == "PUT")
        req += std::format("Content-Length: {}\r\n", body.size());
    req += "\r\n";
    req += body;
    // Read until the answer is complete (Content-Length reached, the last chunk seen, or the peer closed): a server
    // that keeps the connection open despite "Connection: close" doesn't cost the timeout.
    std::string raw;
    if (!c.sendAll(req))
        return std::nullopt;
    for (;;) {
        const int r = c.readSome(raw);
        if (r < 0)
            return std::nullopt;
        if (r == 0)
            break;
        const size_t end = raw.find("\r\n\r\n");
        if (end == std::string::npos)
            continue;
        const std::string head = lower(raw.substr(0, end));
        if (head.find("\r\ntransfer-encoding:") != std::string::npos && head.find("chunked") != std::string::npos) {
            if (dechunk(std::string_view(raw).substr(end + 4)))
                break;
            continue;
        }
        if (const size_t cl = head.find("\r\ncontent-length:"); cl != std::string::npos) {
            const size_t n = size_t(std::strtoull(head.c_str() + cl + 17, nullptr, 10));
            if (raw.size() >= end + 4 + n)
                break;
            continue;
        }
        if (head.starts_with("http/1.1 204") || head.starts_with("http/1.1 304") || method == "HEAD")
            break;
    }
    const size_t sep = raw.find("\r\n\r\n");
    if (sep == std::string::npos || !raw.starts_with("HTTP/"))
        return std::nullopt;
    HttpResponse r;
    const size_t sp = raw.find(' ');
    if (sp == std::string::npos || sp > sep)
        return std::nullopt;
    r.status = std::atoi(raw.c_str() + sp + 1);
    size_t line = raw.find("\r\n") + 2;
    while (line < sep) {
        const size_t end = raw.find("\r\n", line);
        const std::string h = raw.substr(line, end - line);
        const size_t colon = h.find(':');
        if (colon != std::string::npos) {
            std::string v = h.substr(colon + 1);
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
                v.erase(0, 1);
            r.headers[lower(h.substr(0, colon))] = v;
        }
        line = end + 2;
    }
    r.body = raw.substr(sep + 4);
    if (const auto te = r.headers.find("transfer-encoding"); te != r.headers.end() && lower(te->second).find("chunked") != std::string::npos) {
        const auto d = dechunk(r.body);
        if (!d)
            return std::nullopt;
        r.body = *d;
    } else if (const auto cl = r.headers.find("content-length"); cl != r.headers.end()) {
        const size_t n = size_t(std::strtoull(cl->second.c_str(), nullptr, 10));
        if (r.body.size() < n)
            return std::nullopt;   // cut short
        r.body.resize(n);
    }
    return r;
}

} // namespace loom::daemon2::net
