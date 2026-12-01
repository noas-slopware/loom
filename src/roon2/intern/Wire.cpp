#include "Wire.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <bit>
#include <cstring>

namespace loom::intern2 {

void appendFlexInt(std::string &out, int64_t value)
{
    const uint32_t u = uint32_t(value);
    if (u <= 0x7f) {
        out += char(u);
    } else if (u <= 0x3fff) {
        out += char(0x80 | (u >> 7));
        out += char(u & 0x7f);
    } else if (u <= 0x1fffff) {
        out += char(0x80 | (u >> 14));
        out += char(0x80 | ((u >> 7) & 0x7f));
        out += char(u & 0x7f);
    } else if (u <= 0xfffffff) {
        out += char(0x80 | (u >> 21));
        out += char(0x80 | ((u >> 14) & 0x7f));
        out += char(0x80 | ((u >> 7) & 0x7f));
        out += char(u & 0x7f);
    } else {
        out += char(0x80 | (u >> 28));
        out += char(0x80 | ((u >> 21) & 0x7f));
        out += char(0x80 | ((u >> 14) & 0x7f));
        out += char(0x80 | ((u >> 7) & 0x7f));
        out += char(u & 0x7f);
    }
}

void appendFlexLong(std::string &out, uint64_t value)
{
    if (value == 0) {
        out += char(0);
        return;
    }
    char groups[10];
    int n = 0;
    while (value > 0) {
        groups[n++] = char(value & 0x7f);
        value >>= 7;
    }
    for (int i = n - 1; i >= 0; --i)
        out += i == 0 ? groups[i] : char(0x80 | uint8_t(groups[i]));
}

BinaryWriter &BinaryWriter::string(std::string_view v)
{
    integer(int64_t(v.size()));
    m_buf.append(v);
    return *this;
}

BinaryWriter &BinaryWriter::sooid(std::string_view bytes)
{
    integer(int64_t(bytes.size()));
    m_buf.append(bytes);
    return *this;
}

BinaryWriter &BinaryWriter::guid(std::string_view guid16)
{
    if (guid16.size() != 16)   // Q_ASSERT in the Qt port (off in release builds): log and go on
        loom::base::logWarning("loom: BinaryWriter::guid with {} bytes", guid16.size());
    m_buf.append(guid16);
    return *this;
}

namespace {
template <typename T>
void appendLittleEndian(std::string &out, T v)
{
    char b[sizeof(T)];
    std::memcpy(b, &v, sizeof(T));
    if constexpr (std::endian::native == std::endian::big)
        std::reverse(b, b + sizeof(T));
    out.append(b, sizeof(T));
}
template <typename T>
T readLittleEndian(const char *p)
{
    char b[sizeof(T)];
    std::memcpy(b, p, sizeof(T));
    if constexpr (std::endian::native == std::endian::big)
        std::reverse(b, b + sizeof(T));
    T v;
    std::memcpy(&v, b, sizeof(T));
    return v;
}
} // namespace

BinaryWriter &BinaryWriter::f64(double v)
{
    appendLittleEndian(m_buf, v);
    return *this;
}

BinaryWriter &BinaryWriter::f32(float v)
{
    appendLittleEndian(m_buf, v);
    return *this;
}

BinaryWriter &BinaryWriter::byteArray(std::string_view v)
{
    integer(int64_t(v.size()));
    m_buf.append(v);
    return *this;
}

bool BinaryReader::need(int64_t n)
{
    if (m_failed || n < 0 || int64_t(m_buf.size()) - m_pos < n) {
        m_failed = true;
        return false;
    }
    return true;
}

uint32_t BinaryReader::flexInt()
{
    uint32_t num = 0;
    for (int i = 0; i < 5; ++i) {
        if (!need(1))
            return 0;
        const uint8_t b = uint8_t(m_buf[size_t(m_pos++)]);
        num = (num << 7) | (b & 0x7f);
        if (!(b & 0x80))
            return num;
    }
    m_failed = true;
    return 0;
}

uint64_t BinaryReader::flexLong()
{
    uint64_t num = 0;
    for (int i = 0; i < 10; ++i) {
        if (!need(1))
            return 0;
        const uint8_t b = uint8_t(m_buf[size_t(m_pos++)]);
        num = (num << 7) | (b & 0x7f);
        if (!(b & 0x80))
            return num;
    }
    m_failed = true;
    return 0;
}

uint8_t BinaryReader::byte()
{
    if (!need(1))
        return 0;
    return uint8_t(m_buf[size_t(m_pos++)]);
}

bool BinaryReader::boolean()
{
    return byte() != 0;
}

Bytes BinaryReader::bytes(int64_t n)
{
    if (!need(n))
        return {};
    Bytes out(m_buf.substr(size_t(m_pos), size_t(n)));
    m_pos += n;
    return out;
}

double BinaryReader::f64()
{
    if (!need(8))
        return 0;
    const double v = readLittleEndian<double>(m_buf.data() + m_pos);
    m_pos += 8;
    return v;
}

float BinaryReader::f32()
{
    if (!need(4))
        return 0;
    const float v = readLittleEndian<float>(m_buf.data() + m_pos);
    m_pos += 4;
    return v;
}

Bytes BinaryReader::sooid()
{
    const int32_t len = integer();
    if (len < 0)
        return {};
    return bytes(len);
}

std::optional<std::string> BinaryReader::string()
{
    const int32_t len = integer();
    if (len < 0 || !ok())
        return std::nullopt;
    if (!need(len))
        return std::nullopt;
    std::string s = loom::base::utf8Sanitized(m_buf.substr(size_t(m_pos), size_t(len)));
    m_pos += len;
    return s;
}

std::optional<Bytes> BinaryReader::byteArray()
{
    const int32_t len = integer();
    if (len < 0 || !ok())
        return std::nullopt;
    return bytes(len);
}

} // namespace loom::intern2
