#include "Preferences.h"

#include "App.h"
#include "Dates.h"
#include "Devices.h"
#include "Editors.h"
#include "Files.h"
#include "FormRows.h"
#include "Library.h"
#include "Sheets.h"


#include "base/System.h"
#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <format>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

using Rows_ = std::vector<FormRow>;
const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
void setSetting(const std::string &key, const Json &value) { call("setSetting", Json{{"key", key}, {"value", value}}); }
std::string text(const std::string &name) { return prop(name).is_string() ? prop(name).get<std::string>() : std::string(); }
bool yes(const std::string &name) { return prop(name).is_boolean() && prop(name).get<bool>(); }

FormRow setting(const char *label, const std::string &key, const char *help = "") { return check(label, yes(key), [key](bool on) { setSetting(key, on); }, help); }
FormRow pref(const char *label, const std::string &key, const char *help = "") { return check(label, jbool(prop("prefs"), key), [key](bool on) { setSetting("prefs." + key, on); }, help); }

struct State {
    std::set<std::string> devices;   // groups of audio devices shown whole
    bool roonOs = false;             // looked for
    std::string category;            // Play Actions
};

// ---- lists to turn on and off and to put in order: languages, editorial sources, play actions

void orderedList(const std::string &title, const std::string &help, std::set<std::string> props, std::function<Json()> get, std::function<std::string(const Json &)> name, std::function<void(const Json &)> set,
                 std::function<Json()> defaults = {})
{
    auto d = std::make_unique<Dialog>(title, 380, 290);
    Dialog *raw = d.get();
    auto *text = raw->add<Paragraph>(help);
    auto *list = raw->add<CheckList>();
    // The backend may give the ones that are off back after the others: here every line stays where it is.
    auto all = std::make_shared<Json>(Json::array());
    const auto draw = [list, name, all] {
        std::vector<CheckList::Line> lines;
        for (const Json &x : *all)
            lines.push_back({name(x), "", jbool(x, "enabled") ? 1 : 0});
        list->set(std::move(lines));
    };
    const auto fill = [get, name, all, draw] {
        const auto on = [name](const Json &from) {
            std::vector<std::string> out;
            for (const Json &x : from)
                if (jbool(x, "enabled"))
                    out.push_back(name(x));
            return out;
        };
        if (const Json now = get(); now.size() != all->size() || on(now) != on(*all))
            *all = now;
        draw();
    };
    list->picked = [](int) {};   // a line is chosen to be moved without turning it off
    list->toggle = [set, draw, all](int i) {
        if (size_t(i) >= all->size())
            return;
        Json &x = (*all)[size_t(i)];
        x["enabled"] = !jbool(x, "enabled");
        draw();
        set(Json(*all));
    };
    const auto move = [list, set, draw, all](int by) {
        return [list, set, draw, all, by] {
            const int at = list->current(), to = at + by;
            if (at >= 0 && at < int(all->size()) && to >= 0 && to < int(all->size())) {
                std::swap((*all)[size_t(at)], (*all)[size_t(to)]);
                draw();   // which leaves the mark on the line that moved
                set(Json(*all));
            }
            return false;
        };
    };
    raw->framed = {list};
    raw->button("Done", {});
    raw->sideButton("Move Up", move(-1));
    raw->sideButton("Move Down", move(1));
    if (defaults)
        raw->sideButton("Defaults", [set, defaults] {
            set(defaults());
            return false;
        });
    raw->arrange = [text, list](Rect r) {
        const int h = text->fit(widthOf(r));
        text->place(box(r.left, r.top, widthOf(r), h));
        list->place(rect(r.left, r.top + h + 8, r.right, r.bottom));
    };
    raw->watch(std::move(props), fill);
    fill();
    App::get().show(std::move(d));
    raw->focus(list);
}

// ---- the panels

std::vector<Option> playlistOrders()
{
    std::vector<Option> out;
    for (const auto &[label, key, ascending] : {std::tuple{"Name, A to Z", "name", true}, {"Name, Z to A", "name", false}, {"Tracks, most first", "tracks", false}, {"Tracks, fewest first", "tracks", true},
                                                {"Length, longest first", "length", false}, {"Length, shortest first", "length", true}, {"Date modified, newest first", "modified", false}, {"Date modified, oldest first", "modified", true}})
        out.push_back({label, Json{{"key", key}, {"ascending", ascending}}});
    return out;
}

Rows_ general(State &, FormDialog &)
{
    const Json &server = prop("serverSettings"), &prefs = prop("prefs"), &core = prop("corePrefs");
    const std::string name = jstr(jget(server, "server"), "name");
    Rows_ rows = {head("Server"), fact("Roon Server", name.empty() ? text("coreName") : name), buttons({{"Disconnect", [] { call("disconnectCore"); }}})};
    rows.push_back(head("Library"));
    rows.push_back(pref("Show hidden tracks and albums", "showHidden", "Tracks and albums may be hidden manually or because they have been automatically flagged as duplicates. By default, they are not shown."));
    rows.push_back(choice("composers", "Show composer credits", {{"Less", "less"}, {"Default", "default"}, {"More", "more"}, {"Always", "always"}},
                          text("composerCredits").empty() ? "default" : text("composerCredits"), [](const Json &v) { setSetting("composerCredits", v); }));
    rows.push_back(check("Show Essentials on artist pages", App::get().prefs.value("showEssentials", true) != Json(false), [](bool on) { App::get().prefs.setValue("showEssentials", on); },
                         "Shows a strip on artist pages, with quick access to the artist's Essentials."));
    const int without = jint(prop("artistExtras"), "essentialsHiddenCount");
    rows.push_back(buttons({{"Show Essentials for All Artists", [] { call("essentialsShowAll"); }}}, "", without ? std::format("They are hidden for {} artist{}.", without, without == 1 ? "" : "s") : ""));
    const auto ordered = [](const char *title, const char *key, const char *label) {
        return [title, key = std::string(key), label] {
            orderedList(title, "Those with a check mark are used, the first in the list before the others.", {key}, [key] { return Json(asArray(prop(key))); }, [label](const Json &x) { return jstr(x, label); },
                        [key](const Json &all) { setSetting(key, all); });
        };
    };
    rows.push_back(buttons({{"Languages…", ordered("Languages for Artist and Album Names", "nameLanguages", "native")}, {"Editorial Sources…", ordered("Editorial Sources", "editorialList", "name")}}));
    rows.push_back(head("Lists"));
    rows.push_back(check("Smaller covers and photos", App::get().prefs.boolValue("smallCovers"), setSmallCovers, "More of them fit in a window."));
    rows.push_back(check("Show covers in Folders", App::get().prefs.boolValue("folderCovers"), [](bool on) {
        App::get().prefs.setValue("folderCovers", on);
        App::get().prefs.sync();
    }));
    if (const Json &go = prop("continueListening"); jbool(go, "supported")) {
        rows.push_back(head("Home"));
        rows.push_back(check("Show Continue Listening on Home", jbool(go, "enabled"), [](bool on) { call("continueListeningSet", Json{{"on", on}}); }, "For every profile on this Roon Server, in Roon and Roon ARC."));
    }
    rows.push_back(head("Album page"));
    rows.push_back(setting("Show track numbers", "showTrackNumbers"));
    rows.push_back(setting("Show playlist links", "showPlaylistLinks"));
    rows.push_back(setting("Show tag links", "showTagLinks"));
    rows.push_back(pref("Show library counts for recordings", "libraryCounts"));
    rows.push_back(buttons({{"Customize Album Display…", [] {
                                 showForm("Customize Album Display", 360, 320, {"prefs"}, [](FormDialog &) {
                                     Rows_ all = {note("What is shown on albums:")};
                                     for (const auto &[key, label] : {std::pair{"albumFavorite", "Favorite"}, {"albumBanned", "Banned"}, {"albumListenLater", "Listen Later"}, {"albumPick", "Pick badge"}, {"albumRating", "Rating"},
                                                                     {"albumInLibrary", "In library"}, {"albumTidal", "TIDAL"}, {"albumQobuz", "Qobuz"}, {"albumKkbox", "KKBOX"}, {"albumNugs", "nugs"}, {"albumMqa", "MQA"},
                                                                     {"albumExplicit", "Explicit"}, {"albumCompilation", "Compilation"}, {"albumLive", "Live"}, {"albumBootleg", "Bootleg"}, {"albumFormat", "Format"},
                                                                     {"albumLoudness", "Dynamic range"}, {"albumVersion", "Version"}})
                                         all.push_back(pref(label, key));
                                     return all;
                                 });
                             }}}));
    rows.push_back(head("Artist page"));
    rows.push_back(pref("Show Drops creation suggestions", "dropsCreationSuggestions"));
    rows.push_back(head("Sorting"));
    const auto order = [&](const char *label, const char *key, const char *otherwise, const std::vector<Option> &options) {
        rows.push_back(choice(key, label, options, jstr(prefs, key).empty() ? otherwise : jstr(prefs, key), [key](const Json &v) { setSetting(std::string("prefs.") + key, v); }));
    };
    order("Album dates", "albumDates", "original", {{"Original release date", "original"}, {"Release date", "release"}});
    order("Artists by", "artistSort", "first", {{"First name", "first"}, {"Last name", "last"}});
    order("Composers by", "composerSort", "last", {{"First name", "first"}, {"Last name", "last"}});
    order("Compilations by", "compilationSort", "title", {{"Album title", "title"}, {"\"Various Artists\"", "various"}});
    const Json &genres = prop("subgenreOrder");
    rows.push_back(choice("subgenres", "Subgenres by", {{"Albums, most first", Json{{"order", "albums"}, {"ascending", false}}}, {"Name, A to Z", Json{{"order", "name"}, {"ascending", true}}}},
                          Json{{"order", jstr(genres, "order") == "name" ? "name" : "albums"}, {"ascending", jstr(genres, "order") == "name"}}, [](const Json &v) { setSetting("subgenreOrder", v); }));
    rows.push_back(setting("Show playlists in the list at the left", "playlistsInRail"));
    for (const auto &[key, label] : {std::pair{"playlistsSort", "My Playlists by"}, {"railPlaylistsSort", "Playlists at the left by"}})
        rows.push_back(choice(key, label, playlistOrders(), Json{{"key", jstr(prop(key), "key")}, {"ascending", jbool(prop(key), "ascending")}}, [key](const Json &v) { setSetting(key, v); }));
    rows.push_back(head("Listen Later"));
    rows.push_back(setting("Show Listen Later on Home", "listenLaterOnHome"));
    const Json &later = prop("listenLaterPrefs");
    std::vector<Option> minutes, percent;
    for (int m : {0, 15, 30, 60, 120})   // the only ones the Server takes
        minutes.push_back({!m ? "Never" : m < 60 ? std::format("{} minutes", m) : m == 60 ? "1 hour" : "2 hours", m * 60});
    for (int p : {0, 25, 50, 75, 100})
        percent.push_back({p ? std::format("{}% of an album or track", p) : "Never", p});
    rows.push_back(choice("llTime", "Mark as played after", minutes, jint(later, "duration"), [](const Json &v) { call("listenLaterThreshold", Json{{"key", "duration"}, {"value", v}}); }));
    rows.push_back(choice("llPart", "Or after", percent, int(std::lround(jdouble(later, "percent") * 100)), [](const Json &v) { call("listenLaterThreshold", Json{{"key", "percent"}, {"value", v.get<int>() / 100.0}}); }));
    rows.push_back(head("Streaming content preferences"));
    if (const Json &s = jget(server, "streaming"); jbool(s, "supported"))
        rows.push_back(choice("service", "Preferred service", optionsOf(jget(s, "options")), jget(s, "value"), [](const Json &v) { call("corePreferredStreamingService", Json{{"value", v}}); }));
    rows.push_back(check("Prefer edited versions (\"Clean\")", jbool(core, "preferEdited"), [](bool on) { call("corePref", Json{{"key", "preferEdited"}, {"value", on}}); }, "This does not block access to explicit content."));
    rows.push_back(choice("mqa", "MQA", {{"Prefer over anything else", "Prefer"}, {"Better than CD, not as good as hi-res", "Default"}, {"Worse than CD, not as bad as lossy", "Avoid"}, {"Prefer anything else", "ReallyAvoid"}},
                          jget(core, "mqa"), [](const Json &v) { call("corePref", Json{{"key", "mqa"}, {"value", v}}); }));
    return rows;
}

std::string scanned(double ms)
{
    if (ms <= 0)
        return "Never scanned";
    const int m = int((double(std::time(nullptr)) * 1000 - ms) / 60000);
    return "Last scanned " + (m < 2 ? "just now" : m < 120 ? std::format("{} minutes ago", m) : m < 2880 ? std::format("{} hours ago", m / 60) : std::format("{} days ago", m / 1440));
}

Rows_ storage(State &, FormDialog &)
{
    const Json &s = prop("storage");
    Rows_ rows = {head("Folders", "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library."),
                  buttons({{"Add Folder…", [] { chooseCoreFolder(false, [](const std::string &entry, const std::string &) { storageOptions(Json::object(), entry); }); }}, {"Add Network Share…", [] { addShare(); }}})};
    if (const Json &issues = jget(s, "issues"); issues.is_array() && !issues.empty()) {
        Rows_ problems;
        for (const Json &i : issues) {
            problems.push_back(head((jstr(i, "severity") == "error" ? "Error: " : "Attention: ") + jstr(i, "title"), jstr(i, "text")));
            std::vector<Action> what;
            if (const std::string url = jstr(s, "issuesUrl"); !url.empty())
                what.push_back({"Open Roon OS Storage Settings", [url] { openInBrowser(url); }});
            what.push_back({"Remind Me Tomorrow", [key = jstr(i, "key")] { call("storageIssueSnooze", Json{{"key", key}}); }, !jbool(i, "snoozed")});
            problems.push_back(buttons(std::move(what)));
        }
        rows.insert(rows.begin(), problems.begin(), problems.end());
    }
    for (const Json &l : asArray(jget(s, "locations"))) {
        const std::string oid = jstr(l, "oid"), path = jstr(l, "path");
        static const std::map<std::string, std::string> reasons = {
            {"DirectoryNotReady", "This directory is not available. Check the directory, or edit this folder if it's been moved."},
            {"DirectoryEmpty", "This directory appears to be empty. Add some files, or edit this folder if it's been moved."},
            {"DriveNotReady", "This drive is not available. Check the drive, or edit this folder if it's been moved."}, {"Disabled", "Disabled"}};
        const std::string why = jstr(l, "offlineReason");
        const bool online = jbool(l, "isOnline"), live = jbool(l, "realTime");
        std::string state = why == "Removing" ? "Removing folder…" : jbool(l, "isScanning") ? "Scanning now…"
                          : online && live ? "Watching for new files in real time" : online && jstr(l, "type") == "CIFSShare" ? "Connected" : scanned(jdouble(l, "lastScanMs"));
        if (jbool(l, "isEnabled") && why != "Removing") {
            const int tracks = jint(l, "musicFileCount"), files = jint(l, "scannedFileCount");
            state += std::format(", {} track{} imported", tracks, tracks == 1 ? "" : "s");
            if (jbool(l, "isScanning") || files > 0)
                state += std::format(", {} file{} scanned", files, files == 1 ? "" : "s");
        }
        if (const auto known = reasons.find(why); known != reasons.end())
            state += "\n" + known->second;
        else if (!online && why != "Removing")
            state += "\n" + (why.empty() ? "Offline" : why);
        rows.push_back(head(jstr(l, "name"), (path.empty() ? "" : path + "\n") + state));
        std::vector<Action> actions;
        if (jbool(l, "canEditLocation") || jbool(l, "canEditOptions"))
            actions.push_back({"Edit…", [l] { storageOptions(l, ""); }});
        if (jbool(l, "canRescan"))
            actions.push_back({"Force Rescan", [oid] { call("storageRescan", Json{{"oid", oid}}); }});
        if (jbool(l, "canEnableDisable"))
            actions.push_back({jbool(l, "isEnabled") ? "Disable" : "Enable", [oid, on = jbool(l, "isEnabled")] { call(on ? "storageDisable" : "storageEnable", Json{{"oid", oid}}); }});
        if (jbool(l, "canRemove"))
            actions.push_back({"Remove…", [oid] {
                                   ask("Remove this folder?", "Roon will stop watching this folder and its tracks leave your library. Your files are not deleted.", {{"Cancel"}, {"Remove", [oid] { call("storageRemove", Json{{"oid", oid}}); }}});
                               }});
        if (!actions.empty())
            rows.push_back(buttons(std::move(actions)));
    }
    if (const Json &it = jget(s, "itunes"); jbool(it, "supported") && !asArray(jget(it, "locations")).empty()) {
        rows.push_back(head("iTunes libraries (Roon 1.2 and older)"));
        for (const Json &l : asArray(jget(it, "locations")))
            rows.push_back(buttons({{"Remove…", [oid = jstr(l, "oid")] {
                                         const auto sure = std::make_shared<bool>(false);
                                         showForm("Remove iTunes Library", 420, 210, {}, [sure](FormDialog &d) {
                                             return Rows_{note("Roon has a new and improved way to import your iTunes library and playlists."),
                                                          note("You can continue to use the previous one for now, but it is no longer available to new users and may be phased out. Because it has been replaced, removing this iTunes library cannot be undone."),
                                                          check("I understand that I will not be able to undo this", *sure, [sure, &d](bool on) {
                                                              *sure = on;
                                                              d.redo();
                                                          })};
                                         }, [sure, oid](FormDialog &d) {
                                             d.button("Cancel", [] { return true; });
                                             d.sideButton("Remove", [sure, oid] {
                                                 if (*sure)
                                                     call("storageRemove", Json{{"oid", oid}});
                                                 else
                                                     SysBeep(1);
                                                 return *sure;
                                             });
                                         });
                                     }}}, jstr(l, "name"), jbool(l, "isOnline") ? "" : jstr(l, "offlineReason")));
    }
    std::vector<Option> places;
    Json now;
    for (const Json &l : asArray(jget(s, "importLocations"))) {
        places.push_back({jstr(l, "name") + (jstr(l, "freeText").empty() ? "" : " (" + jstr(l, "freeText") + ")"), jstr(l, "oid")});
        if (jbool(l, "current"))
            now = jstr(l, "oid");
    }
    const std::string gone = jstr(s, "importLocationMissingText");
    rows.push_back(head("Import location", gone.empty() && now.is_null() ? "No folder is chosen yet." : gone));
    rows.push_back(choice("import", "Import files to", places, now, [](const Json &v) { call("storageSetImportLocation", Json{{"oid", v}}); }));
    return rows;
}

Rows_ services(State &, FormDialog &)
{
    Rows_ rows;
    for (const Json &s : asArray(prop("serviceLogins"))) {
        const std::string id = jstr(s, "id"), name = jstr(s, "name"), to = jstr(s, "connectedTo");
        rows.push_back(head(name, to.empty() ? "" : "Connected to your " + to + "."));
        rows.push_back(fact("Status", jstr(s, "statusText") + (jstr(s, "username").empty() ? "" : ", " + jstr(s, "username"))));
        for (const char *more : {"upgradeText", "signInNote"})
            if (!jstr(s, more).empty())
                rows.push_back(note(jstr(s, more)));
        if (jbool(s, "canDisable"))
            rows.push_back(check("Enable " + name, jstr(s, "status") != "Disabled", [id](bool on) { call("serviceEnable", Json{{"id", id}, {"on", on}}); }));
        if (const Json &q = jget(s, "streamingQuality"); jbool(q, "supported"))
            rows.push_back(choice("quality" + id, "Streaming quality", optionsOf(jget(q, "options")), jget(q, "value"), [id](const Json &v) { call("serviceSetStreamQuality", Json{{"id", id}, {"value", v}}); }));
        else if (!jstr(q, "emptyText").empty())
            rows.push_back(note(jstr(q, "emptyText")));
        if (jget(s, "scrobbleRadio").is_boolean())
            rows.push_back(check("Scrobble tracks from Live Radio", jbool(s, "scrobbleRadio"), [id](bool on) { call("profileScrobbleRadio", Json{{"service", id}, {"on", on}}); }));
        if (const Json &l = jget(s, "librarySync"); jbool(l, "supported"))
            rows.push_back(buttons({{jbool(l, "syncing") ? "Syncing…" : "Sync Library Now", [id] { call("serviceSyncLibrary", Json{{"id", id}}); }, !jbool(l, "syncing")}}, "", jstr(l, "text")));
        std::vector<Action> actions;
        if (jbool(s, "canSignIn"))
            actions.push_back({"Log In…", [id] { signIn(id); }});
        if (jbool(s, "canRetry"))
            actions.push_back({"Retry", [id] { call("serviceRetry", Json{{"id", id}}); }});
        if (jbool(s, "canSignOut")) {
            const bool mine = to == "profile";
            actions.push_back({mine ? "Disconnect…" : "Log Out…", [id, name, mine] {
                                   ask((mine ? "Disconnect " : "Log out of ") + name + "?", mine ? "What you play in this profile isn't scrobbled any more." : "This logs your Roon Server out, for every app that uses it.",
                                       {{"Cancel"}, {mine ? "Disconnect" : "Log Out", [id] { call("serviceSignOut", Json{{"id", id}}); }}});
                               }});
        }
        if (!actions.empty())
            rows.push_back(buttons(std::move(actions)));
    }
    if (rows.empty())
        rows.push_back(note("No services."));
    return rows;
}

Rows_ setup(State &st, FormDialog &)
{
    const Json &s = jget(prop("serverSettings"), "setup"), &account = jget(prop("serverSettings"), "account");
    const bool in = jstr(account, "status") == "LoggedIn";
    Rows_ rows = {head("Account"), fact("Signed in as", in ? jstr(account, "email") : "Not signed in")};
    if (in)
        rows.push_back(buttons({{"Log Out…", [] {
                                     ask("Log out of Roon?", "This signs your Roon Server out of its account, for every app that uses it. Nothing plays until someone logs in again.", {{"Cancel"}, {"Log Out", [] { call("accountSignOut"); }}});
                                 }}}));
    rows.push_back(head("Roon Server"));
    rows.push_back(field("server", "Server name", jstr(s, "name"), [](const std::string &n) { call("coreSetMachineName", Json{{"name", base::trimmed(n)}}); }));
    const auto on = [&](const char *key, const char *label, const char *method) {
        if (const Json &x = jget(s, key); jbool(x, "supported"))
            rows.push_back(check(label, jbool(x, "enabled"), [method](bool v) { call(method, Json{{"on", v}}); }));
    };
    on("remotes", "Accept connections from remotes", "coreSetEnableServer");
    on("squeezebox", "Enable Squeezebox support", "coreSetEnableSqueezebox");
    if (jbool(jget(s, "hqplayer"), "supported"))
        rows.push_back(buttons({{"Add HQPlayer…", [] { askText("Add HQPlayer", "Address:", "localhost", "Add", [](const std::string &h) { call("coreAddHqPlayer", Json{{"host", base::trimmed(h)}}); }); }}}, "HQPlayer", "HQPlayer is an upsampling multichannel audio player for Windows, Linux, and macOS. The address is the one of the computer that runs it. If it runs on your Roon Server itself, leave localhost."));
    if (const Json &sc = jget(s, "songcast"); jbool(sc, "supported")) {
        std::vector<Option> nets;
        for (const Json &x : asArray(jget(sc, "subnets")))
            nets.push_back({x.is_string() ? x.get<std::string>() : jstr(x, "name"), x.is_string() ? x : Json(jstr(x, "name"))});
        rows.push_back(choice("subnet", "Linn streaming subnet", nets, jget(sc, "subnet"), [](const Json &v) { call("coreSetSongcastSubnet", Json{{"subnet", v}}); }));
    }
    if (const Json &u = jget(s, "update"); jbool(u, "supported"))
        rows.push_back(choice("updates", "Updates", {{"Automatic: compatible updates", "AutoCompatible"}, {"Automatic: all updates", "AutoAlways"}, {"Ask before every update", "AskAlways"}}, jget(u, "mode"), [](const Json &v) { call("coreSetUpdateMode", Json{{"mode", v}}); }));
    rows.push_back(head("Roon OS"));
    const Json &os = prop("roonOs");
    rows.push_back(buttons({{jbool(os, "searching") ? "Searching…" : "Find Roon OS", [&st] {
                                 st.roonOs = true;
                                 call("roonOsScan");
                             }, !jbool(os, "searching")}}, "", jbool(os, "searching") ? "Make sure your Nucleus or Roon OS Server is turned on and connected to your network."
                                                               : st.roonOs && asArray(jget(os, "items")).empty() ? "No Roon OS device was found." : ""));
    for (const Json &d : asArray(jget(os, "items"))) {
        std::string more = jstr(d, "ip");
        for (const auto &[label, key] : {std::pair{", version ", "version"}, {", serial number ", "serial"}})
            if (!jstr(d, key).empty())
                more += label + jstr(d, key);
        rows.push_back(buttons({{"Open", [url = jstr(d, "url").empty() ? "http://" + jstr(d, "ip") + "/" : jstr(d, "url")] { openInBrowser(url); }}}, jstr(d, "name").empty() ? jstr(d, "model") : jstr(d, "name"), more));
    }
    rows.push_back(head("This Mac"));
    rows.push_back(pref("Roon Radio notifications", "radioNotifications"));
    return rows;
}

Rows_ arc(State &, FormDialog &)
{
    const Json &a = jget(prop("serverSettings"), "arc");
    if (!jbool(a, "supported"))
        return {note("Roon ARC is not available on this Server.")};
    const bool testing = jbool(a, "testing"), ready = jbool(a, "ready");
    const std::string status = jstr(a, "status");
    Rows_ rows = {head("Roon ARC", "Roon ARC lets you listen to your library away from home."), fact("Status", testing ? "Testing…" : ready ? "Ready" : "Not ready"),
        note(testing ? "Checking accessibility of Roon Server." : ready ? "Roon ARC can securely access your Roon Server."
             : status == "ManualPortInUse" ? std::format("Port {} is already in use. Either change the listening port or close any applications which may be using this port.", jint(a, "port"))
             : status == "NoInternet" ? "Unable to test Roon ARC access. Check your Internet connection."
             : "Roon ARC was unable to securely access your Roon Server.")};
    if (!testing && !ready && !jbool(a, "upnp"))
        rows.push_back(note("Please ensure UPnP is enabled on all routers so Roon can automatically configure your network for ARC."));
    for (const auto &[label, key] : {std::pair{"External address", "externalIp"}, {"Tailscale", "tailscaleText"}, {"Last test", "testStatus"}})
        if (!jstr(a, key).empty())
            rows.push_back(fact(label, jstr(a, key)));
    rows.push_back(buttons({{jbool(a, "testing") ? "Testing…" : "Perform Connectivity Test", [] { call("arcTestConnectivity"); }, !jbool(a, "testing")}}));
    rows.push_back(head("Listening port", "1024 to 65535, 0 for off, empty for automatic."));
    rows.push_back(field("port", "Port", jint(a, "port") ? std::to_string(jint(a, "port")) : "", [](const std::string &t) {
        const auto n = base::parseInt32(base::trimmed(t));
        call("arcSetPort", Json{{"port", n ? Json(*n) : Json(nullptr)}});
    }));
    rows.push_back(buttons({{"Reset", [] { call("arcSetPort", Json{{"port", nullptr}}); }}}));
    rows.push_back(head("Roon Server information"));
    const Json &server = jget(prop("serverSettings"), "server");
    for (const auto &[label, value] : {std::pair{"Hostname", text("coreName")}, {"MAC address", jstr(a, "mac")}, {"IPv6 address", jstr(a, "externalIpv6")},
                                       {"IPv4 address", jstr(a, "localIp").empty() ? jstr(server, "ipAddress") : jstr(a, "localIp")}})
        if (!value.empty())
            rows.push_back(fact(label, value));
    if (const std::string why = jstr(a, "reason"); !ready && why.find_first_not_of("{} \t\r\n") != std::string::npos) {
        rows.push_back(head("Diagnostics data for Roon Support"));
        rows.push_back(note(why));
        rows.push_back(buttons({{"Copy", [why] { copyText(why); }}}));
    }
    return rows;
}

void profileDialog(const Json &p)
{
    struct Draft {
        std::string name, birth, picture = {};
        bool noPicture = false;
    };
    const std::string born = jstr(p, "birthDate");
    auto st = std::make_shared<Draft>(Draft{jstr(p, "name"), born.size() == 8 ? born.substr(0, 4) + "-" + born.substr(4, 2) + "-" + born.substr(6) : born});
    const std::string oid = jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid");
    const std::string was = jstr(p, "image");
    showForm(oid.empty() ? "New Profile" : "Edit Profile", 420, oid.empty() ? 160 : 326, {}, [st, oid, was](FormDialog &d) {
        FormRow birth = field("birth", "Birth date", st->birth, [st](const std::string &t) { st->birth = base::trimmed(t); });
        birth.help = "YYYY-MM-DD, or empty. Your age and birthday are used to improve and personalize music recommendations. Roon never shares your age with anyone.";
        Rows_ rows = {needed(field("name", "Name", st->name, [st](const std::string &t) { st->name = t; }), d), birth};
        if (!oid.empty()) {
            const std::string shown = !st->picture.empty() ? "file:" + st->picture : st->noPicture ? "" : was;
            if (!shown.empty())
                addPicture(rows, shown, "Picture", d);
            rows.push_back(buttons({{"Choose Picture…", [st, &d] {
                                         if (const auto files = chooseFiles("Choose a picture (PNG or JPEG).", {"png", "jpg", "jpeg"}, false); !files.empty())
                                             st->picture = files[0], st->noPicture = false;
                                         d.redo();
                                     }}, {"Remove Picture", [st, &d] {
                                         st->picture.clear();
                                         st->noPicture = true;
                                         d.redo();
                                     }, !shown.empty()}}, shown.empty() ? "Picture" : "", st->picture.empty() ? st->noPicture && !was.empty() ? "It will be removed." : "" : macPath(st->picture)));
        }
        return rows;
    }, [st, oid, born](FormDialog &d) {
        d.button(oid.empty() ? "Create" : "Save", [st, oid, born] {
            if (base::trimmed(st->name).empty())
                return false;
            std::string birth;
            for (char c : st->birth)
                if (c >= '0' && c <= '9')
                    birth += c;
            if (!st->birth.empty() && (birth.size() != 8 || !base::Date::fromIsoString(birth.substr(0, 4) + "-" + birth.substr(4, 2) + "-" + birth.substr(6)).isValid())) {
                ask("Please enter a valid birth date.", "", {{"OK"}});
                return false;
            }
            Json a{{"name", base::trimmed(st->name)}};
            if (oid.empty() || birth != born)
                a["birthDate"] = birth;
            if (!oid.empty())
                a["oid"] = oid;
            if (!st->picture.empty())
                a["imagePath"] = st->picture;
            else if (st->noPicture)
                a["removeImage"] = true;
            call(oid.empty() ? "createProfile" : "editProfile", a);
            return true;
        });
        d.cancelButton();
    });
}

Rows_ profiles(State &, FormDialog &)
{
    std::vector<Option> all;
    Json now;
    for (const Json &p : asArray(prop("profiles"))) {
        all.push_back({jstr(p, "name"), jstr(p, "id")});
        if (jstr(p, "id") == text("profileId"))
            now = p;
    }
    return {head("Profiles", "Favorites, tags, history and playlists belong to a profile."), choice("profile", "Profile", all, text("profileId"), [](const Json &v) { call("profile", Json{{"id", v}}); }),
            buttons({{"New…", [] { profileDialog(Json::object()); }}, {"Edit…", [now] { profileDialog(now); }, now.is_object()}, {"Delete…", [now] {
                          ask("Are you sure you want to delete the profile “" + jstr(now, "name") + "”?", "Deleting this profile will destroy favorites, play history, and other data associated with this profile. This can not be undone.",
                              {{"Cancel"}, {"Permanently Delete", [oid = jstr(now, "oid").empty() ? jstr(now, "id") : jstr(now, "oid")] { call("deleteProfile", Json{{"oid", oid}}); }}});
                      }, now.is_object() && all.size() > 1}})};
}

Rows_ playActions(State &, FormDialog &)
{
    Rows_ rows = {head("Play actions", "The buttons of the play menu for each kind of item. The first one is the default.")};
    const Json &labels = jget(prop("playActions"), "labels");
    const auto label = [labels](const std::string &how) { return jstr(labels, how).empty() ? how : jstr(labels, how); };
    for (const Json &c : asArray(jget(prop("playActions"), "categories"))) {
        std::string list;
        for (const Json &i : asArray(jget(c, "items")))
            list += (list.empty() ? "" : ", ") + label(jstr(i));
        const auto set = [id = jstr(c, "id")](const Json &items) { setSetting("playActions", Json{{"id", id}, {"items", items}}); };
        // The ones in use first, in their order, then the others.
        const auto get = [id = jstr(c, "id")](const char *used) {
            Json out = Json::array();
            for (const Json &x : asArray(jget(prop("playActions"), "categories")))
                if (jstr(x, "id") == id) {
                    const Json items = asArray(jget(x, used));
                    for (const Json &i : items)
                        out.push_back({{"how", jstr(i)}, {"enabled", true}});
                    for (const Json &v : asArray(jget(x, "valid")))
                        if (std::find(items.begin(), items.end(), v) == items.end())
                            out.push_back({{"how", jstr(v)}, {"enabled", false}});
                }
            return out;
        };
        const auto put = [set](const Json &all) {
            Json items = Json::array();
            for (const Json &x : all)
                if (jbool(x, "enabled"))
                    items.push_back(jstr(x, "how"));
            set(items);
        };
        rows.push_back(buttons({{"Customize…", [name = jstr(c, "name"), get, put, label] {
                                     orderedList("Play Actions: " + name, "Those with a check mark are in the menu.", {"playActions"}, [get] { return get("items"); }, [label](const Json &x) { return label(jstr(x, "how")); }, put,
                                                 [get] { return get("defaults"); });
                                 }}}, jstr(c, "name"), list));
    }
    return rows;
}

// Artists or compositions merged into others, to part them again.
void showMerged(const std::string &title, const std::string &list, const std::string &kind)
{
    call("libraryMappingsLoad", Json{{"what", list}});
    const auto name = [](const Json &r, const char *side) { return base::jstrOr(jget(r, side), "name", jstr(jget(r, side), "title")); };
    const ListDialog l = listDialog(title, 460, 290, {{"Merged", 200, [name](const Json &r) { return name(r, "source"); }}, {"Into", 200, [name](const Json &r) { return name(r, "target"); }}}, true);
    const auto fill = [l, list, name] {
        const std::string q = base::toLowerAscii(base::trimmed(l.filter->text()));
        Json rows = Json::array();
        for (const Json &m : asArray(jget(prop("libraryMappings"), list)))
            if (q.empty() || base::toLowerAscii(name(m, "source") + "\n" + name(m, "target")).find(q) != std::string::npos)
                rows.push_back(m);
        const Json &all = prop("libraryMappings");
        l.note->set(jstr(all, "failed") == list ? "Roon couldn't load the list." : !jget(all, list.c_str()).is_array() || jstr(all, "loading") == list ? "Loading…"
                    : rows.empty() ? (q.empty() ? "Nothing is merged." : "Nothing found.") : "");
        l.table->rows.setList(std::move(rows));
    };
    l.filter->changed = fill;
    l.dialog->button("Done", {});
    l.dialog->sideButton("Unmerge", [l, kind] {
        Json sources = Json::array();
        for (const int i : l.table->selection())
            sources.push_back(jstr(jget(l.table->rows.row(i), "source"), "oid"));
        if (!sources.empty())
            call("unmerge", Json{{"kind", kind}, {"sources", sources}});
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->watch(std::set<std::string>{"libraryMappings"}, fill);
    l.dialog->layout();
    fill();
}

// The albums those files belong to.
void cleanUpAlbums()
{
    const ListDialog l = listDialog("Albums with Deleted or Unavailable Files", 560, 300, {{"Album", 180, [](const Json &r) { return jstr(r, "title"); }},
                                                                                           {"Artist", 130, [](const Json &r) { return jstr(r, "artist"); }},
                                                                                           {"Tracks", 210, [](const Json &r) {
                                                                                                std::string out;
                                                                                                for (const Json &t : asArray(jget(r, "tracks")))
                                                                                                    out += (out.empty() ? "" : ", ") + (t.is_string() ? t.get<std::string>() : "");
                                                                                                return out + (jstr(r, "more").empty() ? "" : " " + jstr(r, "more"));
                                                                                            }}}, false);
    const auto fill = [l] {
        const Json &all = prop("libraryMaintenance"), &list = jget(all, "cleanUp"), &file = jget(all, "export");
        l.note->set(!jstr(file, "text").empty() ? jstr(file, "text") : jstr(list, "note"));
        l.table->rows.setList(asArray(jget(list, "albums")));
        l.dialog->enable("Export to Excel", !jbool(file, "busy"));
    };
    l.dialog->button("Done", {});
    if (jbool(prop("coreFeatures"), "maintenanceExport"))
        l.dialog->sideButton("Export to Excel", [] {
            call("maintenanceExport");
            return false;
        });
    l.dialog->watch(std::set<std::string>{"libraryMaintenance"}, fill);
    l.dialog->layout();
    fill();
}

// What the library still knows of files that aren't there, each kind with its number: only the ones that are checked go.
void cleanUp()
{
    struct Kind {
        const char *key, *one, *more, *help;
    };
    static const Kind kinds[] = {
        {"deleted", "1 deleted file", "{} deleted files", "Deleted in Roon or from the disk, or removed from a streaming service."},
        {"unconfigured", "1 file without a storage location", "{} files without a storage location", "The storage location they belonged to no longer exists."},
        {"disabled", "1 file of a disabled storage location", "{} files of disabled storage locations", "The storage location or account they belong to is disabled."},
    };
    call("maintenanceLoad");
    auto ticked = std::make_shared<std::set<std::string>>();   // none at first, as in Roon
    const auto counted = [](const char *key) { return jint(jget(prop("libraryMaintenance"), "counts"), key); };
    const auto split = [](const std::string &key) {   // " 3 tracks, 2 images or PDFs."
        for (const Json &r : asArray(jget(jget(prop("libraryMaintenance"), "cleanUp"), "rows")))
            if (jstr(r, "key") == key && !jstr(r, "split").empty())
                return " " + jstr(r, "split") + ".";
        return std::string();
    };
    showForm("Clean Up Library", 440, 280, {"libraryMaintenance"}, [ticked, counted, split](FormDialog &) {
        Rows_ rows = {note("Roon forgets these files, with their edits and history. If the files come back, they are new to it.")};
        for (const Kind &k : kinds)
            if (const int n = counted(k.key); n > 0)
                rows.push_back(check(n == 1 ? std::string(k.one) : std::vformat(k.more, std::make_format_args(n)), ticked->contains(k.key), [ticked, key = k.key](bool on) { on ? void(ticked->insert(key)) : void(ticked->erase(key)); }, k.help + split(k.key)));
        if (!asArray(jget(jget(prop("libraryMaintenance"), "cleanUp"), "albums")).empty())
            rows.push_back(buttons({{"Show Albums…", [] { cleanUpAlbums(); }}}));
        if (rows.size() == 1)
            rows = {note(jget(prop("libraryMaintenance"), "counts").is_object() ? "Nothing to clean up." : "One moment…")};
        return rows;
    }, [ticked, counted](FormDialog &d) {
        d.button("Cancel", [] { return true; });   // Return does no harm
        d.sideButton("Clean Up", [ticked, counted] {
            Json a = Json::object();
            bool any = false;
            for (const Kind &k : kinds) {
                const bool on = counted(k.key) > 0 && ticked->contains(k.key);
                a[k.key] = on;   // all three: a call that names none cleans up everything
                any |= on;
            }
            any ? call("libraryCleanUp", a) : SysBeep(1);
            return any;
        });
    });
}

std::string hourText(int h) { return std::format("{} {}", h % 12 ? h % 12 : 12, h < 12 ? "AM" : "PM"); }

void workSchedule()
{
    struct Hours {
        int from, to;
        bool off;
    };
    const Json &now = jget(prop("libraryMaintenance"), "analysis");
    const auto st = std::make_shared<Hours>(jint(now, "scheduleStart") / 3600 % 24, jint(now, "scheduleEnd") / 3600 % 24, jbool(now, "scheduleDisabled"));
    showForm("Background Work", 400, 210, {}, [st](FormDialog &d) {
        std::vector<Option> hours;
        for (int h = 0; h < 24; ++h)
            hours.push_back({hourText(h), h});
        const auto pick = [st, &d](int Hours::*which) {
            return [st, &d, which](const Json &v) {
                (*st).*which = v.get<int>();
                d.redo();
            };
        };
        Rows_ rows = {note("Configure when your server can run background metadata updates and maintenance processes."),
                      check("Disable schedule (run continuously)", st->off, [st, &d](bool on) {
                          st->off = on;
                          d.redo();
                      })};
        if (!st->off) {
            rows.push_back(choice("from", "Start time", hours, st->from, pick(&Hours::from)));
            rows.push_back(choice("to", "End time", hours, st->to, pick(&Hours::to)));
        }
        return rows;
    }, [st](FormDialog &d) {
        d.button("Save", [st] {
            if (!st->off && (st->to - st->from + 24) % 24 < 4) {
                ask("The window must be at least 4 hours long.", "", {{"OK"}});
                return false;
            }
            call("analysisSet", Json{{"scheduleStart", st->from * 3600}, {"scheduleEnd", st->to * 3600}, {"scheduleDisabled", st->off}});
            return true;
        });
        d.cancelButton();
        d.sideButton("Defaults", [st, &d] {
            *st = {1, 5, false};
            d.redo();
            return false;
        });
    });
}

Rows_ library(State &, FormDialog &)
{
    const Json &maps = prop("libraryMappings"), &status = prop("libraryStatus"), &analysis = jget(prop("libraryMaintenance"), "analysis"), &can = jget(maps, "supported");
    if (!can.is_object() || can.empty())   // rows that come and go would move the others under the mouse
        return {head("Library"), note("One moment…")};
    const auto supported = [&](const char *what) { return jbool(can, what); };
    Rows_ rows = {head("Library", jint(status, "hiddenTrackCount") || jint(status, "hiddenAlbumCount") ? std::format("Hidden albums: {}, hidden tracks: {}", jint(status, "hiddenAlbumCount"), jint(status, "hiddenTrackCount")) : "")};
    rows.push_back(buttons({{"Import Settings…", [] { importSettings(); }}}, "", "Settings relating to how your music files are imported into Roon."));
    if (supported("genres"))
        rows.push_back(buttons({{"Genre Mappings…", [] { genreMappings(); }}}, "",
                               jget(jget(prop("libraryMaintenance"), "import"), "UseLocalGenres") == false ? "In order to use this feature, \"Use genres extracted from file tags\" must be enabled in Import Settings."
                                                                                                          : "Map genres embedded in your music files to genres within Roon."));
    if (supported("skippedFiles"))
        rows.push_back(buttons({{"Skipped Files…", [] { skippedFiles(); }}}, "", "See a list of files that Roon skipped while importing."));
    std::vector<Action> merged;
    if (supported("performers"))
        merged.push_back({"Merged Artists…", [] { showMerged("Merged Artists", "artists", "artist"); }});
    if (supported("works"))
        merged.push_back({"Merged Compositions…", [] { showMerged("Merged Compositions", "works", "work"); }});
    if (!merged.empty())
        rows.push_back(buttons(merged, "", "See what you merged, and take it apart again."));
    rows.push_back(buttons({{"Clean Up Library…", [] {
                                 cleanUp();
                             }}}));
    if (jbool(analysis, "supported")) {
        const std::string speed = jstr(analysis, "speed");
        rows.push_back(head("Audio analysis", "Music files in your library are analyzed to enable volume leveling, crossfade, and waveform displays."));
        if (jbool(analysis, "working"))
            rows.push_back(note(std::format("{} of {} analyzed. {}", jint(analysis, "completedItems"), jint(analysis, "totalItems"), jstr(analysis, "pausedUntilText"))));
        // One menu for what it runs at and when.
        std::vector<Option> speeds = {{"Scheduled", Json{{"speed", "Scheduled"}}}, {"Off", Json{{"speed", "Off"}}}, {"Throttled", Json{{"speed", "Normal"}}}};
        for (int n = 1; n <= (jbool(analysis, "parallelSupported") ? std::max(1, jint(analysis, "parallelMax")) : 1); ++n)
            speeds.push_back({std::format("Fast ({} core{})", n, n == 1 ? "" : "s"), Json{{"speed", "Fast"}, {"parallel", n}}});
        FormRow background = choice("background", "Background", speeds, speed == "Fast" ? Json{{"speed", "Fast"}, {"parallel", std::max(1, jint(analysis, "parallel"))}} : Json{{"speed", speed}}, [](const Json &v) {
            const auto send = [v] { call("analysisSet", v); };
            if (jstr(v, "speed") == "Off")
                ask("Turn off background audio analysis?", "Crossfading, volume leveling, and waveform displays depend on audio analysis. Disabling background analysis may cause them to stop working.", {{"Cancel"}, {"Turn Off", send}});
            else if (jstr(v, "speed") == "Fast")
                ask("Turn on fast audio analysis?", "Fast audio analysis requires substantial resources and may cause your PC's fan to run.", {{"Cancel"}, {"Turn On", send}});
            else
                send();
        });
        background.help = speed == "Scheduled" ? "Audio files will be analyzed according to your background work schedule." : "Analysis can happen at any time, including during playback.";
        rows.push_back(std::move(background));
        if (jbool(analysis, "onDemandSupported"))
            rows.push_back(choice("ondemand", "On demand", {{"Off", "Off"}, {"Normal", "Normal"}, {"Fast", "Fast"}}, jget(analysis, "onDemand"), [](const Json &v) {
                const auto send = [v] { call("analysisSet", Json{{"onDemand", v}}); };
                if (v != Json("Off"))
                    return send();
                ask("Turn off on-demand audio analysis?", "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working.", {{"Cancel"}, {"Turn Off", send}});
            }));
        const int from = jint(analysis, "scheduleStart") / 3600 % 24, to = jint(analysis, "scheduleEnd") / 3600 % 24;
        std::string when = jbool(analysis, "scheduleDisabled") ? "Schedule disabled." : "Current schedule: " + hourText(from) + " to " + hourText(to) + ".";
        if (jbool(analysis, "stale"))
            when += "\nBackground work hasn't run in 7+ days! Consider adjusting your schedule.";
        rows.push_back(head("Background work", "When the server updates metadata and does its maintenance."));
        rows.push_back(buttons({{"Schedule…", workSchedule}}, "", when));
    }
    return rows;
}

// How a backup goes and how the last one went, in Roon's words.
std::string backupText(const Json &st)
{
    static const std::map<std::string, std::string> states = {{"Preparing", "Snapshotting databases for backup. This can take a few minutes or an hour, depending on the size of your Roon library."}, {"Restarting", "Unstalling after network issues"}, {"CleaningUp", "Cleaning up"}, {"RemovingOldBackups", "Removing old backups"}, {"RemovingOld", "Removing old backups"},
                                                              {"NetworkDelayed", "Stalled due to network issues"}},
        errors = {{"Unauthorized", "Unable to create backup directory"}, {"MusicPlaying", "Roon cannot start a backup while music is playing"}, {"AlreadyInProgress", "Another backup has already started"},
                  {"NotFound", "Cannot find the backup directory"}, {"NetworkError", "Unable to connect, please check your internet connection"}, {"NetworkTimeout", "Unable to connect, please check your internet connection"},
                  {"NotAvailable", "Backup directory not available"}, {"QuotaExceeded", "Selected drive is full"}, {"UnexpectedError", "Error backing up database"}};
    const auto said = [](const auto &map, const std::string &key) {
        const auto at = map.find(key);
        return at == map.end() ? key : at->second;
    };
    std::string out;
    const auto line = [&](const std::string &t) { out += (out.empty() ? "" : "\n") + t; };
    if (const std::string state = jstr(st, "state"); state == "Copying" || state == "Transferring")
        line(std::format("Backing up, {}%", int(std::lround(jdouble(st, "percent")))));
    else if (!state.empty() && state != "Idle" && state != "None")
        line(said(states, state));
    const double failed = jdouble(st, "lastFailedMs"), done = jdouble(st, "lastSuccessMs");
    if (failed > 0 && failed >= done)
        line("Backup failed at " + dayAndTime(failed) + (jstr(st, "lastFailedError").empty() ? "" : ": " + said(errors, jstr(st, "lastFailedError"))));
    else if (done > 0)
        line("Last successful backup at " + dayAndTime(done));
    if (jbool(st, "retentionStalled"))
        line("Old backups are no longer being removed from this destination. Check that Roon can read and write every file there.");
    return out;
}

Rows_ backups(State &, FormDialog &)
{
    const Json &b = prop("backups"), &now = jget(b, "immediate");
    Rows_ rows = {head("Scheduled backups")};
    if (asArray(jget(b, "schedules")).empty())
        rows.push_back(note("You do not have any scheduled backups configured."));
    for (const Json &s : asArray(jget(b, "schedules"))) {
        const std::string oid = jstr(s, "oid");
        const int at = jint(s, "secondsAfterMidnightLocal"), days = std::max(1, jint(s, "secondsBetweenBackups") / 86400);
        rows.push_back(note(std::format("{}\nEvery {} at {}:{:02} {}, {} kept.", jstr(jget(s, "location"), "path"), days == 1 ? "day" : std::to_string(days) + " days", at / 3600 % 12 ? at / 3600 % 12 : 12, at / 60 % 60, at < 43200 ? "AM" : "PM", jint(s, "backupsKept"))));
        if (const std::string how = backupText(jget(s, "status").is_object() ? jget(s, "status") : s); !how.empty())
            rows.push_back(note(how));
        rows.push_back(buttons({{"Edit…", [s] { backupSchedule(s); }},
                                {"Back Up Now…", [oid] { ask("Back up the database now?", "Playback will stop and Roon will be unavailable for a few minutes before the backup starts.", {{"Back Up", [oid] { call("backupNowAutomatic", Json{{"oid", oid}}); }}, {"Cancel"}}); }},
                                {"Restore or Clean…", [at = jstr(jget(s, "location"), "oid")] {
                                     call("backupsFind", Json{{"location", at}});
                                     backupList(at);
                                 }, !jstr(jget(s, "location"), "oid").empty() && jbool(b, "restoreSupported")},
                                {"Remove…", [oid] {
                                     ask("Are you sure you want to remove this backup destination?", "This will not remove any backup files.", {{"Cancel"}, {"Remove", [oid] { call("backupScheduleRemove", Json{{"oid", oid}}); }}});
                                 }}}));
    }
    rows.push_back(buttons({{"Add a Schedule…", [] { backupSchedule(Json::object()); }}}));
    rows.push_back(head("Backup now", "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts."));
    if (const std::string how = backupText(now); !how.empty())
        rows.push_back(note(how));
    rows.push_back(buttons({{"Choose Folder…", [] {
                                 chooseCoreFolder(true, [](const std::string &entry, const std::string &path) {
                                     ask("Back up the database now?", "To " + path + ".\nPlayback will stop and Roon will be unavailable for a few minutes before the backup starts.", {{"Back Up", [entry] {
                                                                                  call("backupNowManual", Json{{"entry", entry}});
                                                                                  releaseFolders();
                                                                              }}, {"Cancel", releaseFolders}});
                                 });
                             }}}));
    if (jbool(b, "restoreSupported")) {
        rows.push_back(head("Restore or delete", jstr(jget(b, "restore"), "text")));
        rows.push_back(buttons({{"Find Backups…", [] {
                                     chooseCoreFolder(true, [](const std::string &entry, const std::string &) {
                                         call("backupsFind", Json{{"location", entry}});
                                         backupList(entry);
                                     });
                                 }}}));
    }
    if (const std::string deleting = jstr(jget(b, "deleting"), "text"); !deleting.empty())
        rows.push_back(note(deleting));
    return rows;
}

Rows_ extensions(State &, FormDialog &)
{
    Rows_ rows = {head("Extensions"), setting("Approve Loom's own extensions by itself", "autoApproveExtensions"),
                  buttons({{"Authorizations…", [] { authorizations(); }}})};
    if (asArray(prop("extensions")).empty())
        rows.push_back(note("No extensions found."));
    for (const Json &e : asArray(prop("extensions"))) {
        const std::string oid = jstr(e, "oid");
        const std::string act = jbool(e, "needsAuthorization") || jbool(e, "userDisabled") ? "Enable" : jbool(e, "needsPairing") ? "Pair" : "Disable";
        std::vector<Action> actions = {{act, [oid, act] { call(act == "Enable" ? "authorizeExtension" : act == "Pair" ? "pairExtension" : "deauthorizeExtension", Json{{"oid", oid}}); }}};
        if (jbool(e, "supportsSettings"))
            actions.push_back({"Settings…", [oid] { extensionSettings(oid); }});
        rows.push_back(buttons(std::move(actions), jstr(e, "name"), jstr(e, "version") + (jstr(e, "status").empty() ? "" : "\n" + jstr(e, "status"))));
    }
    return rows;
}

Rows_ about(State &, FormDialog &)
{
    const Json &u = prop("updates"), &s = jget(prop("serverSettings"), "server");
    Rows_ rows = {head("Roon Server"), fact("Version", jstr(u, "current").empty() ? text("coreVersion") : jstr(u, "current"))};
    for (const auto &[label, key] : {std::pair{"Hardware", "hardwareModel"}, {"Serial number", "serialNumber"}, {"Vendor version", "vendorVersion"}, {"IP address", "ipAddress"}})
        if (!jstr(s, key).empty())
            rows.push_back(fact(label, jstr(s, key)));
    if (jbool(prop("coreVersionMismatch"), "active"))
        rows.push_back(buttons({{"Details…", versionMismatch}}, "", "The server and this client are not on the same version."));
    const std::string state = jstr(u, "status");
    const bool off = !jbool(u, "supported") || jbool(u, "disabled");
    rows.push_back(head("Updates", off ? "" : updateText(u)));
    std::vector<Action> actions = {{"Check for Updates", [] { call("updatesCheck"); }, !off && state != "checking" && state != "downloading" && state != "installing"}};
    if (state == "available")
        actions.push_back({"Install", [] { call("updatesInstall"); }});
    if (state == "pending")
        actions.push_back({"Relaunch", [] { call("updatesRelaunch"); }});
    if (jbool(u, "hasChangeLog"))
        actions.push_back({"Change Log…", [] {
                               call("updatesChangeLog");
                               showForm("Change Log", 480, 320, {"updates"}, [](FormDialog &) {
                                   const std::string log = jstr(prop("updates"), "changeLog");
                                   return Rows_{note(log.empty() ? "Loading…" : log)};
                               });
                           }});
    rows.push_back(buttons(std::move(actions)));
    if (const Json bridges = asArray(jget(prop("roonBridges"), "items")); !bridges.empty()) {
        rows.push_back(head("Roon Bridges"));
        for (const Json &b : bridges) {
            const Json &its = jget(b, "updates");
            const auto act = [id = jstr(b, "uniqueId")](const char *action) { return [id, action] { call("roonBridgeUpdate", Json{{"uniqueId", id}, {"action", action}}); }; };
            rows.push_back(fact(jstr(b, "machineName"), (jbool(b, "connected") ? "Connected, " : "Offline, ") + jstr(b, "ipAddress") + ", " + jstr(b, "osVersion")));
            if (const std::string v = jstr(jget(its, "currentVersion"), "displayValue"); !v.empty())
                rows.push_back(fact("Version", v));
            std::vector<Action> doing;
            if (jbool(its, "supported"))
                doing.push_back({"Check for Updates", act("check"), jstr(its, "status") != "checking"});
            if (jbool(its, "installVisible"))
                doing.push_back({"Install", act("install")});
            if (jbool(its, "relaunchVisible"))
                doing.push_back({"Relaunch", act("relaunch")});
            if (!doing.empty())
                rows.push_back(buttons(std::move(doing), "", updateText(its)));
        }
        rows.push_back(buttons({{"Refresh", [] { call("roonBridgesRefresh"); }}}));
    }
    rows.push_back(head("Loom Legacy"));
    rows.push_back(fact("Version", LOOM_VERSION));
    return rows;
}

struct Panel {
    const char *title;
    Rows_ (*rows)(State &, FormDialog &);
    std::set<std::string> props;
    std::vector<const char *> load = {};   // what it asks the Core for as it opens
};

const std::vector<Panel> &panels()
{
    static const std::vector<Panel> all = {
        {"General", general, {"serverSettings", "coreName", "prefs", "corePrefs", "composerCredits", "artistExtras", "continueListening", "showTrackNumbers", "showPlaylistLinks", "showTagLinks", "subgenreOrder", "playlistsSort", "railPlaylistsSort", "listenLaterOnHome", "listenLaterPrefs"}, {"essentialsHiddenCount"}},
        {"Storage", storage, {"storage"}},
        {"Services", services, {"serviceLogins"}},
        {"Setup", setup, {"serverSettings", "roonOs", "prefs"}},
        {"Roon ARC", arc, {"serverSettings"}},
        {"Profiles", profiles, {"profiles", "profileId"}},
        {"Play Actions", playActions, {"playActions"}},
        {"Library", library, {"libraryMaintenance", "libraryMappings", "libraryStatus"}, {"maintenanceLoad", "importSettingsLoad", "libraryMappingsLoad"}},
        {"Audio", [](State &s, FormDialog &d) { return audioRows(s.devices, [&d] { d.redo(); }); }, {"audioDevices", "raatEndpoint", "serverSettings"}},
        {"Displays", [](State &, FormDialog &) { return displayRows(); }, {"displays", "webDisplayUrl", "currentZone"}},
        {"Backups", backups, {"backups"}},
        {"Extensions", extensions, {"extensions", "autoApproveExtensions"}},
        {"About", about, {"updates", "serverSettings", "roonBridges", "coreVersion", "coreVersionMismatch"}}};
    return all;
}

} // namespace

void preferences(const std::string &panel)
{
    static size_t shown = 0;   // the one that was open last
    for (size_t i = 0; i < panels().size(); ++i)
        if (panel == panels()[i].title)
            shown = i;
    const auto load = [] {
        call("coreLoad");
        for (const char *what : panels()[shown].load)
            call(what);
    };
    load();
    auto state = std::make_shared<State>();
    showForm("Preferences", 600, std::min(dialogRoom(), 500), {}, [state](FormDialog &d) { return panels()[shown].rows(*state, d); }, [load](FormDialog &d) {
        d.oneSize = true;   // the same for every panel
        auto *list = d.add<CheckList>();
        std::vector<CheckList::Line> lines;
        for (const Panel &p : panels())
            lines.push_back({p.title, "", -1});
        list->set(std::move(lines));
        list->setCurrent(int(shown));
        list->picked = [&d](int i) {
            if (size_t(i) == shown)
                return;
            d.form->commit();
            shown = size_t(i);
            for (const char *what : panels()[shown].load)
                call(what);
            d.form->restart();
            d.redo();
        };
        d.framed = {list};
        d.button("Done", {});
        // What was asked for without a connection was lost.
        d.watch({"internalLink"}, [load, there = text("internalLink") == "connected"]() mutable {
            if (const bool now = text("internalLink") == "connected"; std::exchange(there, now) != now && now)
                load();
        });
        d.watch([](const std::set<std::string> &names) { return std::any_of(names.begin(), names.end(), [](const std::string &n) { return panels()[shown].props.contains(n); }); }, [&d] { d.redo(); });
        d.arrange = [&d, list](Rect r) {
            list->place(rect(r.left, r.top, r.left + 120, r.bottom));
            d.form->place(rect(r.left + 126, 1, d.size().right, r.bottom + 4));
        };
    });
}

} // namespace loom::macos9
