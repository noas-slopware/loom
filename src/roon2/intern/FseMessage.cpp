#include "FseMessage.h"

#include <array>
#include <cstring>
#include <format>

namespace loom::intern2 {

namespace {

enum : uint8_t {
    TElementList = 1,
    TDocument = 2,
    TEnd = 3,
    TString = 129,
    TInt32 = 130,
    TInt64 = 131,
    TGuid = 132,
    TDouble = 133,
    TTrue = 134,
    TFalse = 135,
    TByteStream = 136,
    TSooid = 137,
};

// FSE.StringMRU: 128 names, most recently used first; a hit moves to the front, a full list
// overwrites its least recently used slot.
class Mru {
public:
    bool add(const std::string &v, int &index)
    {
        for (int i = m_first; i != -1; i = m_next[i])
            if (m_values[i] == v) {
                toFront(i);
                index = i;
                return false;
            }
        if (m_count == 128) {
            index = m_last;
            m_values[m_last] = v;
            toFront(m_last);
            return true;
        }
        index = m_count;
        m_values[m_count] = v;
        if (m_count == 0) {
            m_first = m_last = 0;
            m_next[0] = m_prev[0] = -1;
        } else {
            m_next[m_count] = m_first;
            m_prev[m_count] = -1;
            m_prev[m_first] = m_count;
            m_first = m_count;
        }
        ++m_count;
        return true;
    }
    std::optional<std::string> at(int index)
    {
        if (index < 0 || index >= m_count)
            return std::nullopt;
        std::string v = m_values[index];
        toFront(index);
        return v;
    }

private:
    void toFront(int i)
    {
        if (i == m_first)
            return;
        const int p = m_prev[i], n = m_next[i];
        if (p == -1)
            return;
        m_next[p] = n;
        if (n == -1)
            m_last = p;
        else
            m_prev[n] = p;
        m_prev[m_first] = i;
        m_next[i] = m_first;
        m_prev[i] = -1;
        m_first = i;
    }
    std::array<std::string, 128> m_values;
    std::array<int, 128> m_next{}, m_prev{};
    int m_count = 0, m_first = -1, m_last = -1;
};

class Reader {
public:
    explicit Reader(const Bytes &b) : m_b(b) {}
    bool atEnd() const { return m_p >= m_b.size(); }
    bool need(size_t n) const { return m_p + n <= m_b.size(); }
    std::optional<uint8_t> u8()
    {
        if (!need(1))
            return std::nullopt;
        return uint8_t(m_b[m_p++]);
    }
    std::optional<uint32_t> be32()
    {
        if (!need(4))
            return std::nullopt;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v = (v << 8) | uint8_t(m_b[m_p++]);
        return v;
    }
    std::optional<uint64_t> be64()
    {
        if (!need(8))
            return std::nullopt;
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            v = (v << 8) | uint8_t(m_b[m_p++]);
        return v;
    }
    std::optional<std::string> raw(size_t n)
    {
        if (!need(n))
            return std::nullopt;
        std::string s = m_b.substr(m_p, n);
        m_p += n;
        return s;
    }

    // One element: its type and name (the length is read and not needed: every type has a fixed
    // payload layout, and the writer's length for booleans counts 4 bytes it never writes).
    bool header(uint8_t &type, std::string &name)
    {
        const auto first = u8();
        if (!first)
            return false;
        size_t extra = (*first & 0x80) == 0 ? 0 : (*first & 0xC0) == 0x80 ? 1 : (*first & 0xE0) == 0xC0 ? 2 : 3;
        if (!need(extra + 1))
            return false;
        m_p += extra;
        type = uint8_t(m_b[m_p++]);
        name.clear();
        if (type == TEnd)
            return true;
        const auto nb = u8();
        if (!nb)
            return false;
        if (*nb == 0)
            return true;
        if (*nb & 0x80) {
            const auto v = m_mru.at(*nb & 0x7f);
            if (!v)
                return false;
            name = *v;
            return true;
        }
        const auto s = raw(*nb);
        if (!s)
            return false;
        name = *s;
        int ignored = 0;
        m_mru.add(name, ignored);
        return true;
    }

    // The members of a list up to its end marker, into obj.
    bool list(Json &obj, int depth)
    {
        if (depth > 32)
            return false;
        for (;;) {
            uint8_t type = 0;
            std::string name;
            if (!header(type, name))
                return false;
            if (type == TEnd)
                return true;
            Json v;
            if (!value(type, v, depth))
                return false;
            std::string key = name;
            if (const size_t colon = key.find(':'); colon != std::string::npos) {   // WriteMessage: "name:type"
                v["_type"] = key.substr(colon + 1);
                key.resize(colon);
            }
            obj[key] = std::move(v);
        }
    }

    bool value(uint8_t type, Json &v, int depth)
    {
        switch (type) {
        case TElementList:
            v = Json::object();
            return list(v, depth + 1);
        case TDocument:
            if (!be32())
                return false;
            v = Json::object();
            return list(v, depth + 1);
        case TString: {
            const auto n = be32();
            const auto s = n ? raw(*n) : std::nullopt;
            if (!s)
                return false;
            v = *s;
            return true;
        }
        case TByteStream:
        case TSooid: {
            const auto n = be32();
            const auto s = n ? raw(*n) : std::nullopt;
            if (!s)
                return false;
            v = loom::base::toHex(*s);
            return true;
        }
        case TInt32: {
            const auto n = be32();
            if (!n)
                return false;
            v = int32_t(*n);
            return true;
        }
        case TInt64: {
            const auto n = be64();
            if (!n)
                return false;
            v = int64_t(*n);
            return true;
        }
        case TGuid: {
            const auto s = raw(16);
            if (!s)
                return false;
            // .NET Guid.ToByteArray: the first three groups little-endian.
            const auto b = [&](int i) { return uint8_t((*s)[size_t(i)]); };
            v = std::format("{:02x}{:02x}{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}",
                            b(3), b(2), b(1), b(0), b(5), b(4), b(7), b(6), b(8), b(9), b(10), b(11), b(12), b(13), b(14), b(15));
            return true;
        }
        case TDouble: {
            const auto s = raw(8);
            if (!s)
                return false;
            uint64_t bits = 0;
            for (int i = 7; i >= 0; --i)
                bits = (bits << 8) | uint8_t((*s)[size_t(i)]);
            double d = 0;
            std::memcpy(&d, &bits, sizeof d);
            v = d;
            return true;
        }
        case TTrue:
            v = true;
            return true;
        case TFalse:
            v = false;
            return true;
        default:
            return false;   // no other type is written
        }
    }

private:
    const Bytes &m_b;
    size_t m_p = 0;
    Mru m_mru;
};

void writeLength(Bytes &out, uint32_t v)
{
    if (v <= 127) {
        out += char(v);
    } else if (v <= 16383) {
        out += char(0x80 | (v >> 8));
        out += char(v & 0xff);
    } else if (v <= 2097151) {
        out += char(0xC0 | (v >> 16));
        out += char((v >> 8) & 0xff);
        out += char(v & 0xff);
    } else {
        out += char(0xE0 | (v >> 24));
        out += char((v >> 16) & 0xff);
        out += char((v >> 8) & 0xff);
        out += char(v & 0xff);
    }
}

void writeBe32(Bytes &out, uint32_t v)
{
    for (int s = 24; s >= 0; s -= 8)
        out += char((v >> s) & 0xff);
}

} // namespace

std::optional<Json> decodeFseMessage(const Bytes &body)
{
    Reader r(body);
    if (r.be32() != 1u)
        return std::nullopt;
    uint8_t type = 0;
    std::string name;
    if (!r.header(type, name) || type != TElementList || name.empty())
        return std::nullopt;
    Json msg = Json::object();
    if (!r.list(msg, 0))
        return std::nullopt;
    msg["_type"] = name;
    return msg;
}

Bytes encodeFseMessage(const std::string &typeName, const std::vector<std::pair<std::string, std::string>> &stringFields)
{
    // A fresh writer per message (EncodeBinaryMessage), so every name is new to its MRU unless repeated.
    Mru mru;
    Bytes out;
    writeBe32(out, 1);
    auto header = [&](const std::string &name, uint8_t type, int64_t datalen) {
        int index = 0;
        if (!mru.add(name, index)) {
            writeLength(out, datalen >= 0 ? uint32_t(1 + datalen + 1 + 4) : 0);
            out += char(type);
            out += char((index | 0x80) & 0xff);
        } else {
            writeLength(out, datalen >= 0 ? uint32_t(name.size() + 1 + datalen + 1 + 4) : 0);
            out += char(type);
            out += char(name.size());
            out += name;
        }
    };
    header(typeName, TElementList, -1);
    for (const auto &[k, v] : stringFields) {
        header(k, TString, int64_t(v.size()) + 4);
        writeBe32(out, uint32_t(v.size()));
        out += v;
    }
    for (int i = 0; i < 2; ++i) {   // the message's own end, then EncodeBinaryMessage's
        writeLength(out, 5);
        out += char(TEnd);
    }
    return out;
}

} // namespace loom::intern2
