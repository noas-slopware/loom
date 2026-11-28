// Wire primitives of Roon's internal (9332) protocol.
// Ported from arthursoares/roon-api-reverse-engineering
// roon-internal-api/src/proto/{flex,reader,writer}.ts (MIT), which port
// Sooloos.Broker.Remoting.RemotingUtils.
#pragma once

#include <QByteArray>
#include <QString>
#include <optional>

namespace loom::intern {

// Big-endian base-128 varints, continuation bit 0x80 on every byte but the last.
// FlexInt is 32-bit (negative values go out as their uint32 pattern), FlexLong 64-bit.
void appendFlexInt(QByteArray &out, qint64 value);
void appendFlexLong(QByteArray &out, quint64 value);

class BinaryWriter {
public:
    BinaryWriter &raw(const QByteArray &b) { m_buf.append(b); return *this; }
    BinaryWriter &byte(quint8 b) { m_buf.append(char(b)); return *this; }
    BinaryWriter &flexInt(qint64 v) { appendFlexInt(m_buf, v); return *this; }
    BinaryWriter &integer(qint64 v) { appendFlexInt(m_buf, v); return *this; }
    BinaryWriter &flexLong(quint64 v) { appendFlexLong(m_buf, v); return *this; }
    BinaryWriter &boolean(bool v) { return byte(v ? 1 : 0); }
    BinaryWriter &string(const QString &v);           // integer(len) + utf8
    BinaryWriter &nullString() { return integer(-1); }
    BinaryWriter &sooid(const QByteArray &bytes);     // integer(len) + bytes
    BinaryWriter &guid(const QByteArray &guid16);     // 16 raw bytes, .NET order
    BinaryWriter &f64(double v);                      // little-endian
    BinaryWriter &f32(float v);
    BinaryWriter &byteArray(const QByteArray &v);     // integer(len) + bytes
    BinaryWriter &optionalBoolean(std::optional<bool> v) { return byte(v ? (*v ? 1 : 0) : 2); }

    const QByteArray &data() const { return m_buf; }
    qsizetype size() const { return m_buf.size(); }

private:
    QByteArray m_buf;
};

// Reads never run past the buffer: on underrun the reader flips to failed and
// returns zero values, so a malformed frame can't crash the app.
class BinaryReader {
public:
    explicit BinaryReader(QByteArrayView buf) : m_buf(buf) {}

    bool ok() const { return !m_failed; }
    qsizetype pos() const { return m_pos; }
    qsizetype remaining() const { return m_failed ? 0 : m_buf.size() - m_pos; }
    bool atEnd() const { return remaining() <= 0; }

    quint32 flexInt();
    qint32 integer() { return qint32(flexInt()); }   // -1 sentinel for null lengths
    quint64 flexLong();
    bool boolean();
    quint8 byte();
    QByteArray bytes(qsizetype n);
    QByteArray guid() { return bytes(16); }
    double f64();
    float f32();
    QByteArray sooid();
    std::optional<QString> string();
    std::optional<QByteArray> byteArray();

private:
    bool need(qsizetype n);

    QByteArrayView m_buf;
    qsizetype m_pos = 0;
    bool m_failed = false;
};

} // namespace loom::intern
