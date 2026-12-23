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

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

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
    // One of arcd's own calls from a translation. A failure without a reply of its own is told to the user.
    void native(const std::string &method, const Json &args, Reply reply = {});
    // A reply whose failure the user is told about too: the frontends send these calls without waiting for an answer.
    Reply told(Reply reply);
    // The reply of a call that starts playback: until it comes, the Core is still asked for the tracks.
    Reply starting(Reply reply);
    bool isStarting() const { return m_starting > 0; }
    loom::base::Signal<> startingChanged;
    // Prop modelStatus: the last load failure of a list or shelf; no status clears it.
    void setModelStatus(const std::string &model, const std::string &status, const std::string &text = {});
    void dispatch(const std::string &method, const Json &args, Reply reply);
    // Answers a call ARC can't do, and says so in the log: the frontend should have hidden the control (docs/arc-ipc.md).
    static void notInArc(const std::string &what, const Reply &reply);
    bool setArcProp(const std::string &name, const Json &value) { return m_server.setProp(name, value); }

    loom::daemon2::DaemonState &state() { return m_state; }
    loom::daemon2::Controller &controller() { return m_controller; }
    const Json &arc(const std::string &prop) const { return m_arcProps.get(prop); }
    const std::vector<Json> &arcRows(const std::string &model) const;
    // A playlist by its id: the synced one, the open page's, or one a shelf showed (keepPlaylist): the Core syncs none of a
    // service's or Roon's own that aren't in the library. null: nobody knows it.
    Json playlist(const std::string &id) const;
    void keepPlaylist(const Json &playlist) { m_shownPlaylists[loom::base::jstr(playlist, "playlistId")] = playlist; }
    // Runs fn now and whenever one of these props of arcd's changes, at most once per loop turn.
    void follow(std::set<std::string> props, std::function<void()> fn);
    // The same for the rows of one of arcd's models.
    void followModel(const std::string &model, std::function<void()> fn);

private:
    static const std::set<std::string> &sharedMethods();
    static bool shared(const std::string &method, const Json &args);

    ipc::Server &m_server;
    loom::daemon2::DaemonState &m_state;
    loom::daemon2::Controller &m_controller;
    ipc::PropStore &m_arcProps;
    ipc::ModelStore &m_arcModels;
    std::map<std::string, Handler> m_handlers;
    std::map<std::string, Json> m_shownPlaylists;
    int m_starting = 0;
    std::vector<loom::base::ScopedConnection> m_conns;
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
