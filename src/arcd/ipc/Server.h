// arcd on loomd's IPC server (src/daemon2/DaemonServer2.h, docs/arc-ipc.md).
//
// Everything arcd has of its own keeps its short name in here and goes over the socket as "arc:<name>": the calls added
// with addCall(), and the props and models of its own stores. Plain names are loomd's: handleLoom() translates them.
#pragma once

#include "Models.h"
#include "PropStore.h"

#include "daemon2/DaemonServer2.h"
#include "daemon2/DaemonState.h"

#include "base/Json.h"
#include "base/Signal.h"

#include <functional>
#include <map>
#include <string>

namespace arc::ipc {

// Answers a call: ok + result, or !ok + error text. Safe to call later, once, or never.
using Reply = loom::daemon2::ServerExtension::Reply;
using CallHandler = std::function<void(const Json &args, Reply reply)>;

class Server {
public:
    static constexpr const char *kPrefix = "arc:";

    Server(loom::daemon2::DaemonState &state, loom::daemon2::DaemonCommands &commands, PropStore &props, ModelStore &models);
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    bool listen(const std::string &path) { return m_server.listen(path); }

    void addCall(const std::string &method, CallHandler h) { m_calls[method] = std::move(h); }
    // Runs one of arcd's own calls from inside (the translation of loomd's calls).
    void call(const std::string &method, const Json &args, Reply reply);
    // loomd's calls; false = the shared server handles it (settings, sorts, views).
    std::function<bool(const std::string &method, const Json &args, Reply reply)> handleLoom;
    // setProp on one of arcd's own props: false = rejected (the current value goes out again).
    void setPropHandler(std::function<bool(const std::string &name, const Json &value)> h) { m_setProp = std::move(h); }
    bool setProp(const std::string &name, const Json &value) { return m_setProp && m_setProp(name, value); }

    // The playback clock and messages every frontend follows.
    void position(double seconds, bool playing, bool seeked = false) { m_state.setPlayback(seconds, playing, seeked); }
    void message(const std::string &text) { m_state.notify(text); }
    // To raw clients (arcd's tests and tools).
    void broadcastRaw(const Json &event) { m_server.broadcastRaw(event); }

    loom::base::Signal<> &quitRequested() { return m_server.quitRequested; }

private:
    loom::daemon2::DaemonState &m_state;
    loom::daemon2::DaemonServer2 m_server;
    std::map<std::string, CallHandler> m_calls;
    std::function<bool(const std::string &, const Json &)> m_setProp;
};

} // namespace arc::ipc
