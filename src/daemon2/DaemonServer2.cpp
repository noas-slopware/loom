#include "base/ApiLevel.h"
#include "DaemonServer2.h"

#include "Ipc.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::base;

namespace {
constexpr int kInlineRowLimit = 200;

std::string applicationDirPath()
{
    char buf[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0)
        return {};
    return dirName(std::string(buf, size_t(n)));
}
} // namespace

DaemonServer2::DaemonServer2(DaemonState &state, DaemonCommands &commands, std::string version)
    : m_state(state)
    , m_commands(commands)
    , m_version(std::move(version))
    , m_loop(state.loop())
    , m_server(state.loop())
    , m_modelTimer(state.loop())
{
    m_modelTimer.setSingleShot(true);
    m_modelTimer.setInterval(0);
    m_modelTimer.setCallback([this] { flushModelSync(); });

    PropStore &props = m_state.props;
    m_conns.push_back(props.flushed.scoped([this](const Json &changes) {
        broadcastFull(Json{{"event", "props"}, {"changes", changes}});
    }));

    // Mini-state subscribers (DMS bridge) follow what their state is made of.
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] { pushMini(); }));
    m_conns.push_back(m_state.nowPlayingChanged.scoped([this] { pushMini(); }));
    m_conns.push_back(props.changed.scoped([this](const std::string &name) {
        static const std::set<std::string, std::less<>> mini = {"nowPlayingInfo", "zoneDsp", "signalPath", "manualCoreHost", "internalLink",
                                                                "coreName", "currentZoneId"};
        if (mini.contains(name))
            pushMini();
    }));

    // Legacy `search`: answered once the search view is filled.
    m_conns.push_back(props.changed.scoped([this](const std::string &name) {
        if (name != "searchView" || m_pendingSearches.empty())
            return;
        const Json &sv = m_state.props.get("searchView");
        // searchView {terms, state: "searching" | "done" | "timeout" | "error", ...}: answer once it settled.
        if (jstr(sv, "state") == "searching" || jbool(sv, "loading"))
            return;
        const auto waiting = std::exchange(m_pendingSearches, {});
        for (const auto &[cid, rid] : waiting) {
            const auto it = m_clients.find(cid);
            if (it == m_clients.end() || !connected(it->second))
                continue;
            send(it->second, ipc::encodeMessage(Json{{"event", "searchResult"}, {"id", rid}, {"results", sv}}));
        }
    }));

    m_conns.push_back(m_state.playbackUpdated.scoped([this](double sec, bool playing, bool exact) {
        broadcastFull(Json{{"event", "position"}, {"sec", sec}, {"playing", playing}, {"exact", exact}});
    }));
    m_conns.push_back(m_state.lyricsDataChanged.scoped([this](const std::string &lrc, const std::string &plain, const std::string &source) {
        broadcastFull(Json{{"event", "lyrics"}, {"lrc", lrc}, {"plain", plain}, {"source", source}});
    }));
    m_conns.push_back(m_state.message.scoped([this](const std::string &text) {
        broadcastFull(Json{{"event", "message"}, {"text", text}});
    }));
    m_conns.push_back(m_state.playlistDeleted.scoped([this](const std::string &oid) {
        broadcastFull(Json{{"event", "playlistDeleted"}, {"oid", oid}});
    }));
    m_conns.push_back(m_state.folderResolved.scoped([this](const std::string &location, const std::string &path) {
        broadcastFull(Json{{"event", "folderResolved"}, {"location", location}, {"path", path}});
    }));
    m_conns.push_back(m_state.openRequested.scoped([this](const Json &req) { handleOpen("open", req); }));

    m_conns.push_back(m_state.models.modelSet.scoped([this](const std::string &id, Model *m) { watchModel(id, m); }));
    for (const auto &[id, m] : m_state.models.all())
        watchModel(id, m);

    m_server.onNewConnection = [this](std::unique_ptr<UnixConnection> sock) { onNewConnection(std::move(sock)); };
}

void DaemonServer2::setExtension(ServerExtension extension)
{
    m_ext = std::move(extension);
    if (m_ext.props)
        m_conns.push_back(m_ext.props->flushed.scoped([this](const Json &changes) {
            const Json all = extensionProps(changes, true), open = extensionProps(changes, false);
            for (auto &[id, c] : m_clients) {
                const Json &mine = c.raw ? all : open;
                if (c.mode == SubMode::Full && connected(c) && !mine.empty())
                    c.sock->write(ipc::encodeMessage(Json{{"event", "props"}, {"changes", mine}}));
            }
        }));
    if (m_ext.models) {
        m_conns.push_back(m_ext.models->modelSet.scoped([this](const std::string &id, Model *m) { watchModel(m_ext.prefix + id, m); }));
        for (const auto &[id, m] : m_ext.models->all())
            watchModel(m_ext.prefix + id, m);
    }
}

// The extension's props under their wire names: all of them (raw), or the public ones.
Json DaemonServer2::extensionProps(const Json &values, bool raw) const
{
    Json out = Json::object();
    for (const auto &[name, value] : values.items())
        if (raw || m_ext.publicProps.contains(name))
            out[m_ext.prefix + name] = value;
    return out;
}

// A model of the extension that only raw clients get.
bool DaemonServer2::hiddenModel(const std::string &wireId) const
{
    return m_ext.models && wireId.starts_with(m_ext.prefix) && !m_ext.publicModels.contains(wireId.substr(m_ext.prefix.size()));
}

Model *DaemonServer2::findModel(const std::string &wireId) const
{
    if (m_ext.models && wireId.starts_with(m_ext.prefix))
        return m_ext.models->model(wireId.substr(m_ext.prefix.size()));
    return m_state.models.model(wireId);
}

// The `result` event for a call that carried an id. Safe to call after the client has gone.
ServerExtension::Reply DaemonServer2::replyTo(uint64_t client, const Json &requestId, const std::string &method)
{
    return [this, client, requestId, method, alive = m_life.guard()](bool ok, const Json &value) {
        if (!alive)
            return;
        if (!ok)
            logInfo("call {} failed: {}", method, value.is_string() ? value.get<std::string>() : dumpJson(value));
        const auto it = m_clients.find(client);
        if (requestId.is_null() || it == m_clients.end())
            return;
        send(it->second, ipc::encodeMessage(Json{{"event", "result"}, {"id", requestId}, {"method", method}, {"ok", ok},
                                                 {ok ? "result" : "error", value}}));
    };
}

DaemonServer2::~DaemonServer2()
{
    m_life.reset();
    m_watchConns.clear();
    m_conns.clear();
    for (auto &[id, c] : m_clients) {
        if (c.sock) {
            c.sock->onData = nullptr;
            c.sock->onDisconnected = nullptr;
            c.sock->onError = nullptr;
            c.sock->close();
        }
    }
    m_clients.clear();
    m_server.close();
}

bool DaemonServer2::listen(const std::string &socketName)
{
    m_socketName = ipc::socketPath(socketName);
    UnixServer::removeServer(m_socketName);
    return m_server.listen(m_socketName, 0700);   // QLocalServer::UserAccessOption
}

// ---- clients -------------------------------------------------------------------------------------

void DaemonServer2::onNewConnection(std::unique_ptr<UnixConnection> sock)
{
    const uint64_t id = ++m_nextClient;
    UnixConnection *raw = sock.get();
    Client &c = m_clients[id];
    c.sock = std::move(sock);
    const Guard g = m_life.guard();
    raw->onData = [this, g, id](const Bytes &data) {
        if (g)
            onClientData(id, data);
    };
    raw->onDisconnected = [this, g, id] {
        if (g)
            onClientDisconnected(id);
    };
}

void DaemonServer2::onClientData(uint64_t id, const std::string &data)
{
    auto it = m_clients.find(id);
    if (it == m_clients.end())
        return;
    it->second.buf.append(data);
    size_t nl;
    while ((nl = it->second.buf.find('\n')) != std::string::npos) {
        const std::string line(trimmedAscii(std::string_view(it->second.buf).substr(0, nl)));
        it->second.buf.erase(0, nl + 1);
        if (line.empty())
            continue;
        bool ok = false;
        const Json doc = parseJsonQt(line, &ok);
        if (ok && doc.is_object()) {
            const Guard g = m_life.guard();
            handleMessage(id, doc);
            if (!g)
                return;
            it = m_clients.find(id);
            if (it == m_clients.end())
                return;
        }
    }
}

void DaemonServer2::onClientDisconnected(uint64_t id)
{
    const auto it = m_clients.find(id);
    if (it == m_clients.end())
        return;
    // The socket is inside its own callback: let it finish before it goes.
    std::unique_ptr<UnixConnection> sock = std::move(it->second.sock);
    const bool yearOnRecord = it->second.yearOnRecord;
    m_clients.erase(it);
    if (sock) {
        sock->onData = nullptr;
        sock->onDisconnected = nullptr;
        m_loop.deleteLater(std::move(sock));
    }
    // Its music must not play on without a window.
    if (yearOnRecord && std::ranges::none_of(m_clients, [](const auto &c) { return c.second.yearOnRecord; }))
        m_state.command("yearOnRecordClose", Json::object());
    // No frontend left: drop transient sheets/menus so the next session opens clean on Home.
    if (m_clients.empty()) {
        m_state.props.set("trackSheet", Json::object());
        m_state.props.set("trackMenu", Json::object());
    }
}

void DaemonServer2::send(Client &c, const std::string &line)
{
    if (connected(c))
        c.sock->write(line);
}

void DaemonServer2::broadcastFull(const Json &obj, bool rawOnly)
{
    std::string line;
    for (auto &[id, c] : m_clients) {
        if (c.mode != SubMode::Full || !connected(c) || (rawOnly && !c.raw))
            continue;
        if (line.empty())
            line = ipc::encodeMessage(obj);
        c.sock->write(line);
    }
}

// ---- messages ------------------------------------------------------------------------------------

void DaemonServer2::handleMessage(uint64_t id, const Json &req)
{
    Client &c = m_clients.at(id);
    const std::string cmd = qjString(req, "cmd", {});

    if (cmd == "quit") {
        quitRequested.emit();
        return;
    }

    if (cmd == "hello") {
        c.name = qjString(req, "client", {});
        c.role = qjString(req, "role", "ui");
        const std::string sub = qjString(req, "subscribe", "full");
        c.mode = sub == "mini" ? SubMode::Mini : SubMode::Full;
        if (m_ext.call && sub == "none")
            c.mode = SubMode::None;   // one-shot clients: calls and their results only
        c.raw = m_ext.props && qjBool(req, "raw", false);
        Json hello{{"v", ipc::kProtocolVersion},
                   {"event", "hello"},
                   {"version", m_version},
                   {"protocol", ipc::kProtocolVersion},
                   {"apiLevel", loom::kApiLevel}};
        hello.update(m_ext.hello);
        send(c, ipc::encodeMessage(hello));
        if (c.mode == SubMode::Full)
            sendSnapshot(c);
        else if (c.mode == SubMode::Mini)
            sendMiniState(c, true);
        if (c.mode == SubMode::Full && c.role == "ui") {
            if (!c.name.empty()) {
                IniSettings s(m_state.settingsFile());
                s.setValue("daemon/lastFrontend", c.name);
            }
            if (!m_pendingOpen.empty()) {
                if (m_pendingOpenAt >= 0 && Loop::nowMs() - m_pendingOpenAt < 60000)
                    send(c, ipc::encodeMessage(Json{{"event", "open"}, {"req", m_pendingOpen}}));
                m_pendingOpen = Json::object();
                m_pendingOpenAt = -1;
            }
        }
        return;
    }

    if (cmd == "subscribe") {
        c.mode = SubMode::Mini;
        c.role = "bridge";
        sendMiniState(c, true);
        return;
    }

    if (cmd == "call") {
        const std::string method = qjString(req, "method", {});
        const Json args = qjObject(member(req, "args"));
        if ((method == "yearOnRecordOpen" && (c.role == "ui" || jbool(args, "hold"))) || (method == "yearOnRecordSoundtrack" && jstr(member(args, "action")) == "start"))
            c.yearOnRecord = true;   // a script may open it, read it and go; a window or the music may not outlive its client
        else if (method == "yearOnRecordClose")
            c.yearOnRecord = false;
        if (m_ext.call) {
            const ServerExtension::Reply reply = replyTo(id, member(req, "id"), method);
            if (m_ext.call(method, args, reply))
                return;
            handleCall(id, method, args);
            reply(true, Json::object());
            return;
        }
        handleCall(id, method, args);
        return;
    }

    if (cmd == "setProp") {
        const std::string name = qjString(req, "name", {});
        const Json val = member(req, "value");
        if (m_ext.setProp && name.starts_with(m_ext.prefix)) {
            const std::string own = name.substr(m_ext.prefix.size());
            if (!m_ext.setProp(own, val) && m_ext.props)
                m_ext.props->resend(own);
            return;
        }
        if (name == "currentZoneId")
            m_state.setCurrentZoneId(jstr(val));
        else if (name == "autoApproveExtensions")
            m_commands.setAutoApproveExtensions(jbool(val));
        else if (name == "manualCoreHost")
            m_commands.setManualCoreHost(jstr(val));
        else if (name == "tagsView")
            m_commands.setTagsView(asObject(val));
        else if (name == "albumsView")
            m_state.setAlbumsView(asObject(val));
        else if (name == "folderView")
            m_commands.setFolderView(asObject(val));
        return;
    }

    if (cmd == "fetchRows") {
        const std::string mid = qjString(req, "id", {});
        const int start = std::max(0, qjInt(req, "start", 0));
        const int count = std::clamp(qjInt(req, "count", 100), 1, 250);
        Model *m = findModel(mid);
        if (!m && !(m_ext.models && mid.starts_with(m_ext.prefix))) {
            // Lists and shelves are created on demand.
            if (mid.starts_with("list:"))
                m = m_state.models.listModel(mid.substr(5));
            else if (mid.starts_with("shelf:"))
                m = m_state.models.shelfModel(mid.substr(6));
            if (m)
                watchModel(mid, m);
        }
        if (!m)
            return;
        m->ensureRange(start, count);
        const auto again = m_clients.find(id);
        if (again == m_clients.end())
            return;
        const int end = std::min(start + count, m->count());
        Json rows = Json::array();
        bool anyLoaded = false;
        for (int i = start; i < end; ++i) {
            Json r = m->get(i);
            if (!r.empty())
                anyLoaded = true;
            rows.push_back(std::move(r));
        }
        if (anyLoaded)
            send(again->second, ipc::encodeMessage(Json{{"event", "modelRows"}, {"id", mid}, {"start", start}, {"rows", rows}}));
        return;
    }

    // ---- legacy DMS bridge commands (preserved 1:1) ----
    if (cmd == "setZone") {
        const std::string z = qjString(req, "zoneId", {});
        if (!z.empty())
            m_state.setCurrentZoneId(z);
        return;
    }
    if (cmd == "toggleFavorite") {
        const Json &info = m_state.props.get("nowPlayingInfo");
        const std::string oid = jstr(info, "oid");
        if (!oid.empty())
            m_state.command("trackAction", Json{{"oid", oid}, {"action", jbool(info, "favorite") ? "unfavorite" : "favorite"}});
        return;
    }
    if (cmd == "addListenLater") {
        const std::string oid = jstr(m_state.props.get("nowPlayingInfo"), "oid");
        if (!oid.empty())
            m_state.command("trackAction", Json{{"oid", oid}, {"action", "listenLater"}});
        return;
    }
    if (cmd == "loadDsp") {
        m_state.command("loadZoneDsp", Json::object());
        return;
    }
    if (cmd == "setDspEnabled") {
        m_state.command("setDspEnabled", Json{{"on", qjBool(req, "enabled", false)}});
        return;
    }
    if (cmd == "loadDspPreset") {
        const std::string oid = qjString(req, "oid", {});
        if (!oid.empty())
            m_state.command("loadDspPreset", Json{{"oid", oid}});
        return;
    }
    if (cmd == "search") {
        const std::string q = trimmed(qjString(req, "query", {}));
        if (connected(c) && !q.empty()) {
            m_pendingSearches.push_back({id, member(req, "id")});
            m_state.command("search", Json{{"terms", q}});
        }
        return;
    }

    handleOpen(cmd, req);
}

void DaemonServer2::handleCall(uint64_t, const std::string &method, const Json &args)
{
    if (method == "chooseSort") {
        m_commands.chooseSort(jstr(args, "page"), jstr(args, "key"));
        return;
    }
    // View state the daemon's own queries read: applied here so the source sees it.
    if (method == "albumsView") {
        m_state.setAlbumsView(args);
        return;
    }
    if (method == "browserView") {
        m_state.setBrowserView(jstr(args, "page"), asObject(member(args, "view")));
        return;
    }
    if (method == "loadList" && jstr(args, "name") == "tags") {
        Json view = args;
        view.erase("name");
        m_commands.setTagsView(view);
        return;
    }
    if (method == "refreshShelves") {
        m_commands.refreshShelves();
        return;
    }
    if (method == "setPref") {
        m_commands.setPref(jstr(args, "key"), member(args, "value"));
        return;
    }
    if (method == "setSetting") {
        const std::string key = jstr(args, "key");
        if (!m_commands.applySetting(key, member(args, "value")))
            logWarning("loomd: setSetting rejected: {}", key);
        // Re-send the prop even when nothing changed, so a client that guessed ahead is corrected.
        m_state.props.resend(key.substr(0, key.find('.')));
        return;
    }
    // The sheet / preview maps live here too: a client that closes one clears this copy, or
    // opening the same one again would not change the prop and never reach the frontends.
    if (method == "clearTrackSheet") {
        m_state.setTrackSheet(Json::object());
        return;
    }
    if (method == "clearDeletePreview") {
        m_state.setDeletePreview(Json::object());
        m_state.command(method, args);   // the source drops the pending delete list too
        return;
    }
    if (!method.empty())
        m_state.command(method, args);
}

// Open / deep-link request: update the zone if asked, forward to the connected UI frontends or
// start one (frontendToLaunch) and hand it the request once it says hello.
void DaemonServer2::handleOpen(const std::string &cmd, const Json &req)
{
    const std::string zone = qjString(req, "zone", {});
    if (!zone.empty())
        m_state.setCurrentZoneId(zone);
    // A Roon share link (roon://open/album?...): loomd translates it on the Core and sends the page as a new `open`.
    if (const std::string link = qjString(req, "shareLink", {}); !link.empty()) {
        m_state.command("openShareLink", Json{{"url", link}});
        return;
    }
    const bool hasLink = req.contains("page") || req.contains("search") || req.contains("album") || req.contains("artist")
                      || req.contains("playlist") || req.contains("work");
    const bool wantRaise = qjBool(req, "raise", false) || cmd == "open";
    if (!wantRaise && !hasLink)
        return;
    bool delivered = false;
    const std::string payload = ipc::encodeMessage(Json{{"event", "open"}, {"req", req}});
    for (auto &[cid, other] : m_clients) {
        if (other.mode == SubMode::Full && other.role == "ui" && connected(other)) {
            other.sock->write(payload);
            delivered = true;
        }
    }
    if (delivered)
        return;
    const std::string bin = frontendToLaunch();
    if (bin.empty()) {
        logWarning("loomd: open request, but no Loom frontend (loom-dms, loom-kirigami, loom-gtk) is installed");
        return;
    }
    const bool starting = !m_pendingOpen.empty() && m_pendingOpenAt >= 0 && Loop::nowMs() - m_pendingOpenAt < 15000;
    m_pendingOpen = req;
    m_pendingOpenAt = Loop::nowMs();
    if (!starting)
        spawnDetached(bin, m_ext.frontendArgs);
}

// The frontend to start when none is connected: the one that connected last, else the one that
// fits the desktop, else whichever is installed.
std::string DaemonServer2::frontendToLaunch() const
{
    static const std::map<std::string, std::string> byClient = {
        {"loom-dms", "loom-dms"}, {"loom-kirigami", "loom-kirigami"}, {"loom-gtk", "loom-gtk"}};
    std::vector<std::string> order;
    {
        const IniSettings s(m_state.settingsFile());
        const auto it = byClient.find(s.stringValue("daemon/lastFrontend"));
        if (it != byClient.end())
            order.push_back(it->second);
    }
    for (const std::string &d : split(envString("XDG_CURRENT_DESKTOP"), ':', true)) {
        if (equalsIgnoreCaseAscii(d, "KDE"))
            order.push_back("loom-kirigami");
        else if (equalsIgnoreCaseAscii(d, "GNOME"))
            order.push_back("loom-gtk");
    }
    order.insert(order.end(), {"loom-dms", "loom-kirigami", "loom-gtk"});
    const std::string appDir = applicationDirPath();
    for (const std::string &name : order) {
        std::string bin = findExecutable(name);
        if (bin.empty() && !appDir.empty())
            bin = findExecutable(name, {appDir});
        if (!bin.empty())
            return bin;
    }
    return {};
}

// ---- snapshot and mini state ---------------------------------------------------------------------

void DaemonServer2::sendSnapshot(Client &c)
{
    if (!connected(c))
        return;
    Json models = Json::object();
    for (const auto &[id, m] : m_state.models.all()) {
        if (!m)
            continue;
        models[id] = modelPayload(id, *m, m->inlineRows() && m->count() <= kInlineRowLimit);
    }
    if (m_ext.models)
        for (const auto &[id, m] : m_ext.models->all())
            if (m && (c.raw || m_ext.publicModels.contains(id)))
                models[m_ext.prefix + id] = modelPayload(m_ext.prefix + id, *m, m->inlineRows() && m->count() <= kInlineRowLimit);
    // Never replay transient sheets/menus into a newly opened frontend's initial snapshot, nor the last play's
    // toast (playFeedback is one toast per play: a frontend that starts later showed an old "Playing N tracks").
    Json props = m_state.props.all();
    props["trackSheet"] = Json::object();
    props["trackMenu"] = Json::object();
    if (props.contains("playFeedback"))
        props["playFeedback"] = Json::object();
    if (m_ext.props)
        props.update(extensionProps(m_ext.props->all(), c.raw));
    const Json snap{
        {"event", "snapshot"},
        {"props", std::move(props)},
        {"models", models},
        {"position", Json{{"sec", m_state.position()}, {"playing", m_state.playing()}}},
        {"lyrics", Json{{"lrc", m_state.lastLyricsLrc()}, {"plain", m_state.lastLyricsPlain()}, {"source", m_state.lastLyricsSource()}}},
    };
    c.sock->write(ipc::encodeMessage(snap));
}

Json DaemonServer2::buildMiniState() const
{
    const Json &info = m_state.props.get("nowPlayingInfo");
    const Json np = m_state.nowPlaying();
    const Json main = asArray(jget(info, "mainPerformers"));
    const Json perfs = main.empty() ? asArray(jget(info, "performedBy")) : main;
    const std::string artistKey = perfs.empty() ? std::string() : jstr(perfs.front(), "key");
    const Json npObj{
        {"oid", jstr(info, "oid")},
        {"trackKey", jstr(info, "trackKey")},
        {"albumKey", jstr(info, "albumKey")},
        {"artistKey", artistKey},
        {"title", jstr(np, "title")},
        {"artist", jstr(np, "artist")},
        {"album", jstr(np, "album")},
        {"format", jstr(info, "format")},
        {"favorite", jbool(info, "favorite")},
        {"listenLater", jbool(info, "listenLater")},
        // Roon's names in the user's name language (桃寝ちのい where the extension API says "chinoi momone"): the
        // DMS plugin shows these instead of the API's while Loom follows its zone.
        {"mainPerformers", perfs},
        {"albumTitle", jstr(info, "albumTitle")},
    };
    const Json &dsp = m_state.props.get("zoneDsp");
    return Json{
        {"event", "state"},
        {"zoneId", m_state.currentZoneId()},
        {"manualCoreHost", jstr(m_state.props.get("manualCoreHost"))},
        {"internalLink", jstr(m_state.props.get("internalLink"))},
        {"nowPlaying", npObj},
        {"signalPath", m_state.props.get("signalPath")},   // its own prop since the MUSE rework
        {"dsp", Json{{"supported", jbool(dsp, "supported")},
                     {"enabled", jbool(dsp, "enabled")},
                     {"activePreset", jstr(dsp, "activePreset")},
                     {"presets", jget(dsp, "presets")}}},
    };
}

void DaemonServer2::sendMiniState(Client &c, bool force)
{
    if (!connected(c))
        return;
    const std::string line = ipc::encodeMessage(buildMiniState());
    if (!force && line == c.lastMini)
        return;
    c.lastMini = line;
    c.sock->write(line);
}

void DaemonServer2::pushMini()
{
    bool any = false;
    for (const auto &[id, c] : m_clients)
        any = any || (c.mode == SubMode::Mini && connected(c));
    if (!any)
        return;
    const std::string line = ipc::encodeMessage(buildMiniState());
    for (auto &[id, c] : m_clients) {
        if (c.mode != SubMode::Mini || !connected(c) || c.lastMini == line)
            continue;
        c.lastMini = line;
        c.sock->write(line);
    }
}

// ---- models --------------------------------------------------------------------------------------

void DaemonServer2::watchModel(const std::string &id, Model *m)
{
    if (!m)
        return;
    const auto it = m_watched.find(id);
    if (it != m_watched.end() && it->second == m)
        return;
    m_watched[id] = m;
    std::vector<ScopedConnection> &conns = m_watchConns[id];
    conns.clear();   // the model this id had before is not followed any more
    auto current = [this, id, m] { return m_watched.contains(id) && m_watched[id] == m; };
    conns.push_back(m->modelReset.scoped([this, id, current] { if (current()) scheduleModelSync(id, true); }));
    conns.push_back(m->rowsInserted.scoped([this, id, current] { if (current()) scheduleModelSync(id, true); }));
    conns.push_back(m->rowsRemoved.scoped([this, id, current] { if (current()) scheduleModelSync(id, true); }));
    conns.push_back(m->loadingChanged.scoped([this, id, current] { if (current()) scheduleModelSync(id, false); }));
    conns.push_back(m->totalChanged.scoped([this, id, current] { if (current()) scheduleModelSync(id, false); }));
    conns.push_back(m->dataChanged.scoped([this, id, m, current](int first, int last) {
        if (!current() || first < 0 || last < first)
            return;
        // Rows came or went in the same step: the reset on its way has these rows too, and clients still have the
        // old layout, where these positions are other rows.
        if (m_dirtyReset.contains(id))
            return;
        Json rows = Json::array();
        for (int i = first; i <= last; ++i)
            rows.push_back(m->get(i));
        broadcastFull(Json{{"event", "modelRows"}, {"id", id}, {"start", first}, {"rows", rows}}, hiddenModel(id));
    }));
    conns.push_back(m->destroyed.scoped([this, id, m] {
        if (m_watched.contains(id) && m_watched[id] == m)
            m_watched.erase(id);
    }));
    scheduleModelSync(id, true);
}

void DaemonServer2::scheduleModelSync(const std::string &id, bool reset)
{
    if (reset)
        m_dirtyReset.insert(id);
    else
        m_dirtyMeta.insert(id);
    if (!m_modelTimer.isActive())
        m_modelTimer.start();
}

Json DaemonServer2::modelPayload(const std::string &id, const Model &m, bool includeRows) const
{
    Json obj{{"id", id}, {"roles", m.roles()}, {"total", m.total()}, {"count", m.count()}, {"loading", m.loading()}};
    if (includeRows) {
        Json rows = Json::array();
        for (int i = 0; i < m.count(); ++i)
            rows.push_back(m.get(i));
        obj["rows"] = std::move(rows);
    }
    return obj;
}

void DaemonServer2::flushModelSync()
{
    const std::set<std::string> resets = std::exchange(m_dirtyReset, {});
    std::set<std::string> metas = std::exchange(m_dirtyMeta, {});
    for (const std::string &id : resets)
        metas.erase(id);

    for (const std::string &id : resets) {
        const auto it = m_watched.find(id);
        if (it == m_watched.end() || !it->second)
            continue;
        const Model &m = *it->second;
        const bool inlineRows = m.inlineRows() && m.count() <= kInlineRowLimit;
        Json obj = modelPayload(id, m, inlineRows);
        obj["event"] = inlineRows ? "modelReset" : "modelMeta";
        obj["reset"] = true;
        broadcastFull(obj, hiddenModel(id));
    }
    for (const std::string &id : metas) {
        const auto it = m_watched.find(id);
        if (it == m_watched.end() || !it->second)
            continue;
        Json obj = modelPayload(id, *it->second, false);
        obj["event"] = "modelMeta";
        obj["reset"] = false;
        broadcastFull(obj, hiddenModel(id));
    }
}

} // namespace loom::daemon2
