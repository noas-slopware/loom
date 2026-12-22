#include "ImageServer.h"

#include "Rows.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>

namespace arc::loomapi {

using namespace loom::base;

namespace {

const size_t kMaxRequest = 16 * 1024;

const char *mimeOf(const std::string &d)
{
    if (d.starts_with("\x89PNG"))
        return "image/png";
    if (d.starts_with("GIF8"))
        return "image/gif";
    if (d.size() > 12 && d.starts_with("RIFF") && d.compare(8, 4, "WEBP") == 0)
        return "image/webp";
    return "image/jpeg";
}

int sizeOf(const std::string &digits)
{
    const bool number = !digits.empty() && digits.size() <= 4 && std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; });
    return number ? std::clamp(std::stoi(digits), 16, 4096) : 0;
}

// "/image/<key>.jpg", "/image/<key>.<aspect>_<size>.jpg", "/api/image/<key>?scale=fit&width=<w>&height=<h>": the key and
// ARC's scale; false for anything else.
bool parseTarget(const std::string &target, std::string &key, std::string &scale)
{
    const std::string api = "/api/image/", plain = "/image/";
    if (target.starts_with(api)) {
        const size_t q = target.find('?');
        key = target.substr(api.size(), q == std::string::npos ? q : q - api.size());
        int px = 0;
        if (q != std::string::npos)
            for (const std::string &arg : split(target.substr(q + 1), '&'))
                if (arg.starts_with("width=") || arg.starts_with("height="))
                    px = std::max(px, sizeOf(arg.substr(arg.find('=') + 1)));
        scale = px ? std::format("{}sq", px) : "original";
        return true;
    }
    if (!target.starts_with(plain) || !target.ends_with(".jpg"))
        return false;
    const std::string name = target.substr(plain.size(), target.size() - plain.size() - 4);
    const size_t dot = name.find('.');
    key = name.substr(0, dot);
    scale = "original";
    if (dot == std::string::npos)
        return true;
    const std::string want = name.substr(dot + 1);
    const size_t by = want.find("by"), bar = want.find('_');
    if (by == std::string::npos || bar == std::string::npos || by > bar)
        return false;
    const std::string a = want.substr(0, by), b = want.substr(by + 2, bar - by - 2);
    const int px = sizeOf(want.substr(bar + 1));
    if (!px || a.size() > 2 || b.size() > 2 || !sizeOf(a) || !sizeOf(b))
        return false;
    scale = a == b ? std::format("{}sq", px) : std::format("{}by{}_{}", a, b, px);
    return true;
}

} // namespace

ImageServer::ImageServer(Images &images) : m_images(images), m_token(toHex(randomBytes(16)))
{
    m_server.onNewConnection = [this](std::unique_ptr<TcpConnection> sock) { accept(std::move(sock)); };
}

bool ImageServer::start() { return m_server.listenLoopback(); }

std::string ImageServer::base() const { return std::format("http://127.0.0.1:{}/{}", m_server.port(), m_token); }

void ImageServer::accept(std::unique_ptr<TcpConnection> sock)
{
    const uint64_t id = ++m_next;
    TcpConnection *s = sock.get();
    m_clients[id].sock = std::move(sock);
    s->onData = [this, id](const Bytes &data) {
        auto &c = m_clients[id];
        c.in += data;
        if (c.in.size() > kMaxRequest)
            return c.sock->close();
        serve(id);
    };
    s->onDisconnected = [this, id] {
        Loop::instance().invokeLater([this, id] { m_clients.erase(id); }, m_life.guard());
    };
}

void ImageServer::serve(uint64_t id)
{
    const auto it = m_clients.find(id);
    if (it == m_clients.end() || it->second.busy)
        return;
    std::string &in = it->second.in;
    const size_t end = in.find("\r\n\r\n");
    if (end == std::string::npos)
        return;
    const std::string head = in.substr(0, end);
    in.erase(0, end + 4);
    it->second.busy = true;
    const auto line = split(head.substr(0, head.find("\r\n")), ' ');
    const std::string lower = toLowerAscii(head);
    const bool get = line.size() == 3 && line[0] == "GET", isHead = line.size() == 3 && line[0] == "HEAD";
    const bool keep = line.size() == 3 && (line[2] == "HTTP/1.1" ? lower.find("\r\nconnection: close") == std::string::npos
                                                                  : lower.find("\r\nconnection: keep-alive") != std::string::npos);
    const std::string token = "/" + m_token;
    if ((!get && !isHead) || !line[1].starts_with(token + "/"))
        return reply(id, 404, {}, false, false);
    answer(id, line[1].substr(token.size()), isHead, keep);
}

void ImageServer::answer(uint64_t id, const std::string &target, bool head, bool keepAlive)
{
    std::string key, scale;
    const std::string uri = parseTarget(target, key, scale) ? imageUriOf(key) : std::string();
    if (uri.empty())
        return reply(id, 404, {}, head, keepAlive);
    m_images.get(uri, scale, [this, id, head, keepAlive, g = m_life.guard()](bool ok, const std::string &path) {
        if (!g)
            return;
        const auto data = ok ? readFile(path) : std::nullopt;
        reply(id, data ? 200 : 404, data.value_or(std::string()), head, keepAlive);
    });
}

void ImageServer::reply(uint64_t id, int status, const std::string &body, bool head, bool keepAlive)
{
    const auto it = m_clients.find(id);
    if (it == m_clients.end() || !it->second.sock->isConnected())
        return;
    std::string out = status == 200 ? std::format("HTTP/1.1 200 OK\r\nContent-Type: {}\r\nCache-Control: private, max-age=31536000, immutable\r\n", mimeOf(body))
                                    : std::string("HTTP/1.1 404 Not Found\r\nCache-Control: no-store\r\n");
    out += std::format("Content-Length: {}\r\nConnection: {}\r\n\r\n", body.size(), keepAlive ? "keep-alive" : "close");
    if (!head)
        out += body;
    it->second.busy = false;
    it->second.sock->write(out);
    if (!keepAlive)
        return it->second.sock->close();
    // The next one, when the client sent it already. From the loop: a run of cached images must not nest.
    Loop::instance().invokeLater([this, id] { serve(id); }, m_life.guard());
}

} // namespace arc::loomapi
