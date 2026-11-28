#include "Wire.h"

#include <QtEndian>
#include <cstring>

namespace loom::intern {

void appendFlexInt(QByteArray &out, qint64 value)
{
    const quint32 u = quint32(value);
    if (u <= 0x7f) {
        out.append(char(u));
    } else if (u <= 0x3fff) {
        out.append(char(0x80 | (u >> 7)));
        out.append(char(u & 0x7f));
    } else if (u <= 0x1fffff) {
        out.append(char(0x80 | (u >> 14)));
        out.append(char(0x80 | ((u >> 7) & 0x7f)));
        out.append(char(u & 0x7f));
    } else if (u <= 0xfffffff) {
        out.append(char(0x80 | (u >> 21)));
        out.append(char(0x80 | ((u >> 14) & 0x7f)));
        out.append(char(0x80 | ((u >> 7) & 0x7f)));
        out.append(char(u & 0x7f));
    } else {
        out.append(char(0x80 | (u >> 28)));
        out.append(char(0x80 | ((u >> 21) & 0x7f)));
        out.append(char(0x80 | ((u >> 14) & 0x7f)));
        out.append(char(0x80 | ((u >> 7) & 0x7f)));
        out.append(char(u & 0x7f));
    }
}

void appendFlexLong(QByteArray &out, quint64 value)
{
    if (value == 0) {
        out.append(char(0));
        return;
    }
    char groups[10];
    int n = 0;
    while (value > 0) {
        groups[n++] = char(value & 0x7f);
        value >>= 7;
    }
    for (int i = n - 1; i >= 0; --i)
        out.append(i == 0 ? groups[i] : char(0x80 | quint8(groups[i])));
}

BinaryWriter &BinaryWriter::string(const QString &v)
{
    const QByteArray utf8 = v.toUtf8();
    integer(utf8.size());
    m_buf.append(utf8);
    return *this;
}

BinaryWriter &BinaryWriter::sooid(const QByteArray &bytes)
{
    integer(bytes.size());
    m_buf.append(bytes);
    return *this;
}

BinaryWriter &BinaryWriter::guid(const QByteArray &guid16)
{
    Q_ASSERT(guid16.size() == 16);
    m_buf.append(guid16);
    return *this;
}

BinaryWriter &BinaryWriter::f64(double v)
{
    char b[8];
    qToLittleEndian(v, b);
    m_buf.append(b, 8);
    return *this;
}

BinaryWriter &BinaryWriter::f32(float v)
{
    char b[4];
    qToLittleEndian(v, b);
    m_buf.append(b, 4);
    return *this;
}

BinaryWriter &BinaryWriter::byteArray(const QByteArray &v)
{
    if (v.isNull())
        return integer(-1);
    integer(v.size());
    m_buf.append(v);
    return *this;
}

bool BinaryReader::need(qsizetype n)
{
    if (m_failed || n < 0 || m_buf.size() - m_pos < n) {
        m_failed = true;
        return false;
    }
    return true;
}

quint32 BinaryReader::flexInt()
{
    quint32 num = 0;
    for (int i = 0; i < 5; ++i) {
        if (!need(1))
            return 0;
        const quint8 b = quint8(m_buf[m_pos++]);
        num = (num << 7) | (b & 0x7f);
        if (!(b & 0x80))
            return num;
    }
    m_failed = true;
    return 0;
}

quint64 BinaryReader::flexLong()
{
    quint64 num = 0;
    for (int i = 0; i < 10; ++i) {
        if (!need(1))
            return 0;
        const quint8 b = quint8(m_buf[m_pos++]);
        num = (num << 7) | (b & 0x7f);
        if (!(b & 0x80))
            return num;
    }
    m_failed = true;
    return 0;
}

quint8 BinaryReader::byte()
{
    if (!need(1))
        return 0;
    return quint8(m_buf[m_pos++]);
}

bool BinaryReader::boolean()
{
    return byte() != 0;
}

QByteArray BinaryReader::bytes(qsizetype n)
{
    if (!need(n))
        return {};
    QByteArray out(m_buf.data() + m_pos, n);
    m_pos += n;
    return out;
}

double BinaryReader::f64()
{
    if (!need(8))
        return 0;
    const double v = qFromLittleEndian<double>(m_buf.data() + m_pos);
    m_pos += 8;
    return v;
}

float BinaryReader::f32()
{
    if (!need(4))
        return 0;
    const float v = qFromLittleEndian<float>(m_buf.data() + m_pos);
    m_pos += 4;
    return v;
}

QByteArray BinaryReader::sooid()
{
    const qint32 len = integer();
    if (len < 0)
        return {};
    return bytes(len);
}

std::optional<QString> BinaryReader::string()
{
    const qint32 len = integer();
    if (len < 0 || !ok())
        return std::nullopt;
    if (!need(len))
        return std::nullopt;
    QString s = QString::fromUtf8(m_buf.data() + m_pos, len);
    m_pos += len;
    return s;
}

std::optional<QByteArray> BinaryReader::byteArray()
{
    const qint32 len = integer();
    if (len < 0 || !ok())
        return std::nullopt;
    return bytes(len);
}

} // namespace loom::intern
