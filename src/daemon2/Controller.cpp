// The daemon's half of RoonController without Qt (src/core/RoonController.cpp,
// RoonControllerIpc.cpp, Sorting.cpp), non-mock and non-remote: m_mock = false, m_remoteMode = false.
// Every QSettings() is IniSettings(m_state.settingsFile()); every QVariantMap / QVariantList is Json.
#include "Controller.h"

#include "Ipc.h"
#include "live/PlayActions2.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Log.h"
#include "base/Paths.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#ifndef LOOM_OS9
#include <sys/epoll.h>
#include <sys/inotify.h>
#endif
#include <unistd.h>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <utility>

namespace loom::daemon2 {

using namespace loom::base;

// ---- helpers (anonymous namespaces of RoonController.cpp, Sorting.cpp) ------------------------------

namespace {

// Sorting.cpp: Roon's SORT BY menus.
struct SortOption {
    const char *key;
    const char *text;     // menu row
    const char *button;   // the dropdown's label while selected
    bool asc;             // the direction it starts in
    bool dir = true;      // false: no direction (Random)
};

const std::map<std::string, std::vector<SortOption>> &sortTable()
{
    static const std::map<std::string, std::vector<SortOption>> t = {
        {"albums", {{"artist", "Artist", "By artist", true},
                    {"most_played", "Most played", "By most played", false},
                    {"added", "Date added", "By date added", false},
                    {"date", "Date", "By date", true},
                    {"title", "Album title", "By album title", true},
                    {"random", "Random", "By random", true, false}}},
        {"artists", {{"name", "Name", "By name", true},
                     {"most_played", "Most played", "By most played", false},
                     {"albums", "Album count", "By number of albums", false}}},
        {"composers", {{"name", "Name", "By name", true},
                       {"works", "Number of compositions", "By number of compositions", false},
                       {"most_played", "Most played", "By most played", false}}},
        {"playlists", {{"name", "Name", "By name", true},
                       {"tracks", "Track count", "By track count", false},
                       {"length", "Length", "By length", false},
                       {"modified", "Date modified", "By date modified", false}}},
        {"genres", {{"albums", "Number of albums", "By number of albums", false},
                    {"name", "Name", "By name", true}}},
        {"tags", {{"name", "Name", "By name", true},
                  {"created", "Date created", "By date created", false},
                  {"modified", "Date modified", "By date modified", false}}},
        // Table pages sort by their column headers: a header click starts ascending.
        {"tracks", {{"album_artist", "Album artist", "", true}, {"title", "Track", "", true},
                    {"length", "Length", "", true}, {"album", "Album", "", true},
                    {"date", "Release date", "", true},
                    // The gear menu's extra columns (TrackOrdering: TrackMainPerformer, TrackComposer, ImportDate, LoudnessRange, PlayCount, LastPlayed, Path)
                    {"artist", "Artist", "", true}, {"composer", "Composer", "", true}, {"added", "Date added", "", false},
                    {"dynamic_range", "Dynamic range", "", true}, {"plays", "Plays", "", false},
                    {"last_played", "Last played", "", false}, {"path", "Path", "", true},
                    // loomd2: the mini-focus editor's other sorts (dialog_trackfocus "Sort by": Track number, Random) and
                    // TrackOrdering.Format (the shared summary's "Sorted by format").
                    {"track_number", "Track number", "", true}, {"format", "Format", "", true},
                    {"random", "Random", "", true, false}}},
        {"works", {{"title", "Composition", "", true}, {"composer", "Composer", "", true},
                   {"date", "Date", "", true}, {"period", "Period", "", true},
                   {"form", "Form", "", true}, {"instrumentation", "Instrumentation", "", true},
                   // loomd2: workbrowser_spreadsheet_menu's "Recordings" (WorkOrdering.PerformanceCount).
                   {"recordings", "Recordings", "", false}}},
    };
    return t;
}

// kDefault: the first option of each page is Roon's default unless this says otherwise.
std::string defaultSortKey(const std::string &page)
{
    if (page == "playlists")
        return "modified";
    return sortTable().at(page).front().key;
}

const SortOption *findSort(const std::string &page, const std::string &key)
{
    const auto it = sortTable().find(page);
    if (it == sortTable().end())
        return nullptr;
    for (const SortOption &o : it->second)
        if (key == o.key)
            return &o;
    return nullptr;
}

Json sortEntry(const SortOption &o, bool asc)
{
    Json m = Json{{"key", std::string(o.key)}, {"asc", asc}};
    if (!o.dir)
        m["seed"] = int(randomBounded(0, 2147483647));
    return m;
}

Json sortOptionList(const std::vector<SortOption> &options)
{
    Json out = Json::array();
    for (const SortOption &o : options)
        out.push_back(Json{{"key", std::string(o.key)}, {"text", std::string(o.text)}, {"button", std::string(o.button)},
                           {"asc", o.asc}, {"dir", o.dir}});
    return out;
}

// RoonController.cpp: playlist sort keys. Name goes up first, the others down.
bool defaultAscending(const std::string &key) { return key == "name"; }
std::string sortPrefKey(const std::string &where) { return where == "rail" ? "ui/railPlaylistsSort" : "ui/playlistsSort"; }
bool playlistSortKeyOk(const std::string &key)
{
    return key == "name" || key == "tracks" || key == "length" || key == "modified";
}

// Her Roon's own settings files (Bottles).
std::string roonSettingsDir()
{
    return paths::home() + "/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings";
}

std::string roonSetting(const std::string &name)
{
    const auto data = readFile(roonSettingsDir() + "/" + name);
    return data ? trimmed(utf8Sanitized(*data)) : std::string();
}

// QSettings handed back "valid" values only for keys that exist and are not @Invalid().
bool settingValid(const IniSettings &s, std::string_view key)
{
    const auto v = s.rawValue(key);
    return v && v->kind != IniValue::Kind::Invalid;
}

// QJsonDocument::fromJson(bytes).array() / .object().
Json parsedArray(std::string_view text)
{
    Json j = parseJsonQt(text);
    if (!j.is_array())
        return Json::array();
    return j;
}

Json parsedObject(std::string_view text)
{
    Json j = parseJsonQt(text);
    if (!j.is_object())
        return Json::object();
    return j;
}

// Roon's own client keeps this in Settings/localized_name_preferences (JSON). DuxRoon starts
// from the user's Roon (Bottles or a plain Wine prefix) the first time, then owns a copy.
Json importRoonLanguages()
{
    const std::string home = paths::home();
    const std::string candidates[] = {
        home + "/.var/app/com.usebottles.bottles/data/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/localized_name_preferences",
        home + "/.local/share/bottles/bottles/Roon/drive_c/users/steamuser/AppData/Local/Roon/Settings/localized_name_preferences",
    };
    for (const std::string &path : candidates) {
        const auto data = readFile(path);
        if (!data)
            continue;
        Json out = Json::array();
        const Json langs = qjArray(jget(parsedObject(*data), "languages"));
        for (const Json &v : langs) {
            const Json o = qjObject(v);
            out.push_back(Json{{"tag", jstrictStr(o, "tag")}, {"native", jstrictStr(o, "native")}, {"enabled", qjBool(o, "enabled", false)}});
        }
        if (!out.empty())
            return out;
    }
    // Roon's default: English only, the rest listed off (languages.json order).
    static const std::pair<const char *, const char *> all[] = {
        {"en", "English"}, {"de", "Deutsch"}, {"fr", "Français"}, {"nl", "Nederlands"},
        {"ru", "Русский"}, {"it", "Italiano"}, {"pl", "Polski"}, {"hu", "Magyar"}, {"zh-Hans", "简体中文"}, {"sv", "Svenska"}, {"ja", "日本語"},
        {"no", "Norsk"}, {"ko", "한국어"}, {"es", "Español"}, {"da", "Dansk"}, {"vi", "Tiếng Việt"}, {"zh-Hant", "繁體中文"}, {"th", "ภาษาไทย"},
        {"pt", "Português"}, {"pt-BR", "Português Brasileiro"}, {"uk", "Українська"}};
    Json out = Json::array();
    for (const auto &[tag, native] : all)
        out.push_back(Json{{"tag", std::string(tag)}, {"native", std::string(native)}, {"enabled", std::string(tag) == "en"}});
    return out;
}

// prefs() entries that are booleans (QSettings hands back strings for bools written by another run).
const std::vector<std::string> &boolPrefs()
{
    static const std::vector<std::string> k{"showHidden", "albumFormat", "albumLoudness", "albumCompilation", "albumExplicit",
                                            "albumTidal", "albumInLibrary", "allowMoreCovers", "libraryCounts",
                                            "onlyCompletePerformances", "folderArt", "showScrollToTop", "albumPick", "albumRating",
                                            "albumListenLater", "albumFavorite", "albumBanned", "albumQobuz", "albumKkbox",
                                            "albumNugs", "albumMqa", "albumLive", "albumBootleg", "albumVersion",
                                            "dropsCreationSuggestions", "radioNotifications", "nowPlayingRotateArt"};
    return k;
}

bool isBoolPref(const std::string &name)
{
    return std::find(boolPrefs().begin(), boolPrefs().end(), name) != boolPrefs().end();
}

Json defaultEditorialSources()
{
    struct Row { const char *src; const char *lang; const char *name; bool on; };
    static const Row kDefaults[] = {
        {"Rovi-albums", "en", "TiVo album reviews", true},
        {"Wikipedia", "en", "English Wikipedia", true},
        {"Rovi-artists", "en", "TiVo artist biographies", true},
        {"Rovi-compositions", "en", "TiVo composition synopses", true},
        {"Wikipedia", "en-simple", "Simple English Wikipedia", false},
        {"Wikipedia", "da", "Dansk Wikipedia", false},
        {"Wikipedia", "de", "Deutschsprachige Wikipedia", false},
        {"Wikipedia", "es", "Wikipedia en español", false},
        {"Wikipedia", "fr", "Wikipédia en français", false},
        {"Wikipedia", "it", "Wikipedia in italiano", false},
        {"Wikipedia", "hu", "Magyar Wikipédia", false},
        {"Wikipedia", "nl", "Nederlandstalige Wikipedia", false},
        {"Wikipedia", "no", "Norsk Wikipedia", false},
        {"Wikipedia", "pl", "Polskojęzyczna Wikipedia", false},
        {"Wikipedia", "pt", "Wikipédia em português", false},
        {"Wikipedia", "sv", "Svenskspråkiga Wikipedia", false},
        {"Wikipedia", "vi", "Wikipedia tiếng Việt", false},
        {"Wikipedia", "ru", "Русская Википедия", false},
        {"Wikipedia", "uk", "Українська Вікіпедія", false},
        {"Wikipedia", "ja", "ウィキペディア日本語版", false},
        {"Wikipedia", "zh-Hans", "中文维基百科", false},
        {"Wikipedia", "zh-Hant", "中文維基百科", false},
        {"Wikipedia", "ko", "한국어 위키백과", false},
        {"Wikipedia", "th", "วิกิพีเดียภาษาไทย", false},
    };
    Json out = Json::array();
    for (const Row &r : kDefaults)
        out.push_back(Json{{"source_name", std::string(r.src)}, {"language_tag", std::string(r.lang)},
                           {"display_name", std::string(r.name)}, {"enabled", r.on}});
    return out;
}

// QString::section(':', start, end) for the two uses: the part before the first ':' and the rest after it.
std::string sectionBeforeColon(const std::string &s)
{
    const size_t i = s.find(':');
    return i == std::string::npos ? s : s.substr(0, i);
}

std::string sectionAfterColon(const std::string &s)
{
    const size_t i = s.find(':');
    return i == std::string::npos ? std::string() : s.substr(i + 1);
}

// QUrl(base): scheme://host[:port]; host lower-cased, brackets of an IPv6 literal dropped. false when
// QUrl would be invalid or the host is empty.
struct ParsedUrl {
    std::string scheme, host;
    int port = -1;
};

bool parseHttpUrl(const std::string &text, ParsedUrl &out)
{
    const size_t sep = text.find("://");
    if (sep == std::string::npos || sep == 0)
        return false;
    std::string scheme = text.substr(0, sep);
    if (!std::isalpha(static_cast<unsigned char>(scheme[0])))
        return false;
    for (const char c : scheme)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '+' || c == '-' || c == '.'))
            return false;
    const size_t start = sep + 3;
    const size_t end = text.find_first_of("/?#", start);
    std::string authority = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (const size_t at = authority.rfind('@'); at != std::string::npos)
        authority.erase(0, at + 1);
    std::string host, portText;
    if (!authority.empty() && authority[0] == '[') {
        const size_t close = authority.find(']');
        if (close == std::string::npos)
            return false;
        host = authority.substr(1, close - 1);
        const std::string rest = authority.substr(close + 1);
        if (!rest.empty()) {
            if (rest[0] != ':')
                return false;
            portText = rest.substr(1);
        }
        for (const char c : host)
            if (!(std::isxdigit(static_cast<unsigned char>(c)) || c == ':' || c == '.' || c == '%' || std::isalnum(static_cast<unsigned char>(c))))
                return false;
    } else {
        const size_t colon = authority.rfind(':');
        if (colon == std::string::npos) {
            host = authority;
        } else {
            host = authority.substr(0, colon);
            portText = authority.substr(colon + 1);
        }
        for (const char c : host)
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_' || c == '~' || c == '%' || (static_cast<unsigned char>(c) >= 0x80)))
                return false;
    }
    int port = -1;
    if (!portText.empty()) {
        for (const char c : portText)
            if (!isAsciiDigit(c))
                return false;
        const auto p = parseInt64(portText);
        if (!p || *p > 65535)
            return false;
        port = int(*p);
    }
    out.scheme = toLowerAscii(scheme);
    out.host = toLowerAscii(host);
    out.port = port;
    return true;
}

// The boolean settings storeSetting() wrote: name -> Loom.conf key.
struct BoolSettingKey {
    const char *name;
    const char *qkey;
};

constexpr BoolSettingKey kBoolSettings[] = {
    {"lyricsFromDms", "lyrics/fromDms"},
    {"lyricsRoonFallback", "lyrics/roonFallback"},
    {"playlistsInRail", "ui/playlistsInRail"},
    {"railStartsExpanded", "ui/railExpanded"},
    {"nowPlayingLyrics", "ui/nowPlayingLyrics"},
    {"nowPlayingFormat", "ui/nowPlayingFormat"},
    {"showTrackNumbers", "ui/trackNumbers"},
    {"showPlaylistLinks", "ui/playlistLinks"},
    {"showTagLinks", "ui/tagLinks"},
    {"listenLaterOnHome", "ui/listenLaterOnHome"},
    {"composersClassicalOnly", "ui/composersClassicalOnly"},
    {"autoApproveExtensions", "extensions/autoApprove"},
};

// Roon's default folder table (her Roon: #, Name, Length, Album Artist, Album, Format, Date Added, Size).
const Json &folderDefaultColumns()
{
    static const Json k = Json::array({"TrackNumber", "Name", "TrackLength", "AlbumPerformedBy", "AlbumTitle", "Format", "DateAdded", "Size"});
    return k;
}

} // namespace

// Roon's row line: "181 tracks, 12 hours". Hours round up: her "Songs for driving" is
// 40363 s (11 h 13 min) and Roon shows "12 hours" on the row and the playlist header.
std::string playlistSubtitle(int tracks, int64_t seconds)
{
    std::string s = tracks == 1 ? std::string("1 track") : std::to_string(tracks) + " tracks";
    if (seconds <= 0)
        return s;
    if (seconds >= 3600) {
        const int64_t h = (seconds + 3599) / 3600;
        return s + (h == 1 ? std::string(", 1 hour") : ", " + std::to_string(h) + " hours");
    }
    const int64_t m = (seconds + 59) / 60;
    return s + (m == 1 ? std::string(", 1 minute") : ", " + std::to_string(m) + " minutes");
}

// ---- construction -----------------------------------------------------------------------------------

Controller::Controller(DaemonState &state)
    : m_state(state)
{
    seedProps();
    // artBase can be set through DaemonState directly: webDisplayUrl follows it.
    m_conns.push_back(m_state.props.changed.scoped([this](const std::string &name) {
        if (name == "artBase")
            set("webDisplayUrl", webDisplayUrl());
    }));
    watchSettingsFile();
}

Controller::~Controller()
{
#ifndef LOOM_OS9
    m_settingsWatch.reset();
#endif
    if (m_inotifyFd >= 0)
        ::close(m_inotifyFd);
}

#ifdef LOOM_OS9
void Controller::watchSettingsFile() {}   // no other program writes the settings
void Controller::onSettingsDirEvent() {}
#else
void Controller::watchSettingsFile()
{
    const std::string &file = m_state.settingsFile();
    const size_t slash = file.rfind('/');
    if (file.empty() || slash == std::string::npos)
        return;
    const std::string dir = file.substr(0, slash);
    m_settingsBase = file.substr(slash + 1);
    m_inotifyFd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotifyFd < 0)
        return;
    // QSettings writes a temp file and renames it over Loom.conf (IN_MOVED_TO); plain writers close it.
    if (::inotify_add_watch(m_inotifyFd, dir.c_str(), IN_CLOSE_WRITE | IN_MOVED_TO) < 0) {
        ::close(m_inotifyFd);
        m_inotifyFd = -1;
        return;
    }
    m_settingsWatch = std::make_unique<loom::base::IoWatch>(m_inotifyFd, EPOLLIN, [this](uint32_t) { onSettingsDirEvent(); },
                                                            m_state.loop());
}

void Controller::onSettingsDirEvent()
{
    alignas(inotify_event) char buf[4096];
    bool ours = false;
    for (;;) {
        const ssize_t n = ::read(m_inotifyFd, buf, sizeof buf);
        if (n <= 0)
            break;
        for (char *p = buf; p < buf + n;) {
            const auto *ev = reinterpret_cast<const inotify_event *>(p);
            if (ev->len && m_settingsBase == ev->name)
                ours = true;
            p += sizeof(inotify_event) + ev->len;
        }
    }
    if (!ours)
        return;
    // Through set(), never seed(): seed marks a value as sent and would swallow a change still
    // waiting to go out (chooseSort writes the file, the event lands before the flush). set() only
    // sends what differs, so loomd2's own writes cost a diff and nothing else.
    refreshSettingsProps();
    set("sorts", readSorts());
}
#endif // LOOM_OS9

void Controller::seedProps()
{
    // RoonController's member defaults, one entry per prop exportProperties() listed (DaemonState seeds
    // coreName, zones, currentZoneId and artBase; the settings keys, tagsView, webDisplayUrl and
    // sortOptionsAll are computed below, sorts by loadSorts()).
    Json o = Json::object();
    o["services"] = Json::array();
    o["cores"] = Json::array();
    o["coreId"] = "";
    o["coreVersion"] = "";
    o["profiles"] = Json::array();
    o["profileId"] = "";
    for (const char *name : {"album", "artist", "work", "genre", "genreEdit", "composerCounts", "trackMenu", "trackSheet",
                             "nowPlayingInfo", "nowPlayingArtist", "tagInfo", "albumsView", "browserViews", "focusMore",
                             "playlistInfo", "playlistImprover", "deletePreview", "folderInfo", "home", "searchView",
                             "zoneSettings", "corePrefs", "zoneDsp", "signalPath", "updates", "storage", "storageBrowse",
                             "editInfo", "serverSettings", "backups", "libraryMaintenance", "zoneSetup", "searchSuggest",
                             "waveform", "artistExtras", "alerts", "discover", "homeStatsMore", "exportInfo", "shareLink",
                             "liveRadio", "radioInfo", "queueInfo", "dspUploadResult", "deleteResult", "dspHeadphoneDb",
                             "raatEndpoint", "mprisStatus"})
        o[name] = Json::object();
    for (const char *name : {"tags", "focusColumns", "playlistRows", "playlistFolders", "recentSearches", "displays",
                             "serviceLogins", "audioDevices", "extensions", "extensionAuthorizations"})
        o[name] = Json::array();
    o["focusPage"] = "albums";
    o["foldersStatus"] = "";
    o["listenLaterPrefs"] = Json{{"loaded", false}, {"duration", 1800}, {"percent", 0.25}};
    o["tagsView"] = tagsView();
    o["webDisplayUrl"] = webDisplayUrl();
    o["sortOptionsAll"] = sortOptionsAll();
    const Json settings = exportSettings();
    for (const auto &[k, v] : settings.items())
        o[k] = v;
    // DaemonState seeded the link empty; a fresh start is "searching".
    if (jstr(m_state.props.get("internalLink")).empty())
        o["internalLink"] = "searching";
    m_state.props.seed(o);
    loadSorts();
}

void Controller::refreshSettingsProps()
{
    const Json settings = exportSettings();
    for (const auto &[k, v] : settings.items())
        set(k, v);
    set("tagsView", tagsView());
    set("webDisplayUrl", webDisplayUrl());
    set("sortOptionsAll", sortOptionsAll());
}

// ---- Sorting.cpp ----------------------------------------------------------------------------------------

Json Controller::sortOptionsAll() const
{
    Json m = Json::object();
    for (const auto &[page, options] : sortTable()) {
        std::vector<SortOption> offered;
        for (const SortOption &o : options)
            if (sortOffered(page, o.key))
                offered.push_back(o);
        m[page] = sortOptionList(offered);
    }
    return m;
}

void Controller::limitSorts(std::map<std::string, std::set<std::string>> keys)
{
    m_sortKeys = std::move(keys);
    set("sortOptionsAll", sortOptionsAll());
    set("sorts", readSorts());
}

bool Controller::sortOffered(const std::string &page, const std::string &key) const
{
    const auto it = m_sortKeys.find(page);
    return it == m_sortKeys.end() || it->second.contains(key);
}

void Controller::loadSorts()
{
    m_state.props.seed(Json{{"sorts", readSorts()}});
}

Json Controller::readSorts() const
{
    IniSettings s(m_state.settingsFile());
    Json sorts = Json::object();
    for (const auto &[page, options] : sortTable()) {
        (void)options;
        const SortOption *def = findSort(page, defaultSortKey(page));
        std::string key = s.stringValue("ui/sort/" + page + "/key");
        if (key.empty() && page == "albums") {
            // DuxRoon before Roon's own list: ui/albumsSort (added|released|most_played|title|artist|random|popular).
            const std::string old = s.stringValue("ui/albumsSort");
            key = old == "released" ? std::string("date") : old == "popular" ? std::string() : old;
        }
        const SortOption *o = findSort(page, key);
        if (!o || !sortOffered(page, key))
            o = def;
        const bool asc = s.boolValue("ui/sort/" + page + "/asc", o->asc);
        sorts[page] = sortEntry(*o, asc);
    }
    return sorts;
}

void Controller::chooseSort(const std::string &page, const std::string &key)
{
    const SortOption *o = findSort(page, key);
    if (!o || !sortOffered(page, key))
        return;
    const Json cur = sortFor(page);
    // Same option again: flip it (Roon, verified on My Albums); a new one starts in its own direction.
    const bool asc = jstr(cur, "key") == key ? !jbool(cur, "asc") : o->asc;
    const Json e = sortEntry(*o, o->dir ? asc : true);
    Json sorts = asObject(get("sorts"));
    sorts[page] = e;
    {
        IniSettings s(m_state.settingsFile());
        s.setValue("ui/sort/" + page + "/key", key);
        s.setValue("ui/sort/" + page + "/asc", jget(e, "asc"));
    }
    set("sorts", sorts);
    command("sort", Json{{"page", page}});
}

Json Controller::sortFor(const std::string &page) const
{
    return asObject(jget(get("sorts"), page));
}

Json Controller::browserView(const std::string &page) const
{
    return asObject(jget(get("browserViews"), page));
}

// ---- connection ---------------------------------------------------------------------------------------------

void Controller::setConnection(const std::string &coreName, const std::string &link)
{
    m_state.setCoreName(coreName);
    m_state.setInternalLink(link);
}

void Controller::setArtBase(const std::string &base)
{
    m_state.setArtBase(base);
    set("webDisplayUrl", webDisplayUrl());
}

std::string Controller::webDisplayUrl() const
{
    ParsedUrl u;
    if (!parseHttpUrl(m_state.artBase(), u) || u.host.empty())
        return {};
    return u.scheme + "://" + u.host + ":" + std::to_string(u.port >= 0 ? u.port : 9330) + "/display/";
}

void Controller::setCores(const Json &cores, const std::string &currentId, const std::string &version)
{
    set("cores", asArray(cores));
    set("coreId", currentId);
    set("coreVersion", version);
}

void Controller::setProfiles(const Json &profiles, const std::string &current)
{
    set("profiles", asArray(profiles));
    set("profileId", current);
}

// ---- shelves and lists ----------------------------------------------------------------------------------------

std::string Controller::shelfKey(const std::string &service, const std::string &method, const Json &args)
{
    std::string key = service + "/" + method;
    const std::string path = jstr(args, "path");
    if (!path.empty())
        key += "/" + path;
    // nugs shelves differ by their argument (as RoonController::shelfKey); a caller-given `path` already names the shelf.
    if (!path.empty())
        return key;
    if (jhas(args, "year"))
        key += "/year=" + jstr(args, "year");
    if (jhas(args, "song"))
        key += "/song=" + jstr(args, "song");
    if (jhas(args, "venues")) {
        std::string vs;
        for (const std::string &v : jstringList(jget(args, "venues")))
            vs += (vs.empty() ? "" : ",") + v;
        key += "/venues=" + vs;
    } else if (jhas(args, "venue")) {
        key += "/venues=" + jstr(args, "venue");
    }
    return key;
}

void Controller::refreshShelves()
{
    m_staleShelves.clear();
    for (const auto &[id, model] : m_state.models.all()) {
        (void)model;
        if (id.starts_with("shelf:"))
            m_staleShelves.insert(id.substr(6));
    }
}

void Controller::loadList(const std::string &name, const Json &args)
{
    Json a = asObject(args);
    a["name"] = name;
    command("loadList", a);
}

// ---- lyrics ---------------------------------------------------------------------------------------------------

void Controller::requestLyrics(const LyricsQuery &, std::function<void()> roonFallback)
{
    // No DMS provider in the daemon: the Roon fallback when it is on, else the lyrics are cleared.
    if (!lyricsRoonFallback())
        roonFallback = {};
    if (roonFallback)
        roonFallback();
    else
        clearLyricsData();
}

// ---- playlists ---------------------------------------------------------------------------------------------------

Json Controller::playlistSort(const std::string &where) const
{
    IniSettings st(m_state.settingsFile());
    const std::string key = st.stringValue(sortPrefKey(where), "modified");
    return Json{{"key", key}, {"ascending", st.boolValue(sortPrefKey(where) + "Asc", defaultAscending(key))}};
}

void Controller::setPlaylistSortOrder(const std::string &where, const std::string &key, bool ascending)
{
    if (!playlistSortKeyOk(key) || (where != "page" && where != "rail"))
        return;
    {
        IniSettings st(m_state.settingsFile());
        st.setValue(sortPrefKey(where), key);
        st.setValue(sortPrefKey(where) + "Asc", ascending);
    }
    refreshSettingsProps();
    republishPlaylists();
}

void Controller::setPlaylistRows(const Json &rows)
{
    set("playlistRows", asArray(rows));
    republishPlaylists();
}

Json Controller::playlistRow(const std::string &oid) const
{
    for (const Json &r : asArray(get("playlistRows")))
        if (jstr(r, "oid") == oid)
            return asObject(r);
    return Json::object();
}

void Controller::republishPlaylists()
{
    const Json all = asArray(get("playlistRows"));
    const auto sorted = [&](const std::string &where) {
        const Json s = playlistSort(where);
        const std::string key = jstr(s, "key");
        const bool asc = jbool(s, "ascending");
        std::vector<Json> rows(all.begin(), all.end());
        std::stable_sort(rows.begin(), rows.end(), [&](const Json &a, const Json &b) {
            int c = 0;
            if (key == "name")
                c = localeAwareCompare(jstr(a, "sortKey"), jstr(b, "sortKey"));
            else {
                const char *f = key == "tracks" ? "tracks" : key == "length" ? "length" : "modified";
                const int64_t x = jint64(a, f), y = jint64(b, f);
                c = x < y ? -1 : x > y ? 1 : 0;
            }
            return asc ? c < 0 : c > 0;
        });
        Json out = Json::array();
        for (Json &r : rows)
            out.push_back(std::move(r));
        return out;
    };
    // The daemon never set a playlist filter or folder id: the page shows the rows outside any folder.
    Json page = Json::array();
    for (const Json &r : sorted("page"))
        if (jstr(r, "folderId").empty())
            page.push_back(r);
    rowPlaylists()->setRows(page);
    rowRailPlaylists()->setRows(sorted("rail"));
}

// ---- views --------------------------------------------------------------------------------------------------------

Json Controller::tagsView() const
{
    IniSettings s(m_state.settingsFile());
    return Json{{"sort", s.stringValue("ui/tagsSort", "name")},
                {"shared", s.boolValue("ui/tagsShared", true)},
                {"profile", m_tagsProfile},
                {"filter", m_tagsFilter},
                {"ready", m_tagsReady}};
}

void Controller::setTagsView(const Json &v)
{
    {
        IniSettings s(m_state.settingsFile());
        if (jhas(v, "sort"))
            s.setValue("ui/tagsSort", jstr(v, "sort"));
        if (jhas(v, "shared"))
            s.setValue("ui/tagsShared", jbool(v, "shared"));
    }
    if (jhas(v, "profile"))
        m_tagsProfile = jstr(v, "profile");
    if (jhas(v, "filter"))
        m_tagsFilter = jstr(v, "filter");
    set("tagsView", tagsView());
    loadList("tags", tagsView());
}

void Controller::setTagsReady(bool on)
{
    if (on == m_tagsReady)
        return;
    m_tagsReady = on;
    set("tagsView", tagsView());
}

Json Controller::folderView() const
{
    IniSettings s(m_state.settingsFile());
    std::vector<std::string> columns = jstringList(s.value("ui/folderColumns"));
    Json cols;
    if (columns.empty())
        cols = folderDefaultColumns();
    else {
        cols = Json::array();
        for (const std::string &c : columns)
            cols.push_back(c);
    }
    return Json{{"columns", cols},
                {"defaultColumns", folderDefaultColumns()},
                {"sort", int(s.intValue("ui/folderSort", 1))},            // Name
                {"direction", int(s.intValue("ui/folderDirection", 1))}}; // Ascending
}

void Controller::setFolderView(const Json &v)
{
    const Json old = folderView();
    {
        IniSettings s(m_state.settingsFile());
        if (jhas(v, "columns"))
            s.setValue("ui/folderColumns", Json(jstringList(jget(v, "columns"))));
        if (jhas(v, "sort"))
            s.setValue("ui/folderSort", std::clamp(jint(v, "sort"), 0, 13));
        if (jhas(v, "direction"))
            s.setValue("ui/folderDirection", std::clamp(jint(v, "direction"), 0, 2));
    }
    refreshSettingsProps();
    const Json now = folderView();
    // Only a new order needs the rows again; hiding a column is the page's business.
    if (jget(now, "sort") == jget(old, "sort") && jget(now, "direction") == jget(old, "direction"))
        return;
    command("folderView", now);
}

// ---- settings (Loom.conf) --------------------------------------------------------------------------------------------

bool Controller::boolSetting(const std::string &key, bool def) const
{
    return IniSettings(m_state.settingsFile()).boolValue(key, def);
}

bool Controller::lyricsFromDms() const { return boolSetting("lyrics/fromDms", true); }
bool Controller::lyricsRoonFallback() const { return boolSetting("lyrics/roonFallback", true); }
bool Controller::playlistsInRail() const { return boolSetting("ui/playlistsInRail", true); }
bool Controller::railStartsExpanded() const { return boolSetting("ui/railExpanded", true); }
bool Controller::nowPlayingLyrics() const { return boolSetting("ui/nowPlayingLyrics", true); }
bool Controller::nowPlayingFormat() const { return boolSetting("ui/nowPlayingFormat", true); }
bool Controller::showTrackNumbers() const { return boolSetting("ui/trackNumbers", false); }
bool Controller::showPlaylistLinks() const { return boolSetting("ui/playlistLinks", false); }
bool Controller::showTagLinks() const { return boolSetting("ui/tagLinks", false); }
bool Controller::composersClassicalOnly() const { return boolSetting("ui/composersClassicalOnly", true); }
bool Controller::autoApproveExtensions() const { return boolSetting("extensions/autoApprove", true); }

void Controller::setBoolSetting(const std::string &name, bool on)
{
    if (name == "composersClassicalOnly") {
        setComposersClassicalOnly(on);
        return;
    }
    if (name == "autoApproveExtensions") {
        setAutoApproveExtensions(on);
        return;
    }
    std::string qkey;
    for (const BoolSettingKey &k : kBoolSettings)
        if (name == k.name)
            qkey = k.qkey;
    if (qkey.empty() && name.find('/') != std::string::npos)
        qkey = name;   // the Loom.conf key itself
    if (qkey.empty()) {
        logWarning("Controller: unknown boolean setting {}", name);
        return;
    }
    IniSettings(m_state.settingsFile()).setValue(qkey, on);
    prefsChanged();
}

Json Controller::readPrefs() const
{
    // Seeds: her Roon's own files (ui.brooxgz keys, values verified 2026-11-26).
    using Seed = std::pair<std::string, std::function<Json()>>;
    static const std::vector<Seed> seeds{
        {"showHidden", [] { return Json(roonSetting("showhidden") == "1"); }},
        {"albumDates", [] { return Json(roonSetting("album_dates_sort_to") == "releasedate" ? std::string("release") : std::string("original")); }},
        {"artistSort", [] { return Json(roonSetting("artists_sort_to") == "lastname" ? std::string("last") : std::string("first")); }},
        {"composerSort", [] { return Json(roonSetting("composers_sort_to") == "firstname" ? std::string("first") : std::string("last")); }},
        {"compilationSort", [] { return Json(roonSetting("various_artists_sorts").empty() ? std::string("title") : std::string("various")); }},
        {"albumFormat", [] { return Json(roonSetting("album_format") == "true"); }},
        {"albumLoudness", [] { return Json(roonSetting("album_loudness_range") == "true"); }},
        {"albumCompilation", [] { return Json(roonSetting("show_album_compilation") == "true"); }},
        {"albumExplicit", [] { return Json(roonSetting("show_album_explicit") != "false"); }},
        {"albumTidal", [] { return Json(roonSetting("show_album_tidal") != "false"); }},
        {"albumInLibrary", [] { return Json(roonSetting("show_album_in_library") != "false"); }},
        {"allowMoreCovers", [] { return Json(roonSetting("small_covers") == "true"); }},
        // "Show library counts for recordings" (settings_general.show_library_counts): the album page's
        // per-track count is library-only instead of library + streaming.
        {"libraryCounts", [] { return Json(roonSetting("performances_count") == "true"); }},
        // Work details' "Only complete performances" (on unless the file says "false"); the album page
        // counts complete performances with it when the Core has any (client AlbumDetail).
        {"onlyCompletePerformances", [] { return Json(roonSetting("work_details_only_complete_performances") != "false"); }},
        // Roon's default is on; her Roon writes "0" when it is turned off.
        {"folderArt", [] { return Json(roonSetting("showalbumcoversforfolders") != "0"); }},
        {"showScrollToTop", [] { return Json(true); }},
        // Customize album display: "Show album pick badge" / "Show album rating" (settings.show_album_pick /
        // show_album_rating; the toggles write "true" or "", nothing sets them first: off unless "true").
        {"albumPick", [] { return Json(roonSetting("show_album_pick") == "true"); }},
        {"albumRating", [] { return Json(roonSetting("show_album_rating") == "true"); }},
        // The rest of Customize album display (settings.broo:269-597): the toggles write "hide" / "" (on unless "hide")
        // or "true" / "" (off unless "true"), the same way. albumBanned only shows with Broker.SupportsGlobalBans,
        // albumKkbox only while KKBOX is signed in.
        {"albumListenLater", [] { return Json(roonSetting("show_album_listen_later") != "hide"); }},
        {"albumFavorite", [] { return Json(roonSetting("show_album_favorite") != "hide"); }},
        {"albumBanned", [] { return Json(roonSetting("show_album_ban") != "hide"); }},
        {"albumQobuz", [] { return Json(roonSetting("show_album_qobuz") != "hide"); }},
        {"albumKkbox", [] { return Json(roonSetting("show_album_kkbox") != "hide"); }},
        {"albumNugs", [] { return Json(roonSetting("show_album_nugs") != "hide"); }},
        {"albumMqa", [] { return Json(roonSetting("show_album_mqa") == "true"); }},
        {"albumLive", [] { return Json(roonSetting("show_album_live") == "true"); }},
        {"albumBootleg", [] { return Json(roonSetting("show_album_bootleg") == "true"); }},
        {"albumVersion", [] { return Json(roonSetting("album_version") == "true"); }},
        // Settings > General "Show Drops creation suggestions" (settings.broo:1621-1635), under "Show Drops on artist pages".
        {"dropsCreationSuggestions", [] { return Json(roonSetting("show_drops_creation_suggestions") != "hide"); }},
        // Settings > Setup "Enable Roon Radio notifications" (settings.broo:2015-2024): hide_radio_popup "true" = off.
        {"radioNotifications", [] { return Json(roonSetting("hide_radio_popup") != "true"); }},
        // Now Playing's "Album art: Cycle through gallery" (dialog_customize_nowplaying, queue.broo:2705-2712: "true" or "")
        // and its interval in ms as a string (reset_rotating_art_timer, queue.broo:3809-3813: "" becomes "22000").
        {"nowPlayingRotateArt", [] { return Json(roonSetting("nowplaying_rotate_art") == "true"); }},
        {"nowPlayingRotateArtSpeed", [] {
             const std::string v = roonSetting("nowplaying_rotate_art_speed");
             return Json(v.empty() ? std::string("22000") : v);
         }},
    };
    IniSettings s(m_state.settingsFile());
    Json out = Json::object();
    for (const auto &[key, seed] : seeds) {
        const std::string k = "prefs/" + key;
        if (!s.contains(k))
            s.setValue(k, seed());   // seed once, then DuxRoon's own value wins
        out[key] = s.value(k);
    }
    // QSettings hands back strings for bools written by another run: normalise.
    for (const std::string &b : boolPrefs())
        out[b] = Json(jstr(jget(out, b)) == "true");
    return out;
}

void Controller::setPref(const std::string &key, const Json &value)
{
    {
        IniSettings s(m_state.settingsFile());
        s.setValue("prefs/" + key, value);
        // The prefs are read back from the file: unsaved, the switch jumps back, so say why (#22).
        if (!s.sync())
            m_state.notify("Loom couldn't save the setting (" + s.errorString() + ").");
    }
    prefsChanged();
    command("prefsChanged", Json{{"key", key}});
}

// The `setSetting` whitelist (RoonControllerIpc.cpp lists the keys): typed, validated, then through
// the same setter the Qt side uses, so it persists and notifies exactly like it. False = rejected.
bool Controller::applySetting(const std::string &key, const Json &value)
{
    const auto isBool = [&] { return value.is_boolean(); };
    const auto isString = [&] { return value.is_string(); };
    const auto isList = [&] { return value.is_array(); };
    const auto isMap = [&] { return value.is_object(); };
    const auto boolKey = [&](const char *name) { return key == name; };

    if (key.starts_with("prefs.")) {
        const std::string name = key.substr(6);
        if (!jhas(prefs(), name))
            return false;
        if (isBoolPref(name) ? !isBool() : !isString())
            return false;
        setPref(name, value);
        return true;
    }
    if (key == "prefs") {
        if (!isMap())
            return false;
        bool ok = true;
        for (const auto &[k, v] : value.items())
            ok = applySetting("prefs." + k, v) && ok;
        return ok;
    }
    if (boolKey("lyricsFromDms") || boolKey("lyricsRoonFallback") || boolKey("playlistsInRail") || boolKey("railStartsExpanded")
        || boolKey("nowPlayingLyrics") || boolKey("nowPlayingFormat") || boolKey("showTrackNumbers") || boolKey("showPlaylistLinks")
        || boolKey("showTagLinks") || boolKey("listenLaterOnHome") || boolKey("composersClassicalOnly") || boolKey("autoApproveExtensions")) {
        if (!isBool())
            return false;
        const bool on = value.get<bool>();
        if (key == "composersClassicalOnly")
            setComposersClassicalOnly(on);
        else if (key == "autoApproveExtensions")
            setAutoApproveExtensions(on);
        else
            setBoolSetting(key, on);
        return true;
    }
    if (key == "composerCredits") {
        static const std::vector<std::string> levels{"less", "default", "more", "always"};
        if (!isString() || std::find(levels.begin(), levels.end(), jstr(value)) == levels.end())
            return false;
        setComposerCredits(jstr(value));
        return true;
    }
    if (key == "homeStatsPeriod") {
        static const std::vector<std::string> periods{"week", "month", "year", "alltime"};
        if (!isString() || std::find(periods.begin(), periods.end(), jstr(value)) == periods.end())
            return false;
        setHomeStatsPeriod(jstr(value));
        return true;
    }
    if (key == "manualCoreHost") {
        if (!isString())
            return false;
        setManualCoreHost(jstr(value));
        return true;
    }
    if (key == "nowPlayingPages") {
        if (!isList())
            return false;
        Json out = Json::array();
        for (const Json &v : value) {
            Json m = asObject(v);
            if (jstr(m, "type").empty())
                return false;
            m["checked"] = jbool(m, "checked");
            out.push_back(m);
        }
        setNowPlayingPages(out);
        return true;
    }
    if (key == "nameLanguages") {
        if (!isList())
            return false;
        Json out = Json::array();
        for (const Json &v : value) {
            const Json m = asObject(v);
            if (jstr(m, "tag").empty())
                return false;
            out.push_back(Json{{"tag", jstr(m, "tag")}, {"native", jstr(m, "native")}, {"enabled", jbool(m, "enabled")}});
        }
        setNameLanguages(out);
        return true;
    }
    if (key == "editorialList") {
        if (!isList())
            return false;
        Json out = Json::array();
        for (const Json &v : value) {
            const Json m = asObject(v);
            if (jstr(m, "source").find(':') == std::string::npos)
                return false;
            out.push_back(Json{{"name", jstr(m, "name")}, {"source", jstr(m, "source")}, {"enabled", jbool(m, "enabled")}});
        }
        setEditorialList(out);
        return true;
    }
    if (key == "subgenreOrder") {
        const Json m = asObject(value);
        if (!isMap() || !jget(m, "ascending").is_boolean())
            return false;
        const std::string order = jstr(m, "order");
        if (order != "albums" && order != "name")
            return false;
        setSubgenreOrder(order, jbool(m, "ascending"));
        return true;
    }
    if (key == "folderView") {
        if (!isMap())
            return false;
        const Json m = value;
        if (jhas(m, "columns") && !jget(m, "columns").is_array())
            return false;
        Json patch = Json::object();
        for (const char *k : {"columns", "sort", "direction"})
            if (jhas(m, k))
                patch[k] = jget(m, k);
        setFolderView(patch);
        return true;
    }
    if (key == "playActions") {
        Json lists;
        if (!applyPlayActions(playActionLists(), value, &lists))
            return false;
        setPlayActionLists(lists);
        return true;
    }
    if (key == "radioPopups") {
        if (!isMap())
            return false;
        for (const auto &[k, v] : value.items())
            if (!((k == "hideRadioPopup" || k == "hideDisablePopup") ? v.is_boolean() : k == "count" ? v.is_number_integer() : false))
                return false;
        setRadioPopups(value);
        return true;
    }
    if (key == "playlistsSort" || key == "railPlaylistsSort") {
        if (!isMap())
            return false;
        const Json m = value;
        const std::string k = jstr(m, "key");
        if (!playlistSortKeyOk(k))
            return false;
        setPlaylistSortOrder(key == "railPlaylistsSort" ? "rail" : "page", k, jhas(m, "ascending") ? jbool(m, "ascending") : defaultAscending(k));
        return true;
    }
    return false;
}

void Controller::setAutoApproveExtensions(bool on)
{
    if (on == autoApproveExtensions())
        return;
    IniSettings(m_state.settingsFile()).setValue("extensions/autoApprove", on);
    prefsChanged();
    command("autoApproveChanged", Json{{"on", on}});
}

std::string Controller::manualCoreHost() const
{
    std::string env = trimmed(envString("LOOM_CORE_HOST"));
    if (env.empty())
        env = trimmed(envString("DUXROON_CORE_HOST"));
    if (!env.empty())
        return env;
    return trimmed(IniSettings(m_state.settingsFile()).stringValue("core/manualHost"));
}

void Controller::setManualCoreHost(const std::string &host)
{
    const std::string h = trimmed(host);
    {
        IniSettings s(m_state.settingsFile());
        if (h == trimmed(s.stringValue("core/manualHost")))
            return;
        if (h.empty())
            s.remove("core/manualHost");
        else
            s.setValue("core/manualHost", h);
    }
    prefsChanged();
}

Json Controller::nameLanguages() const
{
    IniSettings s(m_state.settingsFile());
    if (settingValid(s, "names/languages"))
        return parsedArray(s.bytesValue("names/languages"));
    return importRoonLanguages();
}

void Controller::setNameLanguages(const Json &langs)
{
    IniSettings(m_state.settingsFile()).setBytes("names/languages", dumpJsonQtCompact(asArray(langs)));
    prefsChanged();
    command("languagesChanged", Json::object());
}

std::vector<std::string> Controller::enabledNameLanguages() const
{
    std::vector<std::string> out;
    for (const Json &v : nameLanguages())
        if (jbool(v, "enabled"))
            out.push_back(jstr(v, "tag"));
    return out.empty() ? std::vector<std::string>{"en"} : out;
}

Json Controller::editorialList() const
{
    IniSettings s(m_state.settingsFile());
    Json sources = Json::array();
    if (settingValid(s, "names/editorial"))
        sources = parsedArray(s.bytesValue("names/editorial"));
    else
        sources = qjArray(jget(parsedObject(roonSetting("editorial_source_preferences_v3")), "sources"));
    if (sources.empty())
        sources = defaultEditorialSources();
    Json out = Json::array();
    for (const Json &x : sources) {
        const Json o = qjObject(x);
        out.push_back(Json{{"name", jstrictStr(o, "display_name")},
                           {"source", jstrictStr(o, "source_name") + ":" + jstrictStr(o, "language_tag")},
                           {"enabled", qjBool(o, "enabled", false)}});
    }
    return out;
}

void Controller::setEditorialList(const Json &list)
{
    Json a = Json::array();
    for (const Json &x : asArray(list)) {
        const std::string src = jstr(x, "source");
        a.push_back(Json{{"display_name", jstr(x, "name")},
                         {"source_name", sectionBeforeColon(src)},
                         {"language_tag", sectionAfterColon(src)},
                         {"enabled", jbool(x, "enabled")}});
    }
    IniSettings(m_state.settingsFile()).setBytes("names/editorial", dumpJsonQtCompact(a));
    prefsChanged();
    command("editorialChanged", Json::object());
}

std::map<std::string, std::string> Controller::editorialSourceNames() const
{
    std::map<std::string, std::string> names;
    for (const Json &o : defaultEditorialSources())
        names[jstr(o, "source_name") + ":" + jstr(o, "language_tag")] = jstr(o, "display_name");
    for (const Json &v : editorialList()) {
        const std::string src = jstr(v, "source");
        const std::string name = jstr(v, "name");
        if (!src.empty() && !name.empty())
            names[src] = name;
    }
    return names;
}

std::vector<std::string> Controller::editorialSources() const
{
    std::vector<std::string> out;
    for (const Json &v : editorialList())
        if (jbool(v, "enabled"))
            out.push_back(jstr(v, "source"));
    if (out.empty())
        out = {"Rovi-albums:en", "Rovi-artists:en", "Wikipedia:en"};
    return out;
}

bool Controller::listenLaterOnHome() const
{
    IniSettings s(m_state.settingsFile());
    if (settingValid(s, "ui/listenLaterOnHome"))
        return s.boolValue("ui/listenLaterOnHome");
    // Roon's "Show Listen Later on Home" (seeded from her Roon: hidden when hide_listen_later_on_home_* exists).
    bool seeded = true;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(roonSettingsDir(), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->path().filename().string().starts_with("hide_listen_later_on_home_"))
            continue;
        std::error_code fec;
        if (std::filesystem::is_regular_file(it->path(), fec)) {
            seeded = false;
            break;
        }
    }
    s.setValue("ui/listenLaterOnHome", seeded);   // seed once
    return seeded;
}

// Seeded from the user's Roon (Settings/composer_verbosity: minimal | "" | more | all).
std::string Controller::composerCredits() const
{
    IniSettings s(m_state.settingsFile());
    if (settingValid(s, "ui/composerCredits"))
        return s.stringValue("ui/composerCredits");
    const std::string roon = roonSetting("composer_verbosity");
    const std::string seeded = roon == "all" ? "always" : roon == "minimal" ? "less" : roon == "more" ? "more" : "default";
    s.setValue("ui/composerCredits", seeded);   // seed once, like the name languages
    return seeded;
}

void Controller::setComposerCredits(const std::string &v)
{
    IniSettings(m_state.settingsFile()).setValue("ui/composerCredits", v);
    prefsChanged();
}

// Roon keeps the pages in Settings/nowplaying_pages_v2 as JSON [{type, bg, checked}]. Until
// Customize saves our own copy, read hers (missing file: the same list her Roon has). Lyrics that
// were switched off with the old Now Playing toggle (ui/nowPlayingLyrics=false) stay off.
Json Controller::nowPlayingPages() const
{
    IniSettings s(m_state.settingsFile());
    if (settingValid(s, "ui/nowPlayingPages"))
        return parsedArray(s.bytesValue("ui/nowPlayingPages"));
    Json pages = Json::array();
    if (const auto data = readFile(roonSettingsDir() + "/nowplaying_pages_v2"))
        pages = parsedArray(*data);
    if (pages.empty())
        pages = parsedArray(R"([{"type":"Nowplaying","bg":"Album","checked":true},{"type":"Lyrics","bg":"Blur","checked":true},)"
                            R"({"type":"Clean","bg":null,"checked":false},{"type":"Composition","bg":"Blur","checked":true},)"
                            R"({"type":"Review","bg":"Blur","checked":true},{"type":"Bio","bg":"Blur","checked":true},)"
                            R"({"type":"Credits","bg":"Blur","checked":true}])");
    if (!s.boolValue("ui/nowPlayingLyrics", true))
        for (Json &v : pages) {
            if (v.is_object() && jget(v, "type").is_string() && jstr(v, "type") == "Lyrics")
                v["checked"] = false;
        }
    return pages;
}

void Controller::setNowPlayingPages(const Json &pages)
{
    IniSettings(m_state.settingsFile()).setBytes("ui/nowPlayingPages", dumpJsonQtCompact(asArray(pages)));
    prefsChanged();
}

std::string Controller::homeStatsPeriod() const
{
    return IniSettings(m_state.settingsFile()).stringValue("ui/homeStatsPeriod", "week");
}

void Controller::setHomeStatsPeriod(const std::string &period)
{
    IniSettings(m_state.settingsFile()).setValue("ui/homeStatsPeriod", period);
    prefsChanged();
    command("homeStatsPeriod", Json{{"period", period}});
}

Json Controller::subgenreOrder() const
{
    IniSettings s(m_state.settingsFile());
    const std::string order = s.stringValue("ui/subgenreOrder", "albums");
    const bool ascending = s.boolValue("ui/subgenreAscending", false);
    return Json{{"order", order == "name" ? order : std::string("albums")}, {"ascending", ascending}};
}

void Controller::setSubgenreOrder(const std::string &order, bool ascending)
{
    {
        IniSettings s(m_state.settingsFile());
        s.setValue("ui/subgenreOrder", order);
        s.setValue("ui/subgenreAscending", ascending);
    }
    prefsChanged();
}

// Settings > Play actions: Roon keeps settings.play_actions as JSON [{id, items}]; Loom.conf ui/playActions holds the same
// text once set here. Until then her Roon's own file is read (never written back: reading seeds nothing).
Json Controller::playActionLists() const
{
    if (!m_playActionsSession.is_null())
        return m_playActionsSession;
    IniSettings s(m_state.settingsFile());
    if (settingValid(s, "ui/playActions"))
        return playButtonLists(loadPlayActions(s.bytesValue("ui/playActions")));
    return playButtonLists(loadPlayActions(roonSetting("play_actions")));
}

void Controller::setPlayActionLists(const Json &lists)
{
    m_playActionsSession = lists;
    IniSettings(m_state.settingsFile()).setBytes("ui/playActions", dumpJsonQtCompact(lists));
    prefsChanged();
}

// hide_radio_popup / hide_disable_popup are "true" when set (queue.broo:5318), radio_popup_count a number.
Json Controller::radioPopups() const
{
    IniSettings s(m_state.settingsFile());
    const bool hideRadio = settingValid(s, "ui/hideRadioPopup") ? s.boolValue("ui/hideRadioPopup") : roonSetting("hide_radio_popup") == "true";
    const bool hideDisable = settingValid(s, "ui/hideDisablePopup") ? s.boolValue("ui/hideDisablePopup")
                                                                     : roonSetting("hide_disable_popup") == "true";
    const int64_t count = settingValid(s, "ui/radioPopupCount") ? s.intValue("ui/radioPopupCount")
                                                                : parseInt64(roonSetting("radio_popup_count")).value_or(0);
    return Json{{"hideRadioPopup", hideRadio}, {"hideDisablePopup", hideDisable}, {"count", count}};
}

void Controller::setRadioPopups(const Json &patch)
{
    {
        IniSettings s(m_state.settingsFile());
        if (jhas(patch, "hideRadioPopup"))
            s.setValue("ui/hideRadioPopup", jbool(patch, "hideRadioPopup"));
        if (jhas(patch, "hideDisablePopup"))
            s.setValue("ui/hideDisablePopup", jbool(patch, "hideDisablePopup"));
        if (jhas(patch, "count"))
            s.setValue("ui/radioPopupCount", jint64(patch, "count"));
    }
    prefsChanged();
}

void Controller::setComposersClassicalOnly(bool on)
{
    if (on == composersClassicalOnly())
        return;
    IniSettings(m_state.settingsFile()).setValue("ui/composersClassicalOnly", on);
    prefsChanged();
    command("composersView", Json::object());
}

// ---- RoonControllerIpc.cpp -------------------------------------------------------------------------------------------

const std::vector<std::string> &Controller::settingKeys()
{
    static const std::vector<std::string> keys{
        "prefs", "lyricsFromDms", "lyricsRoonFallback",
        "playlistsInRail", "railStartsExpanded", "nowPlayingLyrics",
        "nowPlayingPages", "nowPlayingFormat", "composerCredits",
        "showTrackNumbers", "showPlaylistLinks", "showTagLinks",
        "nameLanguages", "editorialList", "autoApproveExtensions",
        "manualCoreHost", "listenLaterOnHome", "composersClassicalOnly",
        "subgenreOrder", "folderView", "homeStatsPeriod",
        "playlistsSort", "railPlaylistsSort", "playActions", "radioPopups",
    };
    return keys;
}

Json Controller::exportSettings() const
{
    Json o = Json::object();
    o["prefs"] = readPrefs();
    o["lyricsFromDms"] = lyricsFromDms();
    o["lyricsRoonFallback"] = lyricsRoonFallback();
    o["playlistsInRail"] = playlistsInRail();
    o["railStartsExpanded"] = railStartsExpanded();
    o["nowPlayingLyrics"] = nowPlayingLyrics();
    o["nowPlayingPages"] = nowPlayingPages();
    o["nowPlayingFormat"] = nowPlayingFormat();
    o["composerCredits"] = composerCredits();
    o["showTrackNumbers"] = showTrackNumbers();
    o["showPlaylistLinks"] = showPlaylistLinks();
    o["showTagLinks"] = showTagLinks();
    o["nameLanguages"] = nameLanguages();
    o["editorialList"] = editorialList();
    o["autoApproveExtensions"] = autoApproveExtensions();
    o["manualCoreHost"] = manualCoreHost();
    o["listenLaterOnHome"] = listenLaterOnHome();
    o["composersClassicalOnly"] = composersClassicalOnly();
    o["subgenreOrder"] = subgenreOrder();
    o["folderView"] = folderView();
    o["homeStatsPeriod"] = homeStatsPeriod();
    o["playlistsSort"] = playlistSort("page");
    o["railPlaylistsSort"] = playlistSort("rail");
    o["playActions"] = playActionsProp(playActionLists());
    o["radioPopups"] = radioPopups();
    return o;
}

} // namespace loom::daemon2
