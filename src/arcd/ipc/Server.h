// IPC v1 server (the owner's Loom wire design, docs/ipc.md): newline-delimited JSON over a 0700
// Unix socket. hello -> hello + snapshot; props diffs; models as modelReset (inline rows) or
// modelMeta + fetchRows/modelRows; call / setProp; events.
#pragma once

#include "Models.h"
#include "PropStore.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace arc::ipc {

using loom::base::Json;

// Answers a call: ok + result, or !ok + error text. Safe to call later, once, or never.
using Reply = std::function<void(bool ok, const Json &resultOrError)>;
using CallHandler = std::function<void(const Json &args, Reply reply)>;

class Server {
public:
    Server(PropStore &props, ModelStore &models, std::string version);
    ~Server();
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    bool listen(const std::string &path);
    std::string errorString() const { return m_error; }

    void addCall(const std::string &method, CallHandler h) { m_calls[method] = std::move(h); }
    // setProp {name, value}: false = rejected (the current value goes back to the sender).
    void setPropHandler(std::function<bool(const std::string &name, const Json &value)> h) { m_setProp = std::move(h); }
    // Extra snapshot members ("position" ...).
    void setSnapshotExtras(std::function<Json()> fn) { m_extras = std::move(fn); }

    // To every full client.
    void broadcast(const Json &event);
    int clientCount() const;
    int fullClientCount() const;

    loom::base::Signal<> quitRequested;
    loom::base::Signal<> clientsChanged;

private:
    struct Client {
        std::unique_ptr<loom::base::UnixConnection> sock;
        bool full = false;
        bool hello = false;
        std::string name, role, buf;
    };

    void onData(uint64_t id, const std::string &data);
    void handle(uint64_t id, const Json &msg);
    void send(uint64_t id, const Json &msg);
    void sendSnapshot(uint64_t id);
    Json modelPayload(const std::string &id, Model &m, bool withRows) const;
    void watch(const std::string &id, Model *m);
    void flushModels();
    void drop(uint64_t id);

    PropStore &m_props;
    ModelStore &m_models;
    std::string m_version;
    loom::base::UnixServer m_server;
    std::string m_error;
    std::map<uint64_t, Client> m_clients;
    uint64_t m_next = 0;
    std::map<std::string, CallHandler> m_calls;
    std::function<bool(const std::string &, const Json &)> m_setProp;
    std::function<Json()> m_extras;
    std::set<std::string> m_dirtyModels;
    loom::base::Timer m_modelTimer;
    std::vector<loom::base::ScopedConnection> m_conns;
    loom::base::Lifetime m_life;
};

} // namespace arc::ipc
