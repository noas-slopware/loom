// Every `loom` subcommand. Each one validates its arguments first (usage errors never connect),
// then connects with the smallest subscription that answers it, sends what it has to and leaves
// as soon as the answer is there.
#include "App.h"
#include "Arc.h"
#include "Help.h"
#include "Verbs.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <csignal>
#include <ctime>
#include <cstdio>
#include <memory>

namespace loom::cli {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::fitCols;
using client2::formatTime;
using client2::sanitize;

namespace {

const Json kNull;

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

bool allDigits(const std::string &s)
{
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return base::isAsciiDigit(c); });
}

// ARC's ids are "47:9:154535", some with a UUID for a number.
bool isId(const App &a, const std::string &s)
{
    return allDigits(s) || (a.ipc.arc() && s.find(':') != std::string::npos && base::isAsciiDigit(s[0]) && s.find(' ') == std::string::npos);
}
int idWidth(const App &a, int loomd) { return a.ipc.arc() ? 16 : loomd; }

int limitOf(const Options &o, int def)
{
    return o.values.count("limit") ? base::parseInt32(o.value("limit")).value_or(def) : def;
}

std::string stateWord(const std::string &state)
{
    if (state == "playing")
        return "Playing";
    if (state == "paused")
        return "Paused";
    if (state == "loading")
        return "Loading";
    if (state == "stopped")
        return "Stopped";
    return state.empty() ? "Stopped" : state;
}

std::string stateGlyph(const std::string &state)
{
    return state == "playing" ? "▶" : state == "paused" ? "⏸" : state == "loading" ? "…" : "■";
}

std::string progressBar(double pos, double len, int width)
{
    if (width <= 0)
        return {};
    const double f = len > 0 ? std::clamp(pos / len, 0.0, 1.0) : 0.0;
    const int fill = int(std::lround(f * width));
    std::string s;
    for (int i = 0; i < width; ++i)
        s += i < fill ? "━" : "─";
    return s;
}

// --- row streaming ---------------------------------------------------------------------------------
// Walks a model from row 0, fetching blocks as needed, and hands every row `keep` accepts to `emit`
// in order, until `limit` rows went out or the model ended. finished(complete) runs once.
class RowStream {
public:
    RowStream(App &a, std::string id, int limit, std::function<bool(const Json &)> keep,
              std::function<void(int, const Json &)> emit, std::function<void(bool)> finished)
        : m_a(a), m_id(std::move(id)), m_limit(limit), m_keep(std::move(keep)), m_emit(std::move(emit)),
          m_finished(std::move(finished)), m_idle(a.loop)
    {
        m_idle.setSingleShot(true);
        m_idle.setCallback([this] { finish(false); });
        m_conn = a.store.modelChanged.connect([this](const std::string &id, const client2::ModelChange &c) {
            if (id != m_id || m_done)
                return;
            if (c.rowsEvent && c.n == 0 && m_waitingAt >= c.start && !m_a.store.model(m_id)->hasRow(m_waitingAt)) {
                // An empty answer: loomd has no more rows to give (a mock or a model that shrank).
                finish(false);
                return;
            }
            pump();
        });
    }
    ~RowStream() { m_a.store.modelChanged.disconnect(m_conn); }
    void start() { pump(); }

private:
    void pump()
    {
        if (m_done)
            return;
        client2::Model *m = m_a.store.model(m_id);
        if (!m->known) {
            m_idle.start(m_a.o.timeoutMs);
            return;
        }
        while (m_next < m->count()) {
            if (!m->hasRow(m_next)) {
                m_waitingAt = m_next;
                m_a.store.ensureRows(m_id, m_next, 250);
                m_idle.start(m_a.o.timeoutMs);
                return;
            }
            const Json &row = m->row(m_next);
            if (!m_keep || m_keep(row)) {
                m_emit(m_next, row);
                if (m_limit > 0 && ++m_emitted >= m_limit) {
                    finish(true);
                    return;
                }
            }
            ++m_next;
        }
        if (m->loading) {
            m_idle.start(m_a.o.timeoutMs);
            return;
        }
        finish(true);
    }
    void finish(bool complete)
    {
        if (m_done)
            return;
        m_done = true;
        m_idle.stop();
        if (m_finished)
            m_finished(complete);
    }

    App &m_a;
    std::string m_id;
    int m_limit;
    std::function<bool(const Json &)> m_keep;
    std::function<void(int, const Json &)> m_emit;
    std::function<void(bool)> m_finished;
    base::Timer m_idle;
    uint64_t m_conn = 0;
    int m_next = 0;
    int m_emitted = 0;
    int m_waitingAt = -1;
    bool m_done = false;
};

// --- search ------------------------------------------------------------------------------------------
// Sends `search`, waits for the searchView of these terms to finish ("done" / "timeout" / "error"),
// then for a short quiet spell (streaming results arrive after library ones), and hands it over.
class SearchWait {
public:
    SearchWait(App &a, std::string terms, std::function<void(const Json &)> done)
        : m_a(a), m_terms(std::move(terms)), m_done(std::move(done)), m_settle(a.loop)
    {
        m_settle.setSingleShot(true);
        m_settle.setCallback([this] { deliver(); });
        m_conn = a.store.propChanged.connect([this](const std::string &name) {
            if (name != "searchView" || m_finished)
                return;
            const Json &sv = m_a.store.prop("searchView");
            if (jstr(sv, "terms") != m_terms)
                return;
            const std::string st = jstr(sv, "state");
            if (st == "done" || st == "timeout" || st == "error")
                m_settle.start(st == "done" ? 400 : 0);
        });
    }
    ~SearchWait() { m_a.store.propChanged.disconnect(m_conn); }
    void start()
    {
        m_a.armTimeout(m_a.o.timeoutMs * 2, "search results");
        m_a.ipc.call("search", Json{{"terms", m_terms}});
    }

private:
    void deliver()
    {
        if (m_finished)
            return;
        m_finished = true;
        m_a.disarmTimeout();
        m_done(m_a.store.prop("searchView"));
    }
    App &m_a;
    std::string m_terms;
    std::function<void(const Json &)> m_done;
    base::Timer m_settle;
    uint64_t m_conn = 0;
    bool m_finished = false;
};

// The handle `loom play KIND ID` takes for a row of that kind.
std::string idOf(const std::string &kind, const Json &row)
{
    if (kind == "track" || kind == "playlist")
        return jstr(row, "oid");
    return jstr(row, "key");
}

const char *sectionOf(const std::string &kind)
{
    return kind == "album" ? "albums" : kind == "artist" ? "artists" : kind == "track" ? "tracks" : kind == "playlist" ? "playlists" : "";
}

// Best row of `kind` for `title`: exact (case-insensitive) title, then prefix, then the first.
// The top result counts first when it is of that kind.
const Json *bestMatch(const Json &view, const std::string &kind, const std::string &title)
{
    std::vector<const Json *> rows;
    const Json &top = jget(view, "top");
    if (top.is_object() && jstr(top, "kind") == kind)
        rows.push_back(&top);
    for (const auto &r : jget(view, sectionOf(kind)))
        rows.push_back(&r);
    if (rows.empty())
        return nullptr;
    const std::string t = lower(title);
    for (const Json *r : rows)
        if (lower(jstr(*r, "title")) == t)
            return r;
    for (const Json *r : rows)
        if (lower(jstr(*r, "title")).starts_with(t))
            return r;
    return rows.front();
}

bool failureText(const std::string &m)
{
    for (const char *w : {"Couldn't", "couldn't", "didn't", "isn't", "still loading", "pick a zone", "Nothing to"})
        if (m.find(w) != std::string::npos)
            return true;
    return false;
}

// After a play/queue call: success is a change of now playing or the queue; failure is a message.
void awaitPlayResult(App &a, const std::string &what, const std::string &how)
{
    auto finished = std::make_shared<bool>(false);
    auto conn = std::make_shared<uint64_t>(0);
    auto end = [&a, finished, conn, what, how](int code, const std::string &msg) {
        if (*finished)
            return;
        *finished = true;
        a.store.propChanged.disconnect(*conn);
        if (code == Ok) {
            if (a.o.json)
                a.printJson(Json{{"ok", true}, {"playing", what}, {"mode", how}, {"message", msg}});
            else
                a.out((how == "next" ? "Added next: " : how == "queue" ? "Queued: " : how == "radio" ? "Started radio from: " : how == "shuffle" ? "Shuffling: " : "Playing: ") + what);
            a.done(Ok);
        } else {
            if (a.o.json)
                a.printJson(Json{{"ok", false}, {"message", msg}});
            a.fail(code, msg);
        }
    };
    *conn = a.store.propChanged.connect([end](const std::string &name) {
        if (name == "nowPlaying" || name == "queueInfo" || name == "radioInfo")
            end(Ok, {});
    });
    a.awaitMessage(4000, [end](const std::string &m) {
        if (m.empty())
            end(Ok, {});
        else
            end(failureText(m) ? Failed : Ok, m);
    });
}

// --- commands ---------------------------------------------------------------------------------------

int cmdStatus(App &a)
{
    return a.run("full", [&a] {
        std::string err;
        const Json &zone = a.targetZone(&err);
        const Json &props = a.store.props();
        const bool coreUp = jstr(props, "internalLink") == "connected" || jstr(props, "publicLink") == "connected";
        if (zone.is_null()) {
            if (a.o.json)
                a.printJson(Json{{"zone", nullptr}, {"core", {{"name", jstr(props, "coreName")}, {"connected", coreUp}}}, {"error", err}});
            a.fail(Failed, err);
            return;
        }
        const bool current = a.targetsCurrentZone(zone);
        const Json &np = jget(zone, "nowPlaying");
        const std::string state = jstr(zone, "state");
        const double len = jdouble(np, "length");
        const double pos = current ? a.store.position() : jdouble(np, "position");
        const Json &info = current ? a.store.prop("nowPlayingInfo") : kNull;
        const Json &sp = current ? a.store.prop("signalPath") : kNull;
        Json outputs = Json::array();
        for (const auto &out : jget(zone, "outputs")) {
            Json v{{"name", jstr(out, "name")}, {"id", jstr(out, "id")}, {"hasVolume", jbool(out, "hasVolume")}};
            if (jbool(out, "hasVolume")) {
                v["volume"] = jget(out, "volume");
                v["muted"] = jbool(out, "muted");
                v["min"] = jget(out, "min");
                v["max"] = jget(out, "max");
                v["type"] = jstr(out, "volumeType");
            }
            outputs.push_back(v);
        }
        if (a.o.json) {
            Json j{{"zone", {{"id", jstr(zone, "id")}, {"name", jstr(zone, "name")}, {"state", state.empty() ? "stopped" : state},
                             {"selected", current}, {"shuffle", jbool(zone, "shuffle")}, {"loop", jstr(zone, "loop")}, {"radio", jbool(zone, "radio")}}},
                   {"outputs", outputs},
                   {"core", {{"name", jstr(props, "coreName")}, {"version", jstr(props, "coreVersion")}, {"connected", coreUp}}}};
            if (np.is_object() && !np.empty()) {
                Json n{{"title", jstr(np, "title")}, {"artist", jstr(np, "artist")}, {"album", jstr(np, "album")},
                       {"length", len}, {"position", std::round(pos * 10) / 10}, {"image", jstr(np, "image")}};
                if (info.is_object() && !info.empty()) {
                    n["format"] = jstr(info, "format");
                    n["favorite"] = jbool(info, "favorite");
                    n["oid"] = jstr(info, "oid");
                    n["albumKey"] = jstr(info, "albumKey");
                }
                j["nowPlaying"] = n;
            } else {
                j["nowPlaying"] = nullptr;
            }
            if (sp.is_object() && !sp.empty())
                j["signalPath"] = {{"quality", jstr(sp, "quality")}, {"label", jstr(sp, "label")}, {"tone", jstr(sp, "tone")}};
            a.printJson(j);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(zone, "name"))) + a.dim("  " + stateWord(state) + (current ? "" : "  (not the selected zone)")));
        if (np.is_object() && !jstr(np, "title").empty()) {
            a.out(stateGlyph(state) + " " + a.bold(sanitize(jstr(np, "title"))));
            std::string line2 = sanitize(jstr(np, "artist"));
            if (!jstr(np, "album").empty())
                line2 += (line2.empty() ? "" : " — ") + sanitize(jstr(np, "album"));
            if (!line2.empty())
                a.out("  " + line2);
            a.out("  " + formatTime(pos) + " " + a.dim(progressBar(pos, len, 30)) + " " + formatTime(len));
        } else {
            a.out(a.dim("Nothing playing"));
        }
        for (const auto &v : outputs) {
            std::string s = "Volume  ";
            if (!jbool(v, "hasVolume"))
                s += a.dim("fixed");
            else if (jbool(v, "muted"))
                s += "muted (" + base::formatDouble(jdouble(v, "volume")) + ")";
            else
                s += base::formatDouble(jdouble(v, "volume")) + (jstr(v, "type") == "db" ? " dB" : "");
            if (outputs.size() > 1 || jstr(v, "name") != jstr(zone, "name"))
                s += a.dim("  " + sanitize(jstr(v, "name")));
            a.out(s);
        }
        if (sp.is_object() && !jstr(sp, "label").empty())
            a.out("Signal  " + a.toneDot(jstr(sp, "tone")) + " " + jstr(sp, "label"));
        if (info.is_object() && !jstr(info, "format").empty())
            a.out("Format  " + sanitize(jstr(info, "format")));
        if (!coreUp)
            a.out(a.dim("Core    not connected"));
        a.done(Ok);
    });
}

int cmdTransport(App &a)
{
    const std::string c = a.o.command;
    if (!a.o.args.empty())
        return Usage;
    const std::string method = c == "toggle" ? "playpause" : c;
    // Fire-and-forget commands on the selected zone need nothing but hello.
    if ((c == "toggle" || c == "next" || c == "previous" || c == "stop") && a.o.zone.empty()) {
        return a.run("mini", [&a, method] {
            a.ipc.call(method);
            a.done(Ok);
        });
    }
    return a.run("full", [&a, c, method] {
        std::string err;
        const Json &zone = a.targetZone(&err);
        if (zone.is_null()) {
            a.fail(Failed, err);
            return;
        }
        const std::string state = jstr(zone, "state");
        const Json args{{"zone", jstr(zone, "id")}};
        if (c == "play" && state == "playing") {
            a.done(Ok);
            return;
        }
        if (c == "pause" && state != "playing") {
            a.done(Ok);
            return;
        }
        if (c == "next" && zone.contains("canNext") && !jbool(zone, "canNext")) {
            a.fail(Failed, "nothing to skip to in " + jstr(zone, "name"));
            return;
        }
        a.ipc.call(c == "play" || c == "pause" ? "playpause" : method, args);
        a.done(Ok);
    });
}

int cmdSeek(App &a)
{
    if (a.o.args.size() != 1)
        return Usage;
    std::string spec = a.o.args[0];
    int sign = 0;
    if (spec[0] == '+' || spec[0] == '-') {
        sign = spec[0] == '+' ? 1 : -1;
        spec = spec.substr(1);
    }
    double secs = 0;
    for (const std::string &part : base::split(spec, ':')) {
        const auto v = base::parseDouble(part);
        if (!v || *v < 0)
            return Usage;
        secs = secs * 60 + *v;
    }
    return a.run("full", [&a, sign, secs] {
        std::string err;
        const Json &zone = a.targetZone(&err);
        if (zone.is_null()) {
            a.fail(Failed, err);
            return;
        }
        if (zone.contains("canSeek") && !jbool(zone, "canSeek")) {
            a.fail(Failed, "this zone can't seek now");
            return;
        }
        const Json &np = jget(zone, "nowPlaying");
        const double cur = a.targetsCurrentZone(zone) ? a.store.position() : jdouble(np, "position");
        double to = sign ? cur + sign * secs : secs;
        const double len = jdouble(np, "length");
        if (len > 0)
            to = std::min(to, len);
        to = std::max(0.0, to);
        a.ipc.call("seek", Json{{"seconds", std::round(to)}, {"zone", jstr(zone, "id")}});
        if (a.o.json)
            a.printJson(Json{{"position", std::round(to)}});
        a.done(Ok);
    });
}

int cmdVolume(App &a)
{
    if (a.o.args.size() > 1)
        return Usage;
    const std::string spec = a.o.arg(0);
    if (!spec.empty() && spec != "mute" && spec != "unmute" && spec != "toggle-mute" && !base::parseDouble(spec[0] == '+' ? spec.substr(1) : spec))
        return Usage;
    return a.run("full", [&a, spec] {
        std::string err;
        const Json &zone = a.targetZone(&err);
        if (zone.is_null()) {
            a.fail(Failed, err);
            return;
        }
        Json result = Json::array();
        int controllable = 0;
        for (const auto &out : jget(zone, "outputs")) {
            const bool has = jbool(out, "hasVolume");
            const double vol = jdouble(out, "volume"), mn = jdouble(out, "min"), mx = jdouble(out, "max");
            const bool muted = jbool(out, "muted");
            Json r{{"name", jstr(out, "name")}, {"hasVolume", has}};
            if (!has) {
                result.push_back(r);
                continue;
            }
            ++controllable;
            double nv = vol;
            bool nm = muted;
            const std::string id = jstr(out, "id");
            if (spec == "mute" || spec == "unmute" || spec == "toggle-mute") {
                nm = spec == "mute" ? true : spec == "unmute" ? false : !muted;
                if (nm != muted)
                    a.ipc.call("mute", Json{{"output", id}, {"zone", jstr(zone, "id")}});
            } else if (!spec.empty()) {
                const bool rel = spec[0] == '+' || spec[0] == '-';
                const double v = *base::parseDouble(spec[0] == '+' ? spec.substr(1) : spec);
                nv = rel ? vol + v : v;
                if (mx > mn)
                    nv = std::clamp(nv, mn, mx);
                const double step = jdouble(out, "step");
                if (step > 0)
                    nv = std::round(nv / step) * step;
                if (nv != vol)
                    a.ipc.call("volume", Json{{"output", id}, {"value", nv}, {"zone", jstr(zone, "id")}});
            }
            r["volume"] = nv;
            r["muted"] = nm;
            r["min"] = mn;
            r["max"] = mx;
            result.push_back(r);
        }
        if (!controllable && !spec.empty()) {
            a.fail(Failed, jstr(zone, "name") + " has no volume control");
            return;
        }
        if (a.o.json) {
            a.printJson(Json{{"zone", jstr(zone, "name")}, {"outputs", result}});
        } else {
            for (const auto &r : result) {
                std::string s = fitCols(sanitize(jstr(r, "name")), 24) + "  ";
                if (!jbool(r, "hasVolume"))
                    s += a.dim("fixed volume");
                else
                    s += base::formatDouble(jdouble(r, "volume")) + (jbool(r, "muted") ? a.dim("  muted") : "");
                a.out(s);
            }
        }
        a.done(Ok);
    });
}

int cmdZone(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "list" : a.o.arg(0);
    if (sub != "list" && sub != "use")
        return Usage;
    if (sub == "use" && a.o.args.size() < 2)
        return Usage;
    std::string name;
    for (size_t i = 1; i < a.o.args.size(); ++i)
        name += (i > 1 ? " " : "") + a.o.args[i];
    return a.run("full", [&a, sub, name] {
        const Json &zones = a.store.prop("zones");
        const std::string cur = a.store.propStr("currentZoneId");
        if (sub == "list") {
            if (a.o.flag("names")) {
                for (const auto &z : zones)
                    a.out(sanitize(jstr(z, "name")));
                a.done(Ok);
                return;
            }
            if (a.o.json) {
                Json list = Json::array();
                for (const auto &z : zones) {
                    const Json &np = jget(z, "nowPlaying");
                    list.push_back(Json{{"id", jstr(z, "id")}, {"name", jstr(z, "name")}, {"state", jstr(z, "state")},
                                        {"selected", jstr(z, "id") == cur}, {"title", jstr(np, "title")}, {"artist", jstr(np, "artist")}});
                }
                a.printJson(list);
                a.done(Ok);
                return;
            }
            if (!zones.is_array() || zones.empty()) {
                a.fail(Failed, forMode("no zones (is loomd connected to a Roon Core?)"));
                return;
            }
            int w = 4;
            for (const auto &z : zones)
                w = std::max(w, std::min(32, displayWidth(sanitize(jstr(z, "name")))));
            for (const auto &z : zones) {
                const Json &np = jget(z, "nowPlaying");
                const bool sel = jstr(z, "id") == cur;
                std::string line = (sel ? a.bold("* ") : "  ") + (sel ? a.bold(fitCols(sanitize(jstr(z, "name")), w)) : fitCols(sanitize(jstr(z, "name")), w));
                line += "  " + fitCols(stateWord(jstr(z, "state")), 8);
                if (!jstr(np, "title").empty())
                    line += "  " + a.dim(sanitize(jstr(np, "title")) + (jstr(np, "artist").empty() ? "" : " — " + sanitize(jstr(np, "artist"))));
                a.out(line);
            }
            a.done(Ok);
            return;
        }
        std::string err;
        const Json &z = a.store.findZone(name, &err);
        if (z.is_null()) {
            a.fail(Failed, err);
            return;
        }
        const std::string id = jstr(z, "id"), zname = jstr(z, "name");
        auto report = [&a, zname, id] {
            if (a.o.json)
                a.printJson(Json{{"selected", {{"id", id}, {"name", zname}}}});
            else
                a.out("Selected zone: " + sanitize(zname));
            a.done(Ok);
        };
        if (id == cur) {
            report();
            return;
        }
        a.store.propChanged.connect([&a, id, report](const std::string &n) {
            if (n == "currentZoneId" && a.store.propStr("currentZoneId") == id)
                report();
        });
        a.armTimeout(a.o.timeoutMs, "loomd to switch zones");
        a.ipc.setProp("currentZoneId", id);
    });
}

int cmdQueue(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "list" : a.o.arg(0);
    const bool needN = sub == "play" || sub == "remove" || sub == "move";
    if (sub != "list" && sub != "clear" && !needN)
        return Usage;
    if (needN && (!allDigits(a.o.arg(1)) || (sub == "move" && !allDigits(a.o.arg(2)))))
        return Usage;
    if (!a.o.zone.empty()) {
        std::fprintf(stderr, "loom: the queue follows the selected zone; pick it with 'loom zone use NAME'\n");
        return Usage;
    }
    if (sub == "clear") {
        return a.run("mini", [&a] {
            if (a.o.flag("all"))
                a.ipc.call("clearQueue", Json{{"all", true}});
            else
                a.ipc.call("clearQueueAuto");
            a.done(Ok);
        });
    }
    const int n = needN ? base::parseInt32(a.o.arg(1)).value_or(0) : 0;
    const int m = sub == "move" ? base::parseInt32(a.o.arg(2)).value_or(0) : 0;
    return a.run("full", [&a, sub, n, m] {
        auto rows = std::make_shared<std::vector<Json>>();
        const int limit = sub == "list" ? limitOf(a.o, 0) : 0;
        auto stream = std::make_shared<std::unique_ptr<RowStream>>();
        *stream = std::make_unique<RowStream>(
            a, "queue", 0, nullptr, [rows](int, const Json &r) { rows->push_back(r); },
            [&a, rows, sub, n, m, limit, stream](bool complete) {
                a.loop.invokeLater([stream] { stream->reset(); });
                if (sub != "list") {
                    auto at = [&](int i) -> const Json * { return i >= 1 && i <= int(rows->size()) ? &(*rows)[size_t(i - 1)] : nullptr; };
                    const Json *it = at(n);
                    if (!it || (sub == "move" && !at(m))) {
                        a.fail(Failed, "no queue item " + std::to_string(!it ? n : m) + " (the queue has " + std::to_string(rows->size()) + ")");
                        return;
                    }
                    const std::string id = jstr(*it, "id");
                    if (sub == "play")
                        a.ipc.call("queueFrom", Json{{"id", id}});
                    else if (sub == "remove")
                        a.ipc.call("removeQueueItem", Json{{"id", id}});
                    else if (m != n)
                        a.ipc.call("moveQueueItem", Json{{"id", id}, {"on", jstr(*at(m), "id")}});
                    if (!a.o.json)
                        a.out((sub == "play" ? "Playing from: " : sub == "remove" ? "Removed: " : "Moved: ") + sanitize(jstr(*it, "title")));
                    a.done(Ok);
                    return;
                }
                const Json &qi = a.store.prop("queueInfo");
                const Json &ri = a.store.prop("radioInfo");
                if (a.o.json) {
                    Json list = Json::array();
                    int i = 0;
                    for (const auto &r : *rows) {
                        if (limit && i >= limit)
                            break;
                        Json x = r;
                        x["position"] = ++i;
                        list.push_back(x);
                    }
                    a.printJson(Json{{"queueInfo", qi}, {"radio", ri}, {"items", list}, {"complete", complete}});
                    a.done(Ok);
                    return;
                }
                const int remaining = jint(qi, "trackCountRemaining");
                std::string head = remaining == 0 ? "Nothing queued" : remaining == 1 ? "1 track remaining" : std::to_string(remaining) + " tracks remaining";
                if (remaining)
                    head += " (" + formatTime(jdouble(qi, "lengthSecondsRemaining")) + ")";
                a.out(a.bold(head));
                int i = 0;
                const int w = std::to_string(rows->size()).size();
                for (const auto &r : *rows) {
                    ++i;
                    if (limit && i > limit)
                        break;
                    const std::string kind = jstr(r, "kind");
                    const bool now = kind == "now" || jbool(r, "current");
                    std::string idx = std::to_string(i);
                    idx = std::string(size_t(std::max(0, w - int(idx.size()))), ' ') + idx;
                    std::string text = sanitize(jstr(r, "title"));
                    if (!jstr(r, "artist").empty())
                        text += " — " + sanitize(jstr(r, "artist"));
                    const std::string len = formatTime(jdouble(r, "length"));
                    std::string line = idx + (now ? " ▶ " : "   ") + text + "  " + a.dim(len) + (jbool(r, "fromRadio") ? a.dim("  radio") : "");
                    if (now)
                        line = a.bold(line);
                    else if (kind == "played" || kind == "skipped")
                        line = a.dim(idx + "   " + text + "  " + len + (kind == "skipped" ? "  skipped" : ""));
                    a.out(line);
                }
                if (jbool(ri, "running"))
                    a.out(a.dim("Roon Radio: ") + sanitize(jstr(ri, "seed").empty() ? "on" : jstr(ri, "seed")));
                else
                    a.out(a.dim(std::string("Roon Radio: ") + (jbool(ri, "auto") ? "on when the queue ends" : "off")
                                + (jbool(ri, "paused") ? " (paused while loop is on)" : "")));
                if (!complete)
                    std::fprintf(stderr, "loom: %s sent only %zu queue items\n", backend::daemonName(a.ipc.arc() ? backend::Kind::Arcd : backend::Kind::Loomd), rows->size());
                a.done(Ok);
            });
        (*stream)->start();
    });
}

int cmdRadio(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "show" : a.o.arg(0);
    if (sub != "show" && sub != "on" && sub != "off" && sub != "end")
        return Usage;
    return a.run("full", [&a, sub] {
        const Json &ri = a.store.prop("radioInfo");
        if (sub == "show") {
            if (a.o.json) {
                a.printJson(ri);
            } else {
                a.out(a.bold("Roon Radio") + "  " + (jbool(ri, "running") ? "running" : jbool(ri, "auto") ? "on" : "off"));
                if (jbool(ri, "running") && !jstr(ri, "seed").empty())
                    a.out(sanitize(jstr(ri, "seed")));
                else if (jbool(ri, "paused"))
                    a.out(a.dim("Paused when loop is on"));
                else
                    a.out(a.dim("Automatically pick music based on your queue"));
                if (jbool(ri, "supportsLibraryOnly"))
                    a.out(a.dim(std::string("Limit to library: ") + (jbool(ri, "libraryOnly") ? "yes" : "no")));
            }
            a.done(Ok);
            return;
        }
        if (sub == "end") {
            if (!jbool(ri, "running")) {
                a.fail(Failed, "Roon Radio isn't running");
                return;
            }
            a.ipc.call("endRadio");
            a.done(Ok);
            return;
        }
        if (jbool(ri, "paused") && sub == "on") {
            a.fail(Failed, "Roon Radio is paused while loop is on");
            return;
        }
        std::string err;
        const Json &zone = a.targetZone(&err);
        Json args{{"on", sub == "on"}};
        if (!zone.is_null())
            args["zone"] = jstr(zone, "id");
        a.ipc.call("radio", args);
        a.done(Ok);
    });
}

void printSearch(App &a, const Json &view, const std::string &kindFilter, int limit)
{
    if (a.o.json) {
        if (kindFilter.empty()) {
            a.printJson(view);
        } else {
            Json rows = jget(view, sectionOf(kindFilter));
            if (limit && rows.is_array() && int(rows.size()) > limit)
                rows.erase(rows.begin() + limit, rows.end());
            a.printJson(rows.is_array() ? rows : Json::array());
        }
        return;
    }
    const std::string st = jstr(view, "state");
    if (st == "timeout")
        std::fprintf(stderr, "loom: Roon Search timed out, library results only\n");
    else if (st == "error")
        std::fprintf(stderr, "loom: Roon Search failed\n");
    bool any = false;
    const struct {
        const char *kind;
        const char *title;
    } sections[] = {{"artist", "Artists"}, {"album", "Albums"}, {"track", "Tracks"}, {"playlist", "Playlists"}};
    if (kindFilter.empty()) {
        const Json &top = jget(view, "top");
        if (top.is_object() && !jstr(top, "title").empty()) {
            const std::string kind = jstr(top, "kind");
            a.out(a.bold("Top result") + a.dim("  " + jstr(top, "label")));
            a.out("  " + fitCols(idOf(kind, top), idWidth(a, 12)) + "  " + sanitize(jstr(top, "title"))
                  + (jstr(top, "subtitle").empty() ? "" : a.dim(" — " + sanitize(jstr(top, "subtitle")))));
            any = true;
        }
    }
    for (const auto &s : sections) {
        if (!kindFilter.empty() && kindFilter != s.kind)
            continue;
        const Json &rows = jget(view, sectionOf(s.kind));
        if (!rows.is_array() || rows.empty())
            continue;
        if (any)
            a.out("");
        a.out(a.bold(s.title));
        int i = 0;
        for (const auto &r : rows) {
            if (limit && i++ >= limit)
                break;
            std::string line = "  " + fitCols(idOf(s.kind, r), idWidth(a, 12)) + "  " + sanitize(jstr(r, "title"));
            if (!jstr(r, "subtitle").empty())
                line += a.dim(" — " + sanitize(jstr(r, "subtitle")));
            if (std::string(s.kind) == "track" && jdouble(r, "length") > 0)
                line += a.dim("  " + formatTime(jdouble(r, "length")));
            if (base::jboolOr(r, "lib", true) == false)
                line += a.dim("  [" + (jget(r, "sources").is_array() && !jget(r, "sources").empty() ? jstr(jget(r, "sources")[0]) : std::string("streaming")) + "]");
            a.out(line);
        }
        any = true;
    }
    if (!any)
        a.out(a.dim("No results found"));
}

int cmdSearch(App &a)
{
    if (a.o.args.empty())
        return Usage;
    std::string terms;
    for (size_t i = 0; i < a.o.args.size(); ++i)
        terms += (i ? " " : "") + a.o.args[i];
    const std::string kind = a.o.value("kind");
    if (!kind.empty() && kind != "album" && kind != "artist" && kind != "track" && kind != "playlist")
        return Usage;
    return a.run("full", [&a, terms, kind] {
        auto w = std::make_shared<std::unique_ptr<SearchWait>>();
        *w = std::make_unique<SearchWait>(a, terms, [&a, kind, w](const Json &view) {
            printSearch(a, view, kind, limitOf(a.o, 10));
            a.done(Ok);
            a.loop.invokeLater([w] { w->reset(); });
        });
        (*w)->start();
    });
}

// `loom play KIND KEY|TITLE`
int cmdPlayItem(App &a)
{
    const std::string kind = a.o.arg(0);
    std::string target;
    for (size_t i = 1; i < a.o.args.size(); ++i)
        target += (i > 1 ? " " : "") + a.o.args[i];
    if (target.empty())
        return Usage;
    const std::string how = playMode(a.o);
    if (how != "now" && how != "next" && how != "queue" && how != "shuffle" && how != "radio")
        return Usage;
    if (kind == "playlist" && how == "radio") {
        std::fprintf(stderr, "loom: Roon can't start radio from a playlist\n");
        return Usage;
    }
    if (!a.o.zone.empty()) {
        std::fprintf(stderr, "loom: playing an item uses the selected zone; pick it with 'loom zone use NAME'\n");
        return Usage;
    }
    return a.run("full", [&a, kind, target, how] {
        auto playIt = [&a, kind, how](const std::string &id, const std::string &title, bool inGraph) {
            const std::string what = title.empty() ? kind + " " + id : title;
            if (kind == "album") {
                // Radio needs the album in loomd's object graph: a search result is, the open album
                // page is; anything else is opened first.
                if (how == "radio" && !inGraph && jstr(a.store.prop("album"), "key") != id) {
                    // Radio from an album needs it open in loomd.
                    auto conn = std::make_shared<uint64_t>(0);
                    *conn = a.store.propChanged.connect([&a, id, how, what, conn](const std::string &n) {
                        if (n != "album" || jstr(a.store.prop("album"), "key") != id)
                            return;
                        a.store.propChanged.disconnect(*conn);
                        a.disarmTimeout();
                        a.ipc.call("playAlbum", Json{{"key", id}, {"how", how}});
                        awaitPlayResult(a, what, how);
                    });
                    a.armTimeout(a.o.timeoutMs, "the album to load");
                    a.ipc.call("openAlbum", Json{{"key", id}});
                    return;
                }
                a.ipc.call("playAlbum", Json{{"key", id}, {"how", how}});
                awaitPlayResult(a, what, how);
            } else if (kind == "artist") {
                // playArtist plays the open artist page: open it unless it already is (a loaded page
                // has its name; loomd knows the artist object before the name arrives).
                const Json &cur = a.store.prop("artist");
                if (jstr(cur, "key") == id && !jstr(cur, "name").empty()) {
                    a.ipc.call("playArtist", Json{{"how", how}});
                    awaitPlayResult(a, jstr(cur, "name"), how);
                    return;
                }
                auto conn = std::make_shared<uint64_t>(0);
                *conn = a.store.propChanged.connect([&a, id, how, what, conn](const std::string &n) {
                    const Json &ar = a.store.prop("artist");
                    if (n != "artist" || jstr(ar, "key") != id || jstr(ar, "name").empty())
                        return;
                    a.store.propChanged.disconnect(*conn);
                    a.disarmTimeout();
                    a.ipc.call("playArtist", Json{{"how", how}});
                    awaitPlayResult(a, jstr(ar, "name"), how);
                });
                a.armTimeout(a.o.timeoutMs, "the artist to load");
                a.ipc.call("openArtist", Json{{"key", id}});
            } else if (kind == "playlist") {
                a.ipc.call("playHome", Json{{"kind", "playlist"}, {"oid", id}, {"how", how}});
                awaitPlayResult(a, what, how);
            } else {
                a.ipc.call("trackAction", Json{{"oid", id}, {"action", how == "shuffle" ? "now" : how}});
                awaitPlayResult(a, what, how);
            }
        };
        if (isId(a, target)) {
            playIt(target, {}, false);
            return;
        }
        auto w = std::make_shared<std::unique_ptr<SearchWait>>();
        *w = std::make_unique<SearchWait>(a, target, [&a, kind, target, playIt, w](const Json &view) {
            a.loop.invokeLater([w] { w->reset(); });
            const Json *hit = bestMatch(view, kind, target);
            if (!hit || idOf(kind, *hit).empty()) {
                if (a.o.json)
                    a.printJson(Json{{"ok", false}, {"message", "no " + kind + " found"}});
                a.fail(Failed, "no " + kind + " matching \"" + target + "\"");
                return;
            }
            std::string title = jstr(*hit, "title");
            if (!jstr(*hit, "subtitle").empty() && kind != "playlist")
                title += " — " + jstr(*hit, "subtitle");
            playIt(idOf(kind, *hit), sanitize(title), true);
        });
        (*w)->start();
    });
}

int cmdPlay(App &a)
{
    const std::string k = a.o.arg(0);
    if (k.empty())
        return cmdTransport(a);
    if (k != "album" && k != "artist" && k != "playlist" && k != "track") {
        std::fprintf(stderr, "loom: play takes album, artist, playlist or track\n");
        return Usage;
    }
    return cmdPlayItem(a);
}

int cmdLibrary(App &a)
{
    const std::string what = a.o.arg(0);
    std::string model;
    if (what == "albums")
        model = "albums";
    else if (what == "artists")
        model = "artists";
    else if (what == "tracks")
        model = "library:tracks";
    else
        return Usage;
    const std::string filter = lower(a.o.value("filter"));
    return a.run("full", [&a, what, model, filter] {
        auto json = std::make_shared<Json>(Json::array());
        auto stream = std::make_shared<std::unique_ptr<RowStream>>();
        auto keep = [what, filter](const Json &r) {
            if (filter.empty())
                return true;
            if (what == "albums")
                return client2::rowMatches(r, filter, {"title", "artist"});
            if (what == "artists")
                return client2::rowMatches(r, filter, {"name", "title"});
            return client2::rowMatches(r, filter, {"title", "subtitle", "albumTitle", "detail"});
        };
        auto emit = [&a, what, json](int, const Json &r) {
            if (a.o.json) {
                json->push_back(r);
                return;
            }
            if (what == "albums")
                a.out(fitCols(jstr(r, "key"), idWidth(a, 10)) + "  " + sanitize(jstr(r, "title")) + a.dim(" — " + sanitize(jstr(r, "artist"))));
            else if (what == "artists")
                a.out(fitCols(jstr(r, "key"), idWidth(a, 10)) + "  " + sanitize(client2::firstStr(r, {"name", "title"})));
            else
                a.out(fitCols(jstr(r, "oid"), idWidth(a, 8)) + "  " + sanitize(jstr(r, "title")) + a.dim(" — " + sanitize(jstr(r, "subtitle")) + " · " + sanitize(jstr(r, "albumTitle")) + "  " + formatTime(jdouble(r, "length"))));
        };
        *stream = std::make_unique<RowStream>(a, model, limitOf(a.o, 0), keep, emit, [&a, json, stream, model](bool complete) {
            a.loop.invokeLater([stream] { stream->reset(); });
            if (a.o.json)
                a.printJson(*json);
            if (!complete) {
                const client2::Model *m = a.store.findModel(model);
                std::fprintf(stderr, "loom: %s sent %d of %d rows\n", backend::daemonName(a.ipc.arc() ? backend::Kind::Arcd : backend::Kind::Loomd), m ? m->loadedCount() : 0, m ? m->total : 0);
                a.done(TimedOut);
                return;
            }
            a.done(Ok);
        });
        (*stream)->start();
    });
}

int cmdFavorite(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "toggle" : a.o.arg(0);
    if (sub != "on" && sub != "off" && sub != "toggle" && sub != "show")
        return Usage;
    return a.run("full", [&a, sub] {
        const Json &info = a.store.prop("nowPlayingInfo");
        const std::string oid = jstr(info, "oid");
        if (oid.empty()) {
            a.fail(Failed, "nothing is playing in the selected zone");
            return;
        }
        const bool fav = jbool(info, "favorite");
        if (sub == "show") {
            if (a.o.json)
                a.printJson(Json{{"favorite", fav}});
            else
                a.out(fav ? "♥ favorite" : "♡ not a favorite");
            a.done(Ok);
            return;
        }
        const bool want = sub == "on" ? true : sub == "off" ? false : !fav;
        if (want == fav) {
            if (a.o.json)
                a.printJson(Json{{"favorite", fav}});
            a.done(Ok);
            return;
        }
        a.ipc.call("trackAction", Json{{"oid", oid}, {"action", want ? "favorite" : "unfavorite"}});
        a.awaitMessage(4000, [&a, want](const std::string &m) {
            if (a.o.json)
                a.printJson(Json{{"favorite", want}, {"message", m}});
            else
                a.out(m.empty() ? (want ? "♥ favorite" : "♡ not a favorite") : sanitize(m));
            a.done(m.find("didn't") != std::string::npos ? Failed : Ok);
        });
    });
}

int cmdLyrics(App &a)
{
    const bool follow = a.o.flag("follow");
    return a.run("full", [&a, follow] {
        struct State {
            std::vector<client2::LyricLine> lines;
            int shown = -2;
            std::string track;
            std::unique_ptr<base::Timer> timer;
        };
        auto st = std::make_shared<State>();
        st->timer = std::make_unique<base::Timer>(a.loop);
        st->timer->setSingleShot(true);
        auto title = [&a] {
            const Json &np = a.store.nowPlaying();
            return sanitize(jstr(np, "title")) + (jstr(np, "artist").empty() ? "" : " — " + sanitize(jstr(np, "artist")));
        };
        auto load = [&a, st] {
            st->lines = client2::parseLrc(a.store.lyricsLrc());
            if (st->lines.empty())
                for (const std::string &l : base::split(a.store.lyricsPlain(), '\n'))
                    st->lines.push_back({-1, base::trimmed(l)});
            st->shown = -2;
        };
        load();
        if (!follow) {
            if (a.o.json) {
                Json lines = Json::array();
                for (const auto &l : st->lines)
                    lines.push_back(l.time >= 0 ? Json{{"time", l.time}, {"text", l.text}} : Json{{"text", l.text}});
                a.printJson(Json{{"source", a.store.lyricsSource()}, {"synced", !a.store.lyricsLrc().empty()}, {"lines", lines},
                                 {"plain", a.store.lyricsPlain()}, {"lrc", a.store.lyricsLrc()}});
                a.done(st->lines.empty() ? Failed : Ok);
                return;
            }
            if (st->lines.empty()) {
                a.fail(Failed, "no lyrics for " + (title().empty() ? std::string("this track") : title()));
                return;
            }
            for (const auto &l : st->lines)
                a.out(sanitize(l.text));
            if (!a.store.lyricsSource().empty())
                a.out(a.dim("Lyrics: " + a.store.lyricsSource()));
            a.done(Ok);
            return;
        }
        // --follow: print each synced line as it comes; arm a timer for the next one (no polling).
        auto tick = std::make_shared<std::function<void()>>();
        *tick = [&a, st, tick, title] {
            st->timer->stop();
            const std::string now = title();
            if (now != st->track) {
                st->track = now;
                if (!now.empty())
                    a.out(a.o.json ? base::dumpJson(Json{{"track", now}}) : a.bold("— " + now + " —"));
                if (st->lines.empty() && !a.o.json)
                    a.out(a.dim("(no lyrics)"));
                st->shown = -2;
            }
            if (st->lines.empty())
                return;
            const bool synced = st->lines.front().time >= 0;
            if (!synced) {
                if (st->shown == -2) {
                    for (const auto &l : st->lines)
                        a.out(a.o.json ? base::dumpJson(Json{{"text", l.text}}) : sanitize(l.text));
                    st->shown = int(st->lines.size());
                }
                return;
            }
            const double pos = a.store.position();
            const int idx = client2::lyricIndexAt(st->lines, pos);
            if (idx != st->shown && idx >= 0) {
                // Print every line passed since the last one (a seek forward prints only the current).
                const int from = (st->shown >= 0 && idx > st->shown && idx - st->shown <= 2) ? st->shown + 1 : idx;
                for (int i = from; i <= idx; ++i) {
                    const auto &l = st->lines[size_t(i)];
                    a.out(a.o.json ? base::dumpJson(Json{{"time", l.time}, {"text", l.text}}) : sanitize(l.text));
                }
                st->shown = idx;
            }
            if (!a.store.playing())
                return;
            const size_t next = size_t(idx + 1);
            if (next < st->lines.size()) {
                const double wait = st->lines[next].time - pos;
                st->timer->start(std::max(1, int(wait * 1000) + 5));
            }
        };
        st->timer->setCallback([tick] { (*tick)(); });
        a.store.event.connect([st, tick, load](const std::string &ev, const Json &) {
            if (ev == "lyrics") {
                load();
                (*tick)();
            } else if (ev == "position") {
                (*tick)();
            }
        });
        a.store.propChanged.connect([tick](const std::string &n) {
            if (n == "nowPlaying")
                (*tick)();
        });
        a.loop.quitOnSignals({SIGINT, SIGTERM});
        (*tick)();
    });
}

int cmdMuse(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "show" : a.o.arg(0);
    if (sub != "show" && sub != "bypass" && sub != "restore" && sub != "on" && sub != "off" && sub != "preset" && sub != "set")
        return Usage;
    if (sub == "preset" && a.o.args.size() < 2)
        return Usage;
    if (sub == "set" && a.o.args.size() != 4)
        return Usage;
    return a.run("full", [&a, sub] {
        const Json &dsp = a.store.prop("zoneDsp");
        const Json &cfg = jget(dsp, "config");
        auto summary = [&a](const Json &d) {
            const Json &c = jget(d, "config");
            if (a.o.json) {
                a.printJson(d);
                return;
            }
            if (!jbool(d, "supported")) {
                a.out(a.dim("MUSE isn't available for this zone"));
                return;
            }
            std::string endpoint;
            for (const auto &e : jget(d, "endpoints"))
                if (jstr(e, "oid") == jstr(d, "endpoint"))
                    endpoint = jstr(e, "name");
            a.out(a.bold("MUSE") + (endpoint.empty() ? "" : a.dim("  " + sanitize(endpoint))) + "  "
                  + (jbool(c, "isEnabled") ? (jbool(c, "isBypass") ? "bypassed" : "on") : "off"));
            const Json &preset = jget(c, "activePreset");
            if (preset.is_object() && !jstr(preset, "name").empty())
                a.out("Preset  " + sanitize(jstr(preset, "name")) + (jbool(c, "activePresetIsModified") ? a.dim(" (modified)") : ""));
            for (const auto &it : jget(d, "items")) {
                const std::string t = sanitize(jstr(it, "title"));
                if (t.empty())
                    continue;
                const bool on = jbool(it, "enabled");
                a.out(std::string(on ? "  ● " : "  ○ ") + (on ? t : a.dim(t)));
            }
            const Json &presets = jget(c, "presets");
            if (presets.is_array() && !presets.empty()) {
                std::string names;
                for (const auto &p : presets)
                    names += (names.empty() ? "" : ", ") + sanitize(jstr(p, "name"));
                a.out(a.dim("Presets: " + names));
            }
        };
        if (sub == "show") {
            summary(dsp);
            a.done(Ok);
            return;
        }
        if (!jbool(dsp, "supported")) {
            a.fail(Failed, "MUSE isn't available for this zone");
            return;
        }
        if (sub == "bypass") {
            if (!jbool(cfg, "canBypass")) {
                a.fail(Failed, jbool(cfg, "isBypass") ? "MUSE is already bypassed" : "nothing to bypass");
                return;
            }
            a.ipc.call("dspBypass");
        } else if (sub == "restore") {
            if (!jbool(cfg, "canRestore")) {
                a.fail(Failed, "nothing to restore");
                return;
            }
            a.ipc.call("dspRestore");
        } else if (sub == "on" || sub == "off") {
            a.ipc.call("setDspEnabled", Json{{"on", sub == "on"}});
        } else if (sub == "preset") {
            std::string name;
            for (size_t i = 1; i < a.o.args.size(); ++i)
                name += (i > 1 ? " " : "") + a.o.args[i];
            std::string oid;
            for (const auto &p : jget(cfg, "presets"))
                if (lower(jstr(p, "name")) == lower(name))
                    oid = jstr(p, "oid");
            if (oid.empty()) {
                a.fail(Failed, "no MUSE preset named \"" + name + "\"");
                return;
            }
            a.ipc.call("loadDspPreset", Json{{"oid", oid}});
        } else {
            bool ok = false;
            Json value = base::parseJson(a.o.arg(3), &ok);
            if (!ok)
                value = a.o.arg(3);
            a.ipc.call("dspSet", Json{{"oid", a.o.arg(1)}, {"prop", a.o.arg(2)}, {"value", value}});
        }
        // The answer is the zoneDsp diff (or a message when the Core refused).
        auto finished = std::make_shared<bool>(false);
        auto end = [&a, finished, summary](const std::string &msg) {
            if (*finished)
                return;
            *finished = true;
            if (!msg.empty() && !a.o.json)
                std::fprintf(stderr, "loom: %s\n", msg.c_str());
            if (!a.o.json || msg.empty())
                summary(a.store.prop("zoneDsp"));
            a.done(msg.find("didn't") != std::string::npos || msg.find("Couldn't") != std::string::npos ? Failed : Ok);
        };
        a.store.propChanged.connect([end](const std::string &n) {
            if (n == "zoneDsp")
                end({});
        });
        a.awaitMessage(4000, end);
    });
}

int cmdSignalPath(App &a)
{
    return a.run("full", [&a] {
        std::string err;
        const Json &zone = a.targetZone(&err);
        if (!zone.is_null() && !a.targetsCurrentZone(zone)) {
            a.fail(Failed, "loomd follows the signal path of the selected zone only ('loom zone use NAME')");
            return;
        }
        const Json &sp = a.store.prop("signalPath");
        if (a.o.json) {
            a.printJson(sp);
            a.done(Ok);
            return;
        }
        if (!sp.is_object() || jstr(sp, "quality").empty() || jstr(sp, "quality") == "None") {
            a.out(a.dim("No signal path (nothing playing)"));
            a.done(Ok);
            return;
        }
        a.out(a.toneDot(jstr(sp, "tone")) + " " + a.bold(jstr(sp, "label").empty() ? std::string("Signal path") : "Signal path: " + jstr(sp, "label")));
        if (jint(sp, "dropoutCount") > 0)
            a.out(a.rgb(0xE02954, std::to_string(jint(sp, "dropoutCount")) + " dropouts"));
        for (const auto &ep : jget(sp, "endpoints")) {
            a.out("");
            a.out(a.bold(sanitize(jstr(ep, "name"))) + (jbool(ep, "available") ? "" : a.dim("  unavailable")));
            for (const auto &s : jget(ep, "stages")) {
                std::string line = "  " + a.toneDot(jstr(s, "tone")) + " " + sanitize(jstr(s, "title"));
                if (!jstr(s, "subtitle").empty())
                    line += a.dim("  " + sanitize(jstr(s, "subtitle")));
                a.out(line);
            }
        }
        a.done(Ok);
    });
}

int cmdHistory(App &a)
{
    return a.run("full", [&a] {
        auto json = std::make_shared<Json>(Json::array());
        auto section = std::make_shared<std::string>();
        auto stream = std::make_shared<std::unique_ptr<RowStream>>();
        *stream = std::make_unique<RowStream>(
            a, "library:history", limitOf(a.o, 30), nullptr,
            [&a, json, section](int, const Json &r) {
                if (a.o.json) {
                    json->push_back(r);
                    return;
                }
                if (jstr(r, "section") != *section) {
                    *section = jstr(r, "section");
                    a.out(a.bold(sanitize(*section)));
                }
                a.out("  " + fitCols(sanitize(jstr(r, "trailing")), 9) + " " + sanitize(jstr(r, "title"))
                      + a.dim(" — " + sanitize(jstr(r, "subtitle"))));
            },
            [&a, json, stream](bool) {
                a.loop.invokeLater([stream] { stream->reset(); });
                if (a.o.json)
                    a.printJson(*json);
                a.done(Ok);
            });
        (*stream)->start();
    });
}

int cmdListenLater(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "list" : a.o.arg(0);
    if (sub != "list" && sub != "add")
        return Usage;
    return a.run("full", [&a, sub] {
        if (sub == "add") {
            const std::string oid = jstr(a.store.prop("nowPlayingInfo"), "oid");
            if (oid.empty()) {
                a.fail(Failed, "nothing is playing in the selected zone");
                return;
            }
            a.ipc.call("trackAction", Json{{"oid", oid}, {"action", "listenLater"}});
            a.awaitMessage(4000, [&a](const std::string &m) {
                if (a.o.json)
                    a.printJson(Json{{"message", m}});
                else if (!m.empty())
                    a.out(sanitize(m));
                a.done(m.find("didn't") != std::string::npos ? Failed : Ok);
            });
            return;
        }
        // The list loads on request; its rows come as a modelReset of list:listenlater. arcd has it ready and only says when it
        // changes.
        auto started = std::make_shared<bool>(false);
        const auto print = [&a, started](const std::string &id, const client2::ModelChange &c) {
            if (id != "list:listenlater" || !c.reset || *started)
                return;
            const client2::Model *m = a.store.findModel(id);
            if (m->loading)
                return;
            *started = true;
            a.disarmTimeout();
            const int limit = limitOf(a.o, 0);
            Json json = Json::array();
            if (m->count() == 0 && !a.o.json)
                a.out(a.dim("Listen Later is empty"));
            for (int i = 0; i < m->count() && (!limit || i < limit); ++i) {
                const Json &r = m->row(i);
                if (a.o.json) {
                    json.push_back(r);
                    continue;
                }
                const bool played = jbool(r, "played");
                std::string line = fitCols(jstr(r, "kind"), 7) + " " + sanitize(jstr(r, "title"));
                if (!jstr(r, "subtitle").empty())
                    line += a.dim(" — " + sanitize(jstr(r, "subtitle")));
                a.out(played ? a.dim(line + "  played") : line);
            }
            if (a.o.json)
                a.printJson(json);
            a.done(Ok);
        };
        if (const client2::Model *m = a.store.findModel("list:listenlater"); a.ipc.arc() && m && m->known) {
            print(m->id, client2::ModelChange{.reset = true});
            return;
        }
        a.store.modelChanged.connect(print);
        a.armTimeout(a.o.timeoutMs, "the Listen Later list");
        a.ipc.call("loadList", Json{{"name", "listenlater"}});
    });
}

int cmdOpen(App &a)
{
    if (a.o.args.size() > 1)
        return Usage;
    Json req{{"cmd", "open"}, {"raise", true}};
    if (!a.o.arg(0).empty())
        req["page"] = a.o.arg(0);
    for (const char *k : {"album", "artist", "search"})
        if (a.o.values.count(k))
            req[k] = a.o.value(k);
    const bool needZone = !a.o.zone.empty();
    return a.run(needZone ? "full" : "mini", [&a, req, needZone] {
        Json r = req;
        if (needZone) {
            std::string err;
            const Json &z = a.targetZone(&err);
            if (z.is_null()) {
                a.fail(Failed, err);
                return;
            }
            r["zone"] = jstr(z, "id");
        }
        a.ipc.send(r);
        a.done(Ok);
    });
}

int cmdWatch(App &a)
{
    if (a.o.json)
        a.rawEvent = [&a](const std::string &ev, const Json &msg) {
            if (ev != "hello")
                a.out(base::dumpJson(msg));
        };
    return a.run("full", [&a] {
        a.loop.quitOnSignals({SIGINT, SIGTERM});
        if (a.o.json)
            return;
        auto stamp = [] {
            time_t t = time(nullptr);
            char buf[16];
            strftime(buf, sizeof buf, "%H:%M:%S", localtime(&t));
            return std::string(buf);
        };
        auto last = std::make_shared<std::map<std::string, std::string>>();
        auto report = [&a, stamp, last](const std::string &key, const std::string &value, const std::string &text) {
            auto &prev = (*last)[key];
            if (prev == value)
                return;
            const bool first = prev.empty() && !last->count(key + "#seen");
            prev = value;
            (*last)[key + "#seen"] = "1";
            if (!first)
                a.out(a.dim(stamp()) + " " + text);
        };
        auto check = [&a, report, stamp](bool initial) {
            const Json &z = a.store.currentZone();
            const Json &np = jget(z, "nowPlaying");
            const std::string zoneName = sanitize(jstr(z, "name"));
            report("zone", jstr(z, "id"), "zone " + a.bold(zoneName));
            const std::string track = sanitize(jstr(np, "title")) + (jstr(np, "artist").empty() ? "" : " — " + sanitize(jstr(np, "artist")));
            report("track", track, track.empty() ? a.dim("nothing playing") : "♪ " + a.bold(track));
            report("state", jstr(z, "state"), stateGlyph(jstr(z, "state")) + " " + stateWord(jstr(z, "state")));
            std::string vol;
            for (const auto &o : jget(z, "outputs"))
                if (jbool(o, "hasVolume"))
                    vol += (vol.empty() ? "" : ", ") + base::formatDouble(jdouble(o, "volume")) + (jbool(o, "muted") ? " (muted)" : "");
            report("volume", vol, "volume " + vol);
            const Json &sp = a.store.prop("signalPath");
            report("signal", jstr(sp, "label"), "signal path " + a.toneDot(jstr(sp, "tone")) + " " + jstr(sp, "label"));
            report("radio", base::dumpJson(jget(a.store.prop("radioInfo"), "running")), std::string("Roon Radio ") + (jbool(a.store.prop("radioInfo"), "running") ? "running" : "stopped"));
            report("core", a.store.propStr("internalLink"), "Core link " + a.store.propStr("internalLink"));
            if (initial) {
                a.out(a.dim(stamp()) + " zone " + a.bold(zoneName) + "  " + stateWord(jstr(z, "state")));
                if (!track.empty())
                    a.out(a.dim(stamp()) + " ♪ " + a.bold(track));
            }
        };
        check(true);
        a.store.propChanged.connect([check](const std::string &n) {
            if (n == "currentZone" || n == "nowPlaying" || n == "signalPath" || n == "radioInfo" || n == "internalLink" || n == "zones")
                check(false);
        });
        a.store.event.connect([&a, stamp](const std::string &ev, const Json &msg) {
            if (ev == "message")
                a.out(a.dim(stamp()) + " " + sanitize(jstr(msg, "text")));
        });
    });
}

int cmdCore(App &a)
{
    const std::string sub = a.o.arg(0).empty() ? "status" : a.o.arg(0);
    if (sub != "status" && sub != "update-check")
        return Usage;
    return a.run("full", [&a, sub] {
        auto show = [&a] {
            const Json &p = a.store.props();
            const Json &u = jget(p, "updates");
            if (a.o.json) {
                a.printJson(Json{{"name", jstr(p, "coreName")}, {"version", jstr(p, "coreVersion")}, {"id", jstr(p, "coreId")},
                                 {"internalLink", jstr(p, "internalLink")}, {"publicLink", jstr(p, "publicLink")},
                                 {"cores", jget(p, "cores")}, {"updates", u}, {"loomd", a.ipc.daemonVersion()}});
                return;
            }
            a.out(a.bold(sanitize(jstr(p, "coreName").empty() ? std::string("No Core") : jstr(p, "coreName")))
                  + a.dim("  " + jstr(p, "coreVersion")));
            a.out("Link    internal " + jstr(p, "internalLink") + ", extension " + jstr(p, "publicLink"));
            for (const auto &c : jget(p, "cores"))
                if (jstr(c, "id") != jstr(p, "coreId"))
                    a.out(a.dim("Also    " + sanitize(jstr(c, "name")) + " (" + jstr(c, "host") + ")"));
            if (u.is_object() && jbool(u, "supported")) {
                const std::string st = jstr(u, "status");
                static const std::map<std::string, std::string> words = {
                    {"upToDate", "up to date"}, {"checking", "checking"}, {"downloading", "downloading"}, {"installing", "installing"},
                    {"available", "update available"}, {"pending", "update pending (restart the Core)"}, {"error", "update check failed"}};
                const auto w = words.find(st);
                std::string line = "Update  " + (w != words.end() ? w->second : st.empty() ? std::string("unknown") : st);
                if (!jstr(u, "available").empty() && st != "upToDate")
                    line += " (" + jstr(u, "available") + ")";
                if (jget(u, "progress").is_number())
                    line += " " + base::formatDouble(jdouble(u, "progress")) + "%";
                a.out(line);
            }
            a.out(a.dim("loomd   " + a.ipc.daemonVersion()));
        };
        if (sub == "status") {
            show();
            a.done(Ok);
            return;
        }
        if (!jbool(a.store.prop("updates"), "supported")) {
            a.fail(Failed, "this Core doesn't report updates");
            return;
        }
        auto seen = std::make_shared<bool>(false);
        a.store.propChanged.connect([&a, seen, show](const std::string &n) {
            if (n != "updates")
                return;
            const std::string st = jstr(a.store.prop("updates"), "status");
            if (st == "checking") {
                *seen = true;
                return;
            }
            a.disarmTimeout();
            show();
            a.done(Ok);
        });
        a.armTimeout(a.o.timeoutMs * 3, "the update check");
        a.ipc.call("updatesCheck");
    });
}

int cmdRaw(App &a)
{
    const bool sendRaw = a.o.values.count("send");
    if (!sendRaw && (a.o.args.empty() || a.o.args.size() > 2))
        return Usage;
    Json msg;
    if (sendRaw) {
        bool ok = false;
        msg = base::parseJson(a.o.value("send"), &ok);
        if (!ok || !msg.is_object()) {
            std::fprintf(stderr, "loom: --send needs a JSON object\n");
            return Usage;
        }
    } else {
        Json args = Json::object();
        if (a.o.args.size() == 2) {
            bool ok = false;
            args = base::parseJson(a.o.args[1], &ok);
            if (!ok || !args.is_object()) {
                std::fprintf(stderr, "loom: ARGS must be a JSON object\n");
                return Usage;
            }
        }
        msg = Json{{"cmd", "call"}, {"method", a.o.args[0]}, {"args", args}};
    }
    const std::string waitProp = a.o.value("wait-prop");
    return a.run(waitProp.empty() ? "mini" : "full", [&a, msg, waitProp] {
        if (!waitProp.empty()) {
            a.store.propChanged.connect([&a, waitProp](const std::string &n) {
                if (n != waitProp)
                    return;
                a.disarmTimeout();
                a.printJson(a.store.prop(waitProp));
                a.done(Ok);
            });
            a.armTimeout(a.o.timeoutMs, "prop " + waitProp);
        }
        a.ipc.send(msg);
        if (waitProp.empty())
            a.done(Ok);
    });
}

// --- setting ---------------------------------------------------------------------------------------

const char *const kSettingKeys[] = {
    "lyricsFromDms", "lyricsRoonFallback", "playlistsInRail", "railStartsExpanded", "nowPlayingLyrics", "nowPlayingFormat",
    "showTrackNumbers", "showPlaylistLinks", "showTagLinks", "listenLaterOnHome", "composersClassicalOnly", "autoApproveExtensions",
    "composerCredits", "homeStatsPeriod", "manualCoreHost", "nowPlayingPages", "nameLanguages", "editorialList", "subgenreOrder",
    "folderView", "playlistsSort", "railPlaylistsSort", "playActions", "radioPopups", "prefs"};

std::string compactValue(const Json &v)
{
    if (v.is_string())
        return sanitize(v.get<std::string>());
    if (v.is_boolean())
        return v.get<bool>() ? "true" : "false";
    return base::dumpJson(v, -1);
}

bool knownSetting(App &a, const std::string &key, std::string *top)
{
    if (key.starts_with("prefs.")) {
        *top = "prefs";
        return a.store.prop("prefs").is_object() && a.store.prop("prefs").contains(key.substr(6));
    }
    *top = key;
    for (const char *k : kSettingKeys)
        if (key == k)
            return true;
    return false;
}

int cmdSetting(App &a)
{
    const std::string first = a.o.arg(0);
    if (a.o.args.size() > 2)
        return Usage;
    return a.run("full", [&a, first] {
        if (first.empty() || first == "list") {
            Json all = Json::object();
            for (const char *k : kSettingKeys) {
                if (std::string(k) == "prefs") {
                    for (auto it = a.store.prop("prefs").begin(); it != a.store.prop("prefs").end(); ++it)
                        all["prefs." + it.key()] = it.value();
                } else if (!a.store.prop(k).is_null()) {
                    all[k] = a.store.prop(k);
                }
            }
            if (a.o.json) {
                a.printJson(all);
            } else {
                for (auto it = all.begin(); it != all.end(); ++it)
                    a.out(fitCols(it.key(), 30) + " " + fitCols(compactValue(it.value()), 60));
            }
            a.done(Ok);
            return;
        }
        std::string top;
        if (!knownSetting(a, first, &top)) {
            a.fail(Usage, "unknown setting '" + first + "' (loom setting lists them)");
            return;
        }
        const Json current = first.starts_with("prefs.") ? a.store.prop("prefs")[first.substr(6)] : a.store.prop(first);
        if (a.o.args.size() == 1) {
            if (a.o.json)
                a.printJson(current);
            else
                a.out(compactValue(current));
            a.done(Ok);
            return;
        }
        bool ok = false;
        Json value = base::parseJson(a.o.args[1], &ok);
        if (!ok)
            value = a.o.args[1];
        if (current.is_boolean() && !value.is_boolean()) {
            a.fail(Usage, first + " takes true or false");
            return;
        }
        if (current.is_string() && !value.is_string())
            value = a.o.args[1];
        auto finished = std::make_shared<bool>(false);
        auto report = [&a, first, finished](const std::string &note) {
            if (*finished)
                return;
            *finished = true;
            const Json now = first.starts_with("prefs.") ? a.store.prop("prefs")[first.substr(6)] : a.store.prop(first);
            if (a.o.json)
                a.printJson(Json{{"key", first}, {"value", now}});
            else
                a.out(first + " = " + compactValue(now) + note);
            a.done(Ok);
        };
        a.store.propChanged.connect([top, report](const std::string &n) {
            if (n == top)
                report("");
        });
        a.awaitMessage(1500, [report](const std::string &) { report(forMode("  (sent; loomd has not confirmed yet)")); });
        a.ipc.call("setSetting", Json{{"key", first}, {"value", value}});
    });
}

// --- delete ----------------------------------------------------------------------------------------
// Roon's delete flow: preview (what would go), confirmation, result. Nothing is deleted without --yes,
// which stands for the "I understand" box and the Yes button.

int cmdDelete(App &a)
{
    const std::string kind = a.o.arg(0);
    if (a.o.args.size() != 2 || (kind != "album" && kind != "track"))
        return Usage;
    const std::string oid = a.o.arg(1);
    std::vector<int> select;
    const bool haveSelect = a.o.values.count("select");
    if (haveSelect) {
        std::string s = a.o.value("select");
        size_t i = 0;
        while (i <= s.size()) {
            size_t e = s.find(',', i);
            if (e == std::string::npos)
                e = s.size();
            const auto n = base::parseInt32(s.substr(i, e - i));
            if (!n || *n < 0) {
                std::fprintf(stderr, "loom: --select takes item numbers like 0,2,3 (the index column of --json)\n");
                return Usage;
            }
            select.push_back(*n);
            i = e + 1;
        }
    }
    return a.run("full", [&a, kind, oid, select, haveSelect] {
        auto stage = std::make_shared<int>(0);   // 0 preview asked, 1 confirm sent
        auto finish = [&a](int code, const std::string &msg) {
            a.ipc.call("clearDeletePreview");
            a.fail(code, msg);
        };
        a.store.propChanged.connect([&a, stage, finish, select, haveSelect](const std::string &n) {
            if (n == "deletePreview" && *stage == 0) {
                const Json &p = a.store.prop("deletePreview");
                if (!jbool(p, "open"))
                    return;
                *stage = 1;
                a.disarmTimeout();
                if (haveSelect)
                    a.ipc.call("setDeleteSelection", Json{{"indexes", select}});
                const Json &counts = jget(p, "counts");
                const bool streamingOnly = jint(counts, "local") == 0;
                if (a.o.json) {
                    a.printJson(p);
                } else {
                    a.out(a.bold(sanitize(jstr(p, "title"))));
                    const Json &sum = jget(p, "summary");
                    if (sum.is_array())
                        for (const auto &l : sum)
                            a.out("  " + sanitize(l.is_string() ? l.get<std::string>() : jstr(l, "text")));
                    else if (sum.is_string())
                        a.out("  " + sanitize(sum.get<std::string>()));
                    for (const auto &it : jget(p, "items"))
                        if (!jbool(it, "selectable"))
                            a.out(a.dim("  not deleted: " + sanitize(jstr(it, "title")) + " (" + sanitize(jstr(it, "reason")) + ")"));
                }
                if (!a.o.flag("yes")) {
                    finish(Failed, std::string(streamingOnly ? "Remove from library? " : "Are you sure you want to delete these tracks? ")
                                       + "This action cannot be undone. Run it again with --yes to go ahead; nothing was deleted.");
                    return;
                }
                if (jint(p, "count") == 0 && !haveSelect) {
                    finish(Failed, "No items selected. View items to view unselected items.");
                    return;
                }
                a.store.propChanged.connect([&a, finish](const std::string &m) {
                    if (m != "deleteResult")
                        return;
                    const Json &r = a.store.prop("deleteResult");
                    if (!r.is_object() || r.empty())
                        return;
                    if (a.o.json)
                        a.printJson(r);
                    const Json &failed = jget(r, "failed");
                    if (!a.o.json) {
                        a.out("Deleted: " + std::to_string(jint(r, "ok")));
                        if (failed.is_array() && !failed.empty()) {
                            a.out("Some tracks were not deleted");
                            for (const auto &f : failed)
                                a.out("  " + sanitize(jstr(f, "title")) + "  " + sanitize(jstr(f, "reason")));
                        }
                    }
                    finish(failed.is_array() && !failed.empty() ? Failed : Ok, "");
                });
                a.armTimeout(a.o.timeoutMs, "the delete result");
                a.ipc.call("confirmDelete");
            }
        });
        a.armTimeout(a.o.timeoutMs, "the delete preview");
        a.ipc.call("previewDelete", Json{{"kind", kind}, {"oid", oid}});
    });
}

} // namespace

int runCommand(App &a)
{
    static const std::map<std::string, int (*)(App &)> table = {
        {"status", cmdStatus}, {"play", cmdPlay}, {"pause", cmdTransport}, {"toggle", cmdTransport},
        {"next", cmdTransport}, {"previous", cmdTransport}, {"stop", cmdTransport}, {"seek", cmdSeek},
        {"volume", cmdVolume}, {"zone", cmdZone}, {"queue", cmdQueue}, {"radio", cmdRadio},
        {"search", cmdSearch}, {"library", cmdLibrary}, {"favorite", cmdFavorite}, {"lyrics", cmdLyrics},
        {"muse", cmdMuse}, {"signal-path", cmdSignalPath}, {"history", cmdHistory}, {"listen-later", cmdListenLater},
        {"open", cmdOpen}, {"watch", cmdWatch}, {"core", cmdCore}, {"raw", cmdRaw}, {"setting", cmdSetting}, {"delete", cmdDelete},
    };
    bool handled = false;
    const int vr = runVerb(a, &handled);
    if (handled)
        return vr;
    auto it = table.find(a.o.command);
    if (it == table.end()) {   // a noun that is only verbs: say which verbs there are
        if (const CommandHelp *c = findCommand(a.o.command))
            std::fprintf(stderr, "loom: %s\nUsage: loom %s\n", a.o.args.empty() ? "needs a verb" : ("no verb '" + a.o.args[0] + "'").c_str(), c->usage);
        return Usage;
    }
    const int r = it->second(a);
    if (r == Usage && !a.ipc.ready()) {
        if (const CommandHelp *c = findCommand(a.o.command))
            std::fprintf(stderr, "Usage: loom %s\n", c->usage);
    }
    return r;
}

} // namespace loom::cli
