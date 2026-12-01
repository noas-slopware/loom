#include "WebSocket.h"

#include "Strings.h"
#include "System.h"

#include <cstring>

namespace loom::base {

// ---- SHA-1 (FIPS 180-4), for the handshake only ---------------------------------------------------

std::array<uint8_t, 20> sha1(std::string_view data)
{
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    auto rol = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
    std::string msg(data);
    const uint64_t bitLen = uint64_t(data.size()) * 8;
    msg += char(0x80);
    while (msg.size() % 64 != 56)
        msg += '\0';
    for (int i = 7; i >= 0; --i)
        msg += char((bitLen >> (i * 8)) & 0xff);
    for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(uint8_t(msg[chunk + 4 * i])) << 24) | (uint32_t(uint8_t(msg[chunk + 4 * i + 1])) << 16)
                 | (uint32_t(uint8_t(msg[chunk + 4 * i + 2])) << 8) | uint32_t(uint8_t(msg[chunk + 4 * i + 3]));
        for (int i = 16; i < 80; ++i)
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::array<uint8_t, 20> out{};
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j)
            out[size_t(i * 4 + j)] = uint8_t(h[i] >> (24 - 8 * j));
    return out;
}

namespace ws {

std::string acceptKey(std::string_view key)
{
    const auto digest = sha1(std::string(key) + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return base64Encode(std::string_view(reinterpret_cast<const char *>(digest.data()), digest.size()));
}

Bytes encodeFrame(uint8_t opcode, std::string_view payload, std::optional<std::array<uint8_t, 4>> mask, bool fin)
{
    Bytes out;
    out.reserve(payload.size() + 14);
    out += char((fin ? 0x80 : 0) | (opcode & 0x0f));
    const uint8_t maskBit = mask ? 0x80 : 0;
    const uint64_t n = payload.size();
    if (n < 126) {
        out += char(maskBit | uint8_t(n));
    } else if (n <= 0xffff) {
        out += char(maskBit | 126);
        out += char((n >> 8) & 0xff);
        out += char(n & 0xff);
    } else {
        out += char(maskBit | 127);
        for (int i = 7; i >= 0; --i)
            out += char((n >> (i * 8)) & 0xff);
    }
    if (mask) {
        for (uint8_t b : *mask)
            out += char(b);
        const size_t start = out.size();
        out.append(payload);
        for (size_t i = 0; i < payload.size(); ++i)
            out[start + i] = char(uint8_t(out[start + i]) ^ (*mask)[i % 4]);
    } else {
        out.append(payload);
    }
    return out;
}

bool FrameDecoder::push(std::string_view bytes, std::vector<Frame> &out)
{
    if (m_pos > 0 && m_pos >= m_buf.size() / 2) {
        m_buf.erase(0, m_pos);
        m_pos = 0;
    }
    m_buf.append(bytes);
    for (;;) {
        const size_t avail = m_buf.size() - m_pos;
        if (avail < 2)
            return true;
        const auto *p = reinterpret_cast<const uint8_t *>(m_buf.data() + m_pos);
        const bool fin = p[0] & 0x80;
        const uint8_t opcode = p[0] & 0x0f;
        if (p[0] & 0x70) {
            m_error = "reserved bits set";
            return false;
        }
        const bool masked = p[1] & 0x80;
        uint64_t len = p[1] & 0x7f;
        size_t hdr = 2;
        if (len == 126) {
            if (avail < 4)
                return true;
            len = (uint64_t(p[2]) << 8) | p[3];
            hdr = 4;
        } else if (len == 127) {
            if (avail < 10)
                return true;
            len = 0;
            for (int i = 0; i < 8; ++i)
                len = (len << 8) | p[2 + i];
            hdr = 10;
            if (len >> 63) {
                m_error = "bad frame length";
                return false;
            }
        }
        if ((opcode & 0x8) && (len > 125 || !fin)) {
            m_error = "bad control frame";
            return false;
        }
        if (len > m_max) {
            m_error = "frame too large";
            return false;
        }
        const size_t maskLen = masked ? 4 : 0;
        if (avail < hdr + maskLen + len)
            return true;
        Frame f;
        f.fin = fin;
        f.opcode = opcode;
        f.payload.assign(m_buf.data() + m_pos + hdr + maskLen, size_t(len));
        if (masked)
            for (size_t i = 0; i < f.payload.size(); ++i)
                f.payload[i] = char(uint8_t(f.payload[i]) ^ p[hdr + (i % 4)]);
        m_pos += hdr + maskLen + size_t(len);
        out.push_back(std::move(f));
    }
}

std::vector<MessageAssembler::Event> MessageAssembler::feed(std::vector<Frame> frames)
{
    std::vector<Event> out;
    for (Frame &f : frames) {
        switch (f.opcode) {
        case Ping: out.push_back({Event::Ping, std::move(f.payload)}); break;
        case Pong: out.push_back({Event::Pong, std::move(f.payload)}); break;
        case Close: {
            Event e{Event::Close, {}};
            if (f.payload.size() >= 2) {
                e.closeCode = uint16_t((uint8_t(f.payload[0]) << 8) | uint8_t(f.payload[1]));
                e.reason = utf8Sanitized(std::string_view(f.payload).substr(2));
            } else {
                e.closeCode = 1005;   // no status received
            }
            out.push_back(std::move(e));
            break;
        }
        case Text:
        case Binary:
            if (m_inMessage) {
                out.push_back({Event::Error, {}, 1002, "new message inside a fragmented one"});
                return out;
            }
            if (f.fin) {
                out.push_back({f.opcode == Text ? Event::TextMessage : Event::BinaryMessage, std::move(f.payload)});
            } else {
                m_inMessage = true;
                m_messageOpcode = f.opcode;
                m_message = std::move(f.payload);
            }
            break;
        case Continuation:
            if (!m_inMessage) {
                out.push_back({Event::Error, {}, 1002, "continuation without a message"});
                return out;
            }
            m_message.append(f.payload);
            if (f.fin) {
                m_inMessage = false;
                out.push_back({m_messageOpcode == Text ? Event::TextMessage : Event::BinaryMessage, std::move(m_message)});
                m_message.clear();
            }
            break;
        default:
            out.push_back({Event::Error, {}, 1002, "unknown opcode"});
            return out;
        }
    }
    return out;
}

} // namespace ws

// ---- WsClient ------------------------------------------------------------------------------------

WsClient::WsClient(Loop &loop) : m_loop(loop), m_closeTimer(loop)
{
    m_closeTimer.setSingleShot(true);
    m_closeTimer.setCallback([this] { finish(m_closeReason, m_closeCode); });
}

WsClient::~WsClient()
{
    m_life.reset();
    if (m_tcp)
        m_tcp->abort();
}

bool WsClient::open(const std::string &url, int timeoutMs)
{
    if (!startsWithIgnoreCaseAscii(url, "ws://"))
        return false;
    std::string rest = url.substr(5);
    std::string path = "/";
    if (const size_t slash = rest.find('/'); slash != std::string::npos) {
        path = rest.substr(slash);
        rest = rest.substr(0, slash);
    }
    std::string host = rest;
    uint16_t port = 80;
    const size_t colon = rest.rfind(':');
    if (colon != std::string::npos && rest.find(']', colon) == std::string::npos) {
        host = rest.substr(0, colon);
        const auto p = parseUInt64(rest.substr(colon + 1));
        if (!p || *p == 0 || *p > 65535)
            return false;
        port = uint16_t(*p);
    }
    if (host.empty())
        return false;
    open(host, port, path, timeoutMs);
    return true;
}

void WsClient::open(const std::string &host, uint16_t port, const std::string &path, int timeoutMs)
{
    abort();
    m_host = host;
    m_port = port;
    m_path = path.empty() ? "/" : path;
    m_handshakeBuf.clear();
    m_decoder = ws::FrameDecoder();
    m_assembler = ws::MessageAssembler();
    m_closeReason.clear();
    m_closeCode = 0;
    m_closeSent = false;
    m_key = base64Encode(randomBytes(16));
    m_state = State::Connecting;
    m_tcp = std::make_unique<TcpClient>(m_loop);
    m_tcp->setNoDelay(true);
    m_tcp->onConnected = [this] { onTcpConnected(); };
    m_tcp->onData = [this](const Bytes &d) { onTcpData(d); };
    // A plain TCP drop leaves closeReason empty, like QWebSocket; real errors keep their text.
    m_tcp->onError = [this](const std::string &e) {
        finish(e == "The remote host closed the connection" ? std::string() : e, 1006);
    };
    m_tcp->onDisconnected = [this] { finish(m_closeReason, m_closeCode ? m_closeCode : 1006); };
    m_tcp->connectToHost(host, port, timeoutMs);
}

void WsClient::abort()
{
    m_closeTimer.stop();
    if (m_tcp) {
        m_tcp->abort();
        m_loop.deleteLater(std::move(m_tcp));
    }
    m_state = State::Unconnected;
}

void WsClient::onTcpConnected()
{
    m_state = State::Handshaking;
    std::string hostHeader = m_host;
    if (hostHeader.find(':') != std::string::npos && hostHeader.front() != '[')
        hostHeader = '[' + hostHeader + ']';
    if (m_port != 80)
        hostHeader += ':' + std::to_string(m_port);
    const std::string req = "GET " + m_path + " HTTP/1.1\r\n"
                          + "Host: " + hostHeader + "\r\n"
                          + "Upgrade: websocket\r\n"
                          + "Connection: Upgrade\r\n"
                          + "Sec-WebSocket-Key: " + m_key + "\r\n"
                          + "Sec-WebSocket-Version: 13\r\n"
                          + "\r\n";
    m_tcp->write(req);
}

void WsClient::onTcpData(const Bytes &data)
{
    if (m_state == State::Handshaking) {
        m_handshakeBuf += data;
        handleHandshake();
        return;
    }
    if (m_state == State::Open || m_state == State::Closing)
        handleFrames(data);
}

void WsClient::handleHandshake()
{
    const size_t end = m_handshakeBuf.find("\r\n\r\n");
    if (end == std::string::npos) {
        if (m_handshakeBuf.size() > 65536)
            finish("handshake response too large", 1002);
        return;
    }
    const std::string head = m_handshakeBuf.substr(0, end);
    const std::string rest = m_handshakeBuf.substr(end + 4);
    m_handshakeBuf.clear();
    const auto lines = split(head, "\r\n");
    if (lines.empty() || !startsWithIgnoreCaseAscii(lines[0], "HTTP/1.1 101")) {
        finish("WebSocket handshake failed: " + (lines.empty() ? std::string() : lines[0]), 1002);
        return;
    }
    std::string accept;
    bool upgrade = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const size_t c = lines[i].find(':');
        if (c == std::string::npos)
            continue;
        const std::string key = toLowerAscii(trimmedAscii(std::string_view(lines[i]).substr(0, c)));
        const std::string value(trimmedAscii(std::string_view(lines[i]).substr(c + 1)));
        if (key == "sec-websocket-accept")
            accept = value;
        else if (key == "upgrade")
            upgrade = equalsIgnoreCaseAscii(value, "websocket");
    }
    if (!upgrade || accept != ws::acceptKey(m_key)) {
        finish("WebSocket handshake failed: bad accept key", 1002);
        return;
    }
    m_state = State::Open;
    const Guard g = m_life.guard();
    if (onConnected) {
        const auto cb = onConnected;
        cb();
    }
    if (g && !rest.empty() && m_state == State::Open)
        handleFrames(rest);
}

void WsClient::handleFrames(std::string_view data)
{
    std::vector<ws::Frame> frames;
    if (!m_decoder.push(data, frames)) {
        const std::string err = m_decoder.error();
        sendFrame(ws::Close, std::string("\x03\xea", 2));   // 1002 protocol error
        finish(err, 1002);
        return;
    }
    const Guard g = m_life.guard();
    for (auto &e : m_assembler.feed(std::move(frames))) {
        if (!g || (m_state != State::Open && m_state != State::Closing))
            return;
        switch (e.kind) {
        case ws::MessageAssembler::Event::TextMessage:
            if (onTextMessage) {
                const auto cb = onTextMessage;
                cb(utf8Sanitized(e.data));
            }
            break;
        case ws::MessageAssembler::Event::BinaryMessage:
            if (onBinaryMessage) {
                const auto cb = onBinaryMessage;
                cb(e.data);
            }
            break;
        case ws::MessageAssembler::Event::Ping:
            sendFrame(ws::Pong, e.data);
            break;
        case ws::MessageAssembler::Event::Pong:
            break;
        case ws::MessageAssembler::Event::Close:
            m_closeCode = e.closeCode;
            m_closeReason = e.reason;
            if (!m_closeSent) {
                std::string body;
                if (e.closeCode != 1005) {
                    body += char(e.closeCode >> 8);
                    body += char(e.closeCode & 0xff);
                }
                sendFrame(ws::Close, body);
                m_closeSent = true;
            }
            m_state = State::Closing;
            if (m_tcp)
                m_tcp->close();   // flush our close, then report disconnected
            return;
        case ws::MessageAssembler::Event::Error:
            sendFrame(ws::Close, std::string("\x03\xea", 2));
            finish(e.reason, 1002);
            return;
        }
    }
}

bool WsClient::sendFrame(uint8_t opcode, std::string_view payload)
{
    if (!m_tcp || !m_tcp->isConnected())
        return false;
    const Bytes k = randomBytes(4);
    std::array<uint8_t, 4> mask{uint8_t(k[0]), uint8_t(k[1]), uint8_t(k[2]), uint8_t(k[3])};
    return m_tcp->write(ws::encodeFrame(opcode, payload, mask));
}

bool WsClient::sendText(std::string_view text)
{
    return m_state == State::Open && sendFrame(ws::Text, text);
}

bool WsClient::sendBinary(std::string_view data)
{
    return m_state == State::Open && sendFrame(ws::Binary, data);
}

bool WsClient::ping(std::string_view payload)
{
    return m_state == State::Open && payload.size() <= 125 && sendFrame(ws::Ping, payload);
}

void WsClient::close(uint16_t code, const std::string &reason)
{
    if (m_state == State::Open) {
        std::string body;
        body += char(code >> 8);
        body += char(code & 0xff);
        body += reason.substr(0, 123);
        sendFrame(ws::Close, body);
        m_closeSent = true;
        m_closeCode = code;
        m_closeReason = reason;
        m_state = State::Closing;
        m_closeTimer.start(5000);   // the server should answer and close; don't wait forever
        return;
    }
    if (m_state == State::Connecting || m_state == State::Handshaking)
        finish(reason, code);
}

void WsClient::finish(const std::string &reason, uint16_t code)
{
    if (m_state == State::Closed || m_state == State::Unconnected)
        return;
    m_closeTimer.stop();
    if (m_closeReason.empty())
        m_closeReason = reason;
    if (!m_closeCode)
        m_closeCode = code;
    m_state = State::Closed;
    if (m_tcp) {
        m_tcp->abort();
        m_loop.deleteLater(std::move(m_tcp));   // we may be inside its callback
    }
    if (onDisconnected) {
        const auto cb = onDisconnected;
        cb();
    }
}

} // namespace loom::base
