// A minimal RFC 6455 client (ws:// only, no TLS, no extensions), enough for Roon's MOO on
// ws://<core>:9330/api. The codec (handshake key/accept, frame encoding and decoding) is pure and
// tested on its own; WsClient puts it on a TcpClient.
#pragma once

#include "Bytes.h"
#include "Socket.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::base {

std::array<uint8_t, 20> sha1(std::string_view data);

namespace ws {

enum Opcode : uint8_t { Continuation = 0x0, Text = 0x1, Binary = 0x2, Close = 0x8, Ping = 0x9, Pong = 0xA };

// Sec-WebSocket-Accept for a Sec-WebSocket-Key: base64(sha1(key + RFC GUID)).
std::string acceptKey(std::string_view key);

// One frame. Clients mask (mask = the 4 key bytes); servers don't (nullopt).
Bytes encodeFrame(uint8_t opcode, std::string_view payload, std::optional<std::array<uint8_t, 4>> mask, bool fin = true);

struct Frame {
    bool fin = true;
    uint8_t opcode = 0;
    Bytes payload;   // unmasked
};

// Feed bytes, get whole frames back (split and coalesced input both fine).
class FrameDecoder {
public:
    explicit FrameDecoder(uint64_t maxPayload = 64ull << 20) : m_max(maxPayload) {}
    // Appends complete frames to `out`; false on a protocol error (oversized frame, bad length).
    bool push(std::string_view bytes, std::vector<Frame> &out);
    std::string error() const { return m_error; }

private:
    std::string m_buf;
    size_t m_pos = 0;
    uint64_t m_max;
    std::string m_error;
};

// Reassembles fragmented messages and sorts out control frames.
class MessageAssembler {
public:
    struct Event {
        enum Kind { TextMessage, BinaryMessage, Ping, Pong, Close, Error } kind;
        Bytes data {};        // message / ping payload
        uint16_t closeCode = 0;
        std::string reason {};   // close reason or error text
    };
    std::vector<Event> feed(std::vector<Frame> frames);

private:
    bool m_inMessage = false;
    uint8_t m_messageOpcode = 0;
    Bytes m_message;
};

} // namespace ws

class WsClient {
public:
    enum class State { Unconnected, Connecting, Handshaking, Open, Closing, Closed };

    explicit WsClient(Loop &loop = Loop::instance());
    ~WsClient();
    WsClient(const WsClient &) = delete;
    WsClient &operator=(const WsClient &) = delete;

    // "ws://host:port/path" (QWebSocket::open(QUrl)); false for a URL it can't use.
    bool open(const std::string &url, int timeoutMs = 30000);
    void open(const std::string &host, uint16_t port, const std::string &path, int timeoutMs = 30000);
    // Close handshake (1000), then disconnected.
    void close(uint16_t code = 1000, const std::string &reason = {});
    // Drop the connection now, no callbacks.
    void abort();
    State state() const { return m_state; }
    bool sendText(std::string_view text);
    bool sendBinary(std::string_view data);
    bool ping(std::string_view payload = {});
    std::string closeReason() const { return m_closeReason; }
    uint16_t closeCode() const { return m_closeCode; }

    std::function<void()> onConnected;
    std::function<void(const std::string &)> onTextMessage;
    std::function<void(const Bytes &)> onBinaryMessage;
    std::function<void()> onDisconnected;   // closeReason()/closeCode() tell why

private:
    void onTcpConnected();
    void onTcpData(const Bytes &data);
    void handleHandshake();
    void handleFrames(std::string_view data);
    bool sendFrame(uint8_t opcode, std::string_view payload);
    void finish(const std::string &reason, uint16_t code);

    Loop &m_loop;
    std::unique_ptr<TcpClient> m_tcp;
    State m_state = State::Unconnected;
    std::string m_host, m_path, m_key;
    uint16_t m_port = 0;
    std::string m_handshakeBuf;
    ws::FrameDecoder m_decoder;
    ws::MessageAssembler m_assembler;
    std::string m_closeReason;
    uint16_t m_closeCode = 0;
    bool m_closeSent = false;
    Timer m_closeTimer;
    Lifetime m_life;
};

} // namespace loom::base
