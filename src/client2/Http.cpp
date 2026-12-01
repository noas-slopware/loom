#include "Http.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::client2 {

bool parseHttpUrl(const std::string &url, ParsedUrl &out)
{
    constexpr std::string_view scheme = "http://";
    if (!url.starts_with(scheme))
        return false;
    const std::string rest = url.substr(scheme.size());
    const size_t slash = rest.find('/');
    std::string hostport = rest.substr(0, slash);
    out.target = slash == std::string::npos ? "/" : rest.substr(slash);
    if (hostport.empty())
        return false;
    if (hostport.front() == '[') {   // [v6]:port
        const size_t close = hostport.find(']');
        if (close == std::string::npos)
            return false;
        out.host = hostport.substr(1, close - 1);
        if (close + 1 < hostport.size() && hostport[close + 1] == ':') {
            const auto p = base::parseInt32(hostport.substr(close + 2));
            if (!p || *p <= 0 || *p > 65535)
                return false;
            out.port = uint16_t(*p);
        }
        return true;
    }
    const size_t colon = hostport.rfind(':');
    if (colon != std::string::npos) {
        const auto p = base::parseInt32(hostport.substr(colon + 1));
        if (!p || *p <= 0 || *p > 65535)
            return false;
        out.port = uint16_t(*p);
        hostport.resize(colon);
    }
    out.host = hostport;
    return !out.host.empty();
}

struct HttpClient::Request {
    uint64_t id = 0;
    ParsedUrl url;
    Done done;
    std::unique_ptr<base::TcpClient> sock;
    std::string raw;
    std::unique_ptr<base::Timer> timer;
    bool finished = false;
};

HttpClient::HttpClient(base::Loop &loop, int maxParallel, int timeoutMs)
    : m_loop(loop)
    , m_maxParallel(std::max(1, maxParallel))
    , m_timeoutMs(timeoutMs)
{
}

HttpClient::~HttpClient()
{
    m_life.reset();
    cancelAll();
}

uint64_t HttpClient::get(const std::string &url, Done done)
{
    auto r = std::make_unique<Request>();
    if (!parseHttpUrl(url, r->url))
        return 0;
    r->id = m_nextId++;
    r->done = std::move(done);
    const uint64_t id = r->id;
    m_queue.push_back(std::move(r));
    m_loop.invokeLater([this] { pump(); }, m_life.guard());
    return id;
}

void HttpClient::cancel(uint64_t id)
{
    for (auto it = m_queue.begin(); it != m_queue.end(); ++it)
        if ((*it)->id == id) {
            m_queue.erase(it);
            return;
        }
    for (auto it = m_active.begin(); it != m_active.end(); ++it)
        if ((*it)->id == id) {
            (*it)->finished = true;
            if ((*it)->sock) {
                (*it)->sock->onData = nullptr;
                (*it)->sock->onError = nullptr;
                (*it)->sock->onDisconnected = nullptr;
                (*it)->sock->abort();
                m_loop.deleteLater(std::move((*it)->sock));
            }
            m_active.erase(it);
            m_loop.invokeLater([this] { pump(); }, m_life.guard());
            return;
        }
}

void HttpClient::cancelAll()
{
    m_queue.clear();
    for (auto &r : m_active)
        if (r->sock) {
            r->sock->onData = nullptr;
            r->sock->onError = nullptr;
            r->sock->onDisconnected = nullptr;
            r->sock->abort();
            m_loop.deleteLater(std::move(r->sock));
        }
    m_active.clear();
}

bool HttpClient::parseResponse(const std::string &raw, bool complete, HttpResponse &out)
{
    const size_t hend = raw.find("\r\n\r\n");
    if (hend == std::string::npos)
        return false;
    const std::string head = raw.substr(0, hend);
    const auto lines = base::split(head, "\r\n");
    if (lines.empty())
        return false;
    const auto parts = base::split(lines[0], ' ', true);
    if (parts.size() < 2 || !parts[0].starts_with("HTTP/1."))
        return complete;
    out.status = base::parseInt32(parts[1]).value_or(0);
    long contentLength = -1;
    bool chunked = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const size_t c = lines[i].find(':');
        if (c == std::string::npos)
            continue;
        const std::string name = base::toLowerAscii(base::trimmed(lines[i].substr(0, c)));
        const std::string value = base::trimmed(lines[i].substr(c + 1));
        if (name == "content-length")
            contentLength = long(base::parseInt64(value).value_or(-1));
        else if (name == "transfer-encoding" && base::containsIgnoreCaseAscii(value, "chunked"))
            chunked = true;
        else if (name == "content-type")
            out.contentType = value;
    }
    const std::string_view body(raw.data() + hend + 4, raw.size() - hend - 4);
    if (chunked) {
        base::Bytes decoded;
        size_t pos = 0;
        for (;;) {
            const size_t eol = body.find("\r\n", pos);
            if (eol == std::string_view::npos)
                return complete;   // truncated
            std::string sizeHex(body.substr(pos, eol - pos));
            if (const size_t semi = sizeHex.find(';'); semi != std::string::npos)
                sizeHex.resize(semi);
            const unsigned long n = std::strtoul(sizeHex.c_str(), nullptr, 16);
            pos = eol + 2;
            if (n == 0) {
                out.body = std::move(decoded);
                return true;
            }
            if (body.size() < pos + n + 2)
                return complete;
            decoded.append(body.substr(pos, n));
            pos += n + 2;
        }
    }
    if (contentLength >= 0) {
        if (long(body.size()) < contentLength)
            return complete;
        out.body = base::Bytes(body.substr(0, size_t(contentLength)));
        return true;
    }
    if (!complete)
        return false;
    out.body = base::Bytes(body);
    return true;
}

void HttpClient::finish(Request *r, HttpResponse resp)
{
    if (r->finished)
        return;
    r->finished = true;
    Done done = std::move(r->done);
    if (r->sock) {
        r->sock->onData = nullptr;
        r->sock->onError = nullptr;
        r->sock->onDisconnected = nullptr;
        r->sock->abort();
        m_loop.deleteLater(std::move(r->sock));
    }
    r->timer.reset();
    auto it = std::find_if(m_active.begin(), m_active.end(), [r](const auto &p) { return p.get() == r; });
    std::unique_ptr<Request> keep;
    if (it != m_active.end()) {
        keep = std::move(*it);
        m_active.erase(it);
    }
    const base::Guard g = m_life.guard();
    if (done)
        done(resp);
    if (g)
        m_loop.invokeLater([this] { pump(); }, m_life.guard());
    if (keep)
        m_loop.deleteLater(std::move(keep));
}

void HttpClient::pump()
{
    while (int(m_active.size()) < m_maxParallel && !m_queue.empty()) {
        std::unique_ptr<Request> owned = std::move(m_queue.front());
        m_queue.pop_front();
        Request *r = owned.get();
        m_active.push_back(std::move(owned));
        r->sock = std::make_unique<base::TcpClient>(m_loop);
        r->timer = std::make_unique<base::Timer>(m_loop);
        r->timer->setSingleShot(true);
        r->timer->setCallback([this, r] { finish(r, HttpResponse{0, "timed out", {}, {}}); });
        r->timer->start(m_timeoutMs);
        r->sock->setNoDelay(true);
        r->sock->onConnected = [r] {
            const bool v6 = r->url.host.find(':') != std::string::npos;
            const std::string host = (v6 ? "[" + r->url.host + "]" : r->url.host)
                                   + (r->url.port == 80 ? std::string() : ":" + std::to_string(r->url.port));
            r->sock->write("GET " + r->url.target + " HTTP/1.1\r\nHost: " + host
                           + "\r\nUser-Agent: loom-tui\r\nAccept: image/*\r\nConnection: close\r\n\r\n");
        };
        r->sock->onData = [this, r](const base::Bytes &b) {
            r->raw.append(b);
            HttpResponse resp;
            if (parseResponse(r->raw, false, resp))
                finish(r, std::move(resp));
        };
        r->sock->onError = [this, r](const std::string &e) {
            HttpResponse resp;
            if (parseResponse(r->raw, true, resp) && resp.status)
                finish(r, std::move(resp));
            else
                finish(r, HttpResponse{0, e, {}, {}});
        };
        r->sock->onDisconnected = [this, r] {
            HttpResponse resp;
            if (parseResponse(r->raw, true, resp) && resp.status)
                finish(r, std::move(resp));
            else
                finish(r, HttpResponse{0, "connection closed", {}, {}});
        };
        r->sock->connectToHost(r->url.host, r->url.port, m_timeoutMs);
    }
}

} // namespace loom::client2
