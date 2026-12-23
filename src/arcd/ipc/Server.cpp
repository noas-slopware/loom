#include "Server.h"

namespace arc::ipc {

using namespace loom::base;

namespace {
// What arcd has, by the names of docs/arc-ipc.md ("Hello and features"). A frontend hides the rest.
const Json kFeatures = {"arcAccount", "arcOffline", "arcStreaming", "arcMuse", "arcOutputs"};
} // namespace

Server::Server(loom::daemon2::DaemonState &state, loom::daemon2::DaemonCommands &commands, PropStore &props, ModelStore &models)
    : m_state(state), m_server(state, commands, state.applicationVersion)
{
    loom::daemon2::ServerExtension ext;
    ext.prefix = kPrefix;
    ext.hello = {{"backend", "arc"}, {"features", kFeatures}};
    ext.props = &props;
    ext.models = &models;
    // docs/arc-ipc.md, "arcd's own names": the public ones.
    ext.publicProps = {"session", "loginUrl", "constants", "connection", "cores", "sync", "browseSettings", "offline", "downloads",
                       "environment", "player", "continueListening", "muse", "outputs"};
    ext.publicModels = {"downloads"};
    ext.frontendArgs = {"--arc"};
    ext.call = [this](const std::string &method, const Json &args, Reply reply) {
        if (method.starts_with(kPrefix)) {
            call(method.substr(std::string_view(kPrefix).size()), args, std::move(reply));
            return true;
        }
        return handleLoom && handleLoom(method, args, std::move(reply));
    };
    ext.setProp = [this](const std::string &name, const Json &value) { return setProp(name, value); };
    m_server.setExtension(std::move(ext));
}

void Server::call(const std::string &method, const Json &args, Reply reply)
{
    const auto it = m_calls.find(method);
    if (it == m_calls.end())
        reply(false, "unknown method " + method);
    else
        it->second(args, std::move(reply));
}

} // namespace arc::ipc
