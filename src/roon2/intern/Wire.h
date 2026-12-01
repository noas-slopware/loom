// Wire primitives of Roon's internal (9332) protocol.
// Ported from arthursoares/roon-api-reverse-engineering
// roon-internal-api/src/proto/{flex,reader,writer}.ts (MIT), which port
// Sooloos.Broker.Remoting.RemotingUtils. Qt-free port of src/roon/intern/Wire.h.
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace loom::intern2 {

using loom::base::Bytes;

// Big-endian base-128 varints, continuation bit 0x80 on every byte but the last.
// FlexInt is 32-bit (negative values go out as their uint32 pattern), FlexLong 64-bit.
void appendFlexInt(std::string &out, int64_t value);
void appendFlexLong(std::string &out, uint64_t value);

class BinaryWriter {
public:
    BinaryWriter &raw(std::string_view b) { m_buf.append(b); return *this; }
    BinaryWriter &byte(uint8_t b) { m_buf += char(b); return *this; }
    BinaryWriter &flexInt(int64_t v) { appendFlexInt(m_buf, v); return *this; }
    BinaryWriter &integer(int64_t v) { appendFlexInt(m_buf, v); return *this; }
    BinaryWriter &flexLong(uint64_t v) { appendFlexLong(m_buf, v); return *this; }
    BinaryWriter &boolean(bool v) { return byte(v ? 1 : 0); }
    BinaryWriter &string(std::string_view utf8);      // integer(len) + utf8
    BinaryWriter &nullString() { return integer(-1); }
    BinaryWriter &sooid(std::string_view bytes);      // integer(len) + bytes
    BinaryWriter &guid(std::string_view guid16);      // 16 raw bytes, .NET order
    BinaryWriter &f64(double v);                      // little-endian
    BinaryWriter &f32(float v);
    BinaryWriter &byteArray(std::string_view v);      // integer(len) + bytes
    BinaryWriter &nullByteArray() { return integer(-1); }
    BinaryWriter &optionalBoolean(std::optional<bool> v) { return byte(v ? (*v ? 1 : 0) : 2); }

    const Bytes &data() const { return m_buf; }
    size_t size() const { return m_buf.size(); }

private:
    Bytes m_buf;
};

// Reads never run past the buffer: on underrun the reader flips to failed and
// returns zero values, so a malformed frame can't crash the app.
class BinaryReader {
public:
    explicit BinaryReader(std::string_view buf) : m_buf(buf) {}

    bool ok() const { return !m_failed; }
    int64_t pos() const { return m_pos; }
    int64_t remaining() const { return m_failed ? 0 : int64_t(m_buf.size()) - m_pos; }
    bool atEnd() const { return remaining() <= 0; }

    uint32_t flexInt();
    int32_t integer() { return int32_t(flexInt()); }   // -1 sentinel for null lengths
    uint64_t flexLong();
    bool boolean();
    uint8_t byte();
    Bytes bytes(int64_t n);
    Bytes guid() { return bytes(16); }
    double f64();
    float f32();
    Bytes sooid();
    // Text as QString::fromUtf8 would hold it: invalid UTF-8 becomes U+FFFD.
    std::optional<std::string> string();
    std::optional<Bytes> byteArray();

private:
    bool need(int64_t n);

    std::string_view m_buf;
    int64_t m_pos = 0;
    bool m_failed = false;
};

} // namespace loom::intern2
