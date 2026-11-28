#include "Sood.h"

#include <QHostInfo>
#include <QNetworkInterface>
#include <QNetworkDatagram>
#include <QUuid>

namespace loom {

namespace {
constexpr quint16 kSoodPort = 9003;
const QString kRoonServiceId = QStringLiteral("00720724-5143-4a9b-abac-0e50cba674bb");
} // namespace

Sood::Sood(QObject *parent)
    : QObject(parent)
{
    m_window.setSingleShot(true);
    connect(&m_window, &QTimer::timeout, this, [this] {
        m_socket.close();
        emit finished();
    });
    connect(&m_socket, &QUdpSocket::readyRead, this, &Sood::onReadyRead);
}

QByteArray Sood::buildQuery(const QString &tid)
{
    QByteArray out("SOOD");
    out.append(char(2)).append('Q');
    auto prop = [&](const QByteArray &name, const QByteArray &value) {
        out.append(char(name.size())).append(name);
        out.append(char((value.size() >> 8) & 0xff)).append(char(value.size() & 0xff)).append(value);
    };
    prop("query_service_id", kRoonServiceId.toUtf8());
    prop("_tid", tid.toUtf8());
    return out;
}

std::optional<QVariantMap> Sood::parseReply(const QByteArray &b)
{
    if (b.size() < 6 || !b.startsWith("SOOD") || b[4] != 2 || b[5] != 'R')
        return std::nullopt;
    QVariantMap props;
    qsizetype i = 6;
    while (i < b.size()) {
        const int nl = quint8(b[i]);
        i += 1;
        if (i + nl + 2 > b.size())
            return std::nullopt;
        const QString name = QString::fromUtf8(b.mid(i, nl));
        i += nl;
        const int vl = (quint8(b[i]) << 8) | quint8(b[i + 1]);
        i += 2;
        if (vl == 0xffff) {
            props.insert(name, QVariant());
            continue;
        }
        if (i + vl > b.size())
            return std::nullopt;
        props.insert(name, QString::fromUtf8(b.mid(i, vl)));
        i += vl;
    }
    return props;
}

void Sood::query(int windowMs, const QStringList &unicastHosts)
{
    m_cores.clear();
    if (m_socket.state() != QAbstractSocket::BoundState
        && !m_socket.bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress)) {
        QTimer::singleShot(0, this, &Sood::finished);
        return;
    }
    m_socket.setSocketOption(QAbstractSocket::MulticastTtlOption, 1);
    const QByteArray q = buildQuery(QUuid::createUuid().toString(QUuid::WithoutBraces));
    m_socket.writeDatagram(q, QHostAddress(QStringLiteral("239.255.90.90")), kSoodPort);
    m_socket.writeDatagram(q, QHostAddress::Broadcast, kSoodPort);
    // Also each interface's directed broadcast, for networks that drop 255.255.255.255.
    for (const QNetworkInterface &nif : QNetworkInterface::allInterfaces()) {
        if (!(nif.flags() & QNetworkInterface::IsUp) || (nif.flags() & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry &e : nif.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.broadcast().isNull())
                m_socket.writeDatagram(q, e.broadcast(), kSoodPort);
    }
    // Unicast SOOD to manually specified IPs / hostnames (e.g. Tailscale / routed subnets).
    for (const QString &raw : unicastHosts) {
        const QString h = raw.trimmed();
        if (h.isEmpty())
            continue;
        QHostAddress addr;
        if (addr.setAddress(h) && addr.protocol() == QAbstractSocket::IPv4Protocol) {
            m_socket.writeDatagram(q, addr, kSoodPort);
        } else {
            QHostInfo::lookupHost(h, this, [this, q](const QHostInfo &info) {
                if (info.error() != QHostInfo::NoError || m_socket.state() != QAbstractSocket::BoundState)
                    return;
                for (const QHostAddress &a : info.addresses())
                    if (a.protocol() == QAbstractSocket::IPv4Protocol)
                        m_socket.writeDatagram(q, a, kSoodPort);
            });
        }
    }
    m_window.start(windowMs);
}

void Sood::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        const QNetworkDatagram d = m_socket.receiveDatagram();
        auto props = parseReply(d.data());
        if (!props || props->value(QStringLiteral("service_id")).toString() != kRoonServiceId)
            continue;
        CoreInfo c;
        c.uniqueId = props->value(QStringLiteral("unique_id")).toString();
        c.name = props->value(QStringLiteral("name")).toString();
        c.version = props->value(QStringLiteral("display_version")).toString();
        c.host = QHostAddress(d.senderAddress().toIPv4Address());
        c.httpPort = quint16(props->value(QStringLiteral("http_port")).toString().toUInt());
        if (c.httpPort == 0)
            c.httpPort = 9330;
        c.props = *props;
        const bool known = std::ranges::any_of(m_cores, [&](const CoreInfo &x) { return x.uniqueId == c.uniqueId; });
        if (known)
            continue;
        m_cores.append(c);
        emit coreFound(c);
    }
}

} // namespace loom
