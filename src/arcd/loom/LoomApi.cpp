#include "LoomApi.h"

#include <set>

namespace arc::loomapi {

using namespace loom::base;

LoomApi::LoomApi(ipc::Server &server, loom::daemon2::DaemonState &state, loom::daemon2::Controller &controller,
                 ipc::PropStore &arcProps, ipc::ModelStore &arcModels)
    : m_server(server), m_state(state), m_controller(controller), m_arcProps(arcProps), m_arcModels(arcModels)
{
    m_server.handleLoom = [this](const std::string &method, const Json &args, Reply reply) {
        if (shared(method, args))
            return false;
        dispatch(method, args, std::move(reply));
        return true;
    };
    m_state.commandRequested.connect(m_life, [this](const std::string &method, const Json &args) {
        dispatch(method, args, [](bool, const Json &) {});
    });
}

// What DaemonServer2::handleCall does itself: settings, sorts and views. It passes on what the source has to load.
bool LoomApi::shared(const std::string &method, const Json &args)
{
    static const std::set<std::string> methods = {"chooseSort", "albumsView", "browserView", "refreshShelves", "setPref", "setSetting",
                                                  "clearTrackSheet", "clearDeletePreview"};
    return methods.contains(method) || (method == "loadList" && jstr(args, "name") == "tags");
}

void LoomApi::alias(const std::string &method, const std::string &native)
{
    on(method, [this, native](const Json &args, Reply reply) { m_server.call(native, args, std::move(reply)); });
}

void LoomApi::dispatch(const std::string &method, const Json &args, Reply reply)
{
    const auto it = m_handlers.find(method);
    if (it == m_handlers.end())
        return reply(false, "notInArc");
    it->second(args, std::move(reply));
}

} // namespace arc::loomapi
