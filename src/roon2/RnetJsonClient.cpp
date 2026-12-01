#include "RnetJsonClient.h"

namespace loom::roon2 {

using namespace loom::base;

namespace {
constexpr uint32_t kRequest = 0x80000001u;
constexpr uint32_t kResponse = 0x80000002u;

void be32(Bytes &out, uint32_t v)
{
    for (int s = 24; s >= 0; s -= 8)
        out += char((v >> s) & 0xff);
}
uint32_t readBe32(std::string_view b, size_t p)
{
    return (uint32_t(uint8_t(b[p])) << 24) | (uint32_t(uint8_t(b[p + 1])) << 16) | (uint32_t(uint8_t(b[p + 2])) << 8)
         | uint32_t(uint8_t(b[p + 3]));
}
} // namespace

RnetJsonClient::RnetJsonClient(Loop &loop) : m_loop(loop) {}

RnetJsonClient::~RnetJsonClient()
{
    if (m_sock) {
        m_sock->onConnected = nullptr;
        m_sock->onData = nullptr;
        m_sock->onError = nullptr;
        m_sock->onDisconnected = nullptr;
        m_sock->abort();
    }
}

Bytes RnetJsonClient::frame(uint32_t type, const Bytes &body)
{
    Bytes out;
    be32(out, uint32_t(body.size() + 8));
    be32(out, type);
    out += body;
    return out;
}

void RnetJsonClient::connectTo(const std::string &host, uint16_t port, int timeoutMs)
{
    close();
    m_sock = std::make_unique<TcpClient>(m_loop);
    TcpClient *s = m_sock.get();
    s->setNoDelay(true);
    s->onConnected = [this] {
        m_connected = true;
        connected.emit();
    };
    s->onData = [this](const Bytes &b) { onData(b); };
    auto down = [this](const std::string &why) {
        const bool was = m_sock != nullptr;
        m_connected = false;
        m_pending.clear();
        m_in.clear();
        if (m_sock) {
            m_sock->onConnected = nullptr;
            m_sock->onData = nullptr;
            m_sock->onError = nullptr;
            m_sock->onDisconnected = nullptr;
            m_loop.deleteLater(std::move(m_sock));   // we're inside its callback
        }
        if (was)
            disconnected.emit(why);
    };
    s->onError = [down](const std::string &e) { down(e); };
    s->onDisconnected = [down] { down("disconnected"); };
    s->connectToHost(host, port, timeoutMs);
}

void RnetJsonClient::close()
{
    m_connected = false;
    m_pending.clear();
    m_in.clear();
    if (m_sock) {
        m_sock->onConnected = nullptr;
        m_sock->onData = nullptr;
        m_sock->onError = nullptr;
        m_sock->onDisconnected = nullptr;
        m_sock->abort();
        m_loop.deleteLater(std::move(m_sock));
    }
}

void RnetJsonClient::request(const Json &body, Callback cb)
{
    if (!m_connected || !m_sock)
        return;
    int32_t rid = -1;
    if (cb) {
        rid = ++m_nextRid;
        m_pending[rid] = std::move(cb);
    }
    Bytes b;
    be32(b, uint32_t(rid));
    b += Bytes(dumpJson(body));
    m_sock->write(frame(kRequest, b));
}

void RnetJsonClient::onData(const Bytes &chunk)
{
    m_in += chunk;
    const Guard alive = m_life.guard();
    size_t p = 0;
    while (m_in.size() - p >= 8) {
        const uint32_t len = readBe32(m_in, p);
        if (len < 8) {   // garbage: drop the link
            close();
            disconnected.emit("bad frame");
            return;
        }
        if (m_in.size() - p < len)
            break;
        const uint32_t type = readBe32(m_in, p + 4);
        const std::string_view body(m_in.data() + p + 8, len - 8);
        p += len;
        if (type != kResponse || body.size() < 5)
            continue;   // keepalives, and anything else Roon's client ignores too
        const int32_t rid = int32_t(readBe32(body, 0));
        const bool isFinal = (uint8_t(body[4]) & 1) != 0;
        const Json j = parseJson(body.substr(5));
        const auto it = m_pending.find(rid);
        if (it == m_pending.end())
            continue;
        Callback cb = it->second;
        if (isFinal)
            m_pending.erase(it);
        cb(j, isFinal);
        if (!alive || !m_sock)
            return;
    }
    m_in.erase(0, p);
}

} // namespace loom::roon2
