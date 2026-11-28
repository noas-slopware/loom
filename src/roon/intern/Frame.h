// Remoting frames: [header] [flexInt rid?] [flexInt bodyLen] [body].
// Ported from roon-internal-api/src/proto/frame.ts (MIT).
//   request:  bit 0x80 clear, cmd = header & 0x3f, 0x40 => rid follows (expects a reply)
//   response: bit 0x80 set, 0x40 => final chunk, rid always follows
#pragma once

#include <QByteArray>
#include <QList>
#include <optional>

namespace loom::intern {

// Commands the client sends.
enum ClientCmd : quint8 {
    CmdPing = 1,
    CmdGetSvc = 2,
    CmdCall = 3,
    CmdGcObjs = 4,
    CmdDefType = 5,
    CmdDefMethod = 6,
    CmdSendMsg = 7,
};

// Commands the Core pushes.
enum ServerCmd : quint8 {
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
    quint8 cmd = 0;               // requests only
    std::optional<quint32> rid;   // responses always, requests when a reply is expected
    bool isFinal = false;         // responses only
    QByteArray body;
};

QByteArray encodeRequest(quint8 cmd, const QByteArray &body, std::optional<quint32> rid);
QByteArray encodeResponse(quint32 rid, const QByteArray &body, bool isFinal = true);

// Feed socket chunks, get whole frames back. Handles split and coalesced reads.
class FrameParser {
public:
    QList<Frame> push(const QByteArray &chunk);
    // Raw bytes of every frame push() returned, for stream recording.
    qsizetype buffered() const { return m_buf.size() - m_pos; }

private:
    std::optional<Frame> tryParseOne();

    QByteArray m_buf;
    qsizetype m_pos = 0;
};

} // namespace loom::intern
