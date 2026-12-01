#include "Frame.h"
#include "Wire.h"

namespace loom::intern2 {

Bytes encodeRequest(uint8_t cmd, std::string_view body, std::optional<uint32_t> rid)
{
    Bytes out;
    out.reserve(body.size() + 8);
    if (rid) {
        out += char((cmd & 0x3f) | 0x40);
        appendFlexInt(out, *rid);
    } else {
        out += char(cmd & 0x3f);
    }
    appendFlexInt(out, int64_t(body.size()));
    out.append(body);
    return out;
}

Bytes encodeResponse(uint32_t rid, std::string_view body, bool isFinal)
{
    Bytes out;
    out.reserve(body.size() + 8);
    out += char(0x80 | (isFinal ? 0x40 : 0));
    appendFlexInt(out, rid);
    appendFlexInt(out, int64_t(body.size()));
    out.append(body);
    return out;
}

std::vector<Frame> FrameParser::push(std::string_view chunk)
{
    if (m_pos > 0 && m_pos >= m_buf.size() / 2) {
        m_buf.erase(0, m_pos);
        m_pos = 0;
    }
    m_buf.append(chunk);
    std::vector<Frame> frames;
    while (auto f = tryParseOne())
        frames.push_back(std::move(*f));
    return frames;
}

std::optional<Frame> FrameParser::tryParseOne()
{
    const size_t avail = m_buf.size() - m_pos;
    if (avail < 2)
        return std::nullopt;

    const char *base = m_buf.data() + m_pos;
    size_t p = 1;

    // Bounded varint read: nullopt means "incomplete, wait for more bytes".
    auto flex = [&](size_t &at) -> std::optional<uint32_t> {
        uint32_t num = 0;
        for (int i = 0; i < 5; ++i) {
            if (at >= avail)
                return std::nullopt;
            const uint8_t b = uint8_t(base[at++]);
            num = (num << 7) | (b & 0x7f);
            if (!(b & 0x80))
                return num;
        }
        return std::nullopt;
    };

    Frame f;
    const uint8_t h = uint8_t(base[0]);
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
    if (avail - p < size_t(*len))
        return std::nullopt;

    f.body.assign(base + p, *len);
    m_pos += p + *len;
    return f;
}

} // namespace loom::intern2
