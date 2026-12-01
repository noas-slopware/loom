// Remoting frames: [header] [flexInt rid?] [flexInt bodyLen] [body].
// Ported from roon-internal-api/src/proto/frame.ts (MIT).
//   request:  bit 0x80 clear, cmd = header & 0x3f, 0x40 => rid follows (expects a reply)
//   response: bit 0x80 set, 0x40 => final chunk, rid always follows
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace loom::intern2 {

using loom::base::Bytes;

// Commands the client sends.
enum ClientCmd : uint8_t {
    CmdPing = 1,
    CmdGetSvc = 2,
    CmdCall = 3,
    CmdGcObjs = 4,
    CmdDefType = 5,
    CmdDefMethod = 6,
    CmdSendMsg = 7,
};

// Commands the Core pushes.
enum ServerCmd : uint8_t {
    SrvPing = 1,
    SrvEvent = 2,
    SrvPushObj = 3,
    SrvPushStub = 4,
    SrvUpdateObj = 5,
    SrvFlush = 6,
    SrvDefType = 7,
    SrvDefEvent = 8,
    SrvFlushResume = 9,
};

struct Frame {
    bool isResponse = false;
    uint8_t cmd = 0;               // requests only
    std::optional<uint32_t> rid;   // responses always, requests when a reply is expected
    bool isFinal = false;          // responses only
    Bytes body;
};

Bytes encodeRequest(uint8_t cmd, std::string_view body, std::optional<uint32_t> rid);
Bytes encodeResponse(uint32_t rid, std::string_view body, bool isFinal = true);

// Feed socket chunks, get whole frames back. Handles split and coalesced reads.
class FrameParser {
public:
    std::vector<Frame> push(std::string_view chunk);
    size_t buffered() const { return m_buf.size() - m_pos; }

private:
    std::optional<Frame> tryParseOne();

    std::string m_buf;
    size_t m_pos = 0;
};

} // namespace loom::intern2
