// IPC v1 server for loomd without Qt: the same Unix socket, the same JSON lines, events and
// commands as src/daemon/DaemonServer.cpp (handshake, full and mini subscriptions, props diffs,
// models, call routing, open requests with the frontend launch, quit, legacy DMS commands).
// docs/ipc-protocol.md is the contract; tst_daemon2's golden transcript checks it against the Qt
// server.
//
// Differences from the Qt server, all invisible to a client that applies what it receives:
//  - roles are listed in their declared order (Qt: QHash order, different on every run);
//  - models flushed together go out sorted by id (Qt: QSet order);
//  - a mini `state` identical to the last one a client got is not sent again (Qt repeated it
//    on every zone / prefs / connection signal);
//  - a client's snapshot no longer swallows prop changes still waiting for the batch: the other
//    full clients get them too (Qt reset its diff baseline on every snapshot).
#pragma once

#include "DaemonState.h"

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

// What another daemon on this server (arcd) adds to loomd's protocol; loomd sets none of it. docs/arc-ipc.md.
struct ServerExtension {
    using Reply = std::function<void(bool ok, const Json &resultOrError)>;

    std::string prefix;   // of every name of its own on the wire ("arc:")
    Json hello = Json::object();   // members added to `hello`
    // Its own props and models, sent with the prefix. A client gets the public ones; one that said `raw` in its hello
    // gets all of them, and the events of broadcastRaw().
    PropStore *props = nullptr;
    ModelStore *models = nullptr;
    std::set<std::string> publicProps, publicModels;
    // Every `call`, before loomd's own handling; false = not taken. With an extension, a call that carries an `id` is
    // answered with a `result` event.
    std::function<bool(const std::string &method, const Json &args, Reply reply)> call;
    // setProp on a prefixed name (given without the prefix); false = rejected, the current value goes out again.
    std::function<bool(const std::string &name, const Json &value)> setProp;
    std::vector<std::string> frontendArgs;   // for a frontend started by an open request
};

class DaemonServer2 {
public:
    // version: what `hello` reports (QCoreApplication::applicationVersion, LOOM_VERSION).
    DaemonServer2(DaemonState &state, DaemonCommands &commands, std::string version);
    ~DaemonServer2();
    DaemonServer2(const DaemonServer2 &) = delete;
    DaemonServer2 &operator=(const DaemonServer2 &) = delete;

    // Before listen().
    void setExtension(ServerExtension extension);
    // To the clients that said `raw` in their hello.
    void broadcastRaw(const Json &event) { broadcastFull(event, true); }

    // A name without a directory lives in /tmp. The file is removed first (QLocalServer::removeServer).
    bool listen(const std::string &socketName);
    std::string socketName() const { return m_socketName; }
    int clientCount() const { return int(m_clients.size()); }

    loom::base::Signal<> quitRequested;

private:
    enum class SubMode { None, Mini, Full };
    struct Client {
        std::unique_ptr<loom::base::UnixConnection> sock;
        SubMode mode = SubMode::None;
        std::string name;
        std::string role;   // "ui", "bridge", "cli"
        std::string buf;
        std::string lastMini;   // the last `state` line it got
        bool raw = false;       // wants the extension's own data too
        bool yearOnRecord = false;   // Year On Record closes when it goes
    };

    void onNewConnection(std::unique_ptr<loom::base::UnixConnection> sock);
    void onClientData(uint64_t id, const std::string &data);
    void onClientDisconnected(uint64_t id);
    void handleMessage(uint64_t id, const Json &req);
    void handleCall(uint64_t id, const std::string &method, const Json &args);
    void handleOpen(const std::string &cmd, const Json &req);
    std::string frontendToLaunch() const;

    bool connected(const Client &c) const { return c.sock && c.sock->isConnected(); }
    void send(Client &c, const std::string &line);
    void sendSnapshot(Client &c);
    void sendMiniState(Client &c, bool force);
    Json buildMiniState() const;
    void pushMini();
    void broadcastFull(const Json &obj, bool rawOnly = false);
    Json extensionProps(const Json &values, bool raw) const;
    bool hiddenModel(const std::string &wireId) const;
    Model *findModel(const std::string &wireId) const;
    ServerExtension::Reply replyTo(uint64_t client, const Json &requestId, const std::string &method);

    void watchModel(const std::string &id, Model *m);
    void scheduleModelSync(const std::string &id, bool reset);
    void flushModelSync();
    Json modelPayload(const std::string &id, const Model &m, bool includeRows) const;

    DaemonState &m_state;
    DaemonCommands &m_commands;
    std::string m_version;
    ServerExtension m_ext;
    loom::base::Loop &m_loop;
    loom::base::UnixServer m_server;
    std::string m_socketName;
    std::map<uint64_t, Client> m_clients;
    uint64_t m_nextClient = 0;
    std::vector<std::pair<uint64_t, Json>> m_pendingSearches;   // client, request id
    // An open request made while no UI frontend was connected: loomd starts one and hands the
    // request over when it says hello.
    Json m_pendingOpen = Json::object();
    int64_t m_pendingOpenAt = -1;   // Loop::nowMs() when it was made, -1 = none

    std::map<std::string, Model *> m_watched;
    std::map<std::string, std::vector<loom::base::ScopedConnection>> m_watchConns;
    std::set<std::string> m_dirtyReset, m_dirtyMeta;
    loom::base::Timer m_modelTimer;
    std::vector<loom::base::ScopedConnection> m_conns;
    loom::base::Lifetime m_life;
};

} // namespace loom::daemon2
