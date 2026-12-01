#include "SoodQuery.h"

#include "Sood.h"

#include "base/System.h"

namespace loom::roon2 {

using namespace loom::base;

namespace {
constexpr uint16_t kSoodPort = 9003;
} // namespace

SoodQuery::SoodQuery(Loop &loop) : m_loop(loop), m_socket(loop), m_window(loop)
{
    m_window.setSingleShot(true);
    m_window.setCallback([this] {
        m_socket.close();
        finished.emit();
    });
    m_socket.onDatagram = [this](const Bytes &data, const std::string &sender, uint16_t) {
        if (const auto props = Sood::parseReply(data))
            reply.emit(*props, sender);
    };
}

Bytes SoodQuery::build(const std::vector<std::pair<std::string, std::string>> &props)
{
    Bytes out("SOOD");
    out += char(2);
    out += 'Q';
    auto prop = [&](std::string_view name, std::string_view value) {
        out += char(name.size());
        out.append(name);
        out += char((value.size() >> 8) & 0xff);
        out += char(value.size() & 0xff);
        out.append(value);
    };
    for (const auto &[k, v] : props)
        prop(k, v);
    prop("_tid", uuidV4());
    return out;
}

void SoodQuery::query(const std::vector<std::pair<std::string, std::string>> &props, int windowMs, const std::vector<std::string> &unicastIpv4)
{
    if (!m_socket.isBound() && !m_socket.bind(0)) {
        m_loop.invokeLater([this] { finished.emit(); }, m_life.guard());
        return;
    }
    m_socket.setMulticastTtl(1);
    const Bytes q = build(props);
    m_socket.writeDatagram(q, "239.255.90.90", kSoodPort);
    m_socket.writeDatagram(q, "255.255.255.255", kSoodPort);
    for (const std::string &bcast : ipv4BroadcastAddresses())
        m_socket.writeDatagram(q, bcast, kSoodPort);
    // The user's own addresses (Sooloos.SOOD.Connection.AddUserIP: Roon sends every query there too).
    for (const std::string &ip : unicastIpv4)
        if (isIpv4Literal(ip))
            m_socket.writeDatagram(q, ip, kSoodPort);
    m_window.start(windowMs);
}

} // namespace loom::roon2
