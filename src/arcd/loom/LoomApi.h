// loomd's IPC for the ARC source (docs/arc-ipc.md): each of loomd's calls, translated into arcd's own.
//
// Calls reach dispatch() from two sides, as in loomd: from the socket (with a reply), and from loomd's shared code through
// the command bus (setPref, browserView, MPRIS...). A call nobody registered is one ARC can't do: "notInArc".
#pragma once

#include "ipc/Server.h"

#include "daemon2/Controller.h"
#include "daemon2/DaemonState.h"

#include "base/Json.h"
#include "base/Signal.h"

#include <initializer_list>
#include <map>
#include <string>

namespace arc::loomapi {

using loom::base::Json;
using ipc::Reply;

class LoomApi {
public:
    using Handler = std::function<void(const Json &args, Reply reply)>;

    LoomApi(ipc::Server &server, loom::daemon2::DaemonState &state, loom::daemon2::Controller &controller,
            ipc::PropStore &arcProps, ipc::ModelStore &arcModels);
    LoomApi(const LoomApi &) = delete;
    LoomApi &operator=(const LoomApi &) = delete;

    void on(const std::string &method, Handler h) { m_handlers[method] = std::move(h); }
    // One of loomd's calls that is one of arcd's own, with the same arguments.
    void alias(const std::string &method, const std::string &native);
    void dispatch(const std::string &method, const Json &args, Reply reply);

private:
    static bool shared(const std::string &method, const Json &args);

    ipc::Server &m_server;
    loom::daemon2::DaemonState &m_state;
    loom::daemon2::Controller &m_controller;
    ipc::PropStore &m_arcProps;
    ipc::ModelStore &m_arcModels;
    std::map<std::string, Handler> m_handlers;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
