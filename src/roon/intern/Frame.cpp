#include "Frame.h"
#include "Wire.h"

namespace loom::intern {

QByteArray encodeRequest(quint8 cmd, const QByteArray &body, std::optional<quint32> rid)
{
    QByteArray out;
    out.reserve(body.size() + 8);
    if (rid) {
        out.append(char((cmd & 0x3f) | 0x40));
        appendFlexInt(out, *rid);
    } else {
        out.append(char(cmd & 0x3f));
    }
    appendFlexInt(out, body.size());
    out.append(body);
    return out;
}

QByteArray encodeResponse(quint32 rid, const QByteArray &body, bool isFinal)
{
    QByteArray out;
    out.reserve(body.size() + 8);
    out.append(char(0x80 | (isFinal ? 0x40 : 0)));
    appendFlexInt(out, rid);
    appendFlexInt(out, body.size());
    out.append(body);
    return out;
}

QList<Frame> FrameParser::push(const QByteArray &chunk)
{
    if (m_pos > 0 && m_pos >= m_buf.size() / 2) {
        m_buf.remove(0, m_pos);
        m_pos = 0;
    }
    m_buf.append(chunk);
    QList<Frame> frames;
    while (auto f = tryParseOne())
        frames.append(std::move(*f));
    return frames;
}

std::optional<Frame> FrameParser::tryParseOne()
{
    const qsizetype avail = m_buf.size() - m_pos;
    if (avail < 2)
        return std::nullopt;

    const char *base = m_buf.constData() + m_pos;
    qsizetype p = 1;

    // Bounded varint read: nullopt means "incomplete, wait for more bytes".
    auto flex = [&](qsizetype &at) -> std::optional<quint32> {
        quint32 num = 0;
        for (int i = 0; i < 5; ++i) {
            if (at >= avail)
                return std::nullopt;
            const quint8 b = quint8(base[at++]);
            num = (num << 7) | (b & 0x7f);
            if (!(b & 0x80))
                return num;
        }
        return std::nullopt;
    };

    Frame f;
    const quint8 h = quint8(base[0]);
    f.isResponse = (h & 0x80) != 0;
    if (!f.isResponse) {
        f.cmd = h & 0x3f;
        if (h & 0x40) {
            auto r = flex(p);
            if (!r)
                return std::nullopt;
            f.rid = *r;
        }
    } else {
        f.isFinal = (h & 0x40) != 0;
        auto r = flex(p);
        if (!r)
            return std::nullopt;
        f.rid = *r;
    }

    auto len = flex(p);
    if (!len)
        return std::nullopt;
    if (avail - p < qsizetype(*len))
        return std::nullopt;

    f.body = QByteArray(base + p, *len);
    m_pos += p + *len;
    return f;
}

} // namespace loom::intern
