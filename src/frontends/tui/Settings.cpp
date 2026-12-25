// Settings: the tab list (Roon's order) and one panel per tab, built from the settings props.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <tuple>
#include <cmath>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
} // namespace

PRow App::prefToggle(const std::string &label, const std::string &key, const std::string &help)
{
    const bool on = jbool(m_store.prop("prefs"), key);
    PRow r = pToggle(label, on, [this, key, on] { m_ipc.call("setSetting", Json{{"key", "prefs." + key}, {"value", !on}}); });
    if (!help.empty())
        r.right = "";
    return r;
}

PRow App::settingToggle(const std::string &label, const std::string &key)
{
    const Json &v = m_store.prop(key);
    const bool cur = v.is_boolean() && v.get<bool>();
    return pToggle(label, cur, [this, key, cur] { m_ipc.call("setSetting", Json{{"key", key}, {"value", !cur}}); });
}

void App::openChoice(const std::string &title, const std::vector<std::pair<std::string, Json>> &opts, const std::function<void(const Json &)> &chosen)
{
    std::vector<MenuItem> items;
    for (const auto &[label, v] : opts) {
        const Json val = v;
        items.push_back({label, 0, [chosen, val] { chosen(val); }});
    }
    openMenu(title, std::move(items));
}

void App::openSettings(const std::string &tab)
{
    static const std::pair<const char *, const char *> tabs[] = {
        {"general", "General"}, {"storage", "Storage"}, {"services", "Services"}, {"setup", "Setup"}, {"arc", "Roon ARC"}, {"profiles", "Profiles"}, {"playactions", "Play actions"},
        {"library", "Library"}, {"audio", "Audio"}, {"displays", "Displays"}, {"backups", "Backups"}, {"extensions", "Extensions"}, {"about", "About"}, {"keys", "Keyboard shortcuts"}};
    // Loom ARC: the account and playback of this device, and what the ARC app knows of the others.
    static const std::pair<const char *, const char *> arcTabs[] = {
        {"account", "Account"}, {"playback", "Playback and downloads"}, {"general", "General"}, {"playactions", "Play actions"}, {"about", "About"}, {"keys", "Keyboard shortcuts"}};
    if (!tab.empty()) {
        if (tab == "general") openSettingsGeneral();
        else if (tab == "storage") openSettingsStorage();
        else if (tab == "services") openSettingsServices();
        else if (tab == "setup") openSettingsSetup();
        else if (tab == "arc") openSettingsArc();
        else if (tab == "profiles") openSettingsProfiles();
        else if (tab == "playactions") openSettingsPlayActions();
        else if (tab == "library") openSettingsLibrary();
        else if (tab == "audio") openAudioDevices();
        else if (tab == "displays") openDisplays();
        else if (tab == "backups") openSettingsBackups();
        else if (tab == "extensions") openSettingsExtensions();
        else if (tab == "about") openSettingsAbout();
        else if (tab == "keys") openHelp();
        else if (tab == "account") openSettingsAccount();
        else if (tab == "playback") openSettingsPlayback();
        return;
    }
    pushPanel("Settings", [this](std::vector<PRow> &rows) {
        auto add = [&](const auto &list) {
            for (const auto &[id, name] : list)
                rows.push_back(pItem(name, "", [this, id = std::string(id)] { openSettings(id); }));
        };
        if (arcMode())
            add(arcTabs);
        else
            add(tabs);
    }, "Enter: open   Esc: close");
}

// --- General -----------------------------------------------------------------------------------------------------------

void App::openSettingsGeneral()
{
    pushPanel("Settings: General", [this](std::vector<PRow> &rows) {
        const Json &cp = m_store.prop("corePrefs");
        const Json &ss = m_store.prop("serverSettings");
        if (!arcMode()) {   // ARC: on the Account page
            rows.push_back(pHead("Server"));
            rows.push_back(pField("Roon Server", s(jget(ss, "server"), "name").empty() ? m_store.propStr("coreName") : s(jget(ss, "server"), "name"), nullptr));
            rows.push_back(pItem("Disconnect", "", [this] { m_ipc.call("disconnectCore"); }));
        }
        rows.push_back(pHead("Library"));
        rows.push_back(prefToggle("Show hidden tracks and albums", "showHidden"));
        rows.push_back(pText("Hidden tracks and albums are not shown in Roon by default.", true));
        rows.push_back(prefToggle("Folder browser shows cover art when available", "folderArt"));
        const std::string cc = m_store.propStr("composerCredits");
        rows.push_back(pField("Show composer credits", cc == "less" ? "Less" : cc == "more" ? "More" : cc == "always" ? "Always" : "Default", [this] {
            openChoice("Show composer credits", {{"Less", "less"}, {"Default", "default"}, {"More", "more"}, {"Always", "always"}},
                       [this](const Json &v) { m_ipc.call("setSetting", Json{{"key", "composerCredits"}, {"value", v}}); });
        }));
        if (feature("essentials"))
            rows.push_back(pItem("Show Essentials for all artists", "", [this] { m_ipc.call("essentialsShowAll"); }));
        rows.push_back(pItem("Languages for artist and album names", "", [this] { openNameLanguages(); }));
        rows.push_back(pItem("Editorial sources", "", [this] { openEditorialSources(); }));
        rows.push_back(pHead("Album page"));
        rows.push_back(settingToggle("Show track numbers", "showTrackNumbers"));
        rows.push_back(settingToggle("Show playlist links", "showPlaylistLinks"));
        rows.push_back(settingToggle("Show tag links", "showTagLinks"));
        rows.push_back(prefToggle("Show library counts for recordings", "libraryCounts"));
        rows.push_back(pItem("Customize album display", "", [this] { openAlbumDisplay(); }));
        if (feature("essentials")) {
            rows.push_back(pHead("Artist page"));
            rows.push_back(prefToggle("Show Drops creation suggestions", "dropsCreationSuggestions"));
        }
        rows.push_back(pHead("Sorting"));
        // ST-29 / LB-37: the list re-queries when these change (loomd does it).
        for (const auto &[title, key, dflt, opts] : std::vector<std::tuple<std::string, std::string, std::string, std::vector<std::pair<std::string, std::string>>>>{
                 {"Album dates for sorting", "albumDates", "original", {{"Original release date", "original"}, {"Release date", "release"}}},
                 {"Name for artist sorting", "artistSort", "first", {{"First name", "first"}, {"Last name", "last"}}},
                 {"Name for composer sorting", "composerSort", "last", {{"First name", "first"}, {"Last name", "last"}}},
                 {"Name for compilation sorting", "compilationSort", "title", {{"Use album title", "title"}, {"Use \"Various Artists\"", "various"}}}}) {
            const Json &pr = m_store.prop("prefs");
            const std::string cur = jstr(pr, key.c_str()).empty() ? dflt : jstr(pr, key.c_str());
            std::string label;
            for (const auto &o : opts)
                if (o.second == cur)
                    label = o.first;
            rows.push_back(pField(title, label, [this, title, key, opts] {
                std::vector<std::pair<std::string, Json>> o;
                for (const auto &x : opts)
                    o.push_back({x.first, Json(x.second)});
                openChoice(title, o, [this, key](const Json &v) { m_ipc.call("setSetting", Json{{"key", "prefs." + key}, {"value", v}}); });
            }));
        }
        const Json &sg = m_store.prop("subgenreOrder");
        rows.push_back(pField("Subgenres sort", std::string(jstr(sg, "order") == "name" ? "Name" : "Albums") + (jbool(sg, "ascending") ? " ▲" : " ▼"), [this, sg] {
            openChoice("Subgenres sort", {{"Albums, most first", Json{{"order", "albums"}, {"ascending", false}}}, {"Name, A to Z", Json{{"order", "name"}, {"ascending", true}}}},
                       [this](const Json &v) { m_ipc.call("setSetting", Json{{"key", "subgenreOrder"}, {"value", v}}); });
        }));
        for (const char *key : {"playlistsSort", "railPlaylistsSort"}) {
            const Json &ps = m_store.prop(key);
            const std::string k = key;
            rows.push_back(pField(k == "playlistsSort" ? "My Playlists sort" : "Playlists in the rail sort", s(ps, "key") + (jbool(ps, "ascending") ? " ▲" : " ▼"), [this, k] {
                std::vector<std::pair<std::string, Json>> o;
                for (const char *kk : {"name", "tracks", "length", "modified"})
                    o.push_back({kk, Json{{"key", kk}}});
                openChoice("Sort playlists by", o, [this, k](const Json &v) { m_ipc.call("setSetting", Json{{"key", k}, {"value", v}}); });
            }));
        }
        rows.push_back(pHead("Listen Later"));
        rows.push_back(settingToggle("Show Listen Later on Home", "listenLaterOnHome"));
        if (!feature("coreAdmin"))   // the rest are the server's own settings
            return;
        const Json &ll = m_store.prop("listenLaterPrefs");
        rows.push_back(pItem("Customize when items are marked as played", std::to_string(jint(ll, "duration") / 60) + " min, " + std::to_string(int(std::lround(jdouble(ll, "percent") * 100))) + "%", [this, ll] {
            std::vector<std::pair<std::string, Json>> o;
            for (int m : {1, 2, 5, 10, 15, 20, 30})
                o.push_back({std::to_string(m) + " minutes of playing", Json{{"key", "duration"}, {"value", m * 60}}});
            for (double p : {0.1, 0.25, 0.5, 0.75, 0.9})
                o.push_back({std::to_string(int(p * 100)) + "% of the item", Json{{"key", "percent"}, {"value", p}}});
            openChoice("Mark as played after", o, [this](const Json &v) { m_ipc.call("listenLaterThreshold", v); });
        }));
        rows.push_back(pHead("Streaming content preferences"));
        const Json &st = jget(ss, "streaming");
        if (jbool(st, "supported")) {
            std::string cur;
            for (const auto &o : jget(st, "options"))
                if (jstr(o, "value") == jstr(st, "value"))
                    cur = s(o, "label");
            const Json opts = jget(st, "options");
            rows.push_back(pField("Streaming service preference", cur, [this, opts] {
                std::vector<std::pair<std::string, Json>> o;
                for (const auto &x : opts)
                    o.push_back({s(x, "label"), jget(x, "value")});
                openChoice("Streaming service preference", o, [this](const Json &v) { m_ipc.call("corePreferredStreamingService", Json{{"value", v}}); });
            }));
        }
        rows.push_back(pToggle("Prefer edited versions (\"Clean\")", jbool(cp, "preferEdited"), [this, on = jbool(cp, "preferEdited")] { m_ipc.call("corePref", Json{{"key", "preferEdited"}, {"value", !on}}); }));
        rows.push_back(pText("This does not block access to explicit content.", true));
        rows.push_back(pField("MQA preference", s(cp, "mqa"), [this] {
            openChoice("MQA preference", {{"Prefer MQA over anything else", "Prefer"}, {"Treat MQA as better than CD quality, but not as good as lossless hi-res content", "Default"},
                                          {"Treat MQA as worse than CD quality, but not as bad as lossy codecs", "Avoid"}, {"Prefer anything else over MQA", "ReallyAvoid"}},
                       [this](const Json &v) { m_ipc.call("corePref", Json{{"key", "mqa"}, {"value", v}}); });
        }));
    }, "Enter / Space: change   Esc: back");
}

void App::openAlbumDisplay()
{
    pushPanel("Customize album display", [this](std::vector<PRow> &rows) {
        static const std::pair<const char *, const char *> keys[] = {
            {"albumFavorite", "Favorite"}, {"albumBanned", "Banned"}, {"albumListenLater", "Listen Later"}, {"albumPick", "Pick badge"}, {"albumRating", "Rating"},
            {"albumInLibrary", "In library"}, {"albumTidal", "TIDAL"}, {"albumQobuz", "Qobuz"}, {"albumKkbox", "KKBOX"}, {"albumNugs", "nugs"}, {"albumMqa", "MQA"},
            {"albumExplicit", "Explicit"}, {"albumCompilation", "Compilation"}, {"albumLive", "Live"}, {"albumBootleg", "Bootleg"}, {"albumFormat", "Format"},
            {"albumLoudness", "Dynamic range"}, {"albumVersion", "Version"}};
        for (const auto &[k, label] : keys)
            rows.push_back(prefToggle(label, k));
    }, "Enter / Space: show or hide this on album cells   Esc: back");
}

void App::openNameLanguages()
{
    pushPanel("Languages for artist and album names", [this](std::vector<PRow> &rows) {
        const Json list = m_store.prop("nameLanguages");
        if (!list.is_array())
            return;
        for (size_t i = 0; i < list.size(); ++i) {
            const size_t idx = i;
            rows.push_back(pToggle(s(list[i], "native"), jbool(list[i], "enabled"), [this, list, idx] {
                Json l = list;
                l[idx]["enabled"] = !jbool(l[idx], "enabled");
                m_ipc.call("setSetting", Json{{"key", "nameLanguages"}, {"value", l}});
            }));
            rows.back().alt = [this, list, idx] {
                std::vector<MenuItem> items;
                if (idx > 0)
                    items.push_back({"Move up", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx - 1]); m_ipc.call("setSetting", Json{{"key", "nameLanguages"}, {"value", l}}); }});
                if (idx + 1 < list.size())
                    items.push_back({"Move down", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx + 1]); m_ipc.call("setSetting", Json{{"key", "nameLanguages"}, {"value", l}}); }});
                openMenu("Language", std::move(items));
            };
        }
    }, "Enter / Space: use it   M: move up or down   Esc: back");
}

void App::openEditorialSources()
{
    pushPanel("Editorial sources", [this](std::vector<PRow> &rows) {
        const Json list = m_store.prop("editorialList");
        if (!list.is_array())
            return;
        for (size_t i = 0; i < list.size(); ++i) {
            const size_t idx = i;
            rows.push_back(pToggle(s(list[i], "name"), jbool(list[i], "enabled"), [this, list, idx] {
                Json l = list;
                l[idx]["enabled"] = !jbool(l[idx], "enabled");
                m_ipc.call("setSetting", Json{{"key", "editorialList"}, {"value", l}});
            }));
            rows.back().alt = [this, list, idx] {
                std::vector<MenuItem> items;
                if (idx > 0)
                    items.push_back({"Move up", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx - 1]); m_ipc.call("setSetting", Json{{"key", "editorialList"}, {"value", l}}); }});
                if (idx + 1 < list.size())
                    items.push_back({"Move down", 0, [this, list, idx] { Json l = list; std::swap(l[idx], l[idx + 1]); m_ipc.call("setSetting", Json{{"key", "editorialList"}, {"value", l}}); }});
                openMenu("Source", std::move(items));
            };
        }
    }, "Enter / Space: use it   M: move up or down   Esc: back");
}

// --- Storage -----------------------------------------------------------------------------------------------------------

namespace {
std::string agoText(double ms)
{
    if (ms <= 0)
        return "Never scanned";
    const double mins = (double(std::time(nullptr)) * 1000.0 - ms) / 60000.0;
    if (mins < 2)
        return "Last scanned: just now";
    if (mins < 120)
        return "Last scanned: " + std::to_string(int(mins)) + " minutes ago";
    if (mins < 2880)
        return "Last scanned: " + std::to_string(int(mins / 60)) + " hours ago";
    return "Last scanned: " + std::to_string(int(mins / 1440)) + " days ago";
}
} // namespace

void App::openSettingsStorage()
{
    pushPanel("Settings: Storage", [this](std::vector<PRow> &rows) {
        const Json &st = m_store.prop("storage");
        rows.push_back(pHead("Folders"));
        addWrapped(rows, "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library.", true);
        rows.push_back(pItem("Add folder", "", [this] { openStorageBrowse([this](const std::string &entry) { openStorageOptions(Json::object(), entry); }); }));
        rows.push_back(pItem("Add network share", "", [this] { openAddShare(); }));
        for (const auto &l : jget(st, "locations")) {
            const Json loc = l;
            std::string line;
            if (jbool(l, "isScanning"))
                line = "Scanning now...";
            else if (!jbool(l, "isOnline"))
                line = s(l, "offlineReason").empty() ? std::string("Offline") : s(l, "offlineReason");
            else if (jbool(l, "realTime"))
                line = "Watching for new files in real time";
            else
                line = agoText(jdouble(l, "lastScanMs"));
            if (jint(l, "musicFileCount") && jbool(l, "isOnline"))
                line += " · " + std::to_string(jint(l, "musicFileCount")) + " tracks imported";
            rows.push_back(pItem(s(l, "name") + (s(l, "path").empty() ? "" : "  " + s(l, "path")), line, [this, loc] { openStorageMenu(loc); }, [this, loc] { openStorageMenu(loc); }));
        }
        const Json &it = jget(st, "itunes");
        if (jbool(it, "supported") && jget(it, "locations").is_array() && !jget(it, "locations").empty()) {
            rows.push_back(pHead("iTunes Libraries (Roon 1.2 and older)"));
            for (const auto &l : jget(it, "locations")) {
                const std::string oid = jstr(l, "oid");
                rows.push_back(pItem(s(l, "name"), jbool(l, "isOnline") ? "Remove" : s(l, "offlineReason"), [this, oid] {
                    confirm("Roon has a new and improved way to import your iTunes library and playlists. You can continue to use Roon's previous iTunes integration for now, but this functionality is no longer available to new users and may eventually be phased out. Finally, because our older iTunes functionality has been replaced, removing this iTunes library from Roon cannot be undone. Remove it anyway? (y/n)", [this, oid] { m_ipc.call("storageRemove", Json{{"oid", oid}}); });
                }));
            }
        }
        rows.push_back(pHead("Import location"));
        if (!s(st, "importLocationMissingText").empty()) {
            rows.push_back(pText(s(st, "importLocationMissingText")));
            rows.back().err = true;
        }
        for (const auto &l : jget(st, "importLocations")) {
            const std::string oid = jstr(l, "oid");
            rows.push_back(pToggle(s(l, "name") + "  " + s(l, "freeText"), jbool(l, "current"), [this, oid] { m_ipc.call("storageSetImportLocation", Json{{"oid", oid}}); }));
        }
    }, "Enter: folder menu   Esc: back");
}

void App::openStorageMenu(const Json &loc)
{
    const std::string oid = jstr(loc, "oid");
    std::vector<MenuItem> items;
    if (jbool(loc, "canRescan"))
        items.push_back({"Force rescan", 0, [this, oid] { m_ipc.call("storageRescan", Json{{"oid", oid}}); }});
    if (jbool(loc, "canEnableDisable"))
        items.push_back({jbool(loc, "isEnabled") ? "Disable" : "Enable", 0, [this, oid, on = jbool(loc, "isEnabled")] { m_ipc.call(on ? "storageDisable" : "storageEnable", Json{{"oid", oid}}); }});
    if (jbool(loc, "canEditLocation") || jbool(loc, "canEditOptions"))
        items.push_back({"Edit", 0, [this, loc] { openStorageOptions(loc, ""); }});
    if (jbool(loc, "canRemove"))
        items.push_back({"Remove", 0, [this, oid, n = jstr(loc, "name")] {
                             confirm("Remove folder? Roon will stop watching this folder and its tracks leave your library. Your files are not deleted. (y/n)", [this, oid] { m_ipc.call("storageRemove", Json{{"oid", oid}}); });
                             (void)n;
                         }});
    if (items.empty())
        showMessage("Nothing to do with this folder.");
    else
        openMenu(s(loc, "name"), std::move(items));
}

void App::openStorageBrowse(std::function<void(const std::string &)> picked, bool dropbox)
{
    m_ipc.call("storageDrives", Json{{"dropbox", dropbox}});
    pushPanel("Choose a folder", [this, picked](std::vector<PRow> &rows) {
        const Json &b = m_store.prop("storageBrowse");
        if (jget(b, "entries").is_array() || jstr(b, "drive").size()) {
            const std::string drive = jstr(b, "drive"), entry = jstr(b, "entry");
            rows.push_back(pText(s(b, "path"), true));
            if (jbool(b, "restricted")) {
                rows.push_back(pText("Using this directory is not recommended in Roon. Using paths in this directory will most likely cause usability and potentially data loss problems now, and in the future."));
                rows.back().err = true;
            }
            rows.push_back(pItem("Select this folder", "", [picked, entry] { picked(entry); }));
            if (!jbool(b, "isRoot"))
                rows.push_back(pItem("..  up", "", [this, drive, entry] { m_ipc.call("storageEntries", Json{{"drive", drive}, {"entry", entry}, {"up", 1}}); }));
            rows.push_back(pItem("New folder", "", [this, drive, entry] {
                openPrompt("New folder", "", [this, drive, entry](const std::string &n) { m_ipc.call("storageNewFolder", Json{{"drive", drive}, {"entry", entry}, {"name", base::trimmed(n)}}); });
            }));
            for (const auto &e : jget(b, "entries")) {
                const std::string eo = jstr(e, "oid");
                rows.push_back(pItem(s(e, "name") + "/", jbool(e, "restricted") ? "restricted" : "", [this, drive, eo] { m_ipc.call("storageEntries", Json{{"drive", drive}, {"entry", eo}}); }));
            }
        } else {
            rows.push_back(pHead("Drives"));
            for (const auto &d : jget(b, "drives")) {
                const std::string drive = jstr(d, "oid");
                rows.push_back(pItem(s(d, "title"), s(d, "subtitle"), [this, drive, root = jstr(d, "root")] { m_ipc.call("storageEntries", Json{{"drive", drive}, {"entry", root}}); }));
            }
        }
    }, "Enter: open a folder   Esc: back", [this] { m_ipc.call("storageCloseBrowse"); });
}

void App::openStorageOptions(const Json &loc, const std::string &entry)
{
    // The options form (Roon's dialog_edit_location): import switches, ignored paths and the rescan interval.
    auto st = std::make_shared<Json>(Json{{"ignoreItunes", !jbool(jget(loc, "config"), "ignoreItunes") ? false : true}, {"ignorePlaylists", jbool(jget(loc, "config"), "ignorePlaylists")},
                                          {"ignorePatterns", jget(jget(loc, "config"), "ignorePatterns").is_array() ? jget(jget(loc, "config"), "ignorePatterns") : jget(m_store.prop("storage"), "defaultIgnorePatterns")},
                                          {"rescanDelay", jint(jget(loc, "config"), "rescanDelay")}, {"schedule", jbool(jget(loc, "config"), "schedule")}});
    pushPanel(entry.empty() ? "Edit " + s(loc, "name") : "Add folder", [this, st, loc, entry](std::vector<PRow> &rows) {
        rows.push_back(pToggle("Import iTunes playlists", !jbool(*st, "ignoreItunes"), [st] { (*st)["ignoreItunes"] = !jbool(*st, "ignoreItunes"); }));
        rows.push_back(pToggle("Import other playlists", !jbool(*st, "ignorePlaylists"), [st] { (*st)["ignorePlaylists"] = !jbool(*st, "ignorePlaylists"); }));
        const int d = jint(*st, "rescanDelay");
        rows.push_back(pField("Automatic rescan interval", d == 0 ? std::string("Only on startup") : std::to_string(d) + (d == 1 ? " hour" : " hours"), [this, st] {
            openChoice("Automatic rescan interval", {{"Only on startup", 0}, {"1 hour", 1}, {"2 hours", 2}, {"4 hours", 4}, {"8 hours", 8}, {"12 hours", 12}, {"24 hours", 24}}, [st](const Json &v) { (*st)["rescanDelay"] = v; });
        }));
        rows.push_back(pToggle("Only rescan during scheduled background work", jbool(*st, "schedule"), [st] { (*st)["schedule"] = !jbool(*st, "schedule"); }));
        rows.push_back(pHead("Ignored paths"));
        const Json pats = jget(*st, "ignorePatterns");
        for (size_t i = 0; i < pats.size(); ++i) {
            const size_t idx = i;
            rows.push_back(pItem(sanitize(pats[i].get<std::string>()), "Remove", [st, idx] {
                Json a = Json::array();
                for (size_t j = 0; j < (*st)["ignorePatterns"].size(); ++j)
                    if (j != idx)
                        a.push_back((*st)["ignorePatterns"][j]);
                (*st)["ignorePatterns"] = a;
            }));
        }
        rows.push_back(pItem("Add an ignored path…", "", [this, st] {
            openPrompt("Ignored path", "", [st](const std::string &p) {
                if (!base::trimmed(p).empty())
                    (*st)["ignorePatterns"].push_back(base::trimmed(p));
            });
        }));
        rows.push_back(pHead(""));
        rows.push_back(pItem("Save", "", [this, st, loc, entry] {
            Json a = *st;
            if (entry.empty()) {
                a["oid"] = jstr(loc, "oid");
                m_ipc.call("storageEdit", a);
            } else {
                a["entry"] = entry;
                m_ipc.call("storageAdd", a);
            }
            closePanels();
            openSettingsStorage();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter / Space: change   Esc: cancel");
}

void App::openAddShare()
{
    auto f = std::make_shared<std::map<std::string, std::string>>();
    pushPanel("Add network share", [this, f](std::vector<PRow> &rows) {
        for (const auto &[key, label] : {std::pair<const char *, const char *>{"path", "Path (//server/share)"}, {"username", "Username"}, {"password", "Password"}, {"workgroup", "Workgroup"}}) {
            const std::string k = key, l = label;
            const std::string v = (*f)[k];
            rows.push_back(pField(l, k == "password" ? std::string(v.size(), '*') : sanitize(v), [this, f, k, l] {
                openPrompt(l, (*f)[k], [f, k](const std::string &t) { (*f)[k] = t; }, k == "password");
            }));
        }
        rows.push_back(pItem("Add", "", [this, f] {
            m_ipc.call("storageAddShare", Json{{"path", (*f)["path"]}, {"username", (*f)["username"]}, {"password", (*f)["password"]}, {"workgroup", (*f)["workgroup"]}});
            popPanel();
        }));
    });
}

// --- Services ----------------------------------------------------------------------------------------------------------

void App::openSettingsServices()
{
    pushPanel("Settings: Services", [this](std::vector<PRow> &rows) {
        for (const auto &sv : m_store.prop("serviceLogins")) {
            const Json svc = sv;
            const std::string id = jstr(sv, "id");
            rows.push_back(pHead(s(sv, "name") + (s(sv, "connectedTo").empty() ? "" : "  Connected to your " + s(sv, "connectedTo"))));
            rows.push_back(pField("Status", s(sv, "statusText") + (s(sv, "username").empty() ? "" : "  " + s(sv, "username")), nullptr));
            if (!s(sv, "upgradeText").empty())
                rows.push_back(pText(s(sv, "upgradeText"), true));
            const Json &q = jget(sv, "streamingQuality");
            if (jbool(q, "supported")) {
                std::string cur;
                for (const auto &o : jget(q, "options"))
                    if (jstr(o, "value") == jstr(q, "value"))
                        cur = s(o, "label");
                const Json opts = jget(q, "options");
                rows.push_back(pField("Streaming quality", cur.empty() ? s(q, "value") : cur, [this, id, opts] {
                    std::vector<std::pair<std::string, Json>> o;
                    for (const auto &x : opts)
                        o.push_back({s(x, "label"), jget(x, "value")});
                    openChoice("Streaming quality", o, [this, id](const Json &v) { m_ipc.call("serviceSetStreamQuality", Json{{"id", id}, {"value", v}}); });
                }));
            } else if (!s(q, "emptyText").empty()) {
                rows.push_back(pText(s(q, "emptyText"), true));
            }
            const Json &ls = jget(sv, "librarySync");
            if (jbool(ls, "supported")) {
                rows.push_back(pItem(jbool(ls, "syncing") ? "Syncing library now" : "Sync library now", s(ls, "text"), [this, id] { m_ipc.call("serviceSyncLibrary", Json{{"id", id}}); }));
            }
            const std::string name = s(sv, "name");
            const bool onProfile = jstr(sv, "connectedTo") == "profile";
            if (!s(sv, "signInNote").empty())
                addWrapped(rows, jstr(sv, "signInNote"), true);
            if (jbool(sv, "canSignIn"))
                rows.push_back(pItem("Log in…", "", [this, id] { openServiceSignIn(id); }));
            if (jbool(sv, "canDisable"))
                rows.push_back(pToggle("Enable " + name, jstr(sv, "status") != "Disabled", [this, id, on = jstr(sv, "status") != "Disabled"] { m_ipc.call("serviceEnable", Json{{"id", id}, {"on", !on}}); }));
            if (jbool(sv, "canRetry"))
                rows.push_back(pItem("Retry", "", [this, id] { m_ipc.call("serviceRetry", Json{{"id", id}}); }));
            if (jbool(sv, "canSignOut"))
                rows.push_back(pItem(onProfile ? "Disconnect" : "Log out", "", [this, id, name, onProfile] {
                    confirm((onProfile ? "Disconnect " + name + "? What you play in this profile isn't scrobbled any more." : "Log out of " + name + "? This logs your Roon Server out, for every app that uses it.") + " (y/n)",
                            [this, id] { m_ipc.call("serviceSignOut", Json{{"id", id}}); });
                }));
            if (jget(sv, "scrobbleRadio").is_boolean())
                rows.push_back(pToggle("Scrobble tracks from Live Radio", jbool(sv, "scrobbleRadio"), [this, id, on = jbool(sv, "scrobbleRadio")] { m_ipc.call("profileScrobbleRadio", Json{{"service", id}, {"on", !on}}); }));
        }
    }, "Enter: change   Esc: back");
}

// --- Setup -------------------------------------------------------------------------------------------------------------

void App::openSettingsSetup()
{
    pushPanel("Settings: Setup", [this](std::vector<PRow> &rows) {
        const Json &set = jget(m_store.prop("serverSettings"), "setup");
        const Json &acc = jget(m_store.prop("serverSettings"), "account");
        const bool in = jstr(acc, "status") == "LoggedIn";
        if (acc.is_object())
            rows.push_back(pField("Signed in as", in ? s(acc, "email") : "Not signed in", nullptr));
        if (in)
            rows.push_back(pItem("Log out", "", [this] {
                confirm("Log out of Roon? This signs your Roon Server out of its account, for every app that uses it. Nothing plays until someone logs in again. (y/n)", [this] { m_ipc.call("accountSignOut"); });
            }));
        rows.push_back(pField("Server name", s(set, "name"), [this, n = jstr(set, "name")] {
            openPrompt("Server name", n, [this](const std::string &v) { m_ipc.call("coreSetMachineName", Json{{"name", base::trimmed(v)}}); });
        }));
        const Json &rem = jget(set, "remotes");
        if (jbool(rem, "supported"))
            rows.push_back(pToggle("Accept connections from remotes", jbool(rem, "enabled"), [this, on = jbool(rem, "enabled")] { m_ipc.call("coreSetEnableServer", Json{{"on", !on}}); }));
        rows.push_back(pItem("Find Roon OS", jbool(m_store.prop("roonOs"), "searching") ? "Searching…" : "", [this] { m_ipc.call("roonOsScan"); }));
        for (const auto &d : jget(m_store.prop("roonOs"), "items"))
            rows.push_back(pText("    " + s(d, "name") + "  " + s(d, "ip"), true));
        rows.push_back(prefToggle("Roon Radio notifications", "radioNotifications"));
        const Json &sq = jget(set, "squeezebox");
        if (jbool(sq, "supported"))
            rows.push_back(pToggle("Enable Squeezebox support", jbool(sq, "enabled"), [this, on = jbool(sq, "enabled")] { m_ipc.call("coreSetEnableSqueezebox", Json{{"on", !on}}); }));
        if (jbool(jget(set, "hqplayer"), "supported"))
            rows.push_back(pItem("Add HQPlayer…", "", [this] {
                openPrompt("HQPlayer address", "", [this](const std::string &h) { m_ipc.call("coreAddHqPlayer", Json{{"host", base::trimmed(h)}}); });
            }));
        const Json &sc = jget(set, "songcast");
        if (jbool(sc, "supported")) {
            rows.push_back(pField("Subnet for Linn streaming", s(sc, "subnet"), [this, sc] {
                std::vector<std::pair<std::string, Json>> o;
                for (const auto &x : jget(sc, "subnets"))
                    o.push_back({sanitize(x.is_string() ? x.get<std::string>() : jstr(x, "name")), x.is_string() ? x : Json(jstr(x, "name"))});
                openChoice("Subnet for Linn streaming", o, [this](const Json &v) { m_ipc.call("coreSetSongcastSubnet", Json{{"subnet", v}}); });
            }));
        }
        const Json &ra = m_store.prop("raatEndpoint");
        if (ra.is_object() && jbool(ra, "compiled"))
            rows.push_back(pToggle("Enable local RAATServer", jbool(ra, "enabled"), [this, on = jbool(ra, "enabled")] { m_ipc.call("setRaatEndpoint", Json{{"enabled", !on}}); }));
        const Json &up = jget(set, "update");
        if (jbool(up, "supported")) {
            rows.push_back(pField("Updates", s(up, "mode"), [this] {
                openChoice("Update mode", {{"Automatic: compatible updates", "AutoCompatible"}, {"Automatic: all updates", "Auto"}, {"Manual", "Manual"}}, [this](const Json &v) { m_ipc.call("coreSetUpdateMode", Json{{"mode", v}}); });
            }));
        }
    }, "Enter: change   Esc: back");
}

void App::openSettingsArc()
{
    pushPanel("Settings: Roon ARC", [this](std::vector<PRow> &rows) {
        const Json &arc = jget(m_store.prop("serverSettings"), "arc");
        if (!jbool(arc, "supported")) {
            rows.push_back(pText("Roon ARC is not available on this Server.", true));
            return;
        }
        addWrapped(rows, "Roon ARC lets you listen to your library away from home.", true);
        rows.push_back(pHead("Status"));
        rows.push_back(pField("Status", s(arc, "status"), nullptr));
        rows.back().err = jstr(arc, "status").find("InUse") != std::string::npos;
        if (!s(arc, "externalIp").empty())
            rows.push_back(pField("External address", s(arc, "externalIp"), nullptr));
        if (!s(arc, "tailscaleText").empty())
            rows.push_back(pField("Tailscale remote access", s(arc, "tailscaleText"), nullptr));
        rows.push_back(pItem(jbool(arc, "testing") ? "Testing..." : "Perform Connectivity Test", s(arc, "testStatus"), [this] { m_ipc.call("arcTestConnectivity"); }));
        if (!s(arc, "reason").empty()) {   // ST-104: when not ready, the data for Roon Support
            rows.push_back(pItem("Diagnostics data for Roon Support", "Copy", [this, r = jstr(arc, "reason")] {
                copyText(r);
                showMessage("Copied to clipboard", 2500);
            }));
            addWrapped(rows, jstr(arc, "reason"), true);
        }
        rows.push_back(pHead("Listening port"));
        rows.push_back(pField("Port", jint(arc, "port") ? std::to_string(jint(arc, "port")) : std::string("automatic"), [this] {
            openPrompt("Port (1024 to 65535, 0 for off, empty for automatic)", "", [this](const std::string &t) {
                const auto n = base::parseInt32(base::trimmed(t));
                m_ipc.call("arcSetPort", Json{{"port", n ? Json(*n) : Json(nullptr)}});
            });
        }));
        rows.push_back(pItem("Reset", "", [this] { m_ipc.call("arcSetPort", Json{{"port", nullptr}}); }));
    }, "Enter: change   Esc: back");
}

// --- Profiles ----------------------------------------------------------------------------------------------------------

void App::openSettingsProfiles()
{
    pushPanel("Settings: Profiles", [this](std::vector<PRow> &rows) {
        const std::string cur = m_store.propStr("profileId");
        for (const auto &p : m_store.prop("profiles")) {
            const Json prof = p;
            const std::string id = jstr(p, "id");
            rows.push_back(pItem((id == cur ? "● " : "  ") + s(p, "name"), s(p, "birthDate"), [this, id] { m_ipc.call("profile", Json{{"id", id}}); }, [this, prof] {
                const std::string oid = jstr(prof, "oid").empty() ? jstr(prof, "id") : jstr(prof, "oid");
                std::vector<MenuItem> items;
                items.push_back({"Edit profile", 0, [this, oid, prof] {
                                     openPrompt("Profile name", jstr(prof, "name"), [this, oid](const std::string &n) { m_ipc.call("editProfile", Json{{"oid", oid}, {"name", base::trimmed(n)}}); });
                                 }});
                items.push_back({"Birth date (YYYYMMDD)", 0, [this, oid, prof] {
                                     openPrompt("Birth date (YYYYMMDD, empty removes)", jstr(prof, "birthDate"), [this, oid](const std::string &n) { m_ipc.call("editProfile", Json{{"oid", oid}, {"birthDate", base::trimmed(n)}}); });
                                 }});
                items.push_back({"Delete profile", 0, [this, oid, n = jstr(prof, "name")] {
                                     confirm("Delete the profile " + n + "? Its history and tags go with it. (y/n)", [this, oid] { m_ipc.call("deleteProfile", Json{{"oid", oid}}); });
                                 }});
                openMenu(s(prof, "name"), std::move(items));
            }));
        }
        rows.push_back(pItem("New profile…", "", [this] {
            openPrompt("Profile name", "", [this](const std::string &n) {
                if (!base::trimmed(n).empty())
                    m_ipc.call("createProfile", Json{{"name", base::trimmed(n)}, {"birthDate", ""}});
            });
        }));
    }, "Enter: switch to this profile   M: edit or delete   Esc: back");
}

// --- Play actions ------------------------------------------------------------------------------------------------------

void App::openSettingsPlayActions()
{
    pushPanel("Settings: Play actions", [this](std::vector<PRow> &rows) {
        const Json &pa = m_store.prop("playActions");
        const Json &labels = jget(pa, "labels");
        addWrapped(rows, "Choose the buttons of the play menu for each kind of item. The first one is the default.", true);
        for (const auto &c : jget(pa, "categories")) {
            const Json cat = c;
            const std::string id = jstr(c, "id");
            std::string list;
            for (const auto &i : jget(c, "items"))
                list += (list.empty() ? "" : ", ") + sanitize(jstr(labels, jstr(i).c_str()).empty() ? jstr(i) : jstr(labels, jstr(i).c_str()));
            rows.push_back(pItem(s(c, "name"), list, [this, cat, labels] {
                // A toggle list of the valid actions; the order is the order of the current items, new ones go last.
                std::vector<MenuItem> items;
                const Json &items0 = jget(cat, "items");
                for (const auto &v : jget(cat, "valid")) {
                    const std::string how = v.get<std::string>();
                    bool on = false;
                    for (const auto &i : items0)
                        on = on || jstr(i) == how;
                    items.push_back({std::string(on ? "[x] " : "[ ] ") + sanitize(jstr(labels, how.c_str()).empty() ? how : jstr(labels, how.c_str())), 0, [this, cat, how, on] {
                                         Json next = Json::array();
                                         for (const auto &i : jget(cat, "items"))
                                             if (jstr(i) != how)
                                                 next.push_back(i);
                                         if (!on)
                                             next.push_back(how);
                                         m_ipc.call("setSetting", Json{{"key", "playActions"}, {"value", Json{{"id", jstr(cat, "id")}, {"items", next}}}});
                                     }});
                }
                items.push_back({"Reset to default", 0, [this, cat] { m_ipc.call("setSetting", Json{{"key", "playActions"}, {"value", Json{{"id", jstr(cat, "id")}, {"items", jget(cat, "defaults")}}}}); }});
                openMenu(sanitize(jstr(cat, "name")), std::move(items));
            }));
            (void)id;
        }
    }, "Enter: customize   Esc: back");
}

// --- Library -----------------------------------------------------------------------------------------------------------

void App::openSettingsLibrary()
{
    m_ipc.call("maintenanceLoad");
    pushPanel("Settings: Library", [this](std::vector<PRow> &rows) {
        const Json &lm = m_store.prop("libraryMaintenance");
        const Json &an = jget(lm, "analysis");
        const Json &map = m_store.prop("libraryMappings");
        const Json &ls = m_store.prop("libraryStatus");
        rows.push_back(pHead("Library"));
        if (jint(ls, "hiddenTrackCount") || jint(ls, "hiddenAlbumCount"))
            rows.push_back(pText(std::to_string(jint(ls, "hiddenAlbumCount")) + " hidden albums, " + std::to_string(jint(ls, "hiddenTrackCount")) + " hidden tracks", true));
        rows.push_back(pItem("Library maintenance: clean up", "", [this] { m_ipc.call("libraryCleanUp", Json{{"unusedFiles", true}}); }));
        rows.push_back(pItem("Import settings", "", [this] { openImportSettings(); }));
        rows.push_back(pText("Settings relating to how your music files are imported into Roon.", true));
        if (jbool(jget(map, "supported"), "genres") || !map.is_object() || jget(map, "supported").empty())
            {
                rows.push_back(pItem("Genre mappings", "", [this] { openGenreMappings(); }));
                rows.push_back(pText("Map genres embedded in your music files to genres within Roon.", true));
            }
        if (jbool(jget(map, "supported"), "skippedFiles") || !map.is_object() || jget(map, "supported").empty())
            {
                rows.push_back(pItem("Skipped files", "", [this] { openSkippedFiles(); }));
                rows.push_back(pText("See a list of files that Roon skipped while importing.", true));
            }
        if (jbool(an, "supported")) {
            rows.push_back(pHead("Audio analysis"));
            if (jbool(an, "working"))
                rows.push_back(pText(std::to_string(jint(an, "completedItems")) + " of " + std::to_string(jint(an, "totalItems")) + " analyzed" + (s(an, "pausedUntilText").empty() ? "" : "  " + s(an, "pausedUntilText")), true));
            rows.push_back(pField("Background Audio Analysis", s(an, "speed") == "Scheduled" ? "Scheduled" : s(an, "speed"), [this] { openAnalysisMode(); }));
            if (jbool(an, "onDemandSupported"))
                rows.push_back(pField("On-demand audio analysis speed", s(an, "onDemand"), [this] {
                    openChoice("On-demand audio analysis speed", {{"Off", "Off"}, {"Normal", "Normal"}, {"Fast", "Fast"}}, [this](const Json &v) { m_ipc.call("analysisSet", Json{{"onDemand", v}}); });
                }));
            if (jstr(an, "speed") == "Scheduled")
                rows.push_back(pField("Background work schedule", s(an, "scheduleStartText") + " to " + s(an, "scheduleEndText"), [this, an] {
                    openPrompt("Start hour (0-23)", std::to_string(jint(an, "scheduleStart") / 3600), [this, an](const std::string &a) {
                        openPrompt("End hour (0-23)", std::to_string(jint(an, "scheduleEnd") / 3600), [this, a](const std::string &b) {
                            m_ipc.call("analysisSet", Json{{"scheduleStart", base::parseInt32(base::trimmed(a)).value_or(1) * 3600}, {"scheduleEnd", base::parseInt32(base::trimmed(b)).value_or(5) * 3600}});
                        });
                    });
                }));
        }
        if (jbool(jget(map, "supported"), "performers")) {
            rows.push_back(pHead("Un-merge artists"));
            for (const auto &m : jget(map, "artists")) {
                const std::string src = jstr(jget(m, "source"), "id");
                rows.push_back(pItem(s(jget(m, "source"), "name") + " → " + s(jget(m, "target"), "name"), "Unmerge", [this, src] { m_ipc.call("unmerge", Json{{"kind", "artist"}, {"sources", Json::array({src})}}); }));
            }
        }
        if (jbool(jget(map, "supported"), "works")) {
            rows.push_back(pHead("Un-merge compositions"));
            for (const auto &m : jget(map, "works")) {
                const std::string src = jstr(jget(m, "source"), "id");
                rows.push_back(pItem(s(jget(m, "source"), "name") + " → " + s(jget(m, "target"), "name"), "Unmerge", [this, src] { m_ipc.call("unmerge", Json{{"kind", "work"}, {"sources", Json::array({src})}}); }));
            }
        }
    }, "Enter: change   Esc: back");
}

// --- Backups -----------------------------------------------------------------------------------------------------------

void App::openSettingsBackups()
{
    pushPanel("Settings: Backups", [this](std::vector<PRow> &rows) {
        const Json &b = m_store.prop("backups");
        const Json &im = jget(b, "immediate");
        if (jget(b, "schedules").empty()) {
            rows.push_back(pText("You do not have any scheduled backups configured."));
            rows.back().err = true;
        }
        if (!s(im, "state").empty())
            rows.push_back(pText("Backup status: " + s(im, "state") + (jget(im, "percent").is_null() ? "" : " " + std::to_string(jint(im, "percent")) + "%"), true));
        if (!s(im, "lastFailedError").empty()) {
            rows.push_back(pText(s(im, "lastFailedError")));
            rows.back().err = true;
        }
        for (const auto &sc : jget(b, "schedules")) {
            const Json sch = sc;
            const std::string oid = jstr(sc, "oid");
            const int secs = jint(sc, "secondsAfterMidnightLocal");
            char buf[16];
            std::snprintf(buf, sizeof buf, "%02d:%02d", secs / 3600, secs / 60 % 60);
            rows.push_back(pItem(std::string("Every ") + std::to_string(jint(sc, "secondsBetweenBackups") / 3600) + " hours at " + buf + ", keep " + std::to_string(jint(sc, "backupsKept")), s(jget(sc, "location"), "path"), [this, oid, sch] {
                std::vector<MenuItem> items;
                items.push_back({"Edit schedule", 'e', [this, sch] { openBackupScheduleEditor(sch); }});
                items.push_back({"Force backup now", 0, [this, oid] { confirm("Confirm backup: back up the database now? (y/n)", [this, oid] { m_ipc.call("backupNowAutomatic", Json{{"oid", oid}}); }); }});
                items.push_back({"Remove schedule", 0, [this, oid] {
                                     confirm("Are you sure you want to remove this backup destination? This will not remove any backup files. (y/n)", [this, oid] { m_ipc.call("backupScheduleRemove", Json{{"oid", oid}}); });
                                 }});
                openMenu("Backup schedule", std::move(items));
            }));
        }
        rows.push_back(pItem("Add a schedule…", "", [this] { openBackupScheduleEditor(Json::object()); }));
        rows.push_back(pItem("Backup now (manual)…", "", [this] {
            openStorageBrowse([this](const std::string &entry) {
                popPanel();
                confirm("Confirm backup: back up the database now? (y/n)", [this, entry] { m_ipc.call("backupNowManual", Json{{"entry", entry}}); });
            }, true);
        }));
        if (jbool(b, "restoreSupported")) {
            rows.push_back(pItem("Find backups…", "", [this] {
                openStorageBrowse([this](const std::string &entry) {
                    popPanel();
                    m_ipc.call("backupsFind", Json{{"location", entry}});
                    openBackupList(entry);
                }, true);
            }));
            const Json &rs = jget(b, "restore");
            if (rs.is_object() && !s(rs, "text").empty())
                rows.push_back(pText(s(rs, "text"), true));
        }
        const Json &dl = jget(b, "deleting");
        if (dl.is_object() && !s(dl, "text").empty())
            rows.push_back(pText(s(dl, "text") + (jbool(dl, "stalled") ? "  (stalled: r retry)" : ""), true));
    }, "Enter: change   Esc: back");
}

void App::openBackupList(const std::string &location)
{
    pushPanel("Backups", [this, location](std::vector<PRow> &rows) {
        const Json &items = jget(m_store.prop("backups"), "items");
        if (!items.is_array() || items.empty()) {
            rows.push_back(pText("No backups found.", true));
            return;
        }
        for (const auto &it : items) {
            const Json b = it;
            rows.push_back(pItem(s(it, "name").empty() ? s(it, "backupName") : s(it, "name"), s(it, "date"), [this, b, location] {
                std::vector<MenuItem> items2;
                items2.push_back({"Restore", 0, [this, b, location] {
                                      confirm("Confirm restore: Roon will restore this backup and relaunch. (y/n)", [this, b, location] {
                                          m_ipc.call("backupRestore", Json{{"location", location}, {"machineId", jstr(b, "machineId")}, {"backupName", jstr(b, "backupName").empty() ? jstr(b, "name") : jstr(b, "backupName")}});
                                      });
                                  }});
                items2.push_back({"Delete", 0, [this, b, location] {
                                      confirm("Confirm delete: delete this backup? (y/n)", [this, b, location] {
                                          m_ipc.call("backupDelete", Json{{"location", location}, {"machineId", jstr(b, "machineId")}, {"backupName", jstr(b, "backupName").empty() ? jstr(b, "name") : jstr(b, "backupName")}});
                                      });
                                  }});
                openMenu("Backup", std::move(items2));
            }));
        }
    }, "Enter: restore or delete   Esc: back");
}

// --- Extensions --------------------------------------------------------------------------------------------------------

void App::openSettingsExtensions()
{
    pushPanel("Settings: Extensions", [this](std::vector<PRow> &rows) {
        const Json &ex = m_store.prop("extensions");
        rows.push_back(pToggle("Auto-approve the DMS plugin", false, [this] {
            const bool on = m_store.prop("autoApproveExtensions").is_boolean() && m_store.prop("autoApproveExtensions").get<bool>();
            m_ipc.setProp("autoApproveExtensions", !on);
        }));
        rows.back().on = m_store.prop("autoApproveExtensions").is_boolean() && m_store.prop("autoApproveExtensions").get<bool>();
        rows.push_back(pItem("Authorizations", "View", [this] { openAuthorizations(); }));
        rows.push_back(pHead("Discovered extensions"));
        if (!ex.is_array() || ex.empty())
            rows.push_back(pText("No extensions found.", true));
        for (const auto &e : ex) {
            const std::string oid = jstr(e, "oid");
            const std::string act = jbool(e, "needsAuthorization") || jbool(e, "userDisabled") ? "Enable" : jbool(e, "needsPairing") ? "Pair" : "Disable";
            rows.push_back(pItem(s(e, "name") + "  " + s(e, "version"), s(e, "status") + "   [" + act + "]", [this, oid, act] {
                m_ipc.call(act == "Enable" ? "authorizeExtension" : act == "Pair" ? "pairExtension" : "deauthorizeExtension", Json{{"oid", oid}});
            }));
            if (jbool(e, "supportsSettings"))
                rows.back().alt = [this, oid] { openExtensionSettings(oid); };
            rows.back().err = jbool(e, "statusIsError");
        }
    }, "Enter: Enable / Pair / Disable   M: the extension's Settings   Esc: back");
}

// --- About -------------------------------------------------------------------------------------------------------------

void App::openSettingsAbout()
{
    pushPanel("Settings: About", [this](std::vector<PRow> &rows) {
        if (arcMode()) {
            rows.push_back(pField("Loom ARC", std::string(LOOM_VERSION), nullptr));
            rows.push_back(pField("arcd", sanitize(m_ipc.daemonVersion()), nullptr));
            rows.push_back(pField("Roon Server version", sanitize(m_store.propStr("coreVersion")), nullptr));
            return;
        }
        const Json &up = m_store.prop("updates");
        const Json &ss = jget(m_store.prop("serverSettings"), "server");
        rows.push_back(pField("Roon Server version", s(up, "current").empty() ? m_store.propStr("coreVersion") : s(up, "current"), nullptr));
        rows.push_back(pField("Hardware", s(ss, "hardwareModel"), nullptr));
        if (!s(ss, "serialNumber").empty())
            rows.push_back(pField("Hardware Serial number", s(ss, "serialNumber"), nullptr));
        if (!s(ss, "vendorVersion").empty())
            rows.push_back(pField("Vendor version", s(ss, "vendorVersion"), nullptr));
        rows.push_back(pField("IP address", s(ss, "ipAddress"), nullptr));
        rows.push_back(pField("Loom", std::string(LOOM_VERSION), nullptr));
        rows.push_back(pHead("Updates"));
        const std::string status = jstr(up, "status");
        rows.push_back(pText(status == "upToDate" ? "Your Roon Server is up to date." : status == "available" ? "An update is available: " + s(up, "available") : s(up, "status"), true));
        rows.push_back(pItem("Check for updates", "", [this] { m_ipc.call("updatesCheck"); }));
        if (status == "available" || status == "downloaded")
            rows.push_back(pItem("Click here to install", "", [this] { m_ipc.call("updatesInstall"); }));
        if (status == "installed" || jbool(up, "wasJustUpdated"))
            rows.push_back(pItem("Click here to relaunch", "", [this] { m_ipc.call("updatesRelaunch"); }));
        const Json &br = m_store.prop("roonBridges");
        if (jget(br, "items").is_array() && !jget(br, "items").empty()) {
            rows.push_back(pHead("Roon Bridges"));
            for (const auto &b : jget(br, "items"))
                rows.push_back(pField(s(b, "machineName"), std::string(jbool(b, "connected") ? "connected " : "offline ") + s(b, "ipAddress") + " " + s(b, "osVersion"), nullptr));
            rows.push_back(pItem("Refresh", "", [this] { m_ipc.call("roonBridgesRefresh"); }));
        }
        const Json &cm = m_store.prop("coreVersionMismatch");
        if (cm.is_object() && !cm.empty())
            rows.push_back(pText("The server and this client are not on the same version.", false));
    }, "Esc: back");
}

} // namespace loom::tui
