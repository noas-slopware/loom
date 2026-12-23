// Loom ARC (loom-tui --arc): signing in, the Roon Server, this machine's outputs, streaming quality, downloads, Smart
// Downloads and Continue Listening (docs/arcd-ipc.md has the calls). ARC's MUSE is in ArcMuse.cpp.
#include "App.h"

#include "base/ArcWords.h"
#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;
namespace words = arcwords;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
bool truthy(const Json &o, const char *key, bool def) { return jget(o, key).is_boolean() ? jbool(o, key) : def; }

std::string joined(std::initializer_list<std::string> parts, const char *sep = " · ")
{
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : sep) + p;
    return out;
}

PRow errorText(const std::string &t)
{
    PRow r = pText(t);
    r.err = true;
    return r;
}
} // namespace

const Json &App::arc(const char *name) const { return m_store.prop(std::string("arc:") + name); }

// arcd answers every call: a refusal is shown, `done` (when there is one) after a success.
void App::arcCall(const char *method, const Json &args, const std::string &done)
{
    m_ipc.request(std::string("arc:") + method, args, [this, done](bool ok, const Json &v) {
        if (!ok)
            showMessage(jstr(v).empty() ? "arcd refused that." : jstr(v));
        else if (!done.empty())
            showMessage(done, 3000);
    });
}

// --- sign-in ------------------------------------------------------------------------------------------------------------

// What stands between the user and the library: "login", "core", "profile", or nothing.
std::string App::arcSetupStep() const
{
    const Json &se = arc("session");
    if (!arcMode() || !m_ipc.ready() || jstr(se, "state").empty())
        return {};
    if (jstr(se, "state") != "loggedIn")
        return "login";
    if (m_store.propStr("coreId").empty()) {   // the props come one by one at start: no question while the saved server is on its way
        const std::string c = jstr(arc("connection"), "state");
        return c == "idle" || c == "unreachable" || c == "error" ? "core" : "";
    }
    return m_arcAskProfile && m_store.prop("profiles").size() > 1 ? "profile" : "";
}

void App::arcPropChanged(const std::string &name)
{
    if (name == "arc:session" || name == "arc:connection" || name == "coreId" || name == "profiles") {
        const bool need = !arcSetupStep().empty();
        if (need && !m_arcSetup) {
            closePanels();
            m_menu.clear();
            openArcSetup();
        } else if (!need && m_arcSetup) {
            m_arcSetup = false;
            closePanels();
        }
    }
    // What there is to continue is asked for once per server and profile.
    if (name == "arc:connection" || name == "coreId" || name == "profileId") {
        const std::string who = jstr(arc("connection"), "state") + "/" + m_store.propStr("coreId") + "/" + m_store.propStr("profileId");
        if (who != m_arcAsked) {
            m_arcAsked = who;
            if (who.starts_with("connected/"))
                m_ipc.request("arc:continueListening", Json::object(), [](bool, const Json &) {});
        }
    }
}

// A page of its own until there's a library to show: it can't be closed, and the other pages wait behind it.
void App::openArcSetup()
{
    m_arcSetup = true;
    pushPanel("Loom ARC", [this](std::vector<PRow> &rows) {
        const std::string step = arcSetupStep();
        if (step == "login")
            addArcLogin(rows);
        else if (step == "core")
            addArcCores(rows);
        else if (step == "profile") {
            rows.push_back(pHead("Who's listening today?"));
            for (const auto &p : m_store.prop("profiles")) {
                const std::string id = jstr(p, "id");
                rows.push_back(pItem(s(p, "name"), "", [this, id] {
                    m_arcAskProfile = false;
                    m_ipc.call("profile", Json{{"id", id}});
                    m_arcSetup = false;
                    popPanel();
                }));
            }
        }
    }, "Enter: choose   q: quit", nullptr, [this](const InputEvent &e, Panel &) {
        switch (e.key) {
        case KeyDown: case KeyUp: case 'j': case 'k': case 'g': case 'G': case KeyHome: case KeyEnd: case KeyPageDown: case KeyPageUp: case KeyEnter:
            return false;
        case 'q':
            m_quit = true;
            m_loop.quit(0);
            return true;
        default:
            return true;
        }
    });
}

void App::addArcLogin(std::vector<PRow> &rows)
{
    const Json &se = arc("session"), &k = arc("constants");
    const std::string state = jstr(se, "state"), keys = jstr(k, "state"), url = m_store.propStr("arc:loginUrl");
    auto login = [this] {
        m_ipc.request("arc:login", Json::object(), [this](bool ok, const Json &v) {
            if (!ok)
                showMessage(jstr(v).empty() ? "arcd refused that." : jstr(v));
        });
    };
    rows.push_back(pHead("Sign in to your Roon account"));
    if (!jbool(se, "canLogin")) {
        if (jstr(k, "source") == "config") {   // a file named in arcd.conf: only the config can fix it
            const std::string why = jstr(k, "error").empty() ? jstr(se, "constantsError") : jstr(k, "error");
            addWrapped(rows, "arcd can't sign in: " + (why.empty() ? std::string("the constants file in arcd.conf doesn't load") : why) + ".");
            rows.back().err = true;
        } else if (keys == "error" || keys == "cancelled") {
            addWrapped(rows, keys == "error" ? "Couldn't download the Roon ARC app's keys: " + jstr(k, "error") + ". Try again, or choose a constants file you have."
                                             : std::string("Download cancelled. Loom ARC needs the Roon ARC app's keys to sign in."));
            rows.back().err = keys == "error";
            rows.push_back(pItem("Try again", "", [this] { arcCall("fetchConstants"); }));
            rows.push_back(pItem("Choose file…", "", [this] {
                openPrompt("App constants file", "", [this](const std::string &p) {
                    std::string path = base::trimmed(p);
                    if (path.empty())
                        return;
                    if (path.starts_with("~/"))
                        path = base::envString("HOME") + path.substr(1);
                    arcCall("importConstants", Json{{"path", path.front() == '/' ? path : base::envString("PWD") + "/" + path}});
                });
            }));
        } else {
            const double got = jdouble(k, "received"), total = jdouble(k, "total");
            rows.push_back(pText("Getting Loom ARC ready…"));
            rows.push_back(pText("Downloading the Roon ARC app's keys" + (total > 0 ? ": " + words::bytes(got) + " of " + words::bytes(total) : std::string()), true));
            rows.push_back(pItem("Cancel", "", [this] { arcCall("cancelConstants"); }));
        }
        return;
    }
    if (!s(se, "error").empty()) {
        addWrapped(rows, jstr(se, "error"));
        rows.back().err = true;
    }
    if (state == "loggedOut") {
        addWrapped(rows, "Loom ARC plays your Roon library on this device, at home or away. It needs a Roon Server that's set up for Roon ARC.", true);
        rows.push_back(pItem("Sign in", "", login));
    } else if (state == "loggingIn") {
        rows.push_back(pText(keys == "resolving" ? "Signing in and checking the app's keys with Roon…" : "Signing in…", true));
    } else {
        addWrapped(rows, "Finish signing in in your browser. Loom ARC continues by itself.");
        if (!url.empty()) {
            rows.push_back(pText("If the browser didn't open, open this address:", true));
            const size_t w = size_t(std::max(20, m_screen.cols() - 8));   // an address has no spaces to wrap at
            for (size_t i = 0; i < url.size(); i += w)
                rows.push_back(pText(sanitize(url.substr(i, w))));
            rows.push_back(pItem("Copy the address", "", [this, url] {
                copyText(url);
                showMessage("Address copied.", 2500);
            }));
        }
        rows.push_back(pItem("Start over", "", login));
    }
}

void App::addArcCores(std::vector<PRow> &rows)
{
    const Json &cores = arc("cores"), &conn = arc("connection");
    const bool any = cores.is_array() && !cores.empty();
    rows.push_back(pHead(any ? "Choose your Roon Server" : "No Roon Server found"));
    if (!any)
        addWrapped(rows, "Loom ARC lists the Roon Servers of your account.", true);
    if (!jstr(conn, "error").empty() && jstr(conn, "state") != "connecting") {
        addWrapped(rows, "Couldn't connect to your Roon Server: " + jstr(conn, "error") + ".");
        rows.back().err = true;
    }
    for (const auto &c : cores) {
        const std::string id = jstr(c, "coreId");
        const bool ok = jstr(c, "accessStatus") == "ok" && jstr(c, "loadStatus") == "ready";
        rows.push_back(pItem(s(c, "name"), joined({s(c, "displayVersion"), ok ? "Online and ready" : joined({s(c, "accessStatus"), s(c, "loadStatus")}, ", ")}), [this, id] {
            m_arcAskProfile = true;
            m_ipc.call("chooseCore", Json{{"id", id}});
        }));
    }
    rows.push_back(pItem("Search again", "", [this] { arcCall("discover"); }));
    rows.push_back(pText(""));
    rows.push_back(pText("Signed in as " + s(arc("session"), "email") + ".", true));
    rows.push_back(pItem("Sign out", "", [this] { arcCall("logout"); }));
}

// --- outputs ------------------------------------------------------------------------------------------------------------

const Json &App::arcOutput() const
{
    static const Json none;
    const Json &o = arc("outputs");
    for (const auto &r : jget(o, "rows"))
        if (jstr(r, "id") == jstr(o, "id"))
            return r;
    return none;
}

// This machine's outputs: the system's default, PipeWire's sinks and the sound cards themselves.
void App::openOutputs()
{
    pushPanel("Outputs", [this](std::vector<PRow> &rows) {
        const Json &o = arc("outputs");
        const std::string selected = jstr(o, "selected");
        auto add = [&](const std::string &id, const std::string &name, const std::string &sub, bool here) {
            rows.push_back(pItem((id == selected ? "● " : "  ") + name, sub, [this, id] { arcCall("setOutput", Json{{"id", id}}); }));
            rows.back().enabled = here;
        };
        std::string standard;
        for (const auto &r : jget(o, "rows"))
            if (jbool(r, "isDefault"))
                standard = s(r, "name");
        add("default", "System default", standard, true);
        for (const auto &r : jget(o, "rows")) {
            const bool here = truthy(r, "available", true);
            add(jstr(r, "id"), s(r, "name"), joined({here ? "" : "Not connected", jstr(r, "kind") == "alsa" ? "Sound card, no other app can play" : "", jbool(r, "bitPerfect") ? "Bit-perfect" : ""}), here);
        }
        const Json &used = arcOutput();
        if (!used.is_object())
            return;
        rows.push_back(pHead(s(used, "name")));
        rows.push_back(pToggle("Bit-perfect", jbool(used, "bitPerfect"), [this, id = jstr(used, "id"), on = jbool(used, "bitPerfect")] {
            arcCall("setOutputOptions", Json{{"id", id}, {"bitPerfect", !on}});
        }));
        addWrapped(rows, jstr(used, "kind") == "alsa"
                             ? "Tracks go to the sound card unchanged. MUSE and volume leveling are skipped."
                             : "Tracks go out unchanged at 100 % volume, so turn your amplifier down first. MUSE and volume leveling are skipped, and other apps can't use this output while music plays.",
                   true);
        const Json &d = jget(o, "device");
        if (d.is_object())
            rows.push_back(pText("Now at " + words::sampleRate(jint(d, "rate")) + ", " + std::to_string(jint(d, "bits")) + " bit, " + std::to_string(jint(d, "channels")) + " channels.", true));
    }, "Enter: play here   Esc: close");
}

// --- downloads ------------------------------------------------------------------------------------------------------------

Json App::arcDownloadOf(const std::string &type, const std::string &id)
{
    client2::Model *m = m_store.model("arc:downloads");
    m_store.ensureRows("arc:downloads", 0, m->total);
    for (int i = 0; i < m->count(); ++i)
        if (m->hasRow(i) && jstr(m->row(i), "objectId") == id && jstr(m->row(i), "objectType") == type)
            return m->row(i);
    return {};
}

std::string App::arcDownloadText(const Json &r) const
{
    const std::string st = jstr(r, "status");
    if (st == "completed")
        return joined({jstr(r, "format").empty() ? words::text(words::kQuality, jstr(r, "quality")) : s(r, "format"), words::bytes(jdouble(r, "sizeBytes"))});
    if (st == "inProgress")
        return std::to_string(std::lround(jdouble(r, "progress") * 100)) + " %";
    if (st == "waitingToConvert")
        return "Converting to " + words::text(words::kQuality, jstr(r, "quality"));
    if (st == "failed")
        return jstr(r, "error").empty() ? "Failed" : s(r, "error");
    return st == "paused" ? "Paused" : "Queued";
}

void App::arcDownload(const std::string &type, const std::string &id, bool force)
{
    m_ipc.request("arc:download", Json{{"objectType", type}, {"objectId", id}, {"force", force}}, [this, type, id](bool ok, const Json &v) {
        if (!ok) {
            showMessage(jstr(v).empty() ? "arcd refused that." : jstr(v));
        } else if (!jstr(v, "needsConfirmation").empty()) {
            const double b = jdouble(v, "estimatedBytes");
            confirm("Download over a metered connection? This " + type + (b > 0 ? " uses about " + words::bytes(b) + " of your data." : std::string(" counts against your data.")) + " (y/n)",
                    [this, type, id] { arcDownload(type, id, true); });
            scheduleRender();
        } else {
            showMessage("Added to your downloads.", 3000);
        }
    });
}

void App::arcRemoveDownload(const std::string &type, const std::string &id)
{
    arcCall("removeDownload", Json{{"objectType", type}, {"objectId", id}}, "Removed from your downloads.");
}

// The Download row of an album's or playlist's info page: starts it, shows how far it is, takes it off again.
void App::addArcDownloadRow(std::vector<PRow> &rows, const std::string &type, const std::string &id, bool downloadable)
{
    const Json r = arcDownloadOf(type, id);
    const std::string st = jstr(r, "status");
    if (st.empty() && !downloadable)
        return;
    if (st.empty() || st == "failed")
        rows.push_back(pItem(st.empty() ? "Download" : "Download failed, try again", st.empty() ? "" : arcDownloadText(r), [this, type, id] { arcDownload(type, id); }));
    else
        rows.push_back(pItem(st == "completed" ? "Remove from downloads" : "Cancel the download", arcDownloadText(r), [this, type, id] { arcRemoveDownload(type, id); }));
}

void App::openDownloads()
{
    static const words::Words sorts = {{"dateDownloaded", "Date downloaded"}, {"fileSize", "File size"}, {"downloadFormat", "Download format"}};
    auto tab = std::make_shared<int>(0);   // Your downloads, Smart Downloads, Queue
    auto sort = std::make_shared<std::string>("dateDownloaded");
    pushPanel("Downloads", [this, tab, sort](std::vector<PRow> &rows) {
        const Json &dl = arc("downloads"), &n = jget(dl, "counts"), &st = jget(dl, "storage");
        const int waiting = jint(n, "queued") + jint(n, "failed");
        const std::string titles[] = {"Your downloads", "Smart Downloads", waiting ? "Queue (" + std::to_string(waiting) + ")" : std::string("Queue")};
        std::string bar;
        for (int i = 0; i < 3; ++i)
            bar += (i == *tab ? "[ " : "  ") + titles[i] + (i == *tab ? " ]" : "  ");
        rows.push_back(pHead(bar));
        rows.push_back(pText(words::bytes(jdouble(st, "roonBytes")) + " of downloads, " + words::bytes(jdouble(st, "freeBytes")) + " free.", true));
        const std::string state = jstr(dl, "state");
        const char *note = state == "paused" ? "Downloads are paused." : state == "outOfStorage" ? "Downloads stopped: there isn't enough free space."
                           : state == "noConnectivity" ? "You're offline. The queue goes on when your Roon Server is reachable again."
                           : state == "noWifiConnectivity" ? "Waiting for Wi-Fi." : "";
        if (*note && jint(n, "queued") > 0)
            rows.push_back(state == "outOfStorage" ? errorText(note) : pText(note));
        client2::Model *m = m_store.model("arc:downloads");
        m_store.ensureRows("arc:downloads", 0, m->total);
        std::vector<Json> list;
        for (int i = 0; i < m->count(); ++i) {
            if (!m->hasRow(i))
                continue;
            const Json &r = m->row(i);
            const bool done = jstr(r, "status") == "completed";
            if (*tab == 2 ? !done : done && (jstr(r, "mode") == "smart") == (*tab == 1))
                list.push_back(r);
        }
        if (*tab != 2) {   // newest and biggest first; the queue keeps its order
            std::stable_sort(list.begin(), list.end(), [&](const Json &a, const Json &b) {
                return *sort == "fileSize" ? jdouble(a, "sizeBytes") > jdouble(b, "sizeBytes")
                       : *sort == "downloadFormat" ? jstr(a, "format") < jstr(b, "format") : jstr(a, "completedAt") > jstr(b, "completedAt");
            });
            if (list.size() > 1)
                rows.push_back(pField("Sort by", words::text(sorts, *sort), [this, sort] {
                    std::vector<MenuItem> items;
                    for (const auto &w : sorts)
                        items.push_back({w.text, 0, [sort, v = std::string(w.value)] { *sort = v; }});
                    openMenu("Sort by", std::move(items));
                }));
        }
        for (const Json &r : list) {
            const std::string type = jstr(r, "objectType"), id = jstr(r, "objectId");
            const int tracks = jint(r, "tracksTotal");
            rows.push_back(pItem(joined({s(r, "title"), type == "playlist" ? "Playlist" : "", s(r, "subtitle"), *tab == 2 && tracks ? std::to_string(tracks) + (tracks == 1 ? " track" : " tracks") : ""}),
                                 arcDownloadText(r), [this, r, type, id] {
                                     closePanels();
                                     if (type == "album")
                                         openAlbum(id);
                                     else
                                         openPlaylistByOid(id, jstr(r, "title"));
                                 }, [this, r, type, id] {
                                     if (jstr(r, "status") == "completed") {   // the album's or playlist's own menu
                                         openItemMenu(type, id, Json{{"context", "grid"}, {"title", jstr(r, "title")}, {"subtitle", jstr(r, "subtitle")}, {"image", jstr(r, "image")}});
                                         return;
                                     }
                                     std::vector<MenuItem> items;
                                     if (jstr(r, "status") == "failed")
                                         items.push_back({"Try again", 0, [this, type, id] { arcDownload(type, id); }});
                                     else if (jstr(r, "mode") == "smart")
                                         items.push_back({"Keep in downloads", 0, [this, type, id] { arcDownload(type, id); }});
                                     items.push_back({"Remove from downloads", 0, [this, type, id] { arcRemoveDownload(type, id); }});
                                     openMenu(s(r, "title"), std::move(items));
                                 }));
            rows.back().err = jstr(r, "status") == "failed";
        }
        if (list.empty() && *tab == 2) {
            rows.push_back(pText("Nothing in the queue.", true));
        } else if (list.empty() && *tab == 1) {
            rows.push_back(pText("No Smart Downloads yet.", true));
            if (!jbool(jget(dl, "smart"), "enabled"))
                addWrapped(rows, "Smart Downloads keep your favorite music on this device by themselves.", true);
        } else if (list.empty()) {
            rows.push_back(pText("You haven't downloaded anything yet.", true));
            addWrapped(rows, "Choose Download in the menu of an album or a playlist, and it plays without a connection.", true);
        }
        rows.push_back(pHead("Manage"));
        rows.push_back(pItem("Smart Downloads", jbool(jget(dl, "smart"), "enabled") ? "On" : "Off", [this] { openSmartDownloads(); }));
        rows.push_back(pItem(jbool(dl, "paused") ? "Resume downloads" : "Pause downloads", "", [this, on = jbool(dl, "paused")] { arcCall("setDownloadsPaused", Json{{"on", !on}}); }));
        if (jint(n, "failed") > 0) {
            rows.push_back(pItem("Retry failed downloads", "", [this] { arcCall("retryFailedDownloads"); }));
            rows.push_back(pItem("Remove failed downloads", "", [this] { arcCall("removeFailedDownloads"); }));
        }
        if (jint(n, "queued") > 0)
            rows.push_back(pItem("Remove queued downloads", "", [this] {
                confirm("Remove queued downloads? Everything waiting to download is taken off the queue. (y/n)", [this] { arcCall("removeQueuedDownloads"); });
            }));
    }, "Enter: open   M: menu   Left / Right: tab   Esc: close", nullptr, [tab](const InputEvent &e, Panel &p) {
        if (e.key != KeyLeft && e.key != KeyRight && e.key != 'h' && e.key != 'l')
            return false;
        *tab = (*tab + (e.key == KeyRight || e.key == 'l' ? 1 : 2)) % 3;
        p.st = {};
        return true;
    });
}

// The switch, how much storage they may take (with how long that music lasts) and the quality.
void App::openSmartDownloads()
{
    arcCall("smartDownloadsEstimate");
    pushPanel("Smart Downloads", [this, pick = int(std::time(nullptr) & 1)](std::vector<PRow> &rows) {
        const Json &dl = arc("downloads"), &sd = jget(dl, "smart");
        const double lo = jdouble(sd, "minBytes"), hi = std::max(lo, jdouble(sd, "maxBytes")), budget = std::max(lo, jdouble(sd, "maxTotalContentSize"));
        const bool on = jbool(sd, "enabled"), noSpace = jget(sd, "enoughSpace").is_boolean() && !jbool(sd, "enoughSpace");
        rows.push_back(pToggle("Smart Downloads", on, [this, on] {
            if (on)
                confirm("Turn Smart Downloads off? What they downloaded is deleted from this device. (y/n)", [this] { arcCall("setSmartDownloads", Json{{"enabled", false}}); });
            else
                arcCall("setSmartDownloads", Json{{"enabled", true}});
        }));
        rows.back().enabled = on || !noSpace;
        rows.push_back(pText("Your favorite music, downloaded automatically.", true));
        if (noSpace) {
            rows.push_back(errorText("Not enough free space. Smart Downloads need at least " + words::bytes(jdouble(sd, "requiredFreeBytes")) + " free."));
        } else if (on) {
            rows.push_back(pText(jbool(sd, "blocked") ? "Waiting. They run on Wi-Fi with enough battery, when nothing else is downloading." : "Up to date.", true));
        }
        rows.push_back(pHead("Storage"));
        auto set = [this](double bytes) { arcCall("setSmartDownloads", Json{{"maxTotalContentSize", bytes}}); };
        rows.push_back(pField("Storage for Smart Downloads", words::bytes(budget), [this, lo, hi, budget, set] {
            openPrompt("Storage in GB (" + words::bytes(lo) + " to " + words::bytes(hi) + ")", base::formatDouble(std::round(budget / 1e8) / 10), [lo, hi, set](const std::string &t) {
                if (const auto gb = base::parseDouble(base::trimmed(t)))
                    set(std::clamp(*gb * 1e9, lo, hi));
            });
        }));
        const double per = jdouble(jget(sd, "bytesPerSecond"), jstr(dl, "quality").c_str()), secs = per > 0 ? budget / per : 0;
        if (secs > 0) {
            rows.push_back(pText(words::durationOfMusic(secs) + ".", true));
            rows.push_back(pText(words::funLine(secs, pick) + ".", true));
        }
        rows.push_back(pText(words::bytes(jdouble(sd, "usedBytes")) + " used, " + words::bytes(jdouble(jget(dl, "storage"), "freeBytes")) + " free.", true));
        rows.push_back(pHead("Quality"));
        addArcDownloadQuality(rows);
    }, "Enter / Space: change   Esc: back");
}

void App::arcWord(std::vector<PRow> &rows, const std::string &label, const arcwords::Words &list, const std::string &now, std::function<void(const std::string &)> set)
{
    rows.push_back(pField(label, words::text(list, now), [this, label, &list, now, set] {
        std::vector<MenuItem> items;
        int sel = 0;
        for (const auto &w : list) {
            if (now == w.value)
                sel = int(items.size());
            items.push_back({w.text, 0, [set, v = std::string(w.value)] { set(v); }});
        }
        openMenu(label, std::move(items));
        m_menuSel = sel;
    }));
}

void App::addArcDownloadQuality(std::vector<PRow> &rows)
{
    arcWord(rows, "Download quality", words::kQuality, jstr(arc("downloads"), "quality"), [this](const std::string &v) {
        if (v == jstr(arc("downloads"), "quality"))
            return;
        if (jint(jget(arc("downloads"), "counts"), "completed") == 0)
            arcCall("setDownloadSettings", Json{{"quality", v}});
        else
            confirm("Change the download quality? Everything you downloaded is downloaded again in the new quality. (y/n)", [this, v] { arcCall("setDownloadSettings", Json{{"quality", v}}); });
    });
}

// --- Settings -------------------------------------------------------------------------------------------------------------

// The Roon Server and the account it comes from, who listens, Offline mode, and the ways out.
void App::openSettingsAccount()
{
    pushPanel("Settings: Account", [this](std::vector<PRow> &rows) {
        const Json &conn = arc("connection");
        const std::string state = jstr(conn, "state");
        const bool forced = jbool(arc("offline"), "forced");
        std::string name = s(Json{{"n", m_store.propStr("coreName")}}, "n"), version = sanitize(m_store.propStr("coreVersion"));
        for (const auto &c : arc("cores"))
            if (jstr(c, "coreId") == m_store.propStr("coreId")) {
                name = name.empty() ? s(c, "name") : name;
                version = version.empty() ? s(c, "displayVersion") : version;
            }
        rows.push_back(pHead("Roon Server"));
        rows.push_back(pField("Server", joined({name.empty() ? "No Roon Server" : name, version}), nullptr));
        rows.push_back(pField("Connection", forced ? "Offline mode is on" : state == "connected" ? "Connected" : state == "connecting" ? "Connecting…"
                              : state == "unreachable" ? "Can't be reached, trying again" : state == "error" ? "Error" : "Not connected", nullptr));
        if (!s(conn, "error").empty()) {
            addWrapped(rows, jstr(conn, "error"));
            rows.back().err = true;
        }
        if (state != "connected" && !forced)
            rows.push_back(pItem("Reconnect", "", [this] { m_ipc.call("reconnect"); }));
        rows.push_back(pToggle("Offline mode", forced, [this, forced] { arcCall("setOfflineMode", Json{{"on", !forced}}); }));
        addWrapped(rows, "Only your downloads play, and nothing is sent to your Roon Server.", true);
        if (state == "connected")
            rows.push_back(pItem("Sync now", "", [this] { arcCall("sync", Json::object(), "Your library is syncing."); }));
        rows.push_back(pItem("Disconnect", "", [this] {
            confirm("Disconnect? Playback stops, and you choose a Roon Server again. Your downloads stay on this device. (y/n)", [this] { m_ipc.call("disconnectCore"); });
        }));
        if (m_store.prop("profiles").is_array() && !m_store.prop("profiles").empty()) {
            rows.push_back(pHead("Profile"));
            for (const auto &p : m_store.prop("profiles")) {
                const std::string id = jstr(p, "id");
                rows.push_back(pItem((id == m_store.propStr("profileId") ? "● " : "  ") + s(p, "name"), "", [this, id] { m_ipc.call("profile", Json{{"id", id}}); }));
            }
            rows.push_back(pText("Library, history and picks are this profile's.", true));
        }
        rows.push_back(pHead("Roon account"));
        rows.push_back(pField("Signed in as", s(arc("session"), "email"), nullptr));
        const Json &bs = arc("browseSettings");
        const std::string lang = jstr(bs, "uiLanguage").empty() ? "en" : jstr(bs, "uiLanguage");
        rows.push_back(pField("Language of Roon's texts", words::text(words::kLanguages, lang), [this] {
            std::vector<MenuItem> items;
            for (const auto &w : words::kLanguages)
                for (const auto &l : jget(arc("browseSettings"), "availableUiLanguages"))
                    if (jstr(l) == w.value)
                        items.push_back({w.text, 0, [this, v = std::string(w.value)] { arcCall("setBrowseSettings", Json{{"uiLanguage", v}}); }});
            if (items.empty())
                showMessage("Your Roon Server hasn't sent its languages yet.");
            else
                openMenu("Language of Roon's texts", std::move(items));
        }));
        rows.push_back(pText("Genres, roles and other names your Roon Server sends.", true));
        rows.push_back(pItem("Sign out", "", [this] { confirm("Sign out? Loom ARC forgets your Roon account on this device. (y/n)", [this] { arcCall("logout"); }); }));
    }, "Enter / Space: choose   Esc: back");
}

// Streaming quality per kind of network, volume leveling, and the downloads' quality, network and storage.
void App::openSettingsPlayback()
{
    pushPanel("Settings: Playback and downloads", [this](std::vector<PRow> &rows) {
        const Json &p = arc("player"), &dl = arc("downloads"), &n = jget(dl, "counts");
        const bool automatic = truthy(p, "qualityAuto", true), metered = jstr(arc("environment"), "network") == "cellular";
        rows.push_back(pHead("Streaming"));
        rows.push_back(pToggle("Automatically pick best quality", automatic, [this, automatic] { arcCall("setStreamingQuality", Json{{"auto", !automatic}}); }));
        if (automatic) {
            if (!jstr(p, "quality").empty())
                rows.push_back(pText("Now: " + words::text(words::kQuality, jstr(p, "quality")) + ".", true));
        } else {
            arcWord(rows, "Wi-Fi and cable", words::kQuality, jstr(p, "wifiQuality"), [this](const std::string &v) { arcCall("setStreamingQuality", Json{{"wifi", v}}); });
            arcWord(rows, "Metered connections", words::kQuality, jstr(p, "cellularQuality"), [this](const std::string &v) { arcCall("setStreamingQuality", Json{{"cellular", v}}); });
        }
        if (metered)
            rows.push_back(pText("This connection is metered.", true));
        arcWord(rows, "Volume leveling", words::kLeveling, jstr(p, "volumeLeveling").empty() ? "auto" : jstr(p, "volumeLeveling"),
                [this](const std::string &v) { arcCall("setReplayGain", Json{{"mode", v}}); });
        rows.push_back(pItem("Outputs", s(arcOutput(), "name"), [this] { openOutputs(); }));
        rows.push_back(pHead("Downloads"));
        const bool wifiOnly = truthy(dl, "wifiOnly", true);
        rows.push_back(pToggle("Don't download on metered connections", wifiOnly, [this, wifiOnly] { arcCall("setDownloadSettings", Json{{"wifiOnly", !wifiOnly}}); }));
        addArcDownloadQuality(rows);
        const Json &sd = jget(dl, "smart");
        rows.push_back(pItem("Smart Downloads", jbool(sd, "enabled") ? "On, up to " + words::bytes(jdouble(sd, "maxTotalContentSize")) : "Off", [this] { openSmartDownloads(); }));
        rows.push_back(pField("Storage", words::bytes(jdouble(jget(dl, "storage"), "roonBytes")) + " of downloads, " + words::bytes(jdouble(jget(dl, "storage"), "freeBytes")) + " free", nullptr));
        if (jint(n, "completed") + jint(n, "queued") + jint(n, "failed") > 0)
            rows.push_back(pItem("Remove all downloads", "", [this] {
                confirm("Remove all downloads? Everything you downloaded is deleted from this device, Smart Downloads too. (y/n)", [this] { arcCall("removeAllDownloads"); });
            }));
        rows.push_back(pHead("Roon Radio"));
        rows.push_back(prefToggle("Roon Radio notifications", "radioNotifications"));
    }, "Enter / Space: change   Esc: back");
}

// --- Continue Listening -----------------------------------------------------------------------------------------------------

// What another zone or device was playing, to go on with here: the first rows of Home.
void App::arcHomeRows(std::vector<Json> &out)
{
    const Json &c = arc("continueListening");
    if (!jget(c, "trackIds").is_array())
        return;
    const int n = std::max(0, int(jget(c, "trackIds").size()) - jint(c, "index"));
    out.push_back(Json{{"_header", "Continue listening"}});
    out.push_back(Json{{"kind", "action"}, {"action", "continue"}, {"title", jstr(c, "title")},
                       {"subtitle", joined({jstr(c, "subtitle"), std::to_string(n) + (n == 1 ? " track left" : " tracks left"), jstr(c, "zoneName").empty() ? "" : "from " + jstr(c, "zoneName")})}});
    out.push_back(Json{{"kind", "action"}, {"action", "continueDismiss"}, {"title", "Dismiss"}, {"subtitle", ""}});
}

} // namespace loom::tui
