#include "Server.h"

#include "base/Log.h"

namespace arc::ipc {

using namespace loom::base;

namespace {
constexpr int kProtocol = 1;
constexpr int kApiLevel = 1;
} // namespace

Server::Server(PropStore &props, ModelStore &models, std::string version)
    : m_props(props), m_models(models), m_version(std::move(version))
{
    m_modelTimer.setSingleShot(true);
    m_modelTimer.setInterval(0);
    m_modelTimer.setCallback([this] { flushModels(); });
    m_props.flushed.connect(m_life, [this](const Json &changes) { broadcast({{"event", "props"}, {"changes", changes}}); });
    m_models.modelSet.connect(m_life, [this](const std::string &id, Model *m) { watch(id, m); });
    for (auto &[id, m] : m_models.all())
        watch(id, m);
    m_server.onNewConnection = [this](std::unique_ptr<UnixConnection> sock) {
        const uint64_t id = ++m_next;
        Client c;
        c.sock = std::move(sock);
        c.sock->onData = [this, id](const Bytes &d) { onData(id, d); };
        c.sock->onDisconnected = [this, id] {
            Loop::instance().invokeLater([this, id] { drop(id); }, m_life.guard());
        };
        m_clients.emplace(id, std::move(c));
        clientsChanged.emit();
    };
}

Server::~Server() { m_life.reset(); }

bool Server::listen(const std::string &path)
{
    if (!m_server.listen(path, 0700)) {
        m_error = m_server.errorString();
        return false;
    }
    return true;
}

int Server::clientCount() const { return int(m_clients.size()); }

int Server::fullClientCount() const
{
    int n = 0;
    for (const auto &[id, c] : m_clients)
        n += c.full ? 1 : 0;
    return n;
}

void Server::drop(uint64_t id)
{
    if (m_clients.erase(id))
        clientsChanged.emit();
}

void Server::onData(uint64_t id, const std::string &data)
{
    auto it = m_clients.find(id);
    if (it == m_clients.end())
        return;
    it->second.buf += data;
    if (it->second.buf.size() > 16 * 1024 * 1024) {
        logWarning("arcd: ipc client sent an over-long line, dropping it");
        it->second.sock->abort();
        Loop::instance().invokeLater([this, id] { drop(id); }, m_life.guard());
        return;
    }
    for (;;) {
        it = m_clients.find(id);
        if (it == m_clients.end())
            return;
        const size_t nl = it->second.buf.find('\n');
        if (nl == std::string::npos)
            return;
        const std::string line = it->second.buf.substr(0, nl);
        it->second.buf.erase(0, nl + 1);
        if (line.find_first_not_of(" \t\r") == std::string::npos)
            continue;
        bool ok = false;
        const Json msg = parseJson(line, &ok);
        if (!ok || !msg.is_object()) {
            send(id, {{"event", "error"}, {"error", "bad json"}});
            continue;
        }
        handle(id, msg);
    }
}

void Server::send(uint64_t id, const Json &msg)
{
    auto it = m_clients.find(id);
    if (it == m_clients.end() || !it->second.sock || !it->second.sock->isConnected())
        return;
    it->second.sock->write(dumpJson(msg) + "\n");
}

void Server::broadcast(const Json &event)
{
    const std::string line = dumpJson(event) + "\n";
    for (auto &[id, c] : m_clients)
        if (c.full && c.sock && c.sock->isConnected())
            c.sock->write(line);
}

void Server::handle(uint64_t id, const Json &msg)
{
    const std::string cmd = jstr(msg, "cmd");
    if (cmd == "hello") {
        auto &c = m_clients[id];
        c.hello = true;
        c.name = jstr(msg, "client");
        c.role = jstr(msg, "role");
        c.full = jstrOr(msg, "subscribe", "full") == "full";
        send(id, {{"v", 1}, {"event", "hello"}, {"version", m_version}, {"protocol", kProtocol}, {"apiLevel", kApiLevel}});
        if (c.full)
            sendSnapshot(id);
        clientsChanged.emit();
        return;
    }
    if (cmd == "call") {
        const std::string method = jstr(msg, "method");
        const Json args = msg.contains("args") && msg["args"].is_object() ? msg["args"] : Json::object();
        const Json reqId = msg.contains("id") ? msg["id"] : Json();
        auto it = m_calls.find(method);
        auto reply = [this, id, reqId, method, g = m_life.guard()](bool ok, const Json &r) {
            if (!g)
                return;
            if (!ok)
                logInfo("arcd: call {} failed: {}", method, r.is_string() ? r.get<std::string>() : dumpJson(r));
            if (reqId.is_null())
                return;
            Json ev = {{"event", "result"}, {"id", reqId}, {"method", method}, {"ok", ok}};
            ev[ok ? "result" : "error"] = r;
            send(id, ev);
        };
        if (it == m_calls.end()) {
            reply(false, "unknown method " + method);
            return;
        }
        it->second(args, reply);
        return;
    }
    if (cmd == "setProp") {
        const std::string name = jstr(msg, "name");
        const bool ok = m_setProp && m_setProp(name, msg.contains("value") ? msg["value"] : Json());
        if (!ok) {
            m_props.resend(name);
            send(id, {{"event", "props"}, {"changes", {{name, m_props.get(name)}}}});
        }
        return;
    }
    if (cmd == "fetchRows") {
        const std::string mid = jstr(msg, "id");
        Model *m = m_models.model(mid);
        if (!m)
            return;
        const int start = std::max(0, jint(msg, "start"));
        const int count = std::clamp(jint(msg, "count"), 0, 1000);
        Json rows = Json::array();
        for (int i = start; i < std::min(m->count(), start + count); ++i)
            rows.push_back(m->get(i));
        send(id, {{"event", "modelRows"}, {"id", mid}, {"start", start}, {"rows", rows}});
        return;
    }
    if (cmd == "quit") {
        quitRequested.emit();
        return;
    }
    send(id, {{"event", "error"}, {"error", "unknown cmd " + cmd}});
}

Json Server::modelPayload(const std::string &id, Model &m, bool withRows) const
{
    Json p = {{"id", id}, {"roles", m.roles()}, {"total", m.total()}, {"count", m.count()}, {"loading", m.loading()}};
    if (withRows && m.inlineRows()) {
        Json rows = Json::array();
        for (int i = 0; i < m.count(); ++i)
            rows.push_back(m.get(i));
        p["rows"] = rows;
    }
    return p;
}

void Server::sendSnapshot(uint64_t id)
{
    Json models = Json::object();
    for (auto &[mid, m] : m_models.all())
        models[mid] = modelPayload(mid, *m, true);
    Json snap = {{"event", "snapshot"}, {"props", m_props.all()}, {"models", models}};
    if (m_extras) {
        const Json extra = m_extras();
        for (auto it = extra.begin(); it != extra.end(); ++it)
            snap[it.key()] = it.value();
    }
    send(id, snap);
}

void Server::watch(const std::string &id, Model *m)
{
    auto mark = [this, id] {
        m_dirtyModels.insert(id);
        if (!m_modelTimer.isActive())
            m_modelTimer.start();
    };
    m_conns.push_back(m->modelReset.scoped(mark));
    m_conns.push_back(m->rowsInserted.scoped(mark));
    m_conns.push_back(m->rowsRemoved.scoped(mark));
    m_conns.push_back(m->loadingChanged.scoped(mark));
    m_conns.push_back(m->totalChanged.scoped(mark));
    m_conns.push_back(m->dataChanged.scoped([mark](int, int) { mark(); }));
    mark();
}

void Server::flushModels()
{
    auto dirty = std::move(m_dirtyModels);
    m_dirtyModels.clear();
    for (const auto &id : dirty) {
        Model *m = m_models.model(id);
        if (!m)
            continue;
        Json p = modelPayload(id, *m, true);
        if (m->inlineRows()) {
            p["event"] = "modelReset";
        } else {
            p["event"] = "modelMeta";
            p["reset"] = true;
        }
        broadcast(p);
    }
}

} // namespace arc::ipc
