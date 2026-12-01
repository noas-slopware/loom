#include "Sood.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>

namespace loom::roon2 {

using namespace loom::base;

namespace {
constexpr uint16_t kSoodPort = 9003;
constexpr const char *kRoonServiceId = "00720724-5143-4a9b-abac-0e50cba674bb";
} // namespace

Sood::Sood(Loop &loop) : m_loop(loop), m_socket(loop), m_window(loop)
{
    m_window.setSingleShot(true);
    m_window.setCallback([this] {
        m_socket.close();
        finished.emit();
    });
    m_socket.onDatagram = [this](const Bytes &data, const std::string &sender, uint16_t) { onDatagram(data, sender); };
}

Bytes Sood::buildQuery(const std::string &tid)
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
    prop("query_service_id", kRoonServiceId);
    prop("_tid", tid);
    return out;
}

std::optional<Json> Sood::parseReply(const Bytes &b)
{
    if (b.size() < 6 || !b.starts_with("SOOD") || b[4] != 2 || b[5] != 'R')
        return std::nullopt;
    Json props = Json::object();
    size_t i = 6;
    while (i < b.size()) {
        const size_t nl = uint8_t(b[i]);
        i += 1;
        if (i + nl + 2 > b.size())
            return std::nullopt;
        const std::string name = utf8Sanitized(std::string_view(b).substr(i, nl));
        i += nl;
        const size_t vl = (size_t(uint8_t(b[i])) << 8) | uint8_t(b[i + 1]);
        i += 2;
        if (vl == 0xffff) {
            props[name] = nullptr;
            continue;
        }
        if (i + vl > b.size())
            return std::nullopt;
        props[name] = utf8Sanitized(std::string_view(b).substr(i, vl));
        i += vl;
    }
    return props;
}

void Sood::query(int windowMs, const std::vector<std::string> &unicastHosts)
{
    m_cores.clear();
    if (!m_socket.isBound() && !m_socket.bind(0)) {
        m_loop.invokeLater([this] { finished.emit(); }, m_life.guard());
        return;
    }
    m_socket.setMulticastTtl(1);
    const Bytes q = buildQuery(uuidV4());
    m_socket.writeDatagram(q, "239.255.90.90", kSoodPort);
    m_socket.writeDatagram(q, "255.255.255.255", kSoodPort);
    // Also each interface's directed broadcast, for networks that drop 255.255.255.255.
    for (const std::string &bcast : ipv4BroadcastAddresses())
        m_socket.writeDatagram(q, bcast, kSoodPort);
    // Unicast SOOD to manually specified IPs / hostnames (e.g. Tailscale / routed subnets).
    for (const std::string &raw : unicastHosts) {
        const std::string h = trimmed(raw);
        if (h.empty())
            continue;
        if (isIpv4Literal(h)) {
            m_socket.writeDatagram(q, h, kSoodPort);
        } else {
            resolveHost(
                h, true,
                [this, q](std::vector<std::string> addrs, std::string) {
                    if (!m_socket.isBound())
                        return;
                    for (const std::string &a : addrs)
                        m_socket.writeDatagram(q, a, kSoodPort);
                },
                m_life.guard(), m_loop);
        }
    }
    m_window.start(windowMs);
}

void Sood::onDatagram(const Bytes &data, const std::string &sender)
{
    auto props = parseReply(data);
    if (!props || jstr(*props, "service_id") != kRoonServiceId)
        return;
    CoreInfo c;
    c.uniqueId = jstr(*props, "unique_id");
    c.name = jstr(*props, "name");
    c.version = jstr(*props, "display_version");
    c.host = sender;
    const auto port = parseUInt64(jstr(*props, "http_port"));
    c.httpPort = port && *port <= 65535 ? uint16_t(*port) : 0;
    if (c.httpPort == 0)
        c.httpPort = 9330;
    c.props = *props;
    if (std::ranges::any_of(m_cores, [&](const CoreInfo &x) { return x.uniqueId == c.uniqueId; }))
        return;
    m_cores.push_back(c);
    coreFound.emit(c);   // the local copy: a slot may start a new query and clear m_cores
}

} // namespace loom::roon2
