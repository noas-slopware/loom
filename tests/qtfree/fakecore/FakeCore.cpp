#include "FakeCore.h"

#include "roon2/Sood.h"

#include "roon2/intern/Args.h"
#include "roon2/moo/MooClient.h"

#include "base/Strings.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace loom::fake {

using namespace loom::intern2;
using namespace loom::base;

namespace {
constexpr const char *kRoonServiceId = "00720724-5143-4a9b-abac-0e50cba674bb";

int listenTcp(const std::string &host, uint16_t port, std::string *error)
{
    const int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    int one = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    ::inet_pton(AF_INET, host.c_str(), &a.sin_addr);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0 || ::listen(fd, 8) < 0) {
        *error = std::format("cannot listen on {}:{}", host, port);
        ::close(fd);
        return -1;
    }
    return fd;
}

void writeAll(int fd, std::string_view data)
{
    while (!data.empty() && fd >= 0) {
        const ssize_t n = ::send(fd, data.data(), data.size(), MSG_NOSIGNAL);
        if (n <= 0)
            return;
        data.remove_prefix(size_t(n));
    }
}

std::string shortName(const std::string &full)
{
    const size_t i = full.rfind("::");
    return i == std::string::npos ? full : full.substr(i + 2);
}

const char *cTypeOf(PropType t)
{
    switch (t) {
    case PropType::Int: return "int";
    case PropType::Long: return "long";
    case PropType::Bool: return "bool";
    case PropType::Guid: return "System.Guid";
    case PropType::Sooid: return "Sooloos.Sooid";
    case PropType::Double: return "double";
    case PropType::Float: return "float";
    case PropType::DateTime: return "System.DateTime";
    case PropType::String: return "string";
    case PropType::ByteArray: return "byte[]";
    default: return "object";
    }
}
} // namespace

Bytes hexBytes(const std::string &hex)
{
    return fromHex(hex);
}

struct FakeCore::WsClient {
    int fd = -1;
    std::unique_ptr<IoWatch> watch;
    bool handshaken = false;
    std::string in;
    ws::FrameDecoder decoder;
};

FakeCore::FakeCore(Options o)
    : m_opt(std::move(o))
{
}

FakeCore::~FakeCore()
{
    m_life.reset();
    m_brokerWatch.reset();
    if (m_broker >= 0)
        ::close(m_broker);
    for (auto &c : m_moo) {
        c->watch.reset();
        if (c->fd >= 0)
            ::close(c->fd);
    }
    m_soodWatch.reset();
    if (m_sood >= 0)
        ::close(m_sood);
    m_brokerListenWatch.reset();
    m_mooListenWatch.reset();
    if (m_brokerListen >= 0)
        ::close(m_brokerListen);
    if (m_mooListen >= 0)
        ::close(m_mooListen);
}

bool FakeCore::start()
{
    // SOOD on the loopback address only (UdpSocket binds the any-address).
    m_sood = ::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(m_opt.soodPort);
    ::inet_pton(AF_INET, m_opt.host.c_str(), &sa.sin_addr);
    if (m_sood < 0 || ::bind(m_sood, reinterpret_cast<sockaddr *>(&sa), sizeof sa) < 0) {
        m_error = std::format("cannot bind UDP {}:{}", m_opt.host, m_opt.soodPort);
        return false;
    }
    m_soodWatch = std::make_unique<IoWatch>(m_sood, EPOLLIN, [this](uint32_t) {
        char buf[2048];
        sockaddr_in from{};
        socklen_t len = sizeof from;
        const ssize_t n = ::recvfrom(m_sood, buf, sizeof buf, 0, reinterpret_cast<sockaddr *>(&from), &len);
        if (n <= 0)
            return;
        char ip[INET_ADDRSTRLEN] = {};
        ::inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
        onSood(Bytes(std::string_view(buf, size_t(n))), ip, ntohs(from.sin_port));
    });
    m_brokerListen = listenTcp(m_opt.host, m_opt.brokerPort, &m_error);
    if (m_brokerListen < 0)
        return false;
    m_mooListen = listenTcp(m_opt.host, m_opt.mooPort, &m_error);
    if (m_mooListen < 0)
        return false;
    m_brokerListenWatch = std::make_unique<IoWatch>(m_brokerListen, EPOLLIN, [this](uint32_t) { onBrokerAccept(); });
    m_mooListenWatch = std::make_unique<IoWatch>(m_mooListen, EPOLLIN, [this](uint32_t) { onMooAccept(); });
    return true;
}

// ---- SOOD ------------------------------------------------------------------------------------------

void FakeCore::onSood(const Bytes &data, const std::string &sender, uint16_t port)
{
    if (!soodAnswers || data.size() < 6 || !data.starts_with("SOOD") || data[5] != 'Q')
        return;
    if (onOtherSood) {
        // The query's properties, read like a reply's.
        Bytes asReply = data;
        asReply[5] = 'R';
        const auto q = loom::roon2::Sood::parseReply(asReply);
        if (q && (q->contains("service_id") || q->contains("who_has_service_id"))) {
            for (const auto &props : onOtherSood(*q)) {
                Bytes r("SOOD");
                r += char(2);
                r += 'R';
                for (const auto &[k, v] : props) {
                    r += char(k.size());
                    r.append(k);
                    r += char((v.size() >> 8) & 0xff);
                    r += char(v.size() & 0xff);
                    r.append(v);
                }
                sockaddr_in to{};
                to.sin_family = AF_INET;
                to.sin_port = htons(port);
                ::inet_pton(AF_INET, sender.c_str(), &to.sin_addr);
                ::sendto(m_sood, r.data(), r.size(), 0, reinterpret_cast<sockaddr *>(&to), sizeof to);
            }
            return;
        }
    }
    Bytes out("SOOD");
    out += char(2);
    out += 'R';
    auto prop = [&](std::string_view name, std::string_view value) {
        out += char(name.size());
        out.append(name);
        out += char((value.size() >> 8) & 0xff);
        out += char(value.size() & 0xff);
        out.append(value);
    };
    prop("service_id", kRoonServiceId);
    prop("unique_id", m_opt.coreId);
    prop("name", m_opt.name);
    prop("display_version", m_opt.version);
    prop("http_port", std::to_string(m_opt.mooPort));
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    ::inet_pton(AF_INET, sender.c_str(), &to.sin_addr);
    ::sendto(m_sood, out.data(), out.size(), 0, reinterpret_cast<sockaddr *>(&to), sizeof to);
}

// ---- graph -------------------------------------------------------------------------------------------

int FakeCore::type(const std::string &name, const std::vector<std::pair<std::string, PropType>> &members)
{
    TypeDef def;
    def.id = int(m_types.size()) + 10;
    def.name = name;
    BinaryWriter w;
    w.flexInt(def.id).string(name).flexInt(int64_t(members.size()));
    for (const auto &[full, pt] : members) {
        def.memberFullNames.push_back(full);
        def.memberNames.push_back(shortName(full));
        def.memberTypes.push_back(pt);
        w.string(full).flexInt(int(pt));
    }
    m_typeFrames += encodeRequest(SrvDefType, w.data(), std::nullopt);
    m_types.push_back(std::move(def));
    return m_types.back().id;
}

int FakeCore::simpleType(const std::string &name, const std::vector<std::pair<std::string, PropType>> &members)
{
    std::vector<std::pair<std::string, PropType>> full;
    for (const auto &[n, pt] : members)
        full.emplace_back(std::format("{} {}::{}", cTypeOf(pt), name, n), pt);
    return type(name, full);
}

int FakeCore::dataListType(const std::string &elementType)
{
    return type("Sooloos.Broker.Api.DataList<" + elementType + ">", {});
}

const TypeDef *FakeCore::typeByName(const std::string &name) const
{
    for (const TypeDef &t : m_types)
        if (t.name == name)
            return &t;
    return nullptr;
}

Bytes FakeCore::encodeFields(const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const
{
    const TypeDef *t = typeByName(typeName);
    BinaryWriter w;
    if (!t)
        return w.flexInt(0).data();
    for (const auto &[name, value] : fields) {
        for (size_t i = 0; i < t->memberNames.size(); ++i) {
            if (t->memberNames[i] != name)
                continue;
            const int pt = int(t->memberTypes[i]);
            const Value v = value.isRef() ? Value(value.refOid()) : value;
            w.flexInt(int64_t(i + 1)).raw(serializeValue(pt, v));
            break;
        }
    }
    w.flexInt(0);
    return w.data();
}

Bytes FakeCore::pushObject(uint64_t oid, const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const
{
    const TypeDef *t = typeByName(typeName);
    const Bytes body = BinaryWriter().flexLong(oid).flexInt(t ? t->id : 0).raw(encodeFields(typeName, fields)).data();
    return encodeRequest(SrvPushObj, body, std::nullopt);
}

Bytes FakeCore::updateObject(uint64_t oid, const std::string &typeName, const std::vector<std::pair<std::string, Value>> &fields) const
{
    const TypeDef *t = typeByName(typeName);
    const Bytes body = BinaryWriter().flexLong(oid).flexInt(t ? t->id : 0).raw(encodeFields(typeName, fields)).data();
    return encodeRequest(SrvUpdateObj, body, std::nullopt);
}

Bytes FakeCore::pushList(uint64_t oid, const std::string &typeName, const std::vector<uint64_t> &refs) const
{
    const TypeDef *t = typeByName(typeName);
    BinaryWriter w;
    w.flexLong(oid).flexInt(t ? t->id : 0).integer(int64_t(refs.size()));
    for (uint64_t r : refs)
        w.flexLong(r);
    return encodeRequest(SrvPushObj, w.data(), std::nullopt);
}

Bytes FakeCore::event(uint64_t oid, const std::string &eventName, const Bytes &args)
{
    Bytes out;
    auto it = m_eventIds.find(eventName);
    if (it == m_eventIds.end()) {
        const int id = int(m_eventIds.size()) + 1;
        it = m_eventIds.emplace(eventName, id).first;
        out += encodeRequest(SrvDefEvent, BinaryWriter().flexInt(id).string(eventName).data(), std::nullopt);
    }
    out += encodeRequest(SrvEvent, BinaryWriter().flexLong(oid).flexInt(it->second).raw(args).data(), std::nullopt);
    return out;
}

Bytes FakeCore::flush()
{
    return encodeRequest(SrvFlush, "", std::nullopt);
}

void FakeCore::send(const Bytes &frames)
{
    if (m_broker >= 0)
        writeAll(m_broker, frames);
}

// ---- broker ------------------------------------------------------------------------------------------

void FakeCore::dropBroker()
{
    m_brokerWatch.reset();
    if (m_broker >= 0)
        ::close(m_broker);
    m_broker = -1;
    m_brokerReady = false;
}

void FakeCore::onBrokerAccept()
{
    const int fd = ::accept4(m_brokerListen, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0)
        return;
    m_brokerWatch.reset();
    if (m_broker >= 0)
        ::close(m_broker);
    m_broker = fd;
    m_handshakeStep = 0;
    m_in.clear();
    m_parser = FrameParser();
    m_brokerReady = false;
    m_methods.clear();
    m_clientTypes.clear();
    m_eventIds.clear();
    m_brokerWatch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) { onBrokerData(); });
}

void FakeCore::onBrokerData()
{
    char buf[65536];
    const ssize_t n = ::recv(m_broker, buf, sizeof buf, 0);
    if (n <= 0) {
        m_brokerWatch.reset();
        ::close(m_broker);
        m_broker = -1;
        m_brokerReady = false;
        return;
    }
    std::string_view chunk(buf, size_t(n));
    if (m_handshakeStep < 2) {
        m_in.append(chunk);
        if (m_handshakeStep == 0) {
            if (m_in.size() < 38)
                return;
            m_in.erase(0, 38);   // ROON 01 04 + server broker + client broker
            writeAll(m_broker, std::string("ROON\x01\x80", 6));
            m_handshakeStep = 1;
        }
        if (m_handshakeStep == 1) {
            if (m_in.size() < 6)
                return;
            m_in.erase(0, 6);   // ROON 01 02
            writeAll(m_broker, std::string("ROON\x01\x82", 6) + std::string(16, 's'));
            m_handshakeStep = 2;
        }
        chunk = std::string_view();
        const std::string rest = std::exchange(m_in, {});
        for (const Frame &f : m_parser.push(rest))
            onBrokerFrame(f);
        return;
    }
    for (const Frame &f : m_parser.push(chunk))
        onBrokerFrame(f);
}

void FakeCore::onBrokerFrame(const Frame &f)
{
    if (f.isResponse || m_broker < 0)
        return;   // the client's acks of our pings / flushes
    switch (f.cmd) {
    case CmdSendMsg:   // ConnectRequest (and, refused, the update requests)
        messages.push_back(f.body);
        if (onConnectRequest && f.rid) {
            send(onConnectRequest(*f.rid));
            return;
        }
        if (f.rid)
            send(encodeResponse(*f.rid, ""));
        return;
    case CmdGetSvc:
        if (f.rid && !answerGetSvc)
            return;
        if (f.rid) {
            // The initial graph and its FLUSH, then the answer (as her Core does).
            send(m_typeFrames + m_initial + flush() + encodeResponse(*f.rid, BinaryWriter().nullString().flexLong(m_opt.rootOid).data()));
            m_brokerReady = true;
        }
        return;
    case CmdPing:
        if (f.rid)
            send(encodeResponse(*f.rid, BinaryWriter().nullString().data()));
        return;
    case CmdDefMethod: {
        BinaryReader r(f.body);
        const int id = int(r.flexInt());
        const auto sig = r.string();
        if (sig)
            m_methods[id] = *sig;
        return;
    }
    case CmdCall: {
        BinaryReader r(f.body);
        Call c;
        c.oid = r.flexLong();
        const int mid = int(r.flexInt());
        c.signature = m_methods.contains(mid) ? m_methods[mid] : std::format("#{}", mid);
        c.args = Bytes(std::string_view(f.body).substr(size_t(r.pos())));
        c.wantsReply = f.rid.has_value();
        m_calls.push_back(c);
        for (const auto &[part, handler] : m_handlers) {
            if (!contains(c.signature, part))
                continue;
            const Reply reply = handler(c);
            Bytes out = reply.before;
            if (f.rid) {
                BinaryWriter w;
                if (reply.status.empty())
                    w.nullString();
                else
                    w.string(reply.status);
                out += encodeResponse(*f.rid, w.data() + reply.payload);
            }
            out += reply.after;
            send(out);
            return;
        }
        if (f.rid)
            send(encodeResponse(*f.rid, BinaryWriter().string("NotFound").data()));
        return;
    }
    case CmdDefType: {
        BinaryReader r(f.body);
        r.flexInt();
        if (const auto name = r.string())
            m_clientTypes.push_back(*name);
        return;
    }
    default:
        return;   // GCOBJS
    }
}

// ---- MOO over WebSocket ----------------------------------------------------------------------------------

void FakeCore::onMooAccept()
{
    const int fd = ::accept4(m_mooListen, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0)
        return;
    auto c = std::make_unique<WsClient>();
    c->fd = fd;
    WsClient *raw = c.get();
    c->watch = std::make_unique<IoWatch>(fd, EPOLLIN, [this, raw](uint32_t) { onMooData(*raw); });
    m_moo.push_back(std::move(c));
}

void FakeCore::onMooData(WsClient &c)
{
    char buf[65536];
    const ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
    if (n <= 0) {
        c.watch.reset();
        ::close(c.fd);
        c.fd = -1;
        return;
    }
    std::string data(buf, size_t(n));
    if (!c.handshaken) {
        c.in += data;
        const size_t end = c.in.find("\r\n\r\n");
        if (end == std::string::npos)
            return;
        // A plain HTTP GET (export's file and image downloads): the handler's bytes, or 404.
        if (c.in.starts_with("GET ") && onHttpGet && !containsIgnoreCaseAscii(c.in.substr(0, end), "Upgrade: websocket")) {
            const std::string target = c.in.substr(4, c.in.find(' ', 4) - 4);
            const std::optional<Bytes> body = onHttpGet(target);
            const std::string extra = httpGetHeaders ? httpGetHeaders(target) : std::string();
            writeAll(c.fd, body ? "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body->size()) + "\r\n" + extra + "Connection: close\r\n\r\n" + *body
                                : std::string("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
            c.watch.reset();
            ::close(c.fd);
            c.fd = -1;
            return;
        }
        // A plain HTTP POST (agent I: the internet discovery query): the handler's answer as JSON, or 404.
        if (c.in.starts_with("POST ")) {
            size_t length = 0;
            for (const std::string &line : split(c.in.substr(0, end), "\r\n"))
                if (startsWithIgnoreCaseAscii(line, "Content-Length:"))
                    length = size_t(parseUInt64(trimmed(line.substr(15))).value_or(0));
            if (c.in.size() < end + 4 + length)
                return;
            const std::string target = c.in.substr(5, c.in.find(' ', 5) - 5);
            const Bytes body(c.in.substr(end + 4, length));
            posts.emplace_back(target, body);
            const std::optional<Bytes> answer = onHttpPost ? onHttpPost(target, body) : std::nullopt;
            writeAll(c.fd, answer ? "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(answer->size()) +
                                        "\r\nConnection: close\r\n\r\n" + *answer
                                  : std::string("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
            c.watch.reset();
            ::close(c.fd);
            c.fd = -1;
            return;
        }
        // A plain HTTP PUT (RemoteImport's /import/upload): the body, then the handler's answer, then close.
        if (c.in.starts_with("PUT ")) {
            size_t length = 0;
            for (const std::string &line : split(c.in.substr(0, end), "\r\n"))
                if (startsWithIgnoreCaseAscii(line, "Content-Length:"))
                    length = size_t(parseUInt64(trimmed(line.substr(15))).value_or(0));
            if (c.in.size() < end + 4 + length)
                return;   // more body to come
            Upload u;
            u.target = c.in.substr(4, c.in.find(' ', 4) - 4);
            u.body = Bytes(c.in.substr(end + 4, length));
            uploads.push_back(u);
            const std::string answer = onUpload ? onUpload(u) : std::string("1502") + toHex(std::to_string(uploads.size()));
            writeAll(c.fd, "HTTP/1.0 200 OK\r\nContent-Length: " + std::to_string(answer.size()) + "\r\n\r\n" + answer);
            c.watch.reset();
            ::close(c.fd);
            c.fd = -1;
            return;
        }
        std::string key;
        for (const std::string &line : split(c.in.substr(0, end), "\r\n"))
            if (startsWithIgnoreCaseAscii(line, "Sec-WebSocket-Key:"))
                key = trimmed(line.substr(18));
        writeAll(c.fd, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                           ws::acceptKey(key) + "\r\n\r\n");
        c.handshaken = true;
        data = c.in.substr(end + 4);
        c.in.clear();
        if (data.empty())
            return;
    }
    std::vector<ws::Frame> frames;
    c.decoder.push(data, frames);
    for (const ws::Frame &f : frames) {
        if (f.opcode == ws::Close) {
            c.watch.reset();
            ::close(c.fd);
            c.fd = -1;
            return;
        }
        if (f.opcode == ws::Ping) {
            writeAll(c.fd, ws::encodeFrame(ws::Pong, f.payload, std::nullopt));
            continue;
        }
        if (f.opcode != ws::Binary && f.opcode != ws::Text)
            continue;
        const auto m = moo2::decode(f.payload);
        if (!m || m->verb != "REQUEST")
            continue;
        mooRequests.push_back(m->name);
        onMooRequest(c, m->name, m->requestId, m->body);
    }
}

void FakeCore::onMooRequest(WsClient &c, const std::string &name, int rid, const Json &)
{
    auto send = [&](const std::string &verb, const std::string &n, const Json &body) {
        writeAll(c.fd, ws::encodeFrame(ws::Binary, moo2::encode(verb, n, rid, &body), std::nullopt));
    };
    if (name == "com.roonlabs.registry:1/info") {
        send("COMPLETE", "Success", Json{{"core_id", m_opt.coreId}, {"display_name", m_opt.name}, {"display_version", m_opt.version}});
    } else if (name == "com.roonlabs.registry:1/register") {
        send("CONTINUE", "Registered", Json{{"core_id", m_opt.coreId}, {"token", "fake-token"}, {"display_name", m_opt.name},
                                          {"display_version", m_opt.version}});
    } else if (name == "com.roonlabs.transport:2/subscribe_zones") {
        send("CONTINUE", "Subscribed", Json{{"zones", zones}});
    } else {
        send("COMPLETE", "Success", Json::object());
    }
}

} // namespace loom::fake
