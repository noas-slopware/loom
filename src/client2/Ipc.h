// Qt-free client of loomd's Unix-socket IPC v1 (docs/ipc-protocol.md), on loom_base's sd-event loop. With kind Arcd it talks to
// arcd instead, which speaks the same protocol (docs/arc-ipc.md); "loomd" below stands for either.
// Shared by the CLI (loom) and the terminal UI (loom-tui).
//
// Connecting: the socket path follows loomd (/tmp/<name>, LOOM_DAEMON_SOCKET or --socket). When nobody
// listens, loomd is started once (stdio on /dev/null, its own session, double-forked so it never
// lingers as a zombie) and the client waits for the socket to appear (inotify on its directory,
// plus a slow retry for a socket file that exists before listen()). No polling while connected.
#pragma once

#include "base/Backend.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace loom::client2 {

using base::Json;

// loomd's rule: a name without '/' lives in /tmp.
std::string socketPath(const std::string &name);
// The daemon to start: $LOOM_DAEMON_BINARY ($ARC_DAEMON_BINARY for arcd), ~/.local/bin, /usr/local/bin,
// /usr/bin, else its name on $PATH.
std::string findDaemonBinary(backend::Kind kind = backend::Kind::Loomd);
// Start `binary [--socket name] [--replace]` detached with stdio on /dev/null. False when it can't be started.
bool spawnDaemon(const std::string &binary, const std::string &socketName, bool passSocket, bool replace = false);

struct ConnectOptions {
    backend::Kind kind = backend::Kind::Loomd;
    std::string socketName;           // empty = backend::defaultSocket(kind)
    std::string clientName = "loom-cli";
    std::string role = "cli";         // "ui" | "bridge" | "cli"
    std::string subscribe = "full";   // "full" | "mini"
    bool spawn = true;                // start loomd when nobody listens
    std::string daemonBinary;         // empty = findDaemonBinary()
    bool reconnect = false;           // after a disconnect, keep trying (TUI)
    int connectTimeoutMs = 10000;     // give up (onFailure) after this long without a connection
};

class IpcClient {
public:
    explicit IpcClient(base::Loop &loop = base::Loop::instance());
    ~IpcClient();
    IpcClient(const IpcClient &) = delete;
    IpcClient &operator=(const IpcClient &) = delete;

    void start(ConnectOptions opts);
    void stop();
    bool connected() const { return m_conn && m_conn->isConnected(); }
    // True after loomd answered hello.
    bool ready() const { return m_ready; }
    const std::string &path() const { return m_path; }
    const std::string &daemonVersion() const { return m_daemonVersion; }
    // The hello reply's apiLevel (base/ApiLevel.h); 1 for a loomd that predates it, 0 before the hello.
    int daemonApiLevel() const { return m_daemonApiLevel; }
    bool spawned() const { return m_spawned; }
    // What the daemon can do (docs/arc-ipc.md, the feature tables): its hello's list, before that what its kind has.
    bool feature(const std::string &name) const;
    bool arc() const { return m_opts.kind == backend::Kind::Arcd; }
    // The daemon on the socket is the other mode's: onFailure said so, and nothing more is tried.
    bool wrongDaemon() const { return m_wrongDaemon; }

    // Every server event, `hello` included (event name, whole message).
    std::function<void(const std::string &event, const Json &msg)> onEvent;
    // Connection up (after hello) / down.
    std::function<void(bool up)> onConnection;
    // Gave up: could not connect (and, if allowed, start loomd) in time, or the link dropped
    // without reconnect. The text says why.
    std::function<void(const std::string &why)> onFailure;
    // ARC mode: arcd refused a call sent with call(), and why ("notInArc", "offline", ...). loomd never answers those.
    std::function<void(const std::string &method, const Json &error)> onRefused;

    // Commands. Queued while not connected are dropped (false).
    bool send(const Json &msg);
    bool call(const std::string &method, const Json &args = Json::object());
    // arcd answers every call: done(ok, result or error). Also false when the link drops first.
    using Reply = std::function<void(bool ok, const Json &value)>;
    void request(const std::string &method, const Json &args, Reply done);
    bool setProp(const std::string &name, const Json &value);
    bool fetchRows(const std::string &model, int start, int count);
    // Flush what is queued, close, then run done (no onFailure / reconnect).
    void finish(std::function<void()> done);
    size_t bytesPending() const { return m_conn ? m_conn->bytesToWrite() : 0; }

private:
    void tryConnect();
    void onConnected();
    void onData(const std::string &chunk);
    void onDropped(const std::string &why);
    void armWait();
    void disarmWait();
    void fail(const std::string &why);
    void failRequests();
    bool isDefaultSocket() const { return m_path == backend::defaultSocket(m_opts.kind); }
    const char *daemon() const { return backend::daemonName(m_opts.kind); }

    base::Loop &m_loop;
    ConnectOptions m_opts;
    std::string m_path;
    std::unique_ptr<base::UnixConnection> m_conn;
    std::string m_buf;
    bool m_started = false;
    bool m_ready = false;
    bool m_spawned = false;
    bool m_finishing = false;
    std::string m_daemonVersion;
    int m_daemonApiLevel = 0;
    bool m_wrongDaemon = false;
    std::vector<std::pair<std::string, bool>> m_features;
    struct Request {
        std::string method;
        Reply done;   // empty: a call(), only its refusal matters
    };
    std::map<int, Request> m_requests;
    int m_lastRequest = 0;
    // Waiting for the socket: inotify fd + watch, retry timer, deadline.
    int m_inotify = -1;
    std::unique_ptr<base::IoWatch> m_inotifyWatch;
    base::Timer m_retry;
    base::Timer m_deadline;
    base::Lifetime m_life;
};

} // namespace loom::client2
