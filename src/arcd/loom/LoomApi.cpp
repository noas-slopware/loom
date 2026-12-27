#include "LoomApi.h"

#include "arc/Http.h"
#include "base/Log.h"
#include "base/ReleaseCheck.h"

#include <memory>
#include <utility>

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
    // Which of loomd's calls are answered here (docs/arc-ipc.md is checked against it).
    m_server.addCall("calls", [this](const Json &, Reply reply) {
        std::set<std::string> names = sharedMethods();
        for (const auto &[name, handler] : m_handlers)
            names.insert(name);
        reply(true, Json(names));
    });
    // Settings > About in an AppImage.
    on("loomReleaseCheck", [this](const Json &args, Reply reply) {
        const std::string current = jstr(args, "current");
        reply(true, Json::object());
        checkRelease(current, [g = m_life.guard()](const std::string &url, auto done) {
            http::Request r;
            r.url = url;
            r.headers = {{"User-Agent", "Loom"}, {"Accept", "application/vnd.github+json"}};
            http::Client::instance().send(std::move(r), [g, done = std::move(done)](http::Response &answer) {
                if (g)
                    done(answer.status, std::string(answer.body.begin(), answer.body.end()));
            });
        }, [this](Json news) { m_state.props.set("loomRelease", std::move(news)); });
    });
    m_state.commandRequested.connect(m_life, [this](const std::string &method, const Json &args) {
        dispatch(method, args, [](bool, const Json &) {});
    });
}

// What DaemonServer2::handleCall does itself: settings, sorts and views. It passes on what the source has to load.
const std::set<std::string> &LoomApi::sharedMethods()
{
    static const std::set<std::string> methods = {"chooseSort", "albumsView", "browserView", "refreshShelves", "setPref", "setSetting",
                                                  "clearTrackSheet", "clearDeletePreview"};
    return methods;
}

bool LoomApi::shared(const std::string &method, const Json &args)
{
    return sharedMethods().contains(method) || (method == "loadList" && jstr(args, "name") == "tags");
}

void LoomApi::alias(const std::string &method, const std::string &native)
{
    on(method, [this, native](const Json &args, Reply reply) { m_server.call(native, args, std::move(reply)); });
}

void LoomApi::native(const std::string &method, const Json &args, Reply reply)
{
    m_server.call(method, args, reply ? std::move(reply) : [this, g = m_life.guard()](bool ok, const Json &r) {
        if (g && !ok && r.is_string())
            m_state.notify(r.get<std::string>());
    });
}

Reply LoomApi::told(Reply reply)
{
    return [this, reply = std::move(reply), g = m_life.guard()](bool ok, const Json &r) {
        if (g && !ok && r.is_string())
            m_state.notify(r.get<std::string>());
        reply(ok, r);
    };
}

Reply LoomApi::starting(Reply reply)
{
    if (++m_starting == 1)
        startingChanged.emit();
    return [this, reply = std::move(reply), g = m_life.guard()](bool ok, const Json &r) {
        if (g && --m_starting == 0)
            startingChanged.emit();
        reply(ok, r);
    };
}

void LoomApi::setModelStatus(const std::string &model, const std::string &status, const std::string &text)
{
    Json all = m_state.props.get("modelStatus");
    if (!all.is_object())
        all = Json::object();
    if (status.empty())
        all.erase(model);
    else
        all[model] = {{"failed", true}, {"status", status}, {"network", status == "NetworkError"}, {"text", text}};
    m_state.props.set("modelStatus", all);
}

const std::vector<Json> &LoomApi::arcRows(const std::string &model) const
{
    static const std::vector<Json> none;
    const auto *m = m_arcModels.rows(model);
    return m ? m->rows() : none;
}

Json LoomApi::playlist(const std::string &id) const
{
    for (const Json &p : arcRows("playlists"))
        if (jstr(p, "playlistId") == id)
            return p;
    if (const Json &open = jget(jget(jget(arc("page:playlist"), "fragments"), "page.playlist.info"), "playlist"); jstr(open, "playlistId") == id)
        return open;
    const auto at = m_shownPlaylists.find(id);
    return at == m_shownPlaylists.end() ? Json() : at->second;
}

void LoomApi::follow(std::set<std::string> props, std::function<void()> fn)
{
    fn();
    m_conns.push_back(m_arcProps.flushed.scoped([props = std::move(props), fn = std::move(fn)](const std::vector<std::string> &changes) {
        if (std::ranges::any_of(changes, [&](const std::string &name) { return props.contains(name); }))
            fn();
    }));
}

void LoomApi::followModel(const std::string &model, std::function<void()> fn)
{
    fn();
    auto queued = std::make_shared<bool>(false);
    const auto soon = [this, queued, fn = std::move(fn)] {
        if (std::exchange(*queued, true))
            return;
        m_state.loop().invokeLater([queued, fn] {
            *queued = false;
            fn();
        }, m_life.guard());
    };
    auto *m = m_arcModels.rows(model, {"id"});
    m_conns.push_back(m->rowsInserted.scoped(soon));
    m_conns.push_back(m->rowsRemoved.scoped(soon));
    m_conns.push_back(m->dataChanged.scoped([soon](int, int) { soon(); }));
}

void LoomApi::notInArc(const std::string &what, const Reply &reply)
{
    logInfo("arcd: a frontend asked for {}, which ARC doesn't have", what);
    reply(false, "notInArc");
}

void LoomApi::dispatch(const std::string &method, const Json &args, Reply reply)
{
    const auto it = m_handlers.find(method);
    if (it == m_handlers.end())
        return notInArc(method, reply);
    it->second(args, std::move(reply));
}

} // namespace arc::loomapi
