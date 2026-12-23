// What only `loom --arc` has: the Roon account and server, offline mode, this machine's outputs, streaming quality, downloads,
// Continue Listening and ARC's own MUSE (docs/arcd-ipc.md has the calls).
#include "Arc.h"
#include "Flow.h"

#include "base/ArcWords.h"
#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace loom::cli {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::fitCols;
using client2::sanitize;
namespace words = arcwords;

namespace {

const Json &arc(App &a, const char *name) { return a.store.prop(std::string("arc:") + name); }
bool truthy(const Json &o, const char *key, bool def) { return jget(o, key).is_boolean() ? jbool(o, key) : def; }

std::string joined(const std::vector<std::string> &parts, const char *sep = " · ")
{
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : sep) + p;
    return out;
}

std::string rest(const ExtCtx &c, size_t from)
{
    std::string s;
    for (size_t i = from; i < c.pos.size(); ++i)
        s += (s.empty() ? "" : " ") + c.pos[i];
    return s;
}

// arcd answers every call: its result goes to `then`, a refusal ends the command.
void ask(App &a, const char *method, const Json &args, std::function<void(const Json &)> then)
{
    a.ipc.request(std::string("arc:") + method, args, [&a, then](bool ok, const Json &v) {
        if (ok)
            then(v);
        else
            finishWith(a, false, jstr(v).empty() ? "arcd refused that." : jstr(v));
    });
}
void send(App &a, const char *method, const Json &args, const std::string &done)
{
    ask(a, method, args, [&a, done](const Json &) { finishWith(a, true, done); });
}

bool confirmed(App &a, const char *what)
{
    if (a.o.flag("yes"))
        return true;
    a.fail(Failed, std::string(what) + " Run it again with --yes to go ahead; nothing was sent.");
    return false;
}

// "on" / "off" of a positional, or the usage error.
bool switchArg(ExtCtx &c, size_t i, bool *on)
{
    if (i < c.pos.size() && parseSwitch(c.pos[i], on))
        return true;
    c.a.fail(Usage, "needs on or off");
    return false;
}

// A value of a word list, by its wire name or its text.
bool wordArg(App &a, const words::Words &list, const std::string &given, std::string *out)
{
    std::string all;
    for (const auto &w : list) {
        if (base::toLowerAscii(given) == base::toLowerAscii(w.value) || base::toLowerAscii(given) == base::toLowerAscii(w.text)) {
            *out = w.value;
            return true;
        }
        all += (all.empty() ? "" : ", ") + std::string(w.value) + " (" + w.text + ")";
    }
    a.fail(Usage, "takes " + all);
    return false;
}

bool numberArg(App &a, const std::string &given, double *out)
{
    const auto d = base::parseDouble(given);
    if (d)
        *out = *d;
    else
        a.fail(Usage, "'" + given + "' is not a number");
    return bool(d);
}

void table(App &a, const std::vector<std::string> &head, const std::vector<std::vector<std::string>> &rows)
{
    std::vector<int> w;
    for (size_t c = 0; c < head.size(); ++c) {
        int n = displayWidth(head[c]);
        for (const auto &r : rows)
            n = std::max(n, std::min(48, displayWidth(r[c])));
        w.push_back(n);
    }
    auto line = [&w](const std::vector<std::string> &r) {
        std::string s;
        for (size_t c = 0; c < r.size(); ++c)
            s += c + 1 < r.size() ? fitCols(r[c], w[c]) + "  " : r[c];
        return s;
    };
    a.out(a.dim(line(head)));
    for (const auto &r : rows)
        a.out(line(r));
}

// ---- account and server --------------------------------------------------------------------------
std::string connectionWord(App &a)
{
    const std::string s = jstr(arc(a, "connection"), "state");
    if (jbool(arc(a, "offline"), "forced"))
        return "Offline mode is on";
    return s == "connected" ? "Connected" : s == "connecting" ? "Connecting…" : s == "unreachable" ? "Can't be reached, trying again"
           : s == "error" ? "Error" : "Not connected";
}

std::string coreName(App &a)
{
    if (!a.store.propStr("coreName").empty())
        return a.store.propStr("coreName");
    for (const Json &c : arc(a, "cores"))
        if (jstr(c, "coreId") == a.store.propStr("coreId"))
            return jstr(c, "name");
    return {};
}

void accountShow(ExtCtx &c)
{
    App &a = c.a;
    const Json &se = arc(a, "session"), &k = arc(a, "constants"), &conn = arc(a, "connection");
    if (a.o.json) {
        a.printJson(Json{{"session", se}, {"constants", k}, {"connection", conn}, {"coreId", a.store.propStr("coreId")}, {"coreName", coreName(a)},
                         {"offline", arc(a, "offline")}, {"sync", arc(a, "sync")}});
        a.done(Ok);
        return;
    }
    const std::string st = jstr(se, "state");
    if (st == "loggedIn") {
        a.out("Account  " + sanitize(jstr(se, "email")));
        a.out("Server   " + (coreName(a).empty() ? std::string("none chosen (core list, core choose ID)") : sanitize(coreName(a))) + a.dim("  " + connectionWord(a)));
        if (!jstr(conn, "error").empty())
            a.out(a.dim("         " + sanitize(jstr(conn, "error"))));
        for (const Json &p : a.store.prop("profiles"))
            if (jstr(p, "id") == a.store.propStr("profileId"))
                a.out("Profile  " + sanitize(jstr(p, "name")));
        a.done(Ok);
        return;
    }
    a.out(st == "awaitingBrowser" ? "Waiting for you to sign in in the browser." : st == "loggingIn" ? "Signing in…" : "Not signed in. Sign in with: loom --arc account login");
    if (st == "awaitingBrowser" && !jstr(arc(a, "loginUrl")).empty())
        a.out(jstr(arc(a, "loginUrl")));
    if (!jstr(se, "error").empty())
        a.out(sanitize(jstr(se, "error")));
    const std::string keys = jstr(k, "state");
    if (!jbool(se, "canLogin")) {
        if (keys == "error")
            a.out("Couldn't get the Roon ARC app's keys: " + sanitize(jstr(k, "error")) + ".");
        else if (keys == "cancelled")
            a.out("The download of the Roon ARC app's keys was cancelled. Start it again with: loom --arc account keys fetch");
        else if (keys == "downloading")
            a.out("Downloading the Roon ARC app's keys: " + words::bytes(jdouble(k, "received")) + " of " + words::bytes(jdouble(k, "total")) + ".");
    }
    a.done(Ok);
}

constexpr int kLoginMs = 10 * 60 * 1000;   // a person signs in in a browser

void accountLogin(ExtCtx &c)
{
    App &a = c.a;
    if (jstr(arc(a, "session"), "state") == "loggedIn") {
        finishWith(a, true, "Already signed in as " + jstr(arc(a, "session"), "email") + ".");
        return;
    }
    auto ready = [&a] {
        const std::string k = jstr(arc(a, "constants"), "state");
        return jbool(arc(a, "session"), "canLogin") || k == "error" || k == "cancelled" || jstr(arc(a, "constants"), "source") == "config";
    };
    if (!ready())
        std::fputs("Downloading the Roon ARC app's keys…\n", stderr);
    waitPropNow(a, "", ready, kLoginMs, [&a](bool ok) {
        if (!ok || !jbool(arc(a, "session"), "canLogin")) {
            const std::string why = jstr(arc(a, "constants"), "error").empty() ? jstr(arc(a, "session"), "constantsError") : jstr(arc(a, "constants"), "error");
            finishWith(a, false, "Couldn't get the Roon ARC app's keys" + (why.empty() ? std::string(".") : ": " + why + "."));
            return;
        }
        ask(a, "login", Json::object(), [&a](const Json &r) {
            std::fprintf(stderr, "%s\n%s\n", jbool(r, "opensBrowser") ? "Finish signing in in your browser. If it didn't open, open this address:" : "Open this address in a browser and sign in:",
                         jstr(r, "url").c_str());
            waitProp(a, "arc:session", [&a] {
                const Json &s = arc(a, "session");
                return jstr(s, "state") == "loggedIn" || (jstr(s, "state") == "loggedOut" && !jstr(s, "error").empty());
            }, kLoginMs, [&a](bool ok) {
                const Json &s = arc(a, "session");
                const bool in = ok && jstr(s, "state") == "loggedIn";
                finishWith(a, in, in ? "Signed in as " + jstr(s, "email") + "." : ok ? jstr(s, "error") : "Nobody signed in for ten minutes.");
            });
        });
    });
}

void accountLogout(ExtCtx &c)
{
    if (confirmed(c.a, "Loom ARC forgets your Roon account on this device."))
        send(c.a, "logout", Json::object(), "Signed out.");
}

void accountKeys(ExtCtx &c)
{
    App &a = c.a;
    if (c.pos[0] == "fetch")
        send(a, "fetchConstants", Json::object(), "Downloading. See how far it is with: loom --arc account");
    else if (c.pos[0] == "cancel")
        send(a, "cancelConstants", Json::object(), "Cancelled.");
    else if (c.pos[0] == "import" && c.pos.size() > 1) {
        const std::string p = rest(c, 1);
        send(a, "importConstants", Json{{"path", p.front() == '/' ? p : base::envString("PWD") + "/" + p}}, "Imported.");
    } else
        a.fail(Usage, "needs fetch, cancel or import FILE");
}

void accountLanguage(ExtCtx &c)
{
    App &a = c.a;
    const Json &b = arc(a, "browseSettings");
    const std::string now = jstr(b, "uiLanguage").empty() ? "en" : jstr(b, "uiLanguage");
    if (c.pos.empty()) {
        if (a.o.json) {
            a.printJson(Json{{"language", now}, {"available", jget(b, "availableUiLanguages")}});
        } else {
            for (const Json &l : jget(b, "availableUiLanguages"))
                a.out((jstr(l) == now ? "● " : "  ") + fitCols(jstr(l), 9) + words::text(words::kLanguages, jstr(l)));
        }
        a.done(Ok);
        return;
    }
    std::string l;
    if (wordArg(a, words::kLanguages, rest(c, 0), &l))
        send(a, "setBrowseSettings", Json{{"uiLanguage", l}}, "Roon's texts are now in " + words::text(words::kLanguages, l) + ".");
}

void coreReconnect(ExtCtx &c)
{
    c.a.ipc.request("reconnect", Json::object(), [&a = c.a](bool ok, const Json &v) { finishWith(a, ok, ok ? "Connecting…" : jstr(v)); });
}
void coreDisconnect(ExtCtx &c)
{
    if (confirmed(c.a, "Playback stops, and you choose a Roon Server again. Your downloads stay on this device."))
        c.a.ipc.request("disconnectCore", Json::object(), [&a = c.a](bool ok, const Json &v) { finishWith(a, ok, ok ? "Disconnected." : jstr(v)); });
}
void coreStatus(ExtCtx &c) { accountShow(c); }
void coreDiscover(ExtCtx &c) { send(c.a, "discover", Json::object(), "Looked for your Roon Servers. See them with: loom --arc core list"); }
void coreSync(ExtCtx &c) { send(c.a, "sync", Json::object(), "Your library is syncing."); }

void offlineShow(ExtCtx &c)
{
    App &a = c.a;
    const Json &o = arc(a, "offline");
    if (a.o.json)
        a.printJson(o);
    else
        a.out(jbool(o, "forced") ? "Offline mode is on. Only your downloads play." : jbool(o, "active") ? "Offline mode is off, but your Roon Server can't be reached. Only your downloads play." : "Offline mode is off.");
    a.done(Ok);
}
void offlineOn(ExtCtx &c) { send(c.a, "setOfflineMode", Json{{"on", true}}, "Offline mode is on. Only your downloads play."); }
void offlineOff(ExtCtx &c) { send(c.a, "setOfflineMode", Json{{"on", false}}, "Offline mode is off."); }

// ---- outputs -------------------------------------------------------------------------------------
void outputList(ExtCtx &c)
{
    App &a = c.a;
    const Json &o = arc(a, "outputs");
    if (a.o.json) {
        a.printJson(o);
        a.done(Ok);
        return;
    }
    const std::string sel = jstr(o, "selected");
    std::vector<std::vector<std::string>> rows;
    std::string standard;
    for (const Json &r : jget(o, "rows"))
        if (jbool(r, "isDefault"))
            standard = jstr(r, "name");
    rows.push_back({sel == "default" ? "●" : "", "System default", sanitize(standard), "default"});
    for (const Json &r : jget(o, "rows"))
        rows.push_back({jstr(r, "id") == sel ? "●" : "", sanitize(jstr(r, "name")),
                        joined({truthy(r, "available", true) ? "" : "Not connected", jstr(r, "kind") == "alsa" ? "Sound card, no other app can play" : "", jbool(r, "bitPerfect") ? "Bit-perfect" : ""}),
                        jstr(r, "id")});
    table(a, {"", "Output", "", "ID"}, rows);
    const Json &d = jget(o, "device");
    if (d.is_object())
        a.out(a.dim("Now at " + words::sampleRate(jint(d, "rate")) + ", " + std::to_string(jint(d, "bits")) + " bit, " + std::to_string(jint(d, "channels")) + " channels."));
    a.done(Ok);
}

// An output by id, or by (a unique prefix of) its name; null with the command ended.
const Json *findArcOutput(App &a, const std::string &name)
{
    const Json *exact = nullptr, *prefix = nullptr;
    int n = 0;
    const std::string l = base::toLowerAscii(name);
    for (const Json &r : jget(arc(a, "outputs"), "rows")) {
        const std::string rn = base::toLowerAscii(jstr(r, "name"));
        if (jstr(r, "id") == name || (rn == l && !exact))
            exact = &r;
        else if (rn.starts_with(l)) {
            prefix = &r;
            ++n;
        }
    }
    if (exact || n == 1)
        return exact ? exact : prefix;
    a.fail(Failed, n ? "'" + name + "' matches more than one output" : "no output called '" + name + "'");
    return nullptr;
}

void outputUse(ExtCtx &c)
{
    App &a = c.a;
    const std::string name = rest(c, 0);
    if (name == "default") {
        send(a, "setOutput", Json{{"id", "default"}}, "Playing on the system's default output.");
        return;
    }
    if (const Json *r = findArcOutput(a, name))
        send(a, "setOutput", Json{{"id", jstr(*r, "id")}}, "Playing on " + jstr(*r, "name") + ".");
}

void outputBitPerfect(ExtCtx &c)
{
    App &a = c.a;
    bool on = false;
    if (!switchArg(c, 0, &on))
        return;
    const Json *r = findArcOutput(a, c.pos.size() > 1 ? rest(c, 1) : jstr(arc(a, "outputs"), "id"));
    if (!r)
        return;
    send(a, "setOutputOptions", Json{{"id", jstr(*r, "id")}, {"bitPerfect", on}},
         !on ? "Bit-perfect is off for " + jstr(*r, "name") + "."
         : jstr(*r, "kind") == "alsa" ? "Tracks go to " + jstr(*r, "name") + " unchanged. MUSE and volume leveling are skipped."
                                      : "Tracks go to " + jstr(*r, "name") + " unchanged at 100 % volume, so turn your amplifier down first. MUSE and volume leveling are skipped, and other apps can't use it while music plays.");
}

// ---- streaming -----------------------------------------------------------------------------------
void streamingShow(ExtCtx &c)
{
    App &a = c.a;
    const Json &p = arc(a, "player");
    if (a.o.json) {
        Json j;
        for (const char *k : {"quality", "qualityAuto", "wifiQuality", "cellularQuality", "volumeLeveling"})
            j[k] = jget(p, k);
        a.printJson(j);
    } else {
        const bool on = truthy(p, "qualityAuto", true);
        a.out("Pick the best quality   " + std::string(on ? "on" : "off") + a.dim("  now " + words::text(words::kQuality, jstr(p, "quality"))));
        a.out("Wi-Fi and cable         " + words::text(words::kQuality, jstr(p, "wifiQuality")));
        a.out("Metered connections     " + words::text(words::kQuality, jstr(p, "cellularQuality")));
        a.out("Volume leveling         " + words::text(words::kLeveling, jstr(p, "volumeLeveling")));
    }
    a.done(Ok);
}
void streamingAuto(ExtCtx &c)
{
    bool on = false;
    if (switchArg(c, 0, &on))
        send(c.a, "setStreamingQuality", Json{{"auto", on}}, on ? "Loom ARC picks the best quality." : "Your own choices are used.");
}
void streamingQuality(ExtCtx &c, const char *key, const char *where)
{
    std::string q;
    if (wordArg(c.a, words::kQuality, rest(c, 0), &q))
        send(c.a, "setStreamingQuality", Json{{key, q}}, words::text(words::kQuality, q) + where
             + (truthy(arc(c.a, "player"), "qualityAuto", true) ? " Used when `streaming auto` is off." : ""));
}
void streamingWifi(ExtCtx &c) { streamingQuality(c, "wifi", " on Wi-Fi and cable."); }
void streamingMetered(ExtCtx &c) { streamingQuality(c, "cellular", " on metered connections."); }
void streamingLeveling(ExtCtx &c)
{
    std::string m;
    if (wordArg(c.a, words::kLeveling, rest(c, 0), &m))
        send(c.a, "setReplayGain", Json{{"mode", m}}, "Volume leveling: " + words::text(words::kLeveling, m) + ".");
}

// ---- Continue Listening --------------------------------------------------------------------------
void withOffer(App &a, std::function<void(const Json &)> then)
{
    ask(a, "continueListening", Json::object(), [&a, then](const Json &) {
        waitPropNow(a, "arc:continueListening", [&a] { return arc(a, "continueListening").is_object(); }, 500, [&a, then](bool ok) {
            if (ok)
                then(arc(a, "continueListening"));
            else if (a.o.json) {
                a.printJson(nullptr);
                a.done(Ok);
            } else
                finishWith(a, false, "There's nothing to continue.");
        });
    });
}
void continueShow(ExtCtx &c)
{
    withOffer(c.a, [&a = c.a](const Json &o) {
        if (a.o.json) {
            a.printJson(o);
        } else {
            a.out(a.bold(sanitize(jstr(o, "title"))));
            if (!jstr(o, "subtitle").empty())
                a.out(sanitize(jstr(o, "subtitle")));
            const int n = std::max(0, int(jget(o, "trackIds").size()) - jint(o, "index"));
            a.out(a.dim(joined({std::to_string(n) + (n == 1 ? " track left" : " tracks left"), jstr(o, "zoneName").empty() ? "" : "from " + sanitize(jstr(o, "zoneName"))})));
        }
        a.done(Ok);
    });
}
void continuePlay(ExtCtx &c)
{
    withOffer(c.a, [&a = c.a](const Json &o) { send(a, "continueFrom", Json::object(), "Playing " + jstr(o, "title") + "."); });
}
void continueDismiss(ExtCtx &c)
{
    withOffer(c.a, [&a = c.a](const Json &) { send(a, "dismissContinueListening", Json::object(), "Dismissed."); });
}

// ---- downloads -----------------------------------------------------------------------------------
std::string stateText(const Json &r)
{
    const std::string s = jstr(r, "status");
    if (s == "completed")
        return joined({jstr(r, "format").empty() ? words::text(words::kQuality, jstr(r, "quality")) : jstr(r, "format"), words::bytes(jdouble(r, "sizeBytes"))});
    if (s == "inProgress")
        return std::to_string(std::lround(jdouble(r, "progress") * 100)) + " %";
    if (s == "waitingToConvert")
        return "Converting to " + words::text(words::kQuality, jstr(r, "quality"));
    if (s == "failed")
        return jstr(r, "error").empty() ? "Failed" : jstr(r, "error");
    return s == "paused" ? "Paused" : "Queued";
}

void downloadList(ExtCtx &c)
{
    App &a = c.a;
    const std::string what = c.pos.empty() ? "all" : c.pos[0];
    if (what != "all" && what != "mine" && what != "smart" && what != "queue") {
        a.fail(Usage, "takes mine, smart or queue");
        return;
    }
    client2::Model *m = a.store.model("arc:downloads");
    auto print = [&a, m, what](bool) {
        Json out = Json::array();
        for (int i = 0; i < m->count(); ++i) {
            const Json &r = m->row(i);
            const bool done = jstr(r, "status") == "completed";
            if (r.is_object() && !r.empty() && (what == "all" || (what == "queue" ? !done : done && (jstr(r, "mode") == "smart") == (what == "smart"))))
                out.push_back(r);
        }
        if (a.o.json) {
            a.printJson(out);
            a.done(Ok);
            return;
        }
        std::vector<std::vector<std::string>> rows;
        for (const Json &r : out)
            rows.push_back({jstr(r, "objectType"), sanitize(jstr(r, "title")), sanitize(jstr(r, "subtitle")), jstr(r, "mode") == "smart" ? "Smart" : "", sanitize(stateText(r)), jstr(r, "objectId")});
        if (rows.empty())
            a.out(a.dim(what == "queue" ? "Nothing in the queue." : what == "smart" ? "No Smart Downloads yet." : "You haven't downloaded anything yet."));
        else
            table(a, {"Kind", "Title", "By", "", "State", "ID"}, rows);
        const Json &d = arc(a, "downloads"), &s = jget(d, "storage");
        const std::string st = jstr(d, "state");
        const char *note = st == "paused" ? "Downloads are paused." : st == "outOfStorage" ? "Downloads stopped: there isn't enough free space."
                           : st == "noConnectivity" ? "You're offline. The queue goes on when your Roon Server is reachable again." : st == "noWifiConnectivity" ? "Waiting for Wi-Fi." : "";
        if (*note && jint(jget(d, "counts"), "queued") > 0)
            a.out(note);
        a.out(a.dim(words::bytes(jdouble(s, "roonBytes")) + " of downloads, " + words::bytes(jdouble(s, "freeBytes")) + " free."));
        a.done(Ok);
    };
    const auto all = [m] { return m->known && !m->loading && m->loadedCount() >= m->total; };
    if (all()) {
        print(true);
        return;
    }
    auto done = std::make_shared<bool>(false);
    a.store.modelChanged.connect([&a, m, all, print, done](const std::string &id, const client2::ModelChange &ch) {
        if (id != "arc:downloads" || *done)
            return;
        if (all()) {
            *done = true;
            a.disarmTimeout();
            print(true);
        } else if (ch.reset) {
            a.store.ensureRows(id, 0, m->total);
        }
    });
    a.armTimeout(a.o.timeoutMs, "the list of downloads");
    a.store.ensureRows("arc:downloads", 0, m->total);
}

bool downloadTarget(ExtCtx &c, Json *out)
{
    if (c.pos[0] != "album" && c.pos[0] != "playlist") {
        c.a.fail(Usage, "takes album ID or playlist ID");
        return false;
    }
    *out = Json{{"objectType", c.pos[0]}, {"objectId", c.pos[1]}};
    return true;
}

void downloadAdd(ExtCtx &c)
{
    App &a = c.a;
    Json t;
    if (!downloadTarget(c, &t))
        return;
    t["force"] = a.o.flag("yes");
    ask(a, "download", t, [&a](const Json &r) {
        if (jstr(r, "needsConfirmation").empty()) {
            finishWith(a, true, "Added to your downloads.");
            return;
        }
        const double b = jdouble(r, "estimatedBytes");
        finishWith(a, false, "This connection is metered, and the download " + (b > 0 ? "uses about " + words::bytes(b) + " of your data." : std::string("counts against your data."))
                             + " Run it again with --yes to download anyway.");
    });
}
void downloadRemove(ExtCtx &c)
{
    Json t;
    if (downloadTarget(c, &t))
        send(c.a, "removeDownload", t, "Removed from your downloads.");
}
void downloadPause(ExtCtx &c) { send(c.a, "setDownloadsPaused", Json{{"on", true}}, "Downloads are paused."); }
void downloadResume(ExtCtx &c) { send(c.a, "setDownloadsPaused", Json{{"on", false}}, "Downloads go on."); }
void downloadRetry(ExtCtx &c) { send(c.a, "retryFailedDownloads", Json::object(), "Trying the failed downloads again."); }
void downloadClear(ExtCtx &c)
{
    App &a = c.a;
    if (c.pos[0] == "failed")
        send(a, "removeFailedDownloads", Json::object(), "Removed the failed downloads.");
    else if (c.pos[0] == "queued") {
        if (confirmed(a, "Everything waiting to download is taken off the queue."))
            send(a, "removeQueuedDownloads", Json::object(), "The queue is empty.");
    } else if (c.pos[0] == "all") {
        if (confirmed(a, "Everything you downloaded is deleted from this device, Smart Downloads too."))
            send(a, "removeAllDownloads", Json::object(), "Removed all downloads.");
    } else
        a.fail(Usage, "takes failed, queued or all");
}
void downloadQuality(ExtCtx &c)
{
    App &a = c.a;
    if (c.pos.empty()) {
        const std::string q = jstr(arc(a, "downloads"), "quality");
        if (a.o.json)
            a.printJson(q);
        else
            a.out(words::text(words::kQuality, q));
        a.done(Ok);
        return;
    }
    std::string q;
    if (wordArg(a, words::kQuality, rest(c, 0), &q) && (q == jstr(arc(a, "downloads"), "quality") || confirmed(a, "Everything you downloaded is downloaded again in the new quality.")))
        send(a, "setDownloadSettings", Json{{"quality", q}}, "Download quality: " + words::text(words::kQuality, q) + ".");
}
void downloadMetered(ExtCtx &c)
{
    bool on = false;
    if (switchArg(c, 0, &on))
        send(c.a, "setDownloadSettings", Json{{"wifiOnly", !on}}, on ? "Downloads run on metered connections too." : "Downloads wait for a connection that isn't metered.");
}
void downloadSmart(ExtCtx &c)
{
    App &a = c.a;
    const Json &s = jget(arc(a, "downloads"), "smart");
    if (c.pos.empty()) {
        if (a.o.json) {
            a.printJson(s);
        } else {
            a.out("Smart Downloads: " + std::string(jbool(s, "enabled") ? "on" : "off") + ", up to " + words::bytes(jdouble(s, "maxTotalContentSize")) + ", "
                  + words::bytes(jdouble(s, "usedBytes")) + " used.");
            a.out(a.dim("Between " + words::bytes(jdouble(s, "minBytes")) + " and " + words::bytes(jdouble(s, "maxBytes")) + " fit on this device."));
        }
        a.done(Ok);
        return;
    }
    bool on = false;
    if (parseSwitch(c.pos[0], &on) && c.pos[0].size() > 1) {   // "1" is a size
        if (on || confirmed(a, "Turning Smart Downloads off deletes what they downloaded."))
            send(a, "setSmartDownloads", Json{{"enabled", on}}, on ? "Smart Downloads are on." : "Smart Downloads are off.");
        return;
    }
    double gb = 0;
    if (!numberArg(a, c.pos[0], &gb))
        return;
    const double lo = jdouble(s, "minBytes"), hi = jdouble(s, "maxBytes"), bytes = gb * 1e9;
    if (bytes > hi || gb <= 0) {
        a.fail(Failed, "takes " + words::bytes(lo) + " to " + words::bytes(hi) + " here");
        return;
    }
    send(a, "setSmartDownloads", Json{{"maxTotalContentSize", std::max(lo, bytes)}}, "Smart Downloads use up to " + words::bytes(std::max(lo, bytes)) + ".");
}

// ---- MUSE ----------------------------------------------------------------------------------------
const Json &muse(App &a, const char *block = nullptr)
{
    const Json &s = jget(arc(a, "muse"), "settings");
    return block ? jget(s, block) : s;
}

std::string blockSummary(App &a, const words::Block &b)
{
    const Json &s = muse(a, b.key);
    const std::string id = b.id;
    if (id == "eq") {
        int n = 0;
        for (const Json &x : jget(s, "bands"))
            n += truthy(x, "is_enabled", true);
        return std::to_string(n) + (n == 1 ? " band" : " bands") + ", " + words::db(jdouble(s, "gain_db"));
    }
    if (id == "hpeq")
        return jget(s, "equalizer").is_object() ? joined({jstr(jget(jget(s, "vendor"), "data"), "name"), jstr(jget(jget(s, "product"), "data"), "name")}, " ") : "No headphones chosen";
    if (id == "crossfeed")
        return std::to_string(std::lround(jdouble(s, "frequency"))) + " Hz, " + words::db(jdouble(s, "feed_level_db"));
    if (id == "leveling")
        return words::text(words::kLeveling, jstr(s, "mode")) + ", " + base::formatDouble(jdouble(s, "target_level_db")) + " LUFS";
    if (id == "balance") {
        const Json &g = jget(s, "channel_gain_db");
        auto at = [&g](size_t i) { return g.is_array() && i < g.size() && g[i].is_number() ? g[i].get<double>() : 0.0; };
        return "Left " + words::db(at(0)) + ", right " + words::db(at(1)) + (jbool(s, "mono_mode") ? ", mono" : "");
    }
    if (id == "src")
        return words::text(words::kSrcModes, jstr(s, "mode")) + (jstr(s, "mode") == "fixed_rate" ? ", " + words::sampleRate(jint(s, "sample_rate")) : "");
    if (id == "dsd")
        return words::text(words::kDsdFilters, jstr(s, "dsd_to_pcm_filter")) + ", " + words::db(jdouble(s, "dsd_to_pcm_gain_db"));
    return words::text(words::kHeadroom, jstr(s, "mode")) + (jstr(s, "mode") == "manual" ? ", " + words::db(jdouble(s, "manual_gain_db")) : "");
}

void museShow(ExtCtx &c)
{
    App &a = c.a;
    const Json &m = arc(a, "muse");
    if (a.o.json) {
        a.printJson(m);
        a.done(Ok);
        return;
    }
    a.out(a.bold("MUSE") + a.dim("  " + sanitize(jstr(jget(m, "output"), "name"))));
    a.out("Preset  " + sanitize(jstr(jget(m, "preset"), "name")));
    for (const auto &b : words::kBlocks) {
        const bool on = jbool(muse(a, b.key), "is_enabled");
        const std::string line = fitCols(b.title, 24) + sanitize(blockSummary(a, b)) + a.dim("  " + std::string(b.id));
        a.out((b.switchable ? (on ? "  ● " : "  ○ ") : "    ") + (on || !b.switchable ? line : a.dim(line)));
    }
    const std::string out = jstr(arc(a, "outputs"), "id");
    for (const Json &r : jget(arc(a, "outputs"), "rows"))
        if (jstr(r, "id") == out && jbool(r, "bitPerfect"))
            a.out("This output is bit-perfect, so MUSE is skipped.");
    a.done(Ok);
}

const words::Block *blockArg(App &a, const std::string &id)
{
    std::string all;
    for (const auto &b : words::kBlocks) {
        if (id == b.id || id == b.key)
            return &b;
        all += (all.empty() ? "" : ", ") + std::string(b.id);
    }
    a.fail(Usage, "no part of MUSE called '" + id + "' (" + all + ")");
    return nullptr;
}
void setBlock(App &a, const std::string &key, const Json &v, const std::string &done) { send(a, "setDspSettings", Json{{"settings", Json{{key, v}}}}, done); }

void museSwitch(ExtCtx &c, bool on)
{
    const words::Block *b = blockArg(c.a, c.pos[0]);
    if (b && !b->switchable)
        c.a.fail(Usage, std::string(b->title) + " has a mode, not a switch: muse set " + b->id + " mode VALUE");
    else if (b)
        setBlock(c.a, b->key, Json{{"is_enabled", on}}, std::string(b->title) + (on ? " is on." : " is off."));
}
void museOn(ExtCtx &c) { museSwitch(c, true); }
void museOff(ExtCtx &c) { museSwitch(c, false); }

void museSettings(ExtCtx &c)
{
    App &a = c.a;
    const words::Block *one = c.pos.empty() ? nullptr : blockArg(a, c.pos[0]);
    if (!c.pos.empty() && !one)
        return;
    if (a.o.json) {
        a.printJson(one ? muse(a, one->key) : muse(a));
        a.done(Ok);
        return;
    }
    for (const auto &b : words::kBlocks)
        if (!one || one == &b)
            for (const auto &[k, v] : muse(a, b.key).items())
                if (!v.is_object() && k != "bands" && k != "repositoryUrl" && !v.is_null())
                    a.out(fitCols(b.id, 11) + fitCols(k, 22) + (v.is_string() ? sanitize(jstr(v)) : base::dumpJson(v)));
    a.done(Ok);
}

void museSet(ExtCtx &c)
{
    App &a = c.a;
    const words::Block *b = blockArg(a, c.pos[0]);
    if (!b)
        return;
    const std::string key = c.pos[1];
    if (!muse(a, b->key).contains(key)) {
        a.fail(Usage, std::string(b->title) + " has no setting '" + key + "' (muse settings " + b->id + ")");
        return;
    }
    const std::string text = rest(c, 2);
    bool on = false;
    const Json &now = jget(muse(a, b->key), key);
    const Json v = now.is_boolean() && parseSwitch(text, &on) ? Json(on) : parseLoose(text);
    ask(a, "setDspSettings", Json{{"settings", Json{{b->key, Json{{key, v}}}}}}, [&a, b, key](const Json &r) {
        const Json &got = jget(jget(r, b->key), key);   // arcd keeps numbers inside ARC's bounds
        finishWith(a, true, key + ": " + (got.is_string() ? jstr(got) : base::dumpJson(got)));
    });
}

void museEq(ExtCtx &c)
{
    App &a = c.a;
    const Json &eq = muse(a, "parametric_eq");
    if (a.o.json) {
        a.printJson(eq);
        a.done(Ok);
        return;
    }
    a.out(a.bold("Equalizer") + "  " + (jbool(eq, "is_enabled") ? "on" : "off") + ", gain " + words::db(jdouble(eq, "gain_db")));
    std::vector<std::vector<std::string>> rows;
    int n = 0;
    for (const Json &b : jget(eq, "bands")) {
        const std::string t = jstr(b, "type");
        const bool pass = t == "low_pass" || t == "high_pass";
        rows.push_back({std::to_string(++n), truthy(b, "is_enabled", true) ? "on" : "off", words::text(words::kBandTypes, t), std::to_string(jint(b, "frequency")) + " Hz",
                        pass ? "" : words::db(jdouble(b, "gain_db")), pass ? std::to_string(jint(b, "slope")) + " dB/oct" : "Q " + base::formatDouble(jdouble(b, "q"))});
    }
    table(a, {"#", "", "Type", "Frequency", "Gain", ""}, rows);
    a.done(Ok);
}

// "type=low_shelf freq=100 gain=3 q=0.7 slope=12 on" onto a band.
bool bandArgs(ExtCtx &c, size_t from, Json *band)
{
    for (size_t i = from; i < c.pos.size(); ++i) {
        const std::string &p = c.pos[i];
        bool on = false;
        if (parseSwitch(p, &on) && p.size() > 1) {
            (*band)["is_enabled"] = on;
            continue;
        }
        const size_t eq = p.find('=');
        const std::string k = p.substr(0, eq), v = eq == std::string::npos ? "" : p.substr(eq + 1);
        double d = 0;
        if (k == "type") {
            std::string t;
            if (!wordArg(c.a, words::kBandTypes, v, &t))
                return false;
            (*band)["type"] = t;
        } else if (k == "freq" || k == "gain" || k == "q" || k == "slope") {
            if (!numberArg(c.a, v, &d))
                return false;
            if (k == "freq" || k == "slope")
                (*band)[k == "freq" ? "frequency" : "slope"] = std::lround(d);
            else
                (*band)[k == "gain" ? "gain_db" : "q"] = d;
        } else {
            c.a.fail(Usage, "takes type=, freq=, gain=, q=, slope=, on or off, not '" + p + "'");
            return false;
        }
    }
    return true;
}
Json bandsOf(App &a) { return jget(muse(a, "parametric_eq"), "bands").is_array() ? jget(muse(a, "parametric_eq"), "bands") : Json::array(); }
bool bandArg(App &a, const std::string &s, size_t count, size_t *out)
{
    const auto n = base::parseInt32(s);
    if (n && *n >= 1 && size_t(*n) <= count) {
        *out = size_t(*n - 1);
        return true;
    }
    a.fail(Usage, "no band " + s + " (muse eq lists them)");
    return false;
}
void museEqBand(ExtCtx &c)
{
    Json bands = bandsOf(c.a);
    size_t i = 0;
    if (bandArg(c.a, c.pos[0], bands.size(), &i) && bandArgs(c, 1, &bands[i]))
        setBlock(c.a, "parametric_eq", Json{{"bands", bands}}, "Changed band " + c.pos[0] + ".");
}
void museEqAdd(ExtCtx &c)
{
    Json bands = bandsOf(c.a), b{{"type", "peak_dip"}, {"is_enabled", true}, {"frequency", 1000}, {"gain_db", 0.0}, {"q", 1.0}, {"slope", 6}};
    if (!bandArgs(c, 0, &b))
        return;
    bands.push_back(b);
    setBlock(c.a, "parametric_eq", Json{{"bands", bands}}, "Added band " + std::to_string(bands.size()) + ".");
}
void museEqRemove(ExtCtx &c)
{
    Json bands = bandsOf(c.a);
    size_t i = 0;
    if (!bandArg(c.a, c.pos[0], bands.size(), &i))
        return;
    bands.erase(i);
    setBlock(c.a, "parametric_eq", Json{{"bands", bands}}, "Removed band " + c.pos[0] + ".");
}

// A preset by its id or (a unique prefix of) its name.
const Json *presetArg(App &a, const char *list, const char *idKey, const std::string &name)
{
    const Json *exact = nullptr, *prefix = nullptr;
    int n = 0;
    const std::string l = base::toLowerAscii(name);
    for (const Json &p : jget(arc(a, "muse"), list)) {
        const std::string pn = base::toLowerAscii(jstr(p, "name"));
        if (jstr(p, idKey) == name || pn == l)
            exact = exact ? exact : &p;
        else if (pn.starts_with(l)) {
            prefix = &p;
            ++n;
        }
    }
    if (exact || n == 1)
        return exact ? exact : prefix;
    a.fail(Failed, n ? "'" + name + "' matches more than one preset" : "no preset called '" + name + "'");
    return nullptr;
}
void presetList(App &a, const char *list, const char *idKey, const std::string &now)
{
    const Json &ps = jget(arc(a, "muse"), list);
    if (a.o.json) {
        a.printJson(ps);
    } else {
        for (const Json &p : ps)
            a.out((jstr(p, idKey) == now ? "● " : "  ") + sanitize(jstr(p, "name")) + a.dim("  " + jstr(p, idKey)));
        if (ps.empty())
            a.out(a.dim("No presets."));
    }
    a.done(Ok);
}
void musePresets(ExtCtx &c) { presetList(c.a, "presets", "dspPresetId", jstr(arc(c.a, "muse"), "presetId")); }
void museEqPresets(ExtCtx &c) { presetList(c.a, "eqPresets", "equalizerPresetId", jstr(jget(arc(c.a, "muse"), "preset"), "equalizerPreset")); }

void musePreset(ExtCtx &c)
{
    if (const Json *p = presetArg(c.a, "presets", "dspPresetId", rest(c, 0)))
        send(c.a, "selectDspPreset", Json{{"dspPresetId", jstr(*p, "dspPresetId")}}, "MUSE uses " + jstr(*p, "name") + ".");
}
void musePresetNew(ExtCtx &c) { send(c.a, "newDspPreset", Json{{"name", rest(c, 0)}, {"copyCurrent", true}}, "Made " + rest(c, 0) + " from the current settings."); }
void musePresetRename(ExtCtx &c)
{
    if (const Json *p = presetArg(c.a, "presets", "dspPresetId", c.pos[0]))
        send(c.a, "updateDspPreset", Json{{"dspPresetId", jstr(*p, "dspPresetId")}, {"name", rest(c, 1)}}, "Renamed it to " + rest(c, 1) + ".");
}
void musePresetDelete(ExtCtx &c)
{
    if (const Json *p = presetArg(c.a, "presets", "dspPresetId", rest(c, 0)); p && confirmed(c.a, "This deletes the preset."))
        send(c.a, "deleteDspPreset", Json{{"dspPresetId", jstr(*p, "dspPresetId")}}, "Deleted " + jstr(*p, "name") + ".");
}
void musePresetMove(ExtCtx &c)
{
    App &a = c.a;
    const Json *p = presetArg(a, "presets", "dspPresetId", c.pos[0]);
    if (!p)
        return;
    std::vector<std::string> ids;
    for (const Json &x : jget(arc(a, "muse"), "presets"))
        if (&x != p)
            ids.push_back(jstr(x, "dspPresetId"));
    size_t i = 0;
    if (!bandArg(a, c.pos[1], ids.size() + 1, &i))
        return;
    ids.insert(ids.begin() + long(i), jstr(*p, "dspPresetId"));
    send(a, "reorderDspPresets", Json{{"ids", ids}}, "Moved " + jstr(*p, "name") + ".");
}
void museEqLoad(ExtCtx &c)
{
    if (const Json *p = presetArg(c.a, "eqPresets", "equalizerPresetId", rest(c, 0)))
        send(c.a, "applyEqPreset", Json{{"equalizerPresetId", jstr(*p, "equalizerPresetId")}}, "The equalizer uses " + jstr(*p, "name") + ".");
}
void museEqSave(ExtCtx &c) { send(c.a, "saveEqPreset", Json{{"name", rest(c, 0)}}, "Saved the equalizer as " + rest(c, 0) + "."); }
void museEqDelete(ExtCtx &c)
{
    if (const Json *p = presetArg(c.a, "eqPresets", "equalizerPresetId", rest(c, 0)); p && confirmed(c.a, "This deletes the EQ preset."))
        send(c.a, "deleteEqPreset", Json{{"equalizerPresetId", jstr(*p, "equalizerPresetId")}}, "Deleted " + jstr(*p, "name") + ".");
}

// The Roon Open Headphone Database.
void opra(App &a, const Json &args)
{
    ask(a, "opra", args, [&a](const Json &r) {
        if (a.o.json) {
            a.printJson(r);
            a.done(Ok);
            return;
        }
        std::vector<std::vector<std::string>> rows;
        for (const auto &[list, kind] : {std::pair{"vendors", "Maker"}, std::pair{"products", "Headphones"}, std::pair{"eqs", "EQ"}})
            for (const Json &x : jget(r, list)) {
                std::string id = jstr(x, "id");
                for (const char *k : {"vendorId", "productId", "eqId"})
                    if (id.empty())
                        id = jstr(x, k);
                rows.push_back({kind, sanitize(joined({jstr(x, "name").empty() ? jstr(x, "author") : jstr(x, "name"), jstr(x, "details")})), id});
            }
        if (rows.empty())
            a.out(a.dim("Nothing found."));
        else
            table(a, {"Kind", "Name", "ID"}, rows);
        a.done(Ok);
    });
}
void headphoneVendors(ExtCtx &c) { opra(c.a, Json{{"op", "vendors"}}); }
void headphoneSearch(ExtCtx &c) { opra(c.a, Json{{"op", "search"}, {"q", rest(c, 0)}}); }
void headphoneProducts(ExtCtx &c) { opra(c.a, Json{{"op", "products"}, {"vendorId", c.pos[0]}}); }
void headphoneEqs(ExtCtx &c) { opra(c.a, Json{{"op", "eqs"}, {"productId", c.pos[0]}}); }
void headphoneUse(ExtCtx &c) { send(c.a, "selectHeadphoneEq", Json{{"eqId", c.pos[0]}}, "Headphone EQ is on."); }
void headphoneClear(ExtCtx &c) { send(c.a, "clearHeadphoneEq", Json::object(), "Headphone EQ is empty."); }

void museDevice(ExtCtx &c)
{
    App &a = c.a;
    const Json &d = jget(arc(a, "muse"), "device");
    if (c.pos.empty()) {
        if (a.o.json) {
            a.printJson(d);
        } else {
            a.out("Highest sample rate  " + words::sampleRate(jint(d, "max_pcm_sample_rate")));
            a.out("DSD                  " + words::text(words::kDsdStrategy, jstr(d, "dsd_playback_strategy")));
        }
        a.done(Ok);
        return;
    }
    if (c.pos[0] == "max-rate" && c.pos.size() > 1) {
        double hz = 0;
        if (numberArg(a, c.pos[1], &hz))
            send(a, "setDeviceSettings", Json{{"max_pcm_sample_rate", std::lround(hz < 1000 ? hz * 1000 : hz)}}, "Changed the highest sample rate.");
        return;
    }
    if (c.pos[0] == "dsd" && c.pos.size() > 1) {
        const std::string v = c.pos[1] == "pcm" ? "convert_to_pcm" : c.pos[1];
        std::string kind;
        for (const Json &r : jget(arc(a, "outputs"), "rows"))
            if (jstr(r, "id") == jstr(arc(a, "outputs"), "id"))
                kind = jstr(r, "kind");
        if (v == "dop" && kind != "alsa")
            a.fail(Failed, "DoP needs a sound card as the output (output list)");
        else if (v == "dop" || v == "convert_to_pcm")
            send(a, "setDeviceSettings", Json{{"dsd_playback_strategy", v}}, v == "dop" ? "DSD goes out over PCM (DoP). Turn it off if your DAC plays noise." : "DSD is converted to PCM.");
        else
            a.fail(Usage, "takes pcm or dop");
        return;
    }
    a.fail(Usage, "takes max-rate HZ or dsd pcm|dop");
}
void museSync(ExtCtx &c) { send(c.a, "museSync", Json::object(), "Your presets are synced."); }

} // namespace

const std::vector<ExtVerb> &arcVerbs()
{
    static const std::vector<ExtVerb> all = {
        {"account", "show", "", "Who is signed in, the Roon Server and the profile.", "", 0, accountShow},
        {"account", "login", "", "Sign in to your Roon account in a browser.", "", 0, accountLogin},
        {"account", "logout", "", "Sign out: Loom ARC forgets the account on this device (needs --yes).", "", 0, accountLogout},
        {"account", "keys", "fetch|cancel|import FILE", "The Roon ARC app's keys: download them again, stop that, or use a file you have.", "", 1, accountKeys},
        {"account", "language", "[LANGUAGE]", "The language of the texts your Roon Server sends.", "", 0, accountLanguage},
        {"core", "status", "", "The Roon Server and how the connection is.", "", 0, coreStatus},
        {"core", "reconnect", "", "Try to reach the Roon Server now.", "", 0, coreReconnect},
        {"core", "disconnect", "", "Let go of this Roon Server to choose another (needs --yes).", "", 0, coreDisconnect},
        {"core", "discover", "", "Look for the Roon Servers of your account again.", "", 0, coreDiscover},
        {"core", "sync", "", "Get your library's changes now.", "", 0, coreSync},
        {"offline", "show", "", "Whether offline mode is on.", "", 0, offlineShow},
        {"offline", "on", "", "Only downloads play, and nothing is sent to your Roon Server.", "", 0, offlineOn},
        {"offline", "off", "", "Use the Roon Server again.", "", 0, offlineOff},
        {"output", "list", "", "This machine's outputs: PipeWire's and the sound cards themselves.", "", 0, outputList},
        {"output", "use", "NAME|ID|default", "Play on this output.", "", 1, outputUse},
        {"output", "bit-perfect", "on|off [NAME|ID]", "Send tracks out unchanged on an output (default: the one in use).", "", 1, outputBitPerfect},
        {"streaming", "show", "", "The streaming quality and volume leveling.", "", 0, streamingShow},
        {"streaming", "auto", "on|off", "Pick the best quality for the connection.", "", 1, streamingAuto},
        {"streaming", "wifi", "original|cd|lossyHigh|lossy", "The quality on Wi-Fi and cable, when auto is off.", "", 1, streamingWifi},
        {"streaming", "metered", "original|cd|lossyHigh|lossy", "The quality on metered connections, when auto is off.", "", 1, streamingMetered},
        {"streaming", "leveling", "off|auto|track|album", "Volume leveling.", "", 1, streamingLeveling},
        {"continue", "show", "", "What another zone or device was playing.", "", 0, continueShow},
        {"continue", "play", "", "Go on with it here.", "", 0, continuePlay},
        {"continue", "dismiss", "", "Take the offer away.", "", 0, continueDismiss},
        {"download", "list", "[mine|smart|queue]", "Your downloads, Smart Downloads and the queue.", "", 0, downloadList},
        {"download", "add", "album|playlist ID", "Download an album or a playlist (ID from `search`, `library` or `playlist list`).", "", 2, downloadAdd},
        {"download", "remove", "album|playlist ID", "Take one off this device or off the queue.", "", 2, downloadRemove},
        {"download", "pause", "", "Pause the queue.", "", 0, downloadPause},
        {"download", "resume", "", "Go on with the queue.", "", 0, downloadResume},
        {"download", "retry", "", "Try the failed ones again.", "", 0, downloadRetry},
        {"download", "clear", "failed|queued|all", "Remove the failed ones, the queue or everything (queued and all need --yes).", "", 1, downloadClear},
        {"download", "quality", "[original|cd|lossyHigh|lossy]", "The quality of downloads; a new one downloads everything again (needs --yes).", "", 0, downloadQuality},
        {"download", "metered", "on|off", "Download on metered connections too.", "", 1, downloadMetered},
        {"download", "smart", "[on|off|GIGABYTES]", "Smart Downloads: on, off (needs --yes), or how much space they may use.", "", 0, downloadSmart},
        {"muse", "show", "", "The preset in use and what every part of MUSE does.", "", 0, museShow},
        {"muse", "on", "PART", "Switch a part on: eq, hpeq, crossfeed, leveling or balance.", "", 1, museOn},
        {"muse", "off", "PART", "Switch a part off.", "", 1, museOff},
        {"muse", "settings", "[PART]", "Every setting with its value.", "", 0, museSettings},
        {"muse", "set", "PART SETTING VALUE", "Change one, e.g. `muse set crossfeed feed_level_db 4.5`.", "", 3, museSet},
        {"muse", "eq", "", "The equalizer's bands.", "", 0, museEq},
        {"muse", "eq-band", "N [type=T] [freq=HZ] [gain=DB] [q=Q] [slope=DB] [on|off]", "Change a band.", "", 2, museEqBand},
        {"muse", "eq-add", "[type=T] [freq=HZ] [gain=DB] [q=Q] [slope=DB]", "Add a band.", "", 0, museEqAdd},
        {"muse", "eq-remove", "N", "Remove a band.", "", 1, museEqRemove},
        {"muse", "eq-presets", "", "The saved EQ presets.", "", 0, museEqPresets},
        {"muse", "eq-load", "NAME", "Use an EQ preset.", "", 1, museEqLoad},
        {"muse", "eq-save", "NAME", "Save the equalizer as an EQ preset.", "", 1, museEqSave},
        {"muse", "eq-delete", "NAME", "Delete an EQ preset (needs --yes).", "", 1, museEqDelete},
        {"muse", "headphone-vendors", "", "The makers in the Roon Open Headphone Database.", "", 0, headphoneVendors},
        {"muse", "headphone-search", "TEXT", "Search the database for your headphones.", "", 1, headphoneSearch},
        {"muse", "headphone-products", "VENDOR_ID", "The headphones of a maker.", "", 1, headphoneProducts},
        {"muse", "headphone-eqs", "PRODUCT_ID", "The curves for a pair of headphones.", "", 1, headphoneEqs},
        {"muse", "headphone-use", "EQ_ID", "Use a curve.", "", 1, headphoneUse},
        {"muse", "headphone-clear", "", "Use none.", "", 0, headphoneClear},
        {"muse", "presets", "", "The saved presets.", "", 0, musePresets},
        {"muse", "preset", "NAME", "Use a preset on this output.", "", 1, musePreset},
        {"muse", "preset-new", "NAME", "Save the current settings as a new preset.", "", 1, musePresetNew},
        {"muse", "preset-rename", "NAME NEW_NAME", "Rename a preset.", "", 2, musePresetRename},
        {"muse", "preset-move", "NAME N", "Move a preset to place N.", "", 2, musePresetMove},
        {"muse", "preset-delete", "NAME", "Delete a preset (needs --yes).", "", 1, musePresetDelete},
        {"muse", "device", "[max-rate HZ|dsd pcm|dsd dop]", "What the output can take: its highest sample rate and how DSD goes out.", "", 0, museDevice},
        {"muse", "sync", "", "Send and get presets now.", "", 0, museSync},
    };
    return all;
}

const std::vector<ExtNoun> &arcNouns()
{
    static const std::vector<ExtNoun> all = {
        {"account", "Show the Roon account, sign in and out."},
        {"core", "Show, choose or let go of the Roon Server."},
        {"offline", "Show offline mode, or switch it on or off."},
        {"output", "List this machine's outputs, choose one, make it bit-perfect."},
        {"streaming", "Show or change the streaming quality and volume leveling."},
        {"continue", "Go on with what another zone or device was playing."},
        {"download", "List, add and remove downloads, and Smart Downloads."},
        {"muse", "Show or change MUSE."},
        {"zone", "Show this machine, the one zone ARC mode has."},
        {"queue", "Show or edit the queue."},
        {"volume", "Show or change the volume."},
        {"radio", "Show Roon Radio and Live Radio, or switch Roon Radio on or off."},
        {"delete", "Take streaming albums or tracks out of your library (Roon ARC can't delete files)."},
        {"profile", "List the Roon profiles, or switch."},
        {"edit", "Rate an album."},
        {"share", "Make a share link."},
        {"play", "Resume playback, or play an album, artist, playlist or track."},
    };
    return all;
}

} // namespace loom::cli
