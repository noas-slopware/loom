#include "Remoting.h"
#include "Connection.h"
#include "Wire.h"

#include "base/Log.h"

#include <format>

namespace loom::intern2 {

using namespace loom::base;

Remoting::Remoting(Connection &conn, Loop &loop) : m_conn(conn), m_loop(loop)
{
    m_dataConn = conn.dataReceived.scoped([this](const Bytes &b) { onData(b); });
    m_closedConn = conn.closed.scoped([this](const std::string &reason) { failAll(reason); });
}

Remoting::~Remoting()
{
    m_life.reset();
}

void Remoting::sendRaw(const Bytes &bytes)
{
    m_conn.send(bytes);
}

int Remoting::methodId(const std::string &signature)
{
    const auto it = m_methodIds.find(signature);
    if (it != m_methodIds.end())
        return it->second;
    const int id = int(m_methodIds.size()) + 1;
    m_methodIds.emplace(signature, id);
    // DEFMETHOD on first use: (methodId, signature). The Core resolves by signature.
    sendRaw(encodeRequest(CmdDefMethod, BinaryWriter().flexInt(id).string(signature).data(), std::nullopt));
    return id;
}

int Remoting::defineType(const std::string &typeName, const std::vector<TypeMemberDecl> &members)
{
    const auto it = m_types.find(typeName);
    if (it != m_types.end()) {
        // The Core stores property mappings per local type id; a second schema
        // for the same name would silently corrupt field indexes.
        if (it->second.second.size() != members.size())
            logWarning("loom: defineType({}) again with {} members, first had {}", typeName, members.size(),
                       it->second.second.size());
        return it->second.first;
    }
    const int id = m_nextTypeId++;
    BinaryWriter w;
    w.flexInt(id).string(typeName).flexInt(int64_t(members.size()));
    for (const auto &m : members)
        w.string(m.name).integer(m.propType);
    sendRaw(encodeRequest(CmdDefType, w.data(), std::nullopt));
    m_types.emplace(typeName, std::make_pair(id, members));
    return id;
}

uint32_t Remoting::sendRequest(uint8_t cmd, const Bytes &body, Callback cb, int timeoutMs)
{
    m_rid = (m_rid + 1) & 0x7fffffff;
    const uint32_t rid = m_rid;
    Pending p;
    p.cb = std::move(cb);
    p.timer = std::make_unique<Timer>(m_loop);
    p.timer->setSingleShot(true);
    p.timer->setCallback([this, rid, cmd] {
        auto it = m_pending.find(rid);
        if (it == m_pending.end())
            return;
        Pending dead = std::move(it->second);
        m_pending.erase(it);
        CallResult r;
        r.transportError = r.unanswered = true;
        r.status = std::format("request {} (cmd {}) timed out", rid, cmd);
        if (dead.cb)
            dead.cb(r);
        // `dead` (and the timer running this callback) goes away here: allowed by Timer.
    });
    p.timer->start(timeoutMs);
    m_pending.emplace(rid, std::move(p));
    sendRaw(encodeRequest(cmd, body, rid));
    return rid;
}

void Remoting::getService(const Bytes &guid16, std::function<void(bool, uint64_t, const std::string &)> cb)
{
    sendRequest(CmdGetSvc, BinaryWriter().guid(guid16).data(), [cb = std::move(cb)](const CallResult &r) {
        if (!r.success) {
            cb(false, 0, r.status);
            return;
        }
        BinaryReader rd(r.payload);
        const uint64_t oid = rd.flexLong();
        cb(rd.ok(), oid, r.status);
    }, 15000);
}

void Remoting::call(uint64_t oid, const std::string &signature, const Bytes &args, Callback cb, int timeoutMs)
{
    const int mid = methodId(signature);
    BinaryWriter w;
    w.flexLong(oid).flexInt(mid).raw(args);
    sendRequest(CmdCall, w.data(), std::move(cb), timeoutMs);
}

void Remoting::callNoReply(uint64_t oid, const std::string &signature, const Bytes &args)
{
    const int mid = methodId(signature);
    BinaryWriter w;
    w.flexLong(oid).flexInt(mid).raw(args);
    sendRaw(encodeRequest(CmdCall, w.data(), std::nullopt));
}

void Remoting::sendMessage(const Bytes &fseMessage)
{
    sendRaw(encodeRequest(CmdSendMsg, fseMessage, std::nullopt));
}

void Remoting::ping(Callback cb)
{
    sendRequest(CmdPing, {}, std::move(cb), 10000);
}

void Remoting::gcObjects(const std::vector<uint64_t> &oids)
{
    if (oids.empty())
        return;
    BinaryWriter w;
    w.flexInt(int64_t(oids.size()));
    for (uint64_t oid : oids)
        w.flexLong(oid);
    sendRaw(encodeRequest(CmdGcObjs, w.data(), std::nullopt));
}

void Remoting::failAll(const std::string &reason)
{
    auto pending = std::exchange(m_pending, {});
    const Guard alive = m_life.guard();
    for (auto &[rid, p] : pending) {
        p.timer->stop();
        CallResult r;
        r.transportError = true;
        r.status = reason;
        if (p.cb)
            p.cb(r);
        if (!alive)
            return;
    }
}

CallResult Remoting::parseResult(const Bytes &body)
{
    CallResult r;
    BinaryReader rd(body);
    const auto status = rd.string();   // null string == success
    r.status = status.value_or(std::string());
    r.success = rd.ok() && (r.status.empty() || r.status == "Success");
    r.payload = body.mid(size_t(rd.pos()));
    return r;
}

void Remoting::onData(const Bytes &bytes)
{
    const Guard alive = m_life.guard();
    for (const Frame &f : m_parser.push(bytes)) {
        handleFrame(f);
        if (!alive)
            return;
    }
}

void Remoting::handleFrame(const Frame &frame)
{
    if (frame.isResponse) {
        if (!frame.rid)
            return;
        if (*frame.rid == 1) {   // the ConnectRequest's answers (non-final, then more on the same rid)
            if (!frame.body.empty())
                connectReply.emit(frame.body);
            return;
        }
        auto it = m_pending.find(*frame.rid);
        if (it == m_pending.end())
            return;   // late answer to a request that already timed out
        it->second.chunks += frame.body;
        if (!frame.isFinal)
            return;
        Pending done = std::move(it->second);
        m_pending.erase(it);
        done.timer->stop();
        if (done.cb)
            done.cb(parseResult(done.chunks));
        return;
    }

    if (frame.cmd == SrvPing) {
        if (frame.rid)
            sendRaw(encodeResponse(*frame.rid, {}));
        pingReceived.emit();
        return;
    }

    const Guard alive = m_life.guard();
    pushed.emit(frame);
    if (!alive)
        return;
    // Every server request that carries a rid wants an (empty) final answer.
    if (frame.rid)
        sendRaw(encodeResponse(*frame.rid, {}));
}

} // namespace loom::intern2
