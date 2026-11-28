#include "Remoting.h"
#include "Connection.h"
#include "Wire.h"

namespace loom::intern {

Remoting::Remoting(Connection *conn, QObject *parent)
    : QObject(parent)
    , m_conn(conn)
{
    connect(conn, &Connection::dataReceived, this, &Remoting::onData);
    connect(conn, &Connection::closed, this, [this](const QString &reason) { failAll(reason); });
}

void Remoting::sendRaw(const QByteArray &bytes)
{
    m_conn->send(bytes);
}

int Remoting::methodId(const QString &signature)
{
    auto it = m_methodIds.constFind(signature);
    if (it != m_methodIds.cend())
        return *it;
    const int id = int(m_methodIds.size()) + 1;
    m_methodIds.insert(signature, id);
    // DEFMETHOD on first use: (methodId, signature). The Core resolves by signature.
    sendRaw(encodeRequest(CmdDefMethod, BinaryWriter().flexInt(id).string(signature).data(), std::nullopt));
    return id;
}

int Remoting::defineType(const QString &typeName, const QList<TypeMemberDecl> &members)
{
    auto it = m_types.constFind(typeName);
    if (it != m_types.cend()) {
        // The Core stores property mappings per local type id; a second schema
        // for the same name would silently corrupt field indexes.
        Q_ASSERT(it->second.size() == members.size());
        return it->first;
    }
    const int id = m_nextTypeId++;
    BinaryWriter w;
    w.flexInt(id).string(typeName).flexInt(members.size());
    for (const auto &m : members)
        w.string(m.name).integer(m.propType);
    sendRaw(encodeRequest(CmdDefType, w.data(), std::nullopt));
    m_types.insert(typeName, {id, members});
    return id;
}

quint32 Remoting::sendRequest(quint8 cmd, const QByteArray &body, Callback cb, int timeoutMs)
{
    m_rid = (m_rid + 1) & 0x7fffffff;
    const quint32 rid = m_rid;
    Pending p;
    p.cb = std::move(cb);
    p.timer = new QTimer(this);
    p.timer->setSingleShot(true);
    connect(p.timer, &QTimer::timeout, this, [this, rid, cmd] {
        auto it = m_pending.find(rid);
        if (it == m_pending.end())
            return;
        Pending dead = std::move(*it);
        m_pending.erase(it);
        dead.timer->deleteLater();
        CallResult r;
        r.transportError = true;
        r.status = QStringLiteral("request %1 (cmd %2) timed out").arg(rid).arg(cmd);
        if (dead.cb)
            dead.cb(r);
    });
    p.timer->start(timeoutMs);
    m_pending.insert(rid, std::move(p));
    sendRaw(encodeRequest(cmd, body, rid));
    return rid;
}

void Remoting::getService(const QByteArray &guid16, std::function<void(bool, quint64, const QString &)> cb)
{
    sendRequest(CmdGetSvc, BinaryWriter().guid(guid16).data(), [cb = std::move(cb)](const CallResult &r) {
        if (!r.success) {
            cb(false, 0, r.status);
            return;
        }
        BinaryReader rd(r.payload);
        const quint64 oid = rd.flexLong();
        cb(rd.ok(), oid, r.status);
    }, 15000);
}

void Remoting::call(quint64 oid, const QString &signature, const QByteArray &args, Callback cb, int timeoutMs)
{
    const int mid = methodId(signature);
    BinaryWriter w;
    w.flexLong(oid).flexInt(mid).raw(args);
    sendRequest(CmdCall, w.data(), std::move(cb), timeoutMs);
}

void Remoting::callNoReply(quint64 oid, const QString &signature, const QByteArray &args)
{
    const int mid = methodId(signature);
    BinaryWriter w;
    w.flexLong(oid).flexInt(mid).raw(args);
    sendRaw(encodeRequest(CmdCall, w.data(), std::nullopt));
}

void Remoting::ping(Callback cb)
{
    sendRequest(CmdPing, {}, std::move(cb), 10000);
}

void Remoting::gcObjects(const QList<quint64> &oids)
{
    if (oids.isEmpty())
        return;
    BinaryWriter w;
    w.flexInt(oids.size());
    for (quint64 oid : oids)
        w.flexLong(oid);
    sendRaw(encodeRequest(CmdGcObjs, w.data(), std::nullopt));
}

void Remoting::failAll(const QString &reason)
{
    auto pending = std::exchange(m_pending, {});
    for (auto &p : pending) {
        p.timer->stop();
        p.timer->deleteLater();
        CallResult r;
        r.transportError = true;
        r.status = reason;
        if (p.cb)
            p.cb(r);
    }
}

CallResult Remoting::parseResult(const QByteArray &body)
{
    CallResult r;
    BinaryReader rd(body);
    const auto status = rd.string();   // null string == success
    r.status = status.value_or(QString());
    r.success = rd.ok() && (r.status.isEmpty() || r.status == QLatin1String("Success"));
    r.payload = body.mid(rd.pos());
    return r;
}

void Remoting::onData(const QByteArray &bytes)
{
    for (const Frame &f : m_parser.push(bytes))
        handleFrame(f);
}

void Remoting::handleFrame(const Frame &frame)
{
    if (frame.isResponse) {
        if (!frame.rid)
            return;
        auto it = m_pending.find(*frame.rid);
        if (it == m_pending.end())
            return;   // late answer to a request that already timed out
        it->chunks.append(frame.body);
        if (!frame.isFinal)
            return;
        Pending done = std::move(*it);
        m_pending.erase(it);
        done.timer->stop();
        done.timer->deleteLater();
        if (done.cb)
            done.cb(parseResult(done.chunks));
        return;
    }

    if (frame.cmd == SrvPing) {
        if (frame.rid)
            sendRaw(encodeResponse(*frame.rid, {}));
        emit pingReceived();
        return;
    }

    emit pushed(frame);
    // Every server request that carries a rid wants an (empty) final answer.
    if (frame.rid)
        sendRaw(encodeResponse(*frame.rid, {}));
}

} // namespace loom::intern
