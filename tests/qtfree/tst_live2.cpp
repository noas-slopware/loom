// loomd2 as a process against a fake Core, side by side with a recording of the Qt loomd (the oracle).
//
// The daemon runs a script over IPC v1 against the fake Core (tests/qtfree/fakecore): SOOD on
// 127.0.0.1:9003, the broker on :9332 with a small synthetic library and a MUSE-capable zone,
// plain HTTP on :9330. After every step the test waits until the daemon has
// been quiet for a while and records what a frontend would hold: every prop, every model (meta and
// the rows it was sent) and the messages of that step. The two recordings must be equal, up to the
// masks listed in maskVolatile().
//
// Never on the host network: the test refuses to start a daemon unless it runs in a private network
// namespace (only `lo`), which tests/qtfree/netns-run.sh provides; MPRIS gets a bus address that leads
// nowhere; config, state and runtime dirs are private.
//
// loomd2 is compared with tests/qtfree/data/live-golden.json: the recording of the Qt loomd, whose zones came over Roon's
// extension API, with the zone fields as loomd2 builds them now. LOOM_LIVE_OUT=<file> writes loomd2's own recording there.
#include "Harness.h"

#include "fakecore/FakeCore.h"
#include "fakecore/Scenario.h"

#include "roon2/intern/Args.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Loop.h"
#include "base/Socket.h"
#include "base/Strings.h"
#include "base/System.h"

#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace loom::base;
using loom::fake::FakeCore;
using loom::fake::fieldsWith;
using loom::fake::membersWith;
using loom::intern2::BinaryReader;
using loom::intern2::BinaryWriter;
using loom::intern2::ObjRef;
using loom::intern2::PropType;
using loom::intern2::Value;

namespace {

void spin(int ms)
{
    const int64_t until = Loop::nowMs() + ms;
    while (Loop::nowMs() < until)
        Loop::instance().processEvents(5);
}

// Only a loopback interface: inside netns-run.sh's private network namespace. /proc/self/net/dev is
// per network namespace (/sys/class/net shows whatever namespace mounted /sys, i.e. the host's).
bool privateNetwork()
{
    const auto dev = loom::base::readFile("/proc/self/net/dev");
    if (!dev)
        return false;
    int interfaces = 0;
    bool onlyLo = true;
    for (const std::string &line : loom::base::split(*dev, '\n')) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        ++interfaces;
        if (loom::base::trimmed(line.substr(0, colon)) != "lo")
            onlyLo = false;
    }
    return interfaces > 0 && onlyLo;
}

const std::string kZoneIdHex = "0110203040506070809000aabbccddeeff";
constexpr int kTracks = 2500;
const std::string kProfileHex = "0104f8f025da53d0498315a4c56ec489e8";   // setupScenario's profile 5

// ProfileData<int?> for profile 5: count, then per profile sooid, has-value, value.
Value profileRating(int halfStars)
{
    return Value(Bytes(BinaryWriter().integer(1).sooid(fromHex(kProfileHex)).boolean(true).integer(halfStars).data()));
}

// ---- the scenario --------------------------------------------------------------------------------

void setupScenario(FakeCore &core)
{
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    core.simpleType(api + "RootService", {{"Library", PT::Object}, {"Transport", PT::Object}, {"Profiles", PT::Object}, {"Extras", PT::Object}});
    core.dataListType(api + "Extra");
    core.simpleType(api + "Profile", membersWith("Profile", {{"ProfileId", PT::Sooid}, {"Name", PT::String}}));
    core.dataListType(api + "Profile");
    core.simpleType(api + "Library", membersWith("Library", {{"AlbumCount", PT::Int}, {"TrackCount", PT::Int}, {"MainPerformerCount", PT::Int},
                                      {"ComposerCount", PT::Int}, {"ClassicalComposerCount", PT::Int}}));
    core.simpleType(api + "Transport", membersWith("Transport", {{"Zones", PT::Object}}));
    core.dataListType(api + "Zone");
    core.simpleType(api + "Zone", membersWith("Zone", {{"ZoneId", PT::Sooid}, {"DisplayName", PT::String}, {"Endpoints", PT::Object}}));
    core.dataListType(api + "Endpoint");
    core.simpleType(api + "Endpoint", membersWith("Endpoint", {{"DisplayName", PT::String}, {"Device", PT::Object}}));
    core.simpleType(api + "AudioDevice", {{"DisplayName", PT::String}, {"CommonConfig", PT::Object}});
    core.simpleType(api + "AudioDeviceCommonConfig", {{"SupportsDspConfig", PT::Bool}});
    core.simpleType(api + "DspConfig", {{"IsEnabled", PT::Bool}, {"AutoApply", PT::Bool}});
    core.simpleType(api + "Image", {{"Url", PT::String}});
    core.simpleType(api + "AlbumFormat", {{"FormatString", PT::String}});
    core.simpleType(api + "AlbumLite", membersWith("AlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"PerformedBy", PT::String},
                                        {"IsCompilation", PT::Bool}, {"Image", PT::Object}, {"AlbumFormat", PT::Object},
                                        {"LoudnessRange", PT::Double}}));
    core.simpleType(api + "PerformerLite", membersWith("PerformerLite", {{"PerformerId", PT::Long}, {"Name", PT::String}}));
    core.simpleType(api + "VirtualQueryElement", {{"Data", PT::Object}});
    for (const char *kind : {"Album", "Performer", "Track", "Work", "HistoryPlay"})
        core.simpleType(api + "Virtual" + kind + (std::string(kind) == "HistoryPlay" ? "Query" : "LiteQuery"), {{"Count", PT::Int}});

    // Settings, displays, devices, extensions, updates, storage, the queue (fakecore/Scenario.cpp),
    // hung off the root so the session's sweep keeps them.
    std::vector<uint64_t> extras;
    loom::fake::addCoreObjects(core, extras);
    const Value profile(fromHex(kProfileHex));
    core.initial(core.pushObject(3, api + "RootService", {{"Library", ObjRef{10}}, {"Transport", ObjRef{11}}, {"Profiles", ObjRef{6}},
                                                        {"Extras", ObjRef{1999}}}));
    core.initial(core.pushList(1999, api + "DataList<" + api + "Extra>", extras));
    core.initial(core.pushList(6, api + "DataList<" + api + "Profile>", {5}));
    core.initial(core.pushObject(5, api + "Profile", fieldsWith("Profile", {{"ProfileId", profile}, {"Name", "Test Profile"}})));
    core.initial(core.pushObject(10, api + "Library", fieldsWith("Library", {{"AlbumCount", 3}, {"TrackCount", 30}, {"MainPerformerCount", 2},
                                                     {"ComposerCount", 4}, {"ClassicalComposerCount", 1}})));
    core.initial(core.pushObject(11, api + "Transport", fieldsWith("Transport", {{"Zones", ObjRef{12}}})));
    core.initial(core.pushList(12, api + "DataList<" + api + "Zone>", {20}));
    core.initial(core.pushObject(20, api + "Zone", fieldsWith("Zone", {{"ZoneId", Value(fromHex(kZoneIdHex))}, {"DisplayName", "Living Room"},
                                                  {"Endpoints", ObjRef{21}}})));
    core.initial(core.pushList(21, api + "DataList<" + api + "Endpoint>", {22}));
    core.initial(core.pushObject(22, api + "Endpoint", fieldsWith("Endpoint", {{"DisplayName", "DAC"}, {"Device", ObjRef{23}}})));
    core.initial(core.pushObject(23, api + "AudioDevice", {{"DisplayName", "USB DAC"}, {"CommonConfig", ObjRef{24}}}));
    core.initial(core.pushObject(24, api + "AudioDeviceCommonConfig", {{"SupportsDspConfig", true}}));

    // MUSE: the zone's DSP configuration.
    core.on("AudioDeviceCommonConfig::GetDspConfig(", [&core, api](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before = core.pushObject(500, api + "DspConfig", {{"IsEnabled", true}, {"AutoApply", false}}) + FakeCore::flush();
        r.payload = BinaryWriter().flexLong(500).data();
        return r;
    });

    // Library browsers: Virtual<Kind>Query -> a query object, RetainPage -> the page's elements + the Page event.
    struct Row {
        uint64_t id;
        std::string title, by;
        double dr;
    };
    static const std::vector<Row> albums = {{7001, "Blue Train", "[[11|John Coltrane]]", 12.4},
                                            {7002, "Kind of Blue", "[[12|Miles Davis]]", 11.0},
                                            {7003, "Giant Steps", "[[11|John Coltrane]] & Friends", 0}};
    static const std::vector<Row> artists = {{11, "John Coltrane", "", 0}, {12, "Miles Davis", "", 0}};
    auto nextQuery = std::make_shared<uint64_t>(10000);
    auto queryKind = std::make_shared<std::map<uint64_t, std::string>>();
    for (const char *kind : {"Album", "Performer", "Track", "Work"}) {
        const std::string k = kind;
        core.on("Library::Virtual" + k + "Query(", [&core, api, k, nextQuery, queryKind](const FakeCore::Call &) {
            const uint64_t q = (*nextQuery += 100);
            (*queryKind)[q] = k;
            // My Tracks is long (25 pages): two clients reading far apart must not make pages thrash.
            const int count = k == "Album" ? int(albums.size()) : k == "Performer" ? int(artists.size()) : k == "Track" ? kTracks : 0;
            FakeCore::Reply r;
            r.before = core.pushObject(q, api + "Virtual" + k + "LiteQuery", {{"Count", count}});
            r.payload = BinaryWriter().flexLong(q).data();
            r.after = FakeCore::flush();
            return r;
        });
        core.on("Virtual" + k + "LiteQuery::RetainPage(", [&core, api, k, queryKind](const FakeCore::Call &c) {
            BinaryReader rd(c.args);
            const int page = rd.integer();
            FakeCore::Reply r;
            std::vector<uint64_t> elements;
            if (k == "Track") {
                const uint64_t base = 1000000 + (c.oid - 10000) / 100 * 100000 + uint64_t(page) * 1000;
                for (int i = 0; i < 100 && page * 100 + i < kTracks; ++i) {
                    const uint64_t obj = base + uint64_t(i) * 2, el = obj + 1;
                    r.before += core.pushObject(obj, api + "TrackLite", {{"Title", std::format("Track {:04}", page * 100 + i)},
                                                                         {"LengthSeconds", 120 + i}});
                    r.before += core.pushObject(el, api + "VirtualQueryElement", {{"Data", ObjRef{obj}}});
                    elements.push_back(el);
                }
            } else if (page == 0) {
                const auto &rows = k == "Album" ? albums : k == "Performer" ? artists : std::vector<Row>();
                for (size_t i = 0; i < rows.size(); ++i) {
                    const uint64_t obj = c.oid + 10 + i * 4, el = obj + 1, img = obj + 2, fmt = obj + 3;
                    if (k == "Album") {
                        r.before += core.pushObject(img, api + "Image", {{"Url", std::format("broker:///image/img{}.__ROON_IMAGE_SIZE__.jpg", rows[i].id)}});
                        r.before += core.pushObject(fmt, api + "AlbumFormat", {{"FormatString", i == 1 ? "FLAC 96kHz 24bit" : "FLAC 44.1/16"}});
                        std::vector<std::pair<std::string, Value>> f = {{"AlbumId", Value(uint64_t(rows[i].id))}, {"Title", rows[i].title},
                                                                         {"PerformedBy", rows[i].by}, {"IsCompilation", i == 2},
                                                                         {"Image", ObjRef{img}}, {"AlbumFormat", ObjRef{fmt}}};
                        if (rows[i].dr > 0)
                            f.emplace_back("LoudnessRange", rows[i].dr);
                        // Customize album display: this profile's rating on the first album, a pick on the second, an
                        // editorial rating alone on the third (Roon's cell falls back to it, issue #15); the first one's
                        // editorial rating loses to the profile's.
                        if (i == 0) {
                            f.emplace_back("ProfileRating", profileRating(8));
                            f.emplace_back("Rating", 4);
                        }
                        if (i == 1)
                            f.emplace_back("IsPick", true);
                        if (i == 2)
                            f.emplace_back("Rating", 7);
                        r.before += core.pushObject(obj, api + "AlbumLite", f);
                    } else {
                        r.before += core.pushObject(obj, api + "PerformerLite", {{"PerformerId", Value(uint64_t(rows[i].id))}, {"Name", rows[i].title}});
                    }
                    r.before += core.pushObject(el, api + "VirtualQueryElement", {{"Data", ObjRef{obj}}});
                    elements.push_back(el);
                }
            }
            BinaryWriter body;
            body.flexInt(int64_t(elements.size()));
            for (uint64_t e : elements)
                body.flexLong(e);
            const Bytes args = BinaryWriter().integer(page).flexInt(int64_t(body.size())).raw(body.data()).data();
            r.before += core.event(c.oid, api + "Virtual" + k + "LiteQuery::Page", args) + FakeCore::flush();
            return r;
        });
    }
}

// ---- a frontend's view of the daemon ----------------------------------------------------------------

struct View {
    Json props = Json::object();
    std::map<std::string, Json> meta;                 // id -> {total, count, loading, roles (sorted)}
    std::map<std::string, std::map<int, Json>> rows;  // id -> index -> row
    std::vector<std::string> messages;
    std::string version;
    int64_t lastEvent = 0;
    int rowEvents = 0;   // modelRows events in the current step
    int zoneEvents = 0;  // times prop `zones` came in the current step
    std::vector<Json> positions;   // the playback clock's events in the current step
    bool gotSnapshot = false;

    void apply(const Json &e)
    {
        const std::string ev = jstr(e, "event");
        if (ev == "position")
        {   // the playback clock: not part of the comparison
            positions.push_back(e);
            return;
        }
        lastEvent = Loop::nowMs();
        if (ev == "hello") {
            version = jstr(e, "version");
        } else if (ev == "snapshot") {
            gotSnapshot = true;
            props = jget(e, "props");
            for (const auto &[id, m] : jget(e, "models").items())
                applyModel(id, m, true);
        } else if (ev == "props") {
            for (const auto &[k, v] : jget(e, "changes").items()) {
                props[k] = v;
                zoneEvents += k == "zones";
            }
        } else if (ev == "modelReset" || ev == "modelMeta") {
            applyModel(jstr(e, "id"), e, ev == "modelReset" || jbool(e, "reset"));
        } else if (ev == "modelRows") {
            ++rowEvents;
            const std::string id = jstr(e, "id");
            int i = jint(e, "start");
            for (const Json &r : jget(e, "rows"))
                rows[id][i++] = r;
        } else if (ev == "message") {
            messages.push_back(jstr(e, "text"));
        }
    }
    void applyModel(const std::string &id, const Json &m, bool reset)
    {
        std::vector<std::string> roles = jstringList(jget(m, "roles"));
        std::sort(roles.begin(), roles.end());
        meta[id] = Json{{"total", jget(m, "total")}, {"count", jget(m, "count")}, {"loading", jget(m, "loading")}, {"roles", roles}};
        if (reset)
            rows[id].clear();
        if (m.contains("rows")) {
            rows[id].clear();
            int i = 0;
            for (const Json &r : m["rows"])
                rows[id][i++] = r;
        }
    }
    Json state() const
    {
        Json models = Json::object();
        for (const auto &[id, m] : meta) {
            Json r = Json::object();
            if (const auto it = rows.find(id); it != rows.end())
                for (const auto &[i, row] : it->second)
                    r[std::to_string(i)] = row;
            models[id] = Json{{"meta", m}, {"rows", r}};
        }
        Json msgs = Json::array();
        for (const std::string &s : messages)
            msgs.push_back(s);
        return Json{{"props", props}, {"models", models}, {"messages", msgs}};
    }
};

int64_t g_idleTicks = -1;   // the last record()'s daemon CPU over its idle window
bool g_cleanExit = false;   // the last record()'s daemon quit on SIGTERM with exit code 0

// A Core call as the recordings compare it: the signature and the argument bytes. Two exceptions:
//  - calls with *QueryCriteria: the Qt loomd wrote AlbumFocus's *Mode members in QHash order, so the
//    member order inside these structs is not part of the contract (bytes compared sorted);
//  - calls that carry the local time or a fresh UUID (the autocomplete cancel key): the signature
//    and the length.
std::string callText(const FakeCore::Call &c)
{
    for (const char *timed : {"::GetDailyPicks(", "::GetMixes(", "::GetProfileListening(", "::UnifiedAutocomplete("})
        if (contains(c.signature, timed))
            return std::format("{} [{} bytes, local time or uuid]", c.signature, c.args.size());
    if (contains(c.signature, "QueryCriteria")) {
        std::string bytes = c.args;
        std::sort(bytes.begin(), bytes.end());
        return std::format("{} [{} bytes, sorted] {}", c.signature, c.args.size(), toHex(bytes));
    }
    return c.signature + " " + toHex(c.args);
}

// This machine's name (the extension id and display name carry it): "<host>" in recordings.
void maskHost(Json &v, const std::string &host)
{
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (!host.empty() && contains(s, host))
            v = replaceAll(s, host, "<host>");
    } else if (v.is_structured()) {
        for (auto &[k, child] : v.items())
            maskHost(child, host);
    }
}

// What differs between two runs of the same daemon on purpose.
void maskVolatile(Json &state)
{
    char host[256] = {};
    gethostname(host, sizeof host - 1);
    maskHost(state, host);
    Json &props = state["props"];
    if (props.contains("sorts") && props["sorts"].is_object())
        for (auto &[page, s] : props["sorts"].items())
            if (s.is_object() && s.contains("seed"))
                s["seed"] = "<random>";
}

struct Step {
    std::string label;
    Json request;   // null: just wait (or run `fake`)
    // loomd2-only scripts: what the fake Core pushes on its own in this step (an UPDATEOBJ, an event), given what the
    // frontend holds so far.
    std::function<void(FakeCore &, const View &)> fake = {};
};

// Generic args every swept command gets: an existing object (the now-playing queue item), the open
// album / artist keys, and a value of each common kind.
Json sweepArgs()
{
    return Json{{"oid", "5600"}, {"key", "7001"}, {"kind", "album"}, {"how", "now"}, {"id", "1"}, {"name", "Sweep name"},
                {"on", true}, {"value", true}, {"enabled", true}, {"active", true}, {"page", "albums"}, {"index", 0},
                {"terms", "coltrane"}, {"action", "favorite"}, {"prop", "IsEnabled"}, {"scope", "all"}, {"mode", "display"}};
}

const std::vector<std::string> &sweepGroups()
{
    static const std::vector<std::string> groups = {
        "activateRow addRadioStation addRecentSearch albumAction albumPick albumRating",
        "albumsView alertsSnooze analysisSet artistExtrasLoad artistWorksMore artistWorksView",
        "authorizeExtension autoApproveChanged backupNowAutomatic backupNowManual backupsFind browserView",
        "clearDeletePreview clearQueue clearQueueAuto clearRecentSearches composersView confirmDelete",
        "coreAddHqPlayer coreLoad corePref coreSetEnableServer coreSetEnableSqueezebox coreSetMachineName",
        "coreSetSongcastSubnet coreSetUpdateMode createPlaylist createPlaylistFolder createProfile createSmartPlaylist",
        "createTag createTrackSmartPlaylist deauthorizeExtension deletePlaylist deletePlaylistFolder deleteProfile",
        "deleteTag disableAudioDevice discoverClear discoverLoad dspAddItem dspApply",
        "dspBypass dspConvolutionClear dspConvolutionUpload dspDeletePreset dspEqDeletePreset dspEqLoadPreset",
        "dspEqRenamePreset dspEqReset dspEqSavePreset dspHeadphoneBrowse dspHeadphoneExport dspHeadphoneLoad",
        "dspHeadphoneSetCustomUrl dspHeadphoneSetPreset dspMoveItem dspPeqAddFilter dspPeqMoveFilter dspPeqRemoveFilter",
        "dspRemixAddRule dspRemixRemoveRule dspRemoveItem dspRenamePreset dspReset dspRestore",
        "dspRevert dspSaveActive dspSavePreset dspSelectEndpoint dspSet dspSetAutoApply",
        "dspSetSpec editClear editLoad editSave enableAudioDevice endRadio",
        "essentialsHiddenCount essentialsHide essentialsShowAll focusMore folderView genreAlbums",
        "genreArtists goToFolder historyDelete historyMove homeStatsMore homeStatsMoreClear",
        "homeStatsPeriod importSettingsLoad importSettingsSet itemAction itemMenu languagesChanged",
        "libHide libraryCleanUp libReAnalyze libReIdentify libReScan listenLaterClearPlayed",
        "listenLaterMarkAllUnplayed listenLaterSetState listenLaterThreshold liveRadioLanguages liveRadioStationClose liveRadioStationEdit",
        "liveRadioStationSave loadDspPreset loadGenreEdit loadHome loadList loadPlaylistImprover",
        "loadRecentSearches loadTags loadTagsFor loadZoneDsp maintenanceLoad movePlaylist",
        "movePlaylistItem moveQueueItem museDump muteAll nowPlayingDetails openAlbum",
        "openArtist openFolder openGenre openPlaylist openTag openWork",
        "pairExtension pauseAllZones playAlbum playAlbumDisc playAlbumsView playAlbumTrack",
        "playArtist playBrowserView playFolder playGenre playHome playPlaylist",
        "playRecording playTag playWork prefsChanged previewDelete queueExport",
        "queueExportClear queueFrom queueMoveTo radio radioFeedback radioThumb",
        "radioThumbDown releasePlaylistImprover removeListenLater removeQueueItem removeRecentSearch renameAudioZone",
        "renameDisplay renamePlaylist renamePlaylistFolder renameProfile renameTag resetAudioDevice",
        "revokeAuthorization saveDailyMix saveGenreEdit search searchSuggest searchSuggestClear",
        "setDeleteSelection setDisplayActive setDisplayEnabled setDisplayLyrics setDisplayMode setDspEnabled",
        "setDspItemEnabled setPlaylistOwner setRadioExplicitFilter setRadioLibraryOnly setTagOwner shareLink",
        "shelf skippedFilesLoad sort storageAdd storageAddShare storageCloseBrowse",
        "storageDisable storageDrives storageEdit storageEnable storageEntries storageNewFolder",
        "storageRefresh storageRemove storageRemoveShare storageRescan tagAlbum tagItem",
        "tagTarget trackAction updatesCheck updatesInstall updatesRelaunch versionsGroup",
        "versionsMakePrimary versionsRemove watchFocus workMore workView zoneIcon",
        "zoneSetting zoneSetupAutoStandby zoneSetupBegin zoneSetupCancel zoneSetupIdentify zoneSetupLoad",
        "zoneSetupProducts zoneSetupSave zoneSetupVolumeLimits",
    };
    return groups;
}

const std::vector<Step> &script()
{
    static const std::vector<Step> all = [] {
    std::vector<Step> steps = {
        {"connected", nullptr},
        {"fetch albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"fetch artists", Json{{"cmd", "fetchRows"}, {"id", "artists"}, {"start", 0}, {"count", 50}}},
        {"sort albums by title", Json{{"cmd", "call"}, {"method", "chooseSort"}, {"args", Json{{"page", "albums"}, {"key", "title"}}}}},
        {"fetch albums again", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"album format off", Json{{"cmd", "call"}, {"method", "setSetting"}, {"args", Json{{"key", "prefs.albumFormat"}, {"value", false}}}}},
        {"fetch albums plain", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"reload MUSE", Json{{"cmd", "call"}, {"method", "loadZoneDsp"}, {"args", Json::object()}}},
        // Areas the fake Core does not serve: the daemon's failure paths (messages, cleared props)
        // must match too.
        {"search", Json{{"cmd", "call"}, {"method", "search"}, {"args", Json{{"terms", "coltrane"}}}}},
        {"open album", Json{{"cmd", "call"}, {"method", "openAlbum"}, {"args", Json{{"key", "7001"}}}}},
        {"open artist", Json{{"cmd", "call"}, {"method", "openArtist"}, {"args", Json{{"key", "11"}}}}},
        {"tags list", Json{{"cmd", "call"}, {"method", "loadList"}, {"args", Json{{"name", "tags"}}}}},
        {"listen later", Json{{"cmd", "call"}, {"method", "loadList"}, {"args", Json{{"name", "listenlater"}}}}},
        {"genre", Json{{"cmd", "call"}, {"method", "openGenre"}, {"args", Json{{"name", "Jazz"}}}}},
        {"shelf", Json{{"cmd", "call"}, {"method", "shelf"}, {"args", Json{{"service", "tidal"}, {"method", "GetNewAlbums"}, {"key", "tidal/GetNewAlbums"}}}}},
        {"tags view", Json{{"cmd", "setProp"}, {"name", "tagsView"}, {"value", Json{{"sort", "created"}}}}},
        {"folder view", Json{{"cmd", "setProp"}, {"name", "folderView"}, {"value", Json{{"sort", 3}, {"direction", 2}}}}},
        {"sort artists", Json{{"cmd", "call"}, {"method", "chooseSort"}, {"args", Json{{"page", "artists"}, {"key", "albums"}}}}},
        {"name languages", Json{{"cmd", "call"}, {"method", "setSetting"},
                                {"args", Json{{"key", "nameLanguages"}, {"value", Json::array({Json{{"tag", "ja"}, {"native", "日本語"}, {"enabled", true}},
                                                                                                Json{{"tag", "en"}, {"native", "English"}, {"enabled", true}}})}}}}},
        {"home stats period", Json{{"cmd", "call"}, {"method", "setSetting"}, {"args", Json{{"key", "homeStatsPeriod"}, {"value", "month"}}}}},
        {"bad setting", Json{{"cmd", "call"}, {"method", "setSetting"}, {"args", Json{{"key", "prefs.nope"}, {"value", true}}}}},
        {"manual host", Json{{"cmd", "setProp"}, {"name", "manualCoreHost"}, {"value", " 127.0.0.1 "}}},
        {"track menu", Json{{"cmd", "call"}, {"method", "itemMenu"}, {"args", Json{{"kind", "album"}, {"oid", "1110"}}}}},
        {"now playing details", Json{{"cmd", "call"}, {"method", "nowPlayingDetails"}, {"args", Json{{"on", true}}}}},
        {"zone settings", Json{{"cmd", "call"}, {"method", "loadServerSettings"}, {"args", Json::object()}}},
        // Two readers far apart in one long list (PagedQuery's LRU): both regions load, then nothing
        // more happens (the old "near the last page" rule released and re-requested pages forever).
        {"tracks top", Json{{"cmd", "fetchRows"}, {"id", "library:tracks"}, {"start", 0}, {"count", 50}}},
        {"tracks far", Json{{"cmd", "fetchRows"}, {"id", "library:tracks"}, {"start", 2400}, {"count", 50}}},
        {"tracks top again", Json{{"cmd", "fetchRows"}, {"id", "library:tracks"}, {"start", 0}, {"count", 50}}},
        {"tracks settled", nullptr},
        // Every daemon command once (after the areas above loaded their pages), with the same args.
        // Answers the fake Core lacks come back NotFound: the calls each command makes, their bytes and
        // the messages and props that follow are compared. Commands that change the link
        // (reconnect, rescan, chooseCore, connectManualCore, profile) are left out:
        // the broker drop below covers a reconnect.
        {"sweep", Json{{"sweep", true}}},
        // The Core hangs up: offline, the retry, a new session, the library again.
        {"reconnect", Json{{"fake", "dropBroker"}}},
        {"fetch albums after reconnect", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
    };
    // The sweep marker becomes one step per group of commands.
    std::vector<Step> out;
    for (Step &st : steps) {
        if (!jbool(st.request, "sweep")) {
            out.push_back(std::move(st));
            continue;
        }
        for (const std::string &group : sweepGroups()) {
            Json batch = Json::array();
            for (const std::string &method : split(group, ' ', true))
                batch.push_back(Json{{"cmd", "call"}, {"method", method}, {"args", sweepArgs()}});
            out.push_back({"sweep: " + group, Json{{"batch", batch}}});
        }
    }
    return out;
    }();
    return all;
}

std::string makeDir()
{
    const char *base = std::getenv("LOOM_TEST_TMPDIR");
    std::string tmpl = std::string(base && *base ? base : std::filesystem::temp_directory_path().c_str()) + "/loom-live2-XXXXXX";
    char *d = mkdtemp(tmpl.data());
    return d ? std::string(d) : std::string();
}

// The daemons' time zone: UTC, or LOOM_LIVE_TZ (Asia/Seoul shows local/UTC mix-ups in date texts).
std::string tz()
{
    const char *z = std::getenv("LOOM_LIVE_TZ");
    return z && *z ? z : "UTC";
}

pid_t spawnDaemon(const std::string &binary, const std::string &dir, const std::string &sock)
{
    std::vector<std::string> env = {"XDG_CONFIG_HOME=" + dir + "/config", "XDG_STATE_HOME=" + dir + "/state",
                                    "XDG_DATA_HOME=" + dir + "/data", "XDG_CACHE_HOME=" + dir + "/cache",
                                    "XDG_RUNTIME_DIR=" + dir + "/run", "DBUS_SESSION_BUS_ADDRESS=unix:path=" + dir + "/no-bus",
                                    "HOME=" + dir + "/home", "PATH=" + dir + "/bin:/usr/bin", "LANG=en_US.UTF-8", "LC_ALL=en_US.UTF-8", "TZ=" + tz(),
                                    "QT_HASH_SEED=0", "QT_LOGGING_RULES=*.debug=false", "QT_FORCE_STDERR_LOGGING=1",
                                    // Roon's internet discovery goes to the fake Core's HTTP port, never to discovery.roonlabs.net.
                                    "LOOM_DISCOVERY_URL=http://127.0.0.1:9330/discovery"};
    for (const char *pass : {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"})   // sanitizer builds
        if (const char *v = std::getenv(pass))
            env.push_back(std::string(pass) + "=" + v);
    const pid_t pid = fork();
    if (pid == 0) {
        const int log = ::open((dir + "/daemon.log").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (log >= 0) {
            dup2(log, 1);
            dup2(log, 2);
        }
        std::vector<char *> argv{const_cast<char *>(binary.c_str()), const_cast<char *>("--socket"), const_cast<char *>(sock.c_str()), nullptr};
        std::vector<char *> envp;
        for (const std::string &e : env)
            envp.push_back(const_cast<char *>(e.c_str()));
        envp.push_back(nullptr);
        execve(binary.c_str(), argv.data(), envp.data());
        _exit(127);
    }
    return pid;
}

// Runs `steps` (the comparison script by default) against `binary`, on setupScenario's fake Core plus `extend`;
// the recording: [{label, state}] (null when the run failed).
Json record(const std::string &binary, std::string *log, const std::vector<Step> &steps = script(),
            const std::function<void(FakeCore &)> &extend = {})
{
    const std::string dir = makeDir();
    if (dir.empty())
        return nullptr;
    for (const char *sub : {"/config/noa.codes", "/state", "/data", "/cache", "/run", "/home", "/bin"})
        mkpath(dir + sub, 0700);
    {   // what an `open` starts: a stand-in, never the Loom installed on this machine
        std::ofstream(dir + "/bin/loom-dms") << "#!/bin/sh\n";
        ::chmod((dir + "/bin/loom-dms").c_str(), 0700);
        // poppler's page drawing, so a document's preview does not depend on what is installed here
        std::ofstream(dir + "/bin/pdftoppm") << "#!/bin/sh\nfor last; do :; done\nprintf 'a page' > \"$last.jpg\"\n";
        ::chmod((dir + "/bin/pdftoppm").c_str(), 0700);
    }
    {
        IniSettings s(dir + "/config/noa.codes/Loom.conf");
        s.setValue("core/manualHost", "127.0.0.1");
        s.setValue("mpris/enabled", false);
    }
    FakeCore core;
    core.soodAnswers = false;   // until our client has its snapshot
    setupScenario(core);
    if (extend)
        extend(core);
    if (!core.start()) {
        *log = "fake core: " + core.error();
        return nullptr;
    }
    const std::string sock = dir + "/loomd.sock";
    const pid_t pid = spawnDaemon(binary, dir, sock);
    UnixConnection conn;
    bool connected = false;
    for (int i = 0; i < 250 && !connected; ++i) {
        spin(20);
        connected = fileExists(sock) && conn.connectToPath(sock);
    }
    Json out = Json::array();
    if (connected) {
        View view;
        std::string buf;
        conn.onData = [&](const Bytes &data) {
            buf += data;
            size_t nl;
            while ((nl = buf.find('\n')) != std::string::npos) {
                const std::string line = buf.substr(0, nl);
                buf.erase(0, nl + 1);
                bool ok = false;
                const Json e = parseJson(line, &ok);
                if (ok)
                    view.apply(e);
            }
        };
        conn.write(dumpJsonQtCompact(Json{{"cmd", "hello"}, {"client", "tst_live2"}, {"role", "cli"}, {"subscribe", "full"}}) + "\n");
        for (const int64_t until = Loop::nowMs() + 10000; !view.gotSnapshot && Loop::nowMs() < until;)
            Loop::instance().processEvents(10);
        core.soodAnswers = true;
        for (const Step &step : steps) {
            view.messages.clear();
            view.rowEvents = 0;
            view.zoneEvents = 0;
            view.positions.clear();
            const size_t callsBefore = core.calls().size();
            const size_t typesBefore = core.clientTypes().size();
            if (step.fake) {
                step.fake(core, view);
            } else if (step.request.is_null()) {
                // Connected: the link up, zones in, the initial loads settled.
                const int64_t until = Loop::nowMs() + 15000;
                while (Loop::nowMs() < until && !(jstr(view.props, "internalLink") == "connected" && !jget(view.props, "zones").empty()))
                    Loop::instance().processEvents(10);
            } else if (jstr(step.request, "fake") == "dropBroker") {
                // Wait for the link to go down and come back (the first retry is 1 s later).
                bool sawOffline = false;
                core.dropBroker();
                const int64_t until = Loop::nowMs() + 15000;
                while (Loop::nowMs() < until && !(sawOffline && jstr(view.props, "internalLink") == "connected")) {
                    Loop::instance().processEvents(10);
                    if (jstr(view.props, "internalLink") != "connected")
                        sawOffline = true;
                }
            } else if (step.request.contains("batch")) {
                for (const Json &r : step.request["batch"])
                    conn.write(dumpJsonQtCompact(r) + "\n");
            } else {
                conn.write(dumpJsonQtCompact(step.request) + "\n");
            }
            view.lastEvent = Loop::nowMs();
            const int64_t until = Loop::nowMs() + 15000;
            while (Loop::nowMs() < until && Loop::nowMs() - view.lastEvent < 700)
                Loop::instance().processEvents(10);
            Json st = view.state();
            // The Core calls of this step, in order (method signature and argument bytes).
            Json calls = Json::array();
            for (size_t i = callsBefore; i < core.calls().size(); ++i)
                calls.push_back(callText(core.calls()[i]));
            st["calls"] = calls;
            Json types = Json::array();
            for (size_t i = typesBefore < core.clientTypes().size() ? typesBefore : core.clientTypes().size(); i < core.clientTypes().size(); ++i)
                types.push_back(core.clientTypes()[i]);
            st["types"] = types;
            st["rowEvents"] = view.rowEvents;
            if (step.fake) {
                st["zoneEvents"] = view.zoneEvents;
                st["positions"] = view.positions;
            }
            maskVolatile(st);
            out.push_back(Json{{"label", step.label}, {"state", st}});
        }
        out.push_back(Json{{"label", "hello"}, {"state", Json{{"version", !view.version.empty()}, {"snapshot", view.gotSnapshot}}}});
        conn.onData = nullptr;   // `view` and `buf` end here; the idle spin below may still bring data
    } else {
        out = nullptr;
    }
    // Idle: with nothing asked, the daemon must not burn CPU (clock ticks over 3 s; 1 tick = 10 ms).
    auto cpuTicks = [pid] {
        const std::string stat = readFile(std::format("/proc/{}/stat", pid)).value_or(Bytes());
        const size_t close = stat.rfind(')');
        const auto f = split(close == std::string::npos ? std::string() : stat.substr(close + 2), ' ');
        return f.size() > 12 ? parseInt64(f[11]).value_or(0) + parseInt64(f[12]).value_or(0) : int64_t(-1);
    };
    const int64_t before = cpuTicks();
    spin(3000);
    g_idleTicks = before < 0 ? -1 : cpuTicks() - before;
    conn.close();
    ::kill(pid, SIGTERM);
    int status = 0;
    bool exited = false;
    for (int i = 0; i < 250 && !exited; ++i) {
        exited = waitpid(pid, &status, WNOHANG) == pid;
        if (!exited)
            spin(20);
    }
    if (!exited) {
        ::kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }
    // SIGTERM: a clean quit (pages and queries given back, links closed), exit code 0.
    g_cleanExit = exited && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!g_cleanExit)
        std::fprintf(stderr, "    %s: %s\n", binary.c_str(),
                     !exited ? "still running 5 s after SIGTERM (killed)"
                     : WIFSIGNALED(status) ? std::format("died of signal {}", WTERMSIG(status)).c_str()
                                           : std::format("exit code {}", WEXITSTATUS(status)).c_str());
    if (const auto l = readFile(dir + "/daemon.log"))
        *log = *l;
    if (out.is_array()) {
        // What the daemon left in Loom.conf (shared with the Qt frontends).
        IniSettings conf(dir + "/config/noa.codes/Loom.conf");
        Json keys = Json::object();
        for (const std::string &k : conf.allKeys()) {
            // The value and how QSettings typed it on disk (a string, a list, @ByteArray, ...).
            const auto raw = conf.rawValue(k);
            keys[k] = Json{{"value", conf.value(k)}, {"kind", raw ? int(raw->kind) : -1}};
        }
        Json files{{"Loom.conf", keys}};
        char host[256] = {};
        gethostname(host, sizeof host - 1);
        maskHost(files, host);
        out.push_back(Json{{"label", "files"}, {"state", files}});
    }
    std::error_code ec;
    if (!std::getenv("LOOM_LIVE_KEEP"))
        std::filesystem::remove_all(dir, ec);
    return out;
}

// Paths where a and b differ ("props.album.title: "x" != "y"").
void diff(const Json &a, const Json &b, const std::string &path, std::vector<std::string> &out)
{
    if (out.size() > 60)
        return;
    if (a.is_object() && b.is_object()) {
        std::set<std::string> keys;
        for (const auto &[k, v] : a.items())
            keys.insert(k);
        for (const auto &[k, v] : b.items())
            keys.insert(k);
        for (const std::string &k : keys)
            diff(jget(a, k), jget(b, k), path.empty() ? k : path + "." + k, out);
        return;
    }
    if (a.is_array() && b.is_array() && a.size() == b.size()) {
        for (size_t i = 0; i < a.size(); ++i)
            diff(a[i], b[i], std::format("{}[{}]", path, i), out);
        return;
    }
    if (a != b)
        out.push_back(std::format("{}: {} != {}", path, dumpJson(a).substr(0, 300), dumpJson(b).substr(0, 300)));
}

// What loomd2 sends that the Qt loomd (frozen, the oracle) never will: docs/ipc-protocol.md documents each. A name
// listed here is dropped from loomd2's recording only where the oracle has nothing at the same path, so wherever the
// oracle does have it (the album prop's editorial `rating` and `isPick`, for one) it is still compared.
//   rating, ratingMine, isPick   album rows: Roon's AlbumLite rating (this profile's, else the editorial one), whether it
//                            is the profile's own, and IsPick (Customize album display)
//   text                     alerts.toasts rows: Roon's words for TextKey + TextParameters
//   year                     Discover performer rows: PerformerLite.BirthDate's year
//   albumPick, albumRating   props.prefs ("Show album pick badge" / "Show album rating")
//   prefs/albumPick, prefs/albumRating   their seeds in Loom.conf (the "files" step)
//   libraryObject, localFiles, contentService, identified, exportSupported, libraryCopy, roonPerformerId,
//   readOnly, playlistType, menu   trackMenu: Roon's item-menu inputs and the menu itself (docs "Item menus")
//   partCount, viewParts     queue rows (and a queue row's trackMenu): Roon's "View parts..." condition (docs "Item menus")
//   oid                      list:tags rows, tag page tag / genre rows, the genre prop and its subgenres: the Tag / genre
//                            object the item-menu calls take (dropped only where the oracle's row has no oid at all)
//   performanceOid           work page recording rows: the recording's Performance (itemMenu / itemExport kind performance)
//   bookmarks, coreMessages, libraryStatus, importLocations, modelStatus, shareSupport   props: docs "Shell services", "Streaming
//                            catalogs and Live Radio pages"
//   labels, nugsSongs, nugsVenues, isClassical   searchView: UnifiedSearchResults' other lists (docs "Streaming catalogs ...")
//   playActions, radioPopups Settings > Play actions and Roon Radio's popup settings (docs "Play actions", "Roon Radio popups")
//   the parity batches 4 to 6 (docs "Library browsers", "Home", "Detail pages"):
//     album prop: version, releaseDate, originalReleaseDate, recordingStartDate, recordingEndDate, catalogNumber, productCode,
//     country, labels, explicit, available, isLive, isBootleg, isCompilation, isShow, isVariousArtists, type, loudnessRange,
//     source, typeLine, banned, listenLater, inLibrary, missingTracks, completeAlbum, imageCount, documents, status,
//     statusText; disc headers: image, date, memberAlbumKey, memberAlbumTitle, memberAlbumArtist; track rows:
//     librettistsBy, conductedBy, ensembles, location, performanceDate, performanceEndDate, hasLyrics, hasLrc, playable,
//     corrupt, kbps, sectionName, partName; Roon texts (reviews, bios, descriptions): language, sourceId, mentions; the new
//     props and the home, genre and history keys listed below
const std::set<std::string> &loomd2Additions()
{
    static const std::set<std::string> names{"coreFeatures", "continueListening", "issues", "hidesDiscMetadata", "preview",   // docs "Newer Core features"
                                             "rating", "ratingMine", "isPick", "text", "year", "albumPick", "albumRating", "prefs/albumPick",
                                             "prefs/albumRating", "libraryObject", "localFiles", "contentService", "identified",
                                             "exportSupported", "libraryCopy", "roonPerformerId", "readOnly",
                                             "playlistType", "menu", "partCount", "viewParts", "oid",
                                             "performanceOid",
                                             // Settings > Audio (LiveDeviceSetup2.cpp): device rows and RAAT server groups
                                             "supportsDeviceSetup", "statusText", "statusFailed", "sinkConnected", "listSection",
                                             "productState", "productOid", "productName", "outputText", "outputName", "isSystemOutput",
                                             "isHdmiPort", "deviceInfo", "hdmiText", "hasDeviceInfo", "errorMessage", "endpointOid",
                                             "connectionText", "canRetry", "canRemove", "requiresPassword", "requiresVerification",
                                             "pinStarted", "notCertified", "supportsForceExit", "machineId", "isThisMachine", "isCore",
                                             "configVersion", "refreshing", "lineArt",
                                             // Customize album display and the other client prefs (Controller.cpp prefs()); the
                                             // Loom.conf keys carry the "prefs/" prefix
                                             "albumListenLater", "albumFavorite", "albumBanned", "albumQobuz", "albumKkbox", "albumNugs",
                                             "albumMqa", "albumLive", "albumBootleg", "albumVersion", "dropsCreationSuggestions",
                                             "radioNotifications", "prefs/albumListenLater", "prefs/albumFavorite", "prefs/albumBanned",
                                             "prefs/albumQobuz", "prefs/albumKkbox", "prefs/albumNugs", "prefs/albumMqa", "prefs/albumLive",
                                             "prefs/albumBootleg", "prefs/albumVersion", "prefs/dropsCreationSuggestions",
                                             "prefs/radioNotifications",
                                             // Settings that need the Core (LiveSettingsMore2.cpp)
                                             "streaming", "serialNumber", "vendorVersion", "ipAddress", "testing", "testStatus",
                                             // signing in and the first run (LiveAccount2.cpp)
                                             "onboarding", "signIn", "signInHow", "signInNote", "canSignIn", "canSignOut", "canDisable",
                                             "connectedTo", "profileName", "scrobbleRadio", "upgradeText", "streamingQuality",
                                             "librarySync", "restoreSupported", "resultText", "deleting", "itunes", "importLocations",
                                             "importLocation", "importLocationMissingText", "supportsSettings", "birthDate",
                                             // backend batches 7, 11, 13: the shell props loomd2 publishes on connect and
                                             // searchView's labels, nugs songs / venues and classical flag
                                             "bookmarks", "coreMessages", "libraryStatus", "importLocations", "modelStatus", "shareSupport",
                                             "labels", "nugsSongs", "nugsVenues", "isClassical",
                                             "playActions", "radioPopups",
                                             // parity round 2, agent H (docs "Version mismatch, Roon OS and Roon Bridges",
                                             // "Import", "Export to a folder")
                                             "coreVersionMismatch", "roonOs", "roonBridges", "importStatus", "exportRun", "exports", "playlistsError", "artistLibrarySort",
                                             "osVersion", "softwareOlder",
                                             // zones / outputs from the internal Transport (docs "Zones and outputs")
                                             "zoneOid", "mode", "canPlay", "canPause", "canSkip", "canUndo", "sleepPendingAtTrackEnd",
                                             "iconKey", "isPrivate", "channel", "audioInput", "supportsLevelingTarget", "levelingTarget",
                                             "supportsLevelingDefault", "levelingDefault", "canGroup", "endpointOid", "endpointName",
                                             "type", "typeText", "device", "deviceInfo", "available", "controlType",
                                             "supportsVolumeLimits", "hardMin", "hardMax", "softLimit", "supportsStandby", "isStandby",
                                             "linkCandidates", "analysisSupported", "playFeedback", "zoneOp",
                                             // queue rows (docs "Roon Radio and the queue")
                                             "secondsPlayed", "playedPercent", "lastPlayed", "playedBy", "corrupt", "favorite",
                                             "hasLyrics", "artists", "lyricsCredit", "author", "publisher", "radioRecommendation",
                                             "currentPart", "currentPartCount", "bubble", "modeName", "manualLinks",
                                             // parity batches 4 to 6
                                             "version", "releaseDate", "originalReleaseDate", "recordingStartDate",
                                             "recordingEndDate", "catalogNumber", "productCode", "country", "labels", "explicit",
                                             "available", "isLive", "isBootleg", "isCompilation", "isShow", "isVariousArtists",
                                             "type", "loudnessRange", "source", "typeLine", "banned", "listenLater", "inLibrary",
                                             "missingTracks", "completeAlbum", "imageCount", "documents", "status", "statusText",
                                             "image", "date", "memberAlbumKey", "memberAlbumTitle", "memberAlbumArtist",
                                             "librettistsBy", "conductedBy", "ensembles", "location", "performanceDate",
                                             "performanceEndDate", "hasLyrics", "hasLrc", "playable", "corrupt", "kbps",
                                             "sectionName", "partName", "language", "sourceId", "mentions",
                                             // new props (never seeded)
                                             "nowPlayingFile", "workKey", "mix", "playlistExtras", "playlistImproverItems",
                                             "playlistDuplicates", "artistPicker", "listeningDetails", "browserSections",
                                             "browserAlphaNav", "browserJump", "genreTree", "smartPlaylistFocus",
                                             // home: recents, radio, dailyPicksBoxes, genresForYou, recommendedArtists; stats7:
                                             // genresDonut, isProfileEmpty, albums' inLibrary / formatLine
                                             "recents", "radio", "dailyPicksBoxes", "genresForYou", "recommendedArtists",
                                             "genresDonut", "isProfileEmpty", "formatLine",
                                             // the genre page's classical one-boxes
                                             "topComposers", "worksByForm",
                                             // history rows
                                             "playedAt", "secondsPlayed", "playedText", "fromRadio", "fromMix",
                                             // library:tracks and folder rows: the heart, marks and service; aux and skipped files
                                             "favorite", "service", "auxFileId", "auxType", "reason", "reasonText",
                                             // artist page / Now Playing artist, tag page, album page, playlist extras
                                             "relatives", "related", "heyday", "alsoFrom", "featuredCollaboration",
                                             "coveredPerformer", "topConductors", "topEnsembles", "parts", "tags",
                                             "sampleImages", "countsText", "moreFromCollaborators", "similarPerformers",
                                             // Discover captions, focus dialog titles
                                             "caption", "daysAgo", "genreTitle", "dialogTitle", "years", "days", "bitrate",
                                             "empty", "group",
                                             // parity round 2 (agent F): the artist / composition pages' browsers and Focus, nugs
                                             // shows, the album page's genre / nugs boxes, version facts, disc versions, folder counts
                                             "discographyLoading", "discographyStatus", "discographyStatusText", "discographyStatusDetail",
                                             "discographyViews", "classicalPerformer", "classicalComposerOnly", "discographyCount",
                                             "discographyFocus", "discographyFocusCounts", "viewAllTitle", "collaborator", "mediaCount",
                                             "total", "more",   // a discography group's, for artistDiscographyMore
                                             "showType", "worksFocus", "worksFocusCounts", "focus", "focusCounts", "recordings",
                                             "recordingsLoading", "recordingsStatus", "recordingsStatusText", "recordingsTotal",
                                             "recordingsMore", "recordingsFocus", "recordingsFocusCounts", "shows", "nugsRecent",
                                             "moreFromGenre", "nugsLiveShows", "nugsFansAlsoListenedTo", "discVersions", "tracksText",
                                             "formats", "formatText", "onTidal", "onQobuz", "onKkbox", "isLocal", "dynamicRange",
                                             "storageLocations", "canAddToLibrary", "countText", "folderCount", "fileCount",
                                             // parity round 2, agent G: Now Playing's bio performers, the Essentials deck, Be the
                                             // DJ's two cards, rotating album art
                                             "nowPlayingBio", "essentialsDeck", "mediaTrackId", "showLine", "items", "reloadable", "nowPlayingRotateArt",
                                             "nowPlayingRotateArtSpeed", "prefs/nowPlayingRotateArt", "prefs/nowPlayingRotateArtSpeed",
                                             // agent J (BACKEND-GAPS-FE): album cell badges, MUSE's grouped-zone block
                                             "isTidal", "isQobuz", "isKkbox", "isMqa", "groupedZone",
                                             // extension authorizations, Background Work state
                                             "website", "servicesText", "services", "lastConnectedMs", "email", "lastSeenText",
                                             "working", "withinWindow", "totalItems", "completedItems", "staleThresholdMinutes",
                                             "stale", "schedulingEnabled", "scheduleStartText", "scheduleEndText",
                                             "pausedUntilText", "lastSuccessfulRunMs", "alertSnoozed",
                                             // agent K (BACKEND-GAPS-FE, later items)
                                             "lastPlayedMs", "age", "agedText", "links", "composerTags", "onlyDuplicates",
                                             "compositionDates", "banned", "supportsGlobalBans", "supportsListenLater",
                                             "albumArtist", "album", "format", "composer", "composers", "dateAdded",
                                             "dateAddedMs", "dynamicRange", "dynamicRangeValue", "plays", "path", "listenLater",
                                             "service", "images", "coverImage", "hasCustomCover", "collage", "shared",
                                             "isRoonFolder", "subPlaylists", "subFolders", "fileSize", "relativePath", "bpp",
                                             "imageType", "frontCover", "tooLarge", "performedByPeople", "composedBy",
                                             "conductedBy", "featuring", "ensembles", "mainPerformers", "performedLabel",
                                             "performedText", "recordingDate", "releaseDate", "dateText", "appearsOn", "openFrom",
                                             "productManualUrl", "bridgeManualUrl", "shown", "hiddenCount", "shownCount", "location",
                                             "nextScheduled", "mainPerformerCount", "mainPerformerCountIncludingHidden", "hiddenTrackCount",
                                             "hiddenAlbumCount", "hiddenWorkCount", "localizedNamesEnabled", "profile", "profileName", "mine",
                                             "itemCount", "itemKind", "itemsText", "albumKey", "page", "view", "inLibrary", "statusText", "status", "lastSeenMs", "itemsState", "itemsText",
                                             "trackRows", "moreFromArtistTimeline", "moreFromArtistTimelineTitle", "fileTags", "buttons",
                                             "compositionDates", "oid", "importDate", "type"};
    return names;
}

// A model's roles list: loomd2's added roles (names in loomd2Additions the oracle's list lacks) are left out.
void dropAddedRoles(const Json &oracle, Json &mine)
{
    if (!mine.contains("models") || !mine["models"].is_object())
        return;
    for (auto &[id, model] : mine["models"].items()) {
        if (!model.is_object() || !model.contains("meta") || !model["meta"].contains("roles"))
            continue;
        const Json &theirs = jget(jget(jget(jget(oracle, "models"), id), "meta"), "roles");
        Json kept = Json::array();
        for (const Json &r : model["meta"]["roles"])
            if (!loomd2Additions().contains(jstr(r)) || std::find(theirs.begin(), theirs.end(), r) != theirs.end())
                kept.push_back(r);
        model["meta"]["roles"] = kept;
    }
}

// Core calls (and the struct types they define) that loomd2 makes where the Qt loomd made none: loomd2's recording of a step
// keeps as many of each as the oracle's step has, the rest are dropped. Each is a read the parity batches added
// (docs/roon-parity.md backend batches 4 to 6: the genre page's classical one-boxes, Now Playing's file facts and full album);
// the argument bytes are checked in tst_intern2.
const std::vector<std::string> &loomd2CallAdditions()
{
    static const std::vector<std::string> calls{"::GetOneBoxGenreTopComposers(", "::GetOneBoxGenreWorksByForm(",
                                                "::GetExtendedTrackInfo(", "::GetAlbum(", "::GetOneBoxHeydayAlbums(",
                                                "::GetOneBoxPerformerAlsoFrom(", "::GetOneBoxPerformerFeaturedCollaboration(",
                                                "::GetOneBoxPerformerFeaturedCoveredPerformer(", "::GetOneBoxWorkTopConductors(",
                                                "::GetOneBoxWorkTopEnsembles(", "::GetOneBoxComposerTopEnsembles(", "::GetOneBoxAlbumMoreFromCollaborators(",
                                                "::GetOneBoxAlbumSimilarPerformers(",
                                                // parity round 2 (agent F): the album page's nugs boxes and more_from_genre
                                                "Nugs::GetArtistRecentReleases(", "Nugs::GetPopularArtistReleases(",
                                                "Nugs::GetSimilarReleases(", "::GetOneBoxMoreFromGenre("};
    return calls;
}

void dropCallAdditions(const Json &oracle, Json &mine)
{
    for (const char *key : {"calls", "types"}) {
        if (!mine.contains(key) || !mine[key].is_array())
            continue;
        std::map<std::string, int> allowed;   // per pattern: how many the oracle made
        for (const std::string &extra : loomd2CallAdditions())
            for (const Json &c : jget(oracle, key).is_array() ? jget(oracle, key) : Json::array())
                if (contains(c.is_string() ? c.get<std::string>() : c.dump(), extra))
                    ++allowed[extra];
        Json kept = Json::array();
        for (const Json &c : mine[key]) {
            const std::string s = c.is_string() ? c.get<std::string>() : c.dump();
            bool drop = false;
            for (const std::string &extra : loomd2CallAdditions())
                if (contains(s, extra) && allowed[extra]-- <= 0)
                    drop = true;
            if (!drop)
                kept.push_back(c);
        }
        mine[key] = kept;
    }
}

// Sort options loomd2 adds to Roon's lists (props.sortOptionsAll): the Tracks editor's Track number / Format / Random and the
// Compositions' Recordings (docs "Library browsers"). Dropped from loomd2's list where the oracle's list doesn't have them.
void dropSortAdditions(const Json &oracle, Json &mine)
{
    if (!mine.contains("props") || !mine["props"].contains("sortOptionsAll") || !mine["props"]["sortOptionsAll"].is_object())
        return;
    static const std::set<std::string> added{"track_number", "format", "random", "recordings"};
    const Json &theirs = jget(jget(oracle, "props"), "sortOptionsAll");
    for (auto &[page, options] : mine["props"]["sortOptionsAll"].items()) {
        if (!options.is_array())
            continue;
        const std::string theirPage = jget(theirs, page).dump();
        Json kept = Json::array();
        for (const Json &o : options) {
            const std::string k = jstr(o, "key");
            if (added.contains(k) && !contains(theirPage, "\"" + k + "\""))
                continue;
            kept.push_back(o);
        }
        options = kept;
    }
}

void dropAdditions(const Json &oracle, Json &mine)
{
    if (oracle.is_object() && mine.is_object()) {
        for (auto it = mine.begin(); it != mine.end();) {
            if (!oracle.contains(it.key()) && loomd2Additions().contains(it.key())) {
                it = mine.erase(it);
                continue;
            }
            if (oracle.contains(it.key()))
                dropAdditions(oracle[it.key()], it.value());
            ++it;
        }
    } else if (oracle.is_array() && mine.is_array() && oracle.size() == mine.size()) {
        for (size_t i = 0; i < mine.size(); ++i)
            dropAdditions(oracle[i], mine[i]);
    }
}

// An answer added on purpose: an editLoad loomd2 can't serve (no such object, not connected) gets editInfo {kind, oid,
// failed, status}, so a frontend's editor stops showing "Loading..."; the Qt loomd left editInfo as it was (issue #16).
// Checked here, then the oracle's value is put back.
void acceptEditRefusals(const Json &oracle, Json &mine)
{
    if (!mine.contains("props") || !mine["props"].contains("editInfo"))
        return;
    Json &me = mine["props"]["editInfo"];
    const Json &oe = jget(jget(oracle, "props"), "editInfo");
    if (!jbool(me, "failed") || jbool(oe, "failed"))
        return;
    CHECK(!jstr(me, "kind").empty());
    CHECK(!jstr(me, "status").empty());
    if (oe.is_null())
        mine["props"].erase("editInfo");
    else
        me = oe;
}

// A fix on purpose: opening the album that is already open again (the sweep's openAlbum) brought it back without its review in
// the Qt loomd (and loomd2 before it): the review was asked for once per album key and the prop started over without it. loomd2
// now asks again: one more GetLocalizedEntityText(..., "review", ...) and props.album.reviews filled where the oracle has null.
// Checked here, then the oracle's state is put back.
void acceptReviewRefetch(const Json &oracle, Json &mine)
{
    static const std::string review = "::GetLocalizedEntityText(";
    static const std::string reviewArg = "726576696577";   // the string "review"
    if (mine.contains("calls") && mine["calls"].is_array()) {
        int allowed = 0;
        for (const Json &c : jget(oracle, "calls").is_array() ? jget(oracle, "calls") : Json::array())
            if (c.is_string() && contains(c.get<std::string>(), review) && contains(c.get<std::string>(), reviewArg))
                ++allowed;
        Json kept = Json::array();
        for (const Json &c : mine["calls"]) {
            const bool isReview = c.is_string() && contains(c.get<std::string>(), review) && contains(c.get<std::string>(), reviewArg);
            if (isReview && allowed-- <= 0)
                continue;
            kept.push_back(c);
        }
        mine["calls"] = kept;
    }
    if (!mine.contains("props") || !mine["props"].contains("album"))
        return;
    Json &ma = mine["props"]["album"];
    const Json &oa = jget(jget(oracle, "props"), "album");
    if (ma.is_object() && oa.is_object() && jget(oa, "reviews").is_null() && jget(ma, "reviews").is_array()
        && !jget(ma, "reviews").empty() && jstr(ma, "key") == jstr(oa, "key"))
        ma["reviews"] = nullptr;
}

// A fix on purpose: ListenLaterItem is by value, so the Core sends the items inline (issue #9). The Qt loomd looks for
// references and always has an empty list, so its bulk actions have nothing to send either. loomd2's rows, its two bulk calls,
// the fake Core's refusal and the reload after each are checked here, then the oracle's state is put back. data/live-golden.json has the rows, so
// against it nothing is taken out.
void acceptListenLater(const Json &oracle, Json &mine)
{
    static const std::string id = "list:listenlater", call = "::SetListenLaterState(", refused = "Roon couldn't change Listen Later (NotFound).";
    const Json &om = jget(jget(oracle, "models"), id);
    if (!mine.contains("models") || !mine["models"].contains(id) || jint(jget(om, "meta"), "total") != 0)
        return;
    Json &mm = mine["models"][id];
    if (jint(jget(mm, "meta"), "total") == 0)
        return;
    CHECK_EQ(jint(jget(mm, "meta"), "total"), 3);   // the fourth item is neither waiting nor played
    const struct { const char *kind, *oid; bool played; } want[] = {{"track", "5522", false}, {"album", "5521", false}, {"artist", "5523", true}};
    for (int i = 0; i < 3; ++i) {
        const Json &r = jget(jget(mm, "rows"), std::to_string(i));
        CHECK_EQ(jstr(r, "kind"), std::string(want[i].kind));
        CHECK_EQ(jstr(r, "listenLaterOid"), std::string(want[i].oid));
        CHECK_EQ(jbool(r, "played"), want[i].played);
    }
    for (const char *k : {"count", "total"})
        mm["meta"][k] = om["meta"][k];
    mm["rows"] = jget(om, "rows");

    // one call for the played artist: "clear played" and "mark all unplayed" are in one sweep step each
    int calls = 0, reloads = 0, messages = 0;
    auto drop = [&](const char *key, int &n, auto &&is) {
        if (!mine.contains(key) || !mine[key].is_array())
            return;
        const Json &theirs = jget(oracle, key);
        int allowed = 0;
        for (const Json &x : theirs.is_array() ? theirs : Json::array())
            allowed += x.is_string() && is(x.get<std::string>());
        Json kept = Json::array();
        for (const Json &x : mine[key])
            if (x.is_string() && is(x.get<std::string>()) && allowed-- <= 0)
                ++n;
            else
                kept.push_back(x);
        mine[key] = kept;
    };
    drop("calls", calls, [](const std::string &x) { return contains(x, call) && contains(x, "IEnumerable<Sooloos.Broker.Api.PerformerBase>"); });
    drop("calls", reloads, [](const std::string &x) { return contains(x, "::GetListenLater("); });
    drop("messages", messages, [](const std::string &x) { return x == refused; });
    CHECK(calls <= 1);
    CHECK_EQ(messages, calls);
    CHECK_EQ(reloads, calls);
}

// After a reconnect loomd2 asks again for every page that was open (loomd2ReconnectPages), the recorded daemon only for the artist and the
// work: the recorded calls are all there, and what the pages add is taken as it is.
void acceptReopenedPages(Json &oracle, Json &mine)
{
    std::multiset<std::string> asked;
    for (const Json &c : jget(mine, "calls"))
        asked.insert(c.dump());
    for (const Json &c : jget(oracle, "calls")) {
        const auto at = asked.find(c.dump());
        if (at == asked.end())
            return;   // the comparison says what is missing
        asked.erase(at);
    }
    oracle["calls"] = jget(mine, "calls");
    Json said = Json::array();
    for (const Json &m : jget(mine, "messages"))
        if (m != Json("Roon couldn't load Discover (NotFound)."))   // the fake Core has none
            said.push_back(m);
    mine["messages"] = said;
    for (const char *page : {"artistExtras", "genre"})
        oracle["props"][page] = jget(jget(mine, "props"), page);
}

// Changed on purpose: once connected, loomd2 asks for what the zone needs first and for the library and the open pages one turn
// later. The calls have to be the same ones, only their order may differ.
void acceptConnectOrder(const Json &oracle, Json &mine)
{
    if (!jget(oracle, "calls").is_array() || !jget(mine, "calls").is_array())
        return;
    auto theirs = jget(oracle, "calls").get<std::vector<std::string>>(), ours = jget(mine, "calls").get<std::vector<std::string>>();
    std::ranges::sort(theirs);
    std::ranges::sort(ours);
    if (theirs == ours)
        mine["calls"] = jget(oracle, "calls");
}

// One value that changed on purpose: props.displays[*].type. ZoneDisplay::Type is a string ("cast", "rock", "roonapi");
// the Qt loomd read it as an int, so every display was "Display" there. loomd2 sends Roon's names (settings.broo:2608-2610).
// Checked here against typeRaw, then the oracle's value is put back so the rest of the row is compared as usual.
void acceptDisplayTypes(const Json &oracle, Json &mine)
{
    const Json &od = jget(jget(oracle, "props"), "displays");
    if (!mine.contains("props") || !mine["props"].contains("displays"))
        return;
    Json &md = mine["props"]["displays"];
    if (!od.is_array() || !md.is_array() || od.size() != md.size())
        return;
    for (size_t i = 0; i < md.size(); ++i) {
        const std::string raw = jstr(md[i], "typeRaw");
        const std::string want = raw == "cast" ? "Chromecast" : raw == "rock" ? "RoonOS" : "Web display";
        CHECK_EQ(jstr(md[i], "type"), want);
        if (od[i].contains("type"))
            md[i]["type"] = od[i]["type"];
    }
}

// Signal path texts that changed on purpose: loomd2 takes each stage's title, subtitle and "Learn more" text from Roon's
// win_signal_path rules (SignalPathTexts2.inc); the Qt loomd had its own table (a generic sample rate sentence, "Unknown
// element"). Checked against Roon's strings, then the oracle's are put back so the rest of the stage is compared.
void acceptSignalPathTexts(const Json &oracle, Json &mine)
{
    if (!mine.contains("props") || !mine["props"].contains("signalPath"))
        return;
    const Json &oe = jget(jget(jget(oracle, "props"), "signalPath"), "endpoints");
    Json &me = mine["props"]["signalPath"]["endpoints"];
    if (!oe.is_array() || !me.is_array() || oe.size() != me.size())
        return;
    for (size_t i = 0; i < me.size(); ++i) {
        const Json &os = jget(oe[i], "stages");
        Json &ms = me[i]["stages"];
        if (!os.is_array() || !ms.is_array() || os.size() != ms.size())
            continue;
        for (size_t j = 0; j < ms.size(); ++j) {
            const std::string kind = jstr(ms[j], "kind");
            if (kind == "SampleRateConversion")
                CHECK(jstr(ms[j], "learnMore").starts_with("A sample rate converter is upsampling the audio stream"));
            if (kind == "unknown")
                CHECK_EQ(jstr(ms[j], "title"), std::string("Unknown filter"));
            for (const char *k : {"title", "subtitle", "learnMore"}) {
                if (jstr(ms[j], k) != jstr(os[j], k))
                    CHECK(k == std::string("subtitle") || !jstr(ms[j], k).empty());
                if (os[j].contains(k))
                    ms[j][k] = os[j][k];
            }
        }
    }
}

// The recording's KKBOX account failed to log in: loomd2 lists that as an alert, the Qt loomd did not.
void acceptServiceAlerts(const Json &oracle, Json &mine)
{
    if (!mine.contains("props") || !mine["props"].contains("alerts") || !mine["props"]["alerts"].contains("items"))
        return;
    for (const Json &it : jget(jget(jget(oracle, "props"), "alerts"), "items"))
        if (jstr(it, "kind") == "service")
            return;
    Json &a = mine["props"]["alerts"];
    Json left = Json::array();
    for (const Json &it : a["items"]) {
        if (jstr(it, "kind") != "service") {
            left.push_back(it);
            continue;
        }
        CHECK_EQ(jstr(it, "text"), std::string("KKBOX login failed"));
        a["count"] = a["count"].get<int>() - 1;
        a["total"] = a["total"].get<int>() - 1;
    }
    a["items"] = left;
}

// An open artist page follows its artist: once names are to be Japanese, the next change of the object has the page say so. The
// Qt loomd looked once.
void acceptArtistFollowed(const Json &oracle, Json &mine)
{
    const Json &o = jget(jget(oracle, "props"), "artist");
    if (!mine.contains("props") || !mine["props"].contains("artist") || jstr(o, "name") != "John Coltrane")
        return;
    Json &a = mine["props"]["artist"];
    if (jstr(a, "name") != jstr(o, "nativeName") || !jstr(a, "nativeName").empty())
        return;
    a["name"] = o["name"];
    a["nativeName"] = o["nativeName"];
}

} // namespace

TEST_CASE(loomd2AgainstRecording)
{
    if (!privateNetwork()) {
        // Under netns-run.sh the namespace must be private: a skip there would hide a broken setup.
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    std::string log2;
    const Json mine = record(LOOMD2_PATH, &log2);
    if (mine.is_null())
        std::fprintf(stderr, "%s\n", log2.c_str());
    REQUIRE(mine.is_array());
    const int64_t idle = g_idleTicks;
    std::printf("    loomd2 idle: %lld clock ticks in 3 s\n", (long long)idle);
    CHECK(idle >= 0 && idle <= (std::getenv("LOOM_LIVE_SLOW") ? 150 : 15));   // under 5% of a core while nothing happens
    CHECK(g_cleanExit);

    // loomd2 on its own: the basics a frontend needs.
    const Json &connected = jget(jget(jat(mine, 0), "state"), "props");
    CHECK_EQ(jstr(connected, "internalLink"), std::string("connected"));
    CHECK_EQ(jget(connected, "zones").size(), size_t(1));
    CHECK_EQ(jstr(connected, "currentZoneId"), kZoneIdHex);
    CHECK(!jget(connected, "zoneDsp").empty());
    // The Zone and Endpoint behind them.
    const Json &zone0 = jat(jget(connected, "zones"), 0);
    CHECK_EQ(jstr(zone0, "zoneOid"), std::string("20"));
    CHECK_EQ(jstr(jat(jget(zone0, "outputs"), 0), "endpointOid"), std::string("22"));
    CHECK(jbool(jat(jget(zone0, "outputs"), 0), "available"));
    const Json &albums = jget(jget(jget(jat(mine, 1), "state"), "models"), "albums");
    CHECK_EQ(jint(jget(albums, "meta"), "total"), 3);
    CHECK_EQ(jstr(jget(jget(albums, "rows"), "0"), "title"), std::string("Blue Train"));
    // Customize album display: the profile's half stars or else the editorial ones (-1 for none), whose they are, and the
    // pick flag on every album row.
    CHECK_EQ(jint(jget(jget(albums, "rows"), "0"), "rating"), 8);
    CHECK(jbool(jget(jget(albums, "rows"), "0"), "ratingMine"));
    CHECK(!jbool(jget(jget(albums, "rows"), "0"), "isPick"));
    CHECK_EQ(jint(jget(jget(albums, "rows"), "1"), "rating"), -1);
    CHECK(!jbool(jget(jget(albums, "rows"), "1"), "ratingMine"));
    CHECK(jbool(jget(jget(albums, "rows"), "1"), "isPick"));
    CHECK_EQ(jint(jget(jget(albums, "rows"), "2"), "rating"), 7);
    CHECK(!jbool(jget(jget(albums, "rows"), "2"), "ratingMine"));
    CHECK(jbool(jget(jat(mine, script().size()), "state"), "version"));
    // Two readers far apart in My Tracks: both regions arrive, then the list is quiet.
    for (const Json &step : mine) {
        const std::string label = jstr(step, "label");
        const Json &st = jget(step, "state");
        if (label == "tracks far")
            CHECK_EQ(jstr(jget(jget(jget(jget(st, "models"), "library:tracks"), "rows"), "2400"), "title"), std::string("Track 2400"));
        if (label == "tracks top again")
            CHECK_EQ(jstr(jget(jget(jget(jget(st, "models"), "library:tracks"), "rows"), "0"), "title"), std::string("Track 0000"));
        if (label == "tracks settled") {
            CHECK_EQ(jint(st, "rowEvents"), 0);
            CHECK(jget(st, "calls").empty());
        }
    }

    Json oracle = parseJson(readFile(std::string(LOOM_QTFREE_TEST_DATA) + "/live-golden.json").value_or(Bytes()));
    REQUIRE(oracle.is_array());
    REQUIRE(oracle.size() == mine.size());
    if (const char *out = std::getenv("LOOM_LIVE_OUT"); out && *out)
        writeFileAtomic(out, dumpJsonIndented(mine));
    Json mineCompared = mine;
    for (size_t i = 0; i < mine.size(); ++i) {
        acceptEditRefusals(oracle[i]["state"], mineCompared[i]["state"]);   // before dropAdditions takes `status`
        acceptReviewRefetch(oracle[i]["state"], mineCompared[i]["state"]);
        acceptListenLater(oracle[i]["state"], mineCompared[i]["state"]);
        dropAddedRoles(oracle[i]["state"], mineCompared[i]["state"]);
        acceptServiceAlerts(oracle[i]["state"], mineCompared[i]["state"]);
        dropAdditions(oracle[i]["state"], mineCompared[i]["state"]);
        dropCallAdditions(oracle[i]["state"], mineCompared[i]["state"]);
        dropSortAdditions(oracle[i]["state"], mineCompared[i]["state"]);
        acceptDisplayTypes(oracle[i]["state"], mineCompared[i]["state"]);
        acceptSignalPathTexts(oracle[i]["state"], mineCompared[i]["state"]);
        acceptArtistFollowed(oracle[i]["state"], mineCompared[i]["state"]);
        if (const std::string label = jstr(mine[i], "label"); label == "connected" || label == "reconnect")
            acceptConnectOrder(oracle[i]["state"], mineCompared[i]["state"]);
        if (contains(jstr(mine[i], "label"), "reconnect"))   // and the step after it
            acceptReopenedPages(oracle[i]["state"], mineCompared[i]["state"]);
    }
    for (size_t i = 0; i < mine.size(); ++i) {
        std::vector<std::string> d;
        diff(oracle[i]["state"], mineCompared[i]["state"], "", d);
        if (!d.empty()) {
            std::fprintf(stderr, "    step \"%s\" differs from data/live-golden.json (recorded != loomd2):\n", jstr(mine[i], "label").c_str());
            for (const std::string &s : d)
                std::fprintf(stderr, "      %s\n", s.c_str());
        }
        CHECK(d.empty());
    }
}

// ---- loomd2 only: what the Qt loomd never had --------------------------------------------------------------------
//
// The same fake Core plus what these steps need (an Alert type, TIDAL favourites, a Discover result), and frames the
// Core pushes on its own (an AlbumLite update, an AlertIssued event). Shapes follow TypeDirectory.cs; the Alert event's
// argument encoding is the daemon's inference (the inline value form of a call argument), so that step proves the
// daemon and this test agree, not that a real Core sends exactly this.

namespace {

struct InlineType {
    int id = 0;
    loom::fake::SceneMembers members;
};

// An inline value object: marker 1, type id, length, sparse fields (1-based member index), 0.
Bytes inlineValue(const InlineType &t, const loom::fake::SceneFields &fields)
{
    BinaryWriter body;
    for (const auto &[name, value] : fields)
        for (size_t i = 0; i < t.members.size(); ++i)
            if (t.members[i].first == name) {
                body.flexInt(int64_t(i + 1)).raw(loom::intern2::serializeValue(int(t.members[i].second), value.isRef() ? Value(value.refOid()) : value));
                break;
            }
    body.flexInt(0);
    return BinaryWriter().flexLong(1).integer(t.id).integer(int64_t(body.size())).raw(body.data()).data();
}

struct Additions {
    InlineType alert, featuredPerformer;
    int featuredPerformers = 0;   // DataList<FeaturedPerformer>
};

void extendForAdditions(FakeCore &core, const std::shared_ptr<Additions> &add)
{
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    // Broker::AlertIssued(Alert): TypeDirectory.cs 9279 (Alert, a value type).
    add->alert.members = {{"AlertId", PT::Sooid}, {"Type", PT::Enum}, {"Sender", PT::String}, {"Name", PT::String},
                          {"WaitUntilIdle", PT::Bool}, {"TextKey", PT::String}, {"TextParameters", PT::ByteArray}};
    add->alert.id = core.simpleType(api + "Alert", add->alert.members);

    // MY TIDAL COLLECTION: Tidal::GetFavoriteArtists(int, int, cb<PartialList<PerformerLite>>).
    core.dataListType(api + "PerformerLite");
    core.simpleType("Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>", {{"Items", PT::Object}, {"TotalCount", PT::Int}});
    core.on("Tidal::GetFavoriteArtists(", [&core, api](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before += core.pushObject(9101, api + "PerformerLite", {{"PerformerId", Value(uint64_t(91))}, {"Name", "Harbor Choir"}});
        r.before += core.pushObject(9102, api + "PerformerLite", {{"PerformerId", Value(uint64_t(92))}, {"Name", "Dana Whitcomb"}});
        r.before += core.pushList(9103, api + "DataList<" + api + "PerformerLite>", {9101, 9102});
        r.before += core.pushObject(9100, "Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>", {{"Items", ObjRef{9103}}, {"TotalCount", 2}});
        r.payload = BinaryWriter().flexLong(9100).data();
        r.after = FakeCore::flush();
        return r;
    });

    // Discover: Library::GetDiscoverData -> DiscoverResult with one featured performer who has a BirthDate; every other
    // shelf empty.
    static const std::vector<std::pair<std::string, std::string>> shelves = {
        {"Works", "FeaturedWork"}, {"MainPerformers", "FeaturedPerformer"}, {"AlbumsReleasedInThePast", "AlbumReleaseInThePast"},
        {"RecentlyImportedAlbums", "FeaturedAlbum"}, {"RecentlyReleasedAlbums", "FeaturedAlbum"}, {"BlastFromPastAlbums", "FeaturedAlbum"},
        {"AlbumsFromMuchPlayedStyle", "FromMuchPlayedStyle"}, {"TrackCollaborations", "TrackCollaboration"},
        {"Collaborators", "FeaturedPerformer"}, {"Labels", "FeaturedLabel"}, {"StyleDecades", "FeaturedStyleDecade"},
        {"LabelDecades", "FeaturedLabelDecade"}, {"Styles", "FeaturedStyle"}, {"Decades", "FeaturedDecade"}, {"HotTracks", "FeaturedTrack"}};
    std::set<std::string> elements;
    loom::fake::SceneMembers resultMembers;
    for (const auto &[field, element] : shelves) {
        resultMembers.push_back({field, PT::Object});
        if (elements.insert(element).second) {
            const int id = core.dataListType(api + element);
            if (element == "FeaturedPerformer")
                add->featuredPerformers = id;
        }
    }
    core.simpleType(api + "DiscoverResult", resultMembers);
    add->featuredPerformer.members = {{"Performer", PT::Object}, {"Biography", PT::String}, {"ClassicalBiography", PT::String}};
    add->featuredPerformer.id = core.simpleType(api + "FeaturedPerformer", add->featuredPerformer.members);
    core.on("Library::GetDiscoverData(", [&core, api, add](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before += core.pushObject(9201, api + "PerformerLite", {{"PerformerId", Value(uint64_t(93))}, {"Name", "Orla Penn"},
                                                                  {"BirthDate", Value(Bytes(BinaryWriter().flexInt((int64_t(1926) << 16) | (5 << 8) | 26).data()))}});
        r.before += core.pushObject(9202, api + "PerformerLite", {{"PerformerId", Value(uint64_t(94))}, {"Name", "Marlow Quintet"}});
        loom::fake::SceneFields result;
        uint64_t oid = 9210;
        for (const auto &[field, element] : shelves) {
            ++oid;
            result.push_back({field, ObjRef{oid}});
            if (field == "MainPerformers" || field == "Collaborators") {
                const uint64_t who = field == "MainPerformers" ? 9201 : 9202;
                BinaryWriter w;
                w.flexLong(oid).flexInt(add->featuredPerformers).integer(1)
                    .raw(inlineValue(add->featuredPerformer, {{"Performer", ObjRef{who}}, {"Biography", "A short biography."}}));
                r.before += loom::intern2::encodeRequest(loom::intern2::SrvPushObj, w.data(), std::nullopt);
            } else {
                r.before += core.pushList(oid, api + "DataList<" + api + element + ">", {});
            }
        }
        r.before += core.pushObject(9200, api + "DiscoverResult", result);
        r.payload = BinaryWriter().flexLong(9200).data();
        r.after = FakeCore::flush();
        return r;
    });
}

const Json &rowsOf(const Json &state, const std::string &model) { return jget(jget(jget(state, "models"), model), "rows"); }

} // namespace

TEST_CASE(loomd2Additions)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto add = std::make_shared<Additions>();
    const std::string api = "Sooloos.Broker.Api.";
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"fetch albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        // The Core answers a rating / pick edit with an UPDATEOBJ of the album (the whole object, sparse).
        {"album edited", nullptr, [api](FakeCore &core, const View &view) {
             const auto it = view.rows.find("albums");
             const uint64_t obj = it == view.rows.end() || !it->second.contains(1) ? 0
                                  : parseUInt64(jstr(it->second.at(1), "oid")).value_or(0);
             core.send(core.updateObject(obj, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7002))}, {"Title", "Kind of Blue"},
                                                                  {"PerformedBy", "[[12|Miles Davis]]"}, {"IsCompilation", false},
                                                                  {"Image", ObjRef{obj + 2}}, {"AlbumFormat", ObjRef{obj + 3}},
                                                                  {"LoudnessRange", 11.0}, {"ProfileRating", profileRating(6)}})
                       + FakeCore::flush());
         }},
        {"alert", nullptr, [add](FakeCore &core, const View &) {
             const Bytes params = BinaryWriter().flexInt(1).string("count").string("2").data();
             core.send(core.event(2000, "Sooloos.Broker.Api.Broker::AlertIssued",
                                  inlineValue(add->alert, {{"AlertId", Value(fromHex("0b0102030405060708090a0b0c0d0e0f10"))}, {"Type", 1},
                                                           {"Sender", "transport"}, {"TextKey", "skipped_unavailable_tracks"},
                                                           {"TextParameters", Value(params)}}))
                       + FakeCore::flush());
         }},
        {"tidal collection", Json{{"cmd", "call"}, {"method", "shelf"},
                                  {"args", Json{{"service", "tidal"}, {"method", "GetFavoriteArtists"}, {"key", "tidal/GetFavoriteArtists"}}}}},
        {"discover", Json{{"cmd", "call"}, {"method", "discoverLoad"}, {"args", Json::object()}}},
        {"rating pref", Json{{"cmd", "call"}, {"method", "setSetting"}, {"args", Json{{"key", "prefs.albumRating"}, {"value", true}}}}},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, [add](FakeCore &core) { extendForAdditions(core, add); });
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };

    // Settings, displays, updates (connected).
    const Json &props = jget(state(0), "props");
    CHECK(jget(props, "prefs").contains("albumPick") && !jbool(jget(props, "prefs"), "albumPick"));
    CHECK(jget(props, "prefs").contains("albumRating") && !jbool(jget(props, "prefs"), "albumRating"));
    std::map<std::string, std::string> types;
    for (const Json &d : jget(props, "displays"))
        types[jstr(d, "name")] = jstr(d, "type") + "/" + jstr(d, "typeRaw");
    CHECK_EQ(types["Test Chromecast"], std::string("Chromecast/cast"));
    CHECK_EQ(types["Test Web Display"], std::string("Web display/roonapi"));
    CHECK_EQ(types["Test Display"], std::string("RoonOS/rock"));
    CHECK(jget(props, "updates").is_object() && !jget(props, "updates").empty());

    // Album rows, then the same row after the Core's update; the other rows stay as they were.
    CHECK_EQ(jint(jget(rowsOf(state(1), "albums"), "0"), "rating"), 8);
    CHECK(jbool(jget(rowsOf(state(1), "albums"), "1"), "isPick"));
    CHECK_EQ(jint(jget(rowsOf(state(2), "albums"), "1"), "rating"), 6);
    CHECK(!jbool(jget(rowsOf(state(2), "albums"), "1"), "isPick"));
    CHECK_EQ(jint(jget(rowsOf(state(2), "albums"), "0"), "rating"), 8);
    CHECK_EQ(jstr(jget(rowsOf(state(2), "albums"), "1"), "title"), std::string("Kind of Blue"));
    CHECK(jint(state(2), "rowEvents") >= 1);

    // The toast with Roon's words next to the key.
    const Json &toasts = jget(jget(jget(state(3), "props"), "alerts"), "toasts");
    REQUIRE(toasts.is_array() && toasts.size() == 1);
    CHECK_EQ(jstr(toasts[0], "textKey"), std::string("skipped_unavailable_tracks"));
    CHECK_EQ(jstr(toasts[0], "text"), std::string("2 tracks skipped due to unavailability."));
    CHECK_EQ(jstr(toasts[0], "type"), std::string("error"));

    // MY TIDAL COLLECTION's Favorite Artists shelf.
    const Json &fav = rowsOf(state(4), "shelf:tidal/GetFavoriteArtists");
    CHECK_EQ(jstr(jget(fav, "0"), "name"), std::string("Harbor Choir"));
    CHECK_EQ(jstr(jget(fav, "1"), "name"), std::string("Dana Whitcomb"));
    CHECK(contains(jget(state(4), "calls").dump(), "Tidal::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>>)"));

    // Discover: the performer's birth year, none for one without a BirthDate.
    const Json &discover = jget(jget(state(5), "props"), "discover");
    const Json &main = jget(jget(discover, "shelves"), "mainPerformers");
    REQUIRE(main.is_array() && main.size() == 1);
    CHECK_EQ(jstr(main[0], "name"), std::string("Orla Penn"));
    CHECK_EQ(jint(main[0], "year"), 1926);
    const Json &collab = jget(jget(discover, "shelves"), "collaborators");
    REQUIRE(collab.is_array() && collab.size() == 1);
    CHECK(!collab[0].contains("year"));
    CHECK(!jbool(discover, "loading"));

    // "Show album rating": a frontend setting only, no new library query.
    CHECK(jbool(jget(jget(state(6), "props"), "prefs"), "albumRating"));
    CHECK(jget(state(6), "calls").empty());
    CHECK_EQ(jint(state(6), "rowEvents"), 0);
}

// ---- loomd2 only: item menus (docs "Item menus (Roon's entries and order)") ----------------------------------------------
//
// trackMenu.menu for the scenario's AlbumLite 1110 opened from a grid, Export... of that album against a fake
// GetTrackExportInfoForAlbums, and the wire calls of Report Junk Content, Set as album cover and a station's Remove from
// library (the fake Core answers those NotFound; what is checked is the call loomd2 makes).

TEST_CASE(loomd2ItemMenus)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto exportInfo = std::make_shared<InlineType>();
    auto extend = [api, exportInfo](FakeCore &core) {
        exportInfo->members = {{"Track", PT::Object}, {"FilePath", PT::String}, {"HttpPath", PT::String}, {"Format", PT::String}};
        exportInfo->id = core.simpleType(api + "TrackExportInfo", exportInfo->members);
        core.on("Library::GetTrackExportInfoForAlbums(", [&core, api, exportInfo](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before += core.pushObject(9311, api + "TrackLite", {{"Title", "Giant Steps"}, {"TrackId", Value(uint64_t(5001))}});
            BinaryWriter body;
            body.flexInt(1).raw(inlineValue(*exportInfo, {{"Track", ObjRef{9311}}, {"FilePath", "/music/Coltrane/Giant Steps/01.flac"},
                                                          {"Format", "FLAC"}}));
            r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
            r.after = FakeCore::flush();
            return r;
        });
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"menu", callArgs("itemMenu", Json{{"kind", "album"}, {"oid", "1110"}, {"hint", Json{{"context", "grid"}}}})},
        {"export", callArgs("itemExport", Json{{"kind", "album"}, {"oid", "1110"}})},
        {"junk", callArgs("reportJunk", Json{{"oid", "1110"}})},
        {"cover", callArgs("albumSetMainImage", Json{{"oid", "1110"}, {"image", "9401"}})},
        {"station pushed", nullptr, [api](FakeCore &core, const View &) {
             core.send(core.pushObject(9500, api + "Channel", {{"Name", "Harbor FM"}}) + FakeCore::flush());
         }},
        {"station", callArgs("stationLibrary", Json{{"oid", "9500"}, {"add", false}})},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };

    // The menu: a library album from a grid. Roon's order; the header's title is the album's.
    const Json &menu = jget(jget(jget(state(1), "props"), "trackMenu"), "menu");
    std::vector<std::string> labels;
    for (const Json &e : jget(menu, "entries"))
        labels.push_back(jstr(e, "label"));
    CHECK_EQ(join(labels, " | "), std::string("Add to tag | Export... | Edit... | Ban this album"));
    CHECK_EQ(jstr(jget(menu, "header"), "title"), std::string("Harbor Lights"));
    CHECK_EQ(jstr(jget(menu, "header"), "heart"), std::string("favorite"));
    CHECK(jbool(jget(jget(state(1), "props"), "trackMenu"), "libraryObject"));
    CHECK_EQ(jstr(jat(jget(menu, "quick"), 1), "label"), std::string("Add to playlist"));

    // Export...: the typed call, then the same rows queueExport makes, with the album's name.
    CHECK(contains(jget(state(2), "calls").dump(), "Library::GetTrackExportInfoForAlbums(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.AlbumBase>"));
    const Json &info = jget(jget(state(2), "props"), "exportInfo");
    CHECK_EQ(jstr(info, "scope"), std::string("album"));
    CHECK_EQ(jstr(info, "title"), std::string("Harbor Lights"));
    CHECK(!jbool(info, "loading"));
    REQUIRE(jget(info, "tracks").is_array() && jget(info, "tracks").size() == 1);
    CHECK_EQ(jstr(jget(info, "tracks")[0], "title"), std::string("Giant Steps"));
    CHECK_EQ(jstr(jget(info, "tracks")[0], "filePath"), std::string("/music/Coltrane/Giant Steps/01.flac"));

    // The three calls as they go out.
    CHECK(contains(jget(state(3), "calls").dump(), "Library::ReportJunkContent(System.Collections.Generic.IList<Sooloos.Broker.Api.AlbumBase>, Base.ResultCallback)"));
    CHECK(contains(jget(state(4), "calls").dump(), "Library::SetMainImage(Sooloos.Broker.Api.AlbumBase, Sooloos.Broker.Api.AuxFileBase, Base.ResultCallback)"));
    CHECK(contains(jget(state(6), "calls").dump(), "Radio::RemoveFromLibrary(System.Collections.Generic.IList<Sooloos.Broker.Api.Channel>, Base.ResultCallback)"));
}

// ---- loomd2 only: the parity batches 4 to 6 (docs "Library browsers", "Home", "Detail pages") -------------------------------
// Type-to-jump on a sort Roon can't jump in (no Core call, Roon's alert texts) and on one it can (AlphaNavIndexOf on the
// running VirtualAlbumLiteQuery with the lower-cased letter path), "Dismiss from this list" in the item menu and its call, the
// album page's ban and load status, and a mix the Core doesn't know.
TEST_CASE(loomd2PageCalls)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"fetch albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"sort random", callArgs("chooseSort", Json{{"page", "albums"}, {"key", "random"}})},
        {"jump random", callArgs("browserJump", Json{{"page", "albums"}, {"text", "b"}})},
        {"sort title", callArgs("chooseSort", Json{{"page", "albums"}, {"key", "title"}})},
        {"fetch again", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"alpha jump", callArgs("browserAlphaNavJump", Json{{"page", "albums"}, {"prefix", "Bl"}})},
        {"menu", callArgs("itemMenu", Json{{"kind", "album"}, {"oid", "1110"},
                                           {"hint", Json{{"context", "grid"}, {"dismissList", "NewReleasesForYou"}}}})},
        {"dismiss", callArgs("dismissRecommendations", Json{{"list", "NewReleasesForYou"}, {"oids", Json::array({"1110"})}})},
        {"open album", callArgs("openAlbum", Json{{"key", "7001"}})},
        {"ban", callArgs("albumAction", Json{{"action", "ban"}})},
        {"mix", callArgs("openMix", Json{{"oid", "99999"}})},
        {"page menu", callArgs("itemMenu", Json{{"kind", "album"}, {"oid", ""}, {"hint", Json{{"context", "albumPage"}}}})},
        {"edit nothing", callArgs("editLoad", Json{{"kind", "album"}, {"oid", "99999"}})},
        {"open album again", callArgs("openAlbum", Json{{"key", "7001"}})},
        {"from Lee Morgan's page", callArgs("openAlbum", Json{{"key", "7001"}, {"performer", "15"}})},
        {"from John Coltrane's page", callArgs("openAlbum", Json{{"key", "7001"}, {"performer", "11"}})},
        {"an artist", callArgs("openArtist", Json{{"key", "11"}})},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };

    // Random: Roon's "Can't jump" without asking the Core.
    const Json &cant = jget(jget(state(3), "props"), "browserJump");
    CHECK_EQ(jstr(cant, "status"), std::string("cannotJump"));
    CHECK_EQ(jstr(cant, "title"), std::string("Can't jump"));
    CHECK_EQ(jstr(cant, "message"), std::string("You can't quick jump using this sort method."));
    CHECK(!contains(jget(state(3), "calls").dump(), "IndexOf("));
    // By title: AlphaNavIndexOf with ["b"], ["l"] (list(2) of list(1) of char).
    const std::string jump = jget(state(6), "calls").dump();
    CHECK(contains(jump, "VirtualAlbumLiteQuery::AlphaNavIndexOf(System.Collections.Generic.IList<System.Collections.Generic.IList<char>>, "
                         "Base.ResultCallback<int>) 070202016202016c"));
    // The menu offers Dismiss from this list for the album; the call names the list and the album (1110 = 0x8856).
    std::vector<std::string> labels;
    for (const Json &e : jget(jget(jget(jget(state(7), "props"), "trackMenu"), "menu"), "entries"))
        labels.push_back(jstr(e, "label"));
    CHECK(contains(join(labels, " | "), "Dismiss from this list"));
    const std::string dismiss = jget(state(8), "calls").dump();
    CHECK(contains(dismiss, "Library::DismissRecommendations(string, System.Collections.Generic.IList<System.Object>, Base.ResultCallback)"));
    CHECK(contains(dismiss, toHex(loom::intern2::Args().str("NewReleasesForYou").data()) + "03018856"));
    // The album page: Loaded, then Ban (FavoriteBanState Ban = 2).
    CHECK_EQ(jstr(jget(jget(state(9), "props"), "album"), "status"), std::string("Loaded"));
    CHECK(contains(jget(state(10), "calls").dump(), "Library::FavoriteOrBan(System.Sooid, Sooloos.Broker.Api.AlbumBase, Sooloos.Broker.Api.FavoriteBanState, "
                                                    "Base.ResultCallback)"));
    // A mix the Core doesn't know: Roon's error text.
    CHECK_EQ(jstr(jget(jget(state(11), "props"), "mix"), "error"), std::string("There was an error loading your mix."));
    // The album page's own ⋯ asks with no oid: the menu names the Album the page holds (GetAlbum's answer), which Edit... and
    // the rest act on (issue #16: it said "0" and the editor waited for object 0 forever).
    const std::string menuOid = jstr(jget(jget(state(12), "props"), "trackMenu"), "oid");
    CHECK(!menuOid.empty() && menuOid != "0");
    // An editor for nothing gets an answer, not "Loading..." forever.
    const Json &refused = jget(jget(state(13), "props"), "editInfo");
    CHECK(jbool(refused, "failed"));
    CHECK_EQ(jstr(refused, "oid"), std::string("99999"));
    CHECK_EQ(jstr(refused, "status"), std::string("NotFound"));
    // The same album opened again keeps its review (it came back without one: the review was asked for once per album).
    const Json &again = jget(jget(state(14), "props"), "album");
    CHECK_EQ(jstr(again, "status"), std::string("Loaded"));
    CHECK(jget(again, "reviews").is_array() && !jget(again, "reviews").empty());
    // Opened from the page of somebody who only plays on it, the album starts with a Focus on them; from its main performer's
    // or from anywhere else it doesn't.
    const Json &guest = jget(jget(jget(state(15), "props"), "album"), "openFocus");
    CHECK_EQ(jstr(guest, "key"), std::string("15"));
    CHECK_EQ(jstr(guest, "name"), std::string("Lee Morgan"));
    CHECK_EQ(jstr(guest, "oid"), std::string("5231"));
    CHECK(jget(again, "openFocus").is_null());
    CHECK_EQ(jstr(jget(jget(state(16), "props"), "album"), "status"), std::string("Loaded"));
    CHECK(jget(jget(jget(state(16), "props"), "album"), "openFocus").is_null());
    // The artist page's rows say so themselves: Appears on names the artist, their own albums don't.
    const Json &person = jget(jget(state(17), "props"), "artist");
    REQUIRE(!jget(person, "appearsOn").empty());
    for (const Json &row : jget(person, "appearsOn"))
        CHECK_EQ(jstr(row, "openFrom"), jstr(person, "key"));
    for (const Json &group : jget(person, "libraryGroups"))
        for (const Json &row : jget(group, "albums"))
            CHECK_EQ(jstr(row, "openFrom"), jstr(group, "type") == "MainAlbums" || jstr(group, "type") == "OtherAlbums" ? std::string() : jstr(person, "key"));
}

// Headphone EQ opens on the manufacturers: loading the database sends them, before anything is looked for.
// `late`: they come after the answer to that, as from a real Core.
void headphoneDatabase(bool late)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto extend = [api, late](FakeCore &core) {
        core.simpleType(api + "LoadedDsp.DspConfig", {{"IsEnabled", PT::Bool}, {"Items", PT::Object}});
        core.simpleType(api + "DspConfigItem", {{"OpenHeadphoneDatabase", PT::Object}});
        core.dataListType(api + "DspConfigItem");
        core.simpleType(api + "HeadphoneEqItem", {{"LoadStatus", PT::String}, {"Vendors", PT::Object}});
        core.simpleType(api + "OHDVendor", {{"Name", PT::String}, {"Products", PT::Object}});
        core.dataListType(api + "OHDVendor");
        core.simpleType(api + "OHDProduct", {{"Name", PT::String}});
        core.dataListType(api + "OHDProduct");
        core.onFirst("AudioDeviceCommonConfig::GetDspConfig(", [&core, api](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(600003, api + "HeadphoneEqItem", {{"LoadStatus", "IsLoading"}}) + core.pushObject(600002, api + "DspConfigItem", {{"OpenHeadphoneDatabase", ObjRef{600003}}})
                + core.pushList(600001, api + "DataList<" + api + "DspConfigItem>", {600002})
                + core.pushObject(600000, api + "LoadedDsp.DspConfig", {{"IsEnabled", true}, {"Items", ObjRef{600001}}}) + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(600000).data();
            return r;
        });
        core.onFirst("HeadphoneEqItem::Load(", [&core, api, late](const FakeCore::Call &) {
            FakeCore::Reply r;
            (late ? r.after : r.before) = core.pushObject(600012, api + "OHDProduct", {{"Name", "HD650"}}) + core.pushList(600011, api + "DataList<" + api + "OHDProduct>", {600012})
                + core.pushObject(600010, api + "OHDVendor", {{"Name", "Sennheiser"}, {"Products", ObjRef{600011}}}) + core.pushList(600004, api + "DataList<" + api + "OHDVendor>", {600010})
                + core.updateObject(600003, api + "HeadphoneEqItem", {{"LoadStatus", "Success"}, {"Vendors", ObjRef{600004}}}) + FakeCore::flush();
            return r;
        });
    };
    const std::vector<Step> steps = {{"connected", nullptr},
                                     {"open MUSE", Json{{"cmd", "call"}, {"method", "loadZoneDsp"}, {"args", Json::object()}}},
                                     {"open Headphone EQ", Json{{"cmd", "call"}, {"method", "dspHeadphoneLoad"}, {"args", Json{{"oid", "600003"}}}}}};
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    CHECK(g_cleanExit);
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    const Json &vendors = jget(jget(jget(jget(rec[2], "state"), "props"), "dspHeadphoneDb"), "vendors");
    REQUIRE(vendors.is_array());
    REQUIRE(vendors.size() == 1);
    CHECK_EQ(jstr(vendors[0], "name"), std::string("Sennheiser"));
    CHECK_EQ(jint(vendors[0], "count"), 1);
}

TEST_CASE(loomd2HeadphoneDatabase)
{
    for (const bool late : {false, true})
        headphoneDatabase(late);
}

// Closing a list of mappings drops the list, not what the Core supports: the settings page behind it shows its rows by that.
TEST_CASE(loomd2MappingsClearKeepsSupported)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const std::vector<Step> steps = {{"connected", nullptr},
                                     {"open the page", Json{{"cmd", "call"}, {"method", "libraryMappingsLoad"}, {"args", Json::object()}}},
                                     {"close a list", Json{{"cmd", "call"}, {"method", "libraryMappingsClear"}, {"args", Json::object()}}}};
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, [](FakeCore &) {});
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    CHECK(g_cleanExit);
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    for (const int at : {1, 2})
        CHECK(jget(jget(jget(jget(rec[size_t(at)], "state"), "props"), "libraryMappings"), "supported").is_object());
}

// A person's death date has their age; the date a band split up doesn't.
TEST_CASE(loomd2ArtistAge)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const Step open{"open artist", Json{{"cmd", "call"}, {"method", "openArtist"}, {"args", Json{{"key", "11"}}}}};
    const auto artist = [&](const std::function<void(FakeCore &)> &extend) {
        const std::vector<Step> steps = {{"connected", nullptr}, open};
        std::string log;
        const Json rec = record(LOOMD2_PATH, &log, steps, extend);
        if (!rec.is_array() || rec.size() < steps.size()) {
            std::fprintf(stderr, "%s\n", log.c_str());
            return Json();
        }
        return jget(jget(jget(rec[1], "state"), "props"), "artist");
    };
    const Json person = artist([](FakeCore &) {});
    CHECK_EQ(jstr(person, "died"), std::string("17 July 1967 (aged 40)"));
    CHECK_EQ(jstr(person, "agedText"), std::string(" (aged 40)"));
    const Json band = artist([](FakeCore &core) {
        core.onFirst("Library::GetPerformer(", [&core](const FakeCore::Call &) {
            const auto date = [](int64_t y, int64_t m, int64_t d) { return Value(Bytes(BinaryWriter().flexInt((y << 16) | (m << 8) | d).data())); };
            FakeCore::Reply r;
            r.before = core.pushObject(600100, "Sooloos.Broker.Api.Performer", {{"PerformerId", Value(uint64_t(11))}, {"Name", "The Example Band"}, {"Type", 2},
                                                                                {"BirthDate", date(1960, 3, 27)}, {"DeathDate", date(1970, 4, 10)}})
                + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(600100).data();
            return r;
        });
    });
    CHECK(jbool(band, "isGroup"));
    CHECK_EQ(jstr(band, "died"), std::string("10 April 1970"));
    CHECK_EQ(jstr(band, "agedText"), std::string());
}

// Roon 1732 renamed the flag for the Essentials strip. A Core with the new one has them, one with neither isn't asked.
TEST_CASE(loomd2Essentials)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    for (const bool has : {false, true}) {
        int asked = 0;
        const Step open{"open artist", Json{{"cmd", "call"}, {"method", "openArtist"}, {"args", Json{{"key", "11"}}}}};
        const std::vector<Step> steps = {
            {"connected", nullptr},
            Step{"the flag", nullptr, [has](FakeCore &core, const View &) {
                 if (has)
                     core.send(core.updateObject(10, "Sooloos.Broker.Api.Library", {{"AlbumCount", 3}, {"SupportsEssentials", true}}) + FakeCore::flush());
             }},
            open,
            Step{"look", nullptr, [&asked](FakeCore &core, const View &) {
                 for (const FakeCore::Call &c : core.calls())
                     asked += loom::base::contains(c.signature, "Library::GetArtistDrops(");
             }}};
        std::string log;
        const Json rec = record(LOOMD2_PATH, &log, steps, [](FakeCore &) {});
        if (!rec.is_array())
            std::fprintf(stderr, "%s\n", log.c_str());
        REQUIRE(rec.is_array());
        REQUIRE(rec.size() >= steps.size());
        CHECK_EQ(asked, has ? 1 : 0);
        CHECK_EQ(jbool(jget(jget(jget(jget(rec[2], "state"), "props"), "artistExtras"), "essentials"), "supported"), has);
    }
}

// Audeze's Mix is 0..100 on the Core and Radiance's 0..1; clients see and set 0..1 for both.
TEST_CASE(loomd2MuseMix)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto extend = [api](FakeCore &core) {
        core.simpleType(api + "LoadedDsp.DspConfig", {{"IsEnabled", PT::Bool}, {"Items", PT::Object}});
        core.simpleType(api + "DspConfigItem", {{"AudezePresets", PT::Object}, {"Radiance", PT::Object}});
        core.dataListType(api + "DspConfigItem");
        core.simpleType(api + "AudezePresetsItem", {{"SupportsMix", PT::Bool}, {"SupportsFilterType", PT::Bool}, {"Mix", PT::Double}});
        core.simpleType(api + "RadianceItem", {{"SupportsMix", PT::Bool}, {"Mix", PT::Double}});
        core.onFirst("AudioDeviceCommonConfig::GetDspConfig(", [&core, api](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(600013, api + "AudezePresetsItem", {{"SupportsMix", true}, {"SupportsFilterType", true}, {"Mix", 100.0}})
                + core.pushObject(600014, api + "RadianceItem", {{"SupportsMix", true}, {"Mix", 1.0}})
                + core.pushObject(600002, api + "DspConfigItem", {{"AudezePresets", ObjRef{600013}}}) + core.pushObject(600005, api + "DspConfigItem", {{"Radiance", ObjRef{600014}}})
                + core.pushList(600001, api + "DataList<" + api + "DspConfigItem>", {600002, 600005})
                + core.pushObject(600000, api + "LoadedDsp.DspConfig", {{"IsEnabled", true}, {"Items", ObjRef{600001}}}) + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(600000).data();
            return r;
        });
    };
    auto set = [](const char *oid) { return Json{{"cmd", "call"}, {"method", "dspSet"}, {"args", Json{{"oid", oid}, {"prop", "Mix"}, {"value", 0.5}}}}; };
    std::map<uint64_t, double> sent;
    Step look{"look", nullptr};
    look.fake = [&sent](FakeCore &core, const View &) {
        for (const FakeCore::Call &c : core.calls())
            if (loom::base::contains(c.signature, "::SetMix(double"))
                sent[c.oid] = loom::intern2::BinaryReader(c.args).f64();
    };
    const std::vector<Step> steps = {{"connected", nullptr}, {"open MUSE", Json{{"cmd", "call"}, {"method", "loadZoneDsp"}, {"args", Json::object()}}},
                                     {"Audeze to half", set("600013")}, {"Radiance to half", set("600014")}, look};
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    CHECK(g_cleanExit);
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    int seen = 0;
    for (const Json &item : jget(jget(jget(rec[1], "state"), "props"), "zoneDsp")["items"])
        for (const Json &c : jget(item, "controls"))
            if (jstr(c, "prop") == "Mix") {
                ++seen;
                CHECK_EQ(jget(c, "value").get<double>(), 1.0);
            }
    CHECK_EQ(seen, 2);
    CHECK_EQ(sent[600013], 50.0);
    CHECK_EQ(sent[600014], 0.5);
}

// The Core keeps a list's query up to date (an artist comes with an import, a play is added): the pages that are held come
// again and Count changes, in either order. Clients see the new length and the new rows without asking for the list again.
TEST_CASE(loomd2ListGrowsAndShrinks)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const std::string api = "Sooloos.Broker.Api.", type = api + "VirtualPerformerLiteQuery";
    // The query says it has these artists now.
    auto now = [api, type](FakeCore &core, const std::vector<std::string> &names, bool countFirst) {
        uint64_t q = 0;
        for (const FakeCore::Call &c : core.calls())
            if (loom::base::contains(c.signature, "VirtualPerformerLiteQuery::RetainPage("))
                q = c.oid;
        CHECK(q != 0);
        static uint64_t next = 700000;
        Bytes frames;
        BinaryWriter body;
        body.flexInt(int64_t(names.size()));
        for (const std::string &n : names) {
            const uint64_t obj = next++, el = next++;
            frames += core.pushObject(obj, api + "PerformerLite", {{"PerformerId", Value(obj)}, {"Name", n}});
            frames += core.pushObject(el, api + "VirtualQueryElement", {{"Data", ObjRef{obj}}});
            body.flexLong(el);
        }
        const Bytes count = core.updateObject(q, type, names.empty() ? std::vector<std::pair<std::string, Value>>{} : std::vector<std::pair<std::string, Value>>{{"Count", int(names.size())}});
        const Bytes page = core.event(q, type + "::Page", BinaryWriter().integer(0).flexInt(int64_t(body.size())).raw(body.data()).data());
        core.send(frames + (countFirst ? count + page : page + count) + FakeCore::flush());
    };
    auto to = [now](std::vector<std::string> names, bool countFirst) {
        Step st;
        st.label = "now " + std::to_string(names.size());
        st.fake = [now, names, countFirst](FakeCore &core, const View &) { now(core, names, countFirst); };
        return st;
    };
    const std::vector<std::vector<std::string>> lists = {{"Bill Evans", "John Coltrane", "Miles Davis"}, {"Art Blakey", "Bill Evans", "John Coltrane", "Miles Davis"}, {"Miles Davis"}, {}, {"Chet Baker"}};
    std::vector<Step> steps = {{"connected", nullptr}, {"fetch artists", Json{{"cmd", "fetchRows"}, {"id", "artists"}, {"start", 0}, {"count", 50}}}};
    for (size_t i = 0; i < lists.size(); ++i)
        steps.push_back(to(lists[i], i % 2));
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    CHECK(g_cleanExit);
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    for (size_t i = 0; i < lists.size(); ++i) {
        const Json &model = jget(jget(jget(rec[2 + i], "state"), "models"), "artists");
        CHECK_EQ(jint(jget(model, "meta"), "count"), int(lists[i].size()));
        CHECK_EQ(jint(jget(model, "meta"), "total"), int(lists[i].size()));
        const std::string rows = jget(model, "rows").dump();
        if (i == 0 || !lists[i - 1].empty())   // after an empty list nobody holds a page: the rows come when they are asked for
            for (const std::string &n : lists[i])
                CHECK_MSG(loom::base::contains(rows, n), rows);
    }
}

// An album so long that its rows need many turns, and somebody credited on every track whose name never comes: the page has to
// be there all the same (it began again with the first row in every turn, for good).
TEST_CASE(loomd2LongAlbum)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    constexpr int kLong = 4000;
    auto extend = [api](FakeCore &core) {
        core.simpleType(api + "LongAlbum", {{"Title", PT::String}, {"Tracks", PT::Object}});
        core.simpleType(api + "LongTrack", {{"TrackId", PT::Long}, {"Title", PT::String}, {"LengthSeconds", PT::Int}, {"Credits", PT::Object}});
        core.dataListType(api + "LongTrack");
        InlineType credit;
        credit.members = {{"Performer", PT::Object}, {"Role", PT::String}, {"Type", PT::Int}};
        credit.id = core.simpleType(api + "LongCredit", credit.members);
        const int credits = core.dataListType(api + "LongCredit");
        core.onFirst("Library::GetAlbum(", [api, credit, credits, &core](const FakeCore::Call &) {
            FakeCore::Reply r;
            BinaryWriter w;
            w.flexLong(500001).flexInt(credits).integer(1).raw(inlineValue(credit, {{"Performer", ObjRef{500002}}, {"Role", "Vocals"}, {"Type", 3}}));
            r.before += loom::intern2::encodeRequest(loom::intern2::SrvPushObj, w.data(), std::nullopt);
            std::vector<uint64_t> tracks;
            for (int i = 0; i < kLong; ++i) {
                tracks.push_back(uint64_t(510000 + i));
                r.before += core.pushObject(tracks.back(), api + "LongTrack", {{"TrackId", Value(uint64_t(i + 1))}, {"Title", std::format("Part {}", i + 1)},
                                                                               {"LengthSeconds", 60}, {"Credits", ObjRef{500001}}});
            }
            r.before += core.pushList(500003, api + "DataList<" + api + "LongTrack>", tracks);
            r.before += core.pushObject(500004, api + "LongAlbum", {{"Title", "Blue Train"}, {"Tracks", ObjRef{500003}}});
            r.payload = BinaryWriter().flexLong(500004).data();
            r.after = FakeCore::flush();
            return r;
        });
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"fetch albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"open album", Json{{"cmd", "call"}, {"method", "openAlbum"}, {"args", Json{{"key", "7001"}}}}},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    CHECK(g_cleanExit);
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    const Json &album = jget(jget(jget(rec[2], "state"), "props"), "album");
    CHECK_EQ(jstr(album, "status"), std::string("Loaded"));
    const Json &tracks = jget(album, "tracks");
    REQUIRE(tracks.is_array());
    CHECK_EQ(tracks.size(), size_t(kLong));
    CHECK_EQ(jstr(tracks.back(), "title"), std::format("Part {}", kLong));
}

TEST_CASE(loomd2QueueRows)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    // Rows a frontend already has while what they are made from changes. loomd makes only those again, so every way a row
    // can change has a step of its own.
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto items = std::make_shared<std::vector<uint64_t>>(std::vector<uint64_t>{2610, 2615, 2620, 2625, 2630});
    auto credit = std::make_shared<InlineType>();
    auto credits = std::make_shared<int>();
    auto extend = [api, items, credit, credits](FakeCore &core) {
        credit->members = {{"Performer", PT::Object}, {"Role", PT::String}, {"Type", PT::Int}};
        credit->id = core.simpleType(api + "QueueCredit", credit->members);
        *credits = core.dataListType(api + "QueueCredit");
        core.simpleType(api + "QueueSinger", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"IsVariousArtists", PT::Bool}});
        core.dataListType(api + "QueueSinger");
        core.simpleType(api + "QueueCompilation", {{"Title", PT::String}, {"PerformedBy", PT::String}, {"MainPerformers", PT::Object}});
        core.simpleType(api + "QueueCredited", {{"Title", PT::String}, {"LengthSeconds", PT::Int}, {"Album", PT::Object}, {"Performance", PT::Object},
                                                {"Credits", PT::Object}});
        core.simpleType(api + "PartWorkLite", {{"Title", PT::String}, {"IsWorkInteresting", PT::Bool}});
        core.simpleType(api + "PartTrackLite", {{"Title", PT::String}, {"LengthSeconds", PT::Int}, {"Album", PT::Object},
                                                {"Performance", PT::Object}});
        core.onFirst("Queue::GetItems(", [items](const FakeCore::Call &) {
            BinaryWriter inner;
            inner.flexInt(int64_t(items->size()));
            for (uint64_t o : *items)
                inner.flexLong(o);
            FakeCore::Reply r;
            r.payload = BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
            return r;
        });
    };
    auto step = [](const std::string &label, std::function<Bytes(FakeCore &)> frames) {
        return Step{label, nullptr, [frames = std::move(frames)](FakeCore &core, const View &) { core.send(frames(core) + FakeCore::flush()); }};
    };
    auto queue = [api](FakeCore &core, int current, int count) {
        return core.updateObject(2600, api + "Queue", {{"CurrentItemIndex", current}, {"Count", count}});
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"fetch", Json{{"cmd", "fetchRows"}, {"id", "queue"}, {"start", 0}, {"count", 50}}},
        // Track Three is over: played, by profile 1.
        step("next track", [=](FakeCore &core) {
            return core.updateObject(2622, api + "TransportTrack", {{"Track", ObjRef{2623}}, {"LastPlayed", Value((int64_t(1796050000) * 10000000 + 621355968000000000) | (int64_t(1) << 62))}, {"SecondsPlayed", 301}})
                 + queue(core, 3, 5);
        }),
        // A title changes; the Queue only says that something did.
        step("album renamed", [=](FakeCore &core) {
            return core.updateObject(2651, api + "QueueAlbum", {{"Title", "Test Album Two (Deluxe)"}, {"PerformedBy", "[[12|Other Artist]] & Friends"},
                                                               {"Image", ObjRef{2653}}}) + queue(core, 3, 5);
        }),
        step("one removed", [=](FakeCore &core) {
            items->erase(items->begin() + 1);
            return queue(core, 2, 4);
        }),
        step("one moved", [=](FakeCore &core) {
            std::swap((*items)[0], (*items)[3]);
            // The Queue has nothing new to say: the Core only updates the items that changed places.
            return core.updateObject(2610, api + "TransportItem", {{"Tracks", ObjRef{2611}}})
                 + core.updateObject(2630, api + "TransportItem", {{"Tracks", ObjRef{2631}}});
        }),
        // Track Five becomes a recording of two tracks whose Work isn't here yet, ...
        step("parts begin", [=](FakeCore &core) {
            return core.pushObject(9713, api + "PartTrackLite", {{"Title", "Suite in D: I. Prelude"}, {"LengthSeconds", 120},
                                                                 {"Album", ObjRef{2650}}, {"Performance", ObjRef{9703}}})
                 + core.pushObject(9703, api + "PerformanceLite", {{"Work", ObjRef{9704}}})
                 + core.pushObject(9723, api + "PartTrackLite", {{"Title", "Suite in D: II. Finale"}, {"LengthSeconds", 180}})
                 + core.pushObject(9712, api + "TransportTrack", {{"Track", ObjRef{9713}}})
                 + core.pushObject(9722, api + "TransportTrack", {{"Track", ObjRef{9723}}})
                 + core.pushList(9711, api + "DataList<" + api + "TransportTrack>", {9712, 9722})
                 + core.pushObject(2630, api + "TransportItem", {{"Tracks", ObjRef{9711}}}) + queue(core, 2, 4);
        }),
        // ... and then is. Nothing says so on the Queue: loomd looks again by itself.
        step("parts land", [=](FakeCore &core) {
            return core.pushObject(9704, api + "PartWorkLite", {{"Title", "Suite in D"}, {"IsWorkInteresting", true}});
        }),
        // The second part plays.
        step("second part", [=](FakeCore &core) {
            return core.updateObject(9722, api + "TransportTrack", {{"Track", ObjRef{9723}}, {"IsCurrent", true}}) + queue(core, 0, 4);
        }),
        step("nothing new", [=](FakeCore &core) { return queue(core, 0, 4); }),
        // Only the item changes, then only an item's tracks.
        step("thumbs up", [=](FakeCore &core) {
            return core.updateObject(2620, api + "TransportItem", {{"Tracks", ObjRef{2621}}, {"IsThumbsUp", true}}) + queue(core, 0, 4);
        }),
        step("first part", [=](FakeCore &core) {
            return core.updateObject(9722, api + "TransportTrack", {{"Track", ObjRef{9723}}})
                 + core.updateObject(9712, api + "TransportTrack", {{"Track", ObjRef{9713}}, {"IsCurrent", true}}) + queue(core, 0, 4);
        }),
        // A track of a compilation says who sings it, not whose album it is; Various Artists goes once somebody has a name.
        step("credits", [=](FakeCore &core) {
            BinaryWriter w;
            w.flexLong(9801).flexInt(*credits).integer(2)
             .raw(inlineValue(*credit, {{"Performer", ObjRef{9803}}, {"Role", "Vocals"}, {"Type", 3}}))
             .raw(inlineValue(*credit, {{"Performer", ObjRef{9804}}, {"Role", "Composer"}, {"Type", 1}}));
            return core.pushObject(9802, api + "QueueSinger", {{"PerformerId", Value(uint64_t(20))}, {"Name", "Various Artists"}, {"IsVariousArtists", true}})
                 + core.pushObject(9803, api + "QueueSinger", {{"PerformerId", Value(uint64_t(21))}, {"Name", "Petit Rabbit's"}, {"IsVariousArtists", false}})
                 + core.pushObject(9804, api + "QueueSinger", {{"PerformerId", Value(uint64_t(22))}, {"Name", "A Composer"}, {"IsVariousArtists", false}})
                 + core.pushList(9805, api + "DataList<" + api + "QueueSinger>", {9802})
                 + loom::intern2::encodeRequest(loom::intern2::SrvPushObj, w.data(), std::nullopt)
                 + core.pushObject(9806, api + "QueueCompilation", {{"Title", "Compilation"}, {"PerformedBy", "[[20|Various Artists]]"}, {"MainPerformers", ObjRef{9805}}})
                 + core.updateObject(9713, api + "QueueCredited", {{"Title", "Suite in D: I. Prelude"}, {"LengthSeconds", 120}, {"Album", ObjRef{9806}},
                                                                   {"Performance", ObjRef{9703}}, {"Credits", ObjRef{9801}}})
                 + queue(core, 0, 4);
        }),
        step("cleared", [=](FakeCore &core) {
            items->clear();
            return queue(core, 0, 0);
        }),
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto rows = [&](size_t i) {
        std::vector<Json> out;
        for (const auto &[at, row] : jget(jget(jget(jget(rec[i], "state"), "models"), "queue"), "rows").items())
            out.push_back(row);
        return out;
    };
    auto column = [&](size_t i, const std::string &role) {
        std::string out;
        for (const Json &row : rows(i))
            out += (out.empty() ? "" : " | ") + (jget(row, role).is_string() ? jstr(row, role) : jget(row, role).dump());
        return out;
    };
    if (const char *path = std::getenv("LOOM_DUMP_QUEUE")) {
        Json all = Json::array();
        for (size_t i = 0; i < steps.size(); ++i)
            all.push_back(Json{{"label", steps[i].label}, {"rows", rows(i)}});
        std::ofstream(path) << all.dump(1);
    }

    CHECK_EQ(column(1, "id"), std::string("2610 | 2615 | 2620 | 2625 | 2630"));
    CHECK_EQ(column(1, "kind"), std::string("played | skipped | now | upcoming | upcoming"));
    CHECK_EQ(column(1, "secondsPlayed"), std::string("0 | 0 | 0 | 0 | 0"));

    CHECK_EQ(column(2, "kind"), std::string("played | skipped | played | now | upcoming"));
    CHECK_EQ(column(2, "current"), std::string("false | false | false | true | false"));
    CHECK_EQ(column(2, "played"), std::string("true | true | true | false | false"));
    CHECK_EQ(column(2, "playedPercent"), std::string("0 | 0 | 100 | 0 | 0"));

    CHECK_EQ(column(3, "album"), std::string("Test Album One | Test Album One | Test Album Two (Deluxe) | Test Album Two (Deluxe) | "));

    CHECK_EQ(column(4, "id"), std::string("2610 | 2620 | 2625 | 2630"));
    CHECK_EQ(column(4, "kind"), std::string("played | played | now | upcoming"));

    CHECK_EQ(column(5, "id"), std::string("2630 | 2620 | 2625 | 2610"));
    CHECK_EQ(column(5, "kind"), std::string("skipped | played | now | upcoming"));

    CHECK_EQ(column(6, "title"), std::string("Suite in D: I. Prelude | Test Track Three | Test Track Four | Test Track One"));
    CHECK_EQ(column(6, "partCount"), std::string("2 | 1 | 1 | 1"));
    CHECK_EQ(column(6, "viewParts"), std::string("false | false | false | false"));
    CHECK_EQ(column(7, "viewParts"), std::string("true | false | false | false"));

    CHECK_EQ(column(8, "kind"), std::string("now | upcoming | upcoming | upcoming"));
    CHECK_EQ(column(8, "currentPart"), std::string("2 | 0 | 0 | 0"));
    CHECK(rows(9) == rows(8));
    CHECK_EQ(column(10, "thumbsUp"), std::string("false | true | true | false"));
    CHECK_EQ(column(11, "currentPart"), std::string("1 | 0 | 0 | 0"));
    CHECK_EQ(jstr(rows(11)[0], "artist"), std::string("Example Artist"));
    CHECK_EQ(jstr(rows(12)[0], "artist"), std::string("Petit Rabbit's"));
    CHECK_EQ(jget(rows(12)[0], "artists").dump(), std::string(R"([{"key":"21","name":"Petit Rabbit's"}])"));
    CHECK_EQ(rows(13).size(), size_t(0));
}

// ---- loomd2 only: Home keeps the parts whose objects are the same ---------------------------------------------------------
TEST_CASE(loomd2HomeParts)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const std::string api = "Sooloos.Broker.Api.";
    // From here on an answer is the object the Core gave before, with only `frames` pushed: the rest of the part's objects
    // stay as they are.
    auto answer = [](FakeCore &core, const std::string &call, uint64_t oid, Bytes frames) {
        core.onFirst(call, [oid, frames](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = frames;
            r.payload = BinaryWriter().flexLong(int64_t(oid)).data();
            r.after = FakeCore::flush();
            return r;
        });
    };
    const Json load{{"cmd", "call"}, {"method", "loadHome"}, {"args", Json::object()}};
    const std::vector<Step> steps = {
        {"connected", nullptr},
        // Only the two root objects change.
        {"new totals", nullptr, [=](FakeCore &core, const View &) {
            answer(core, "Library::GetProfileListening(", 5450, core.updateObject(5450, api + "ProfileListening",
                   {{"DailyPlayTimeMinutes", ObjRef{5451}}, {"WeeklyPlayTimeMinutes", ObjRef{5452}}, {"TotalPlayTimeMinutes", 4599},
                    {"MaxWeeklyPlayTimeMinutes", 310}, {"MaxDailyPlayTimeMinutes", 84}}));
            answer(core, "Library::GetProfileStats(", 5460, core.updateObject(5460, api + "ProfileStats",
                   {{"Period", "week"}, {"ValidPeriods", ObjRef{5461}}, {"Genres", ObjRef{5465}}, {"TopPerformers", ObjRef{5467}},
                    {"TopAlbums", ObjRef{5469}}, {"MaxPerformerPlayTimeMinutes", 133}, {"MaxAlbumPlayTimeMinutes", 95}}));
        }},
        {"loaded", load},
        // Only an object deep inside changes.
        {"new title", nullptr, [=](FakeCore &core, const View &) {
            answer(core, "Library::GetProfileListening(", 5450, {});
            answer(core, "Library::GetProfileStats(", 5460, core.updateObject(5468, api + "AlbumLite",
                   {{"AlbumId", Value(uint64_t(7468))}, {"Title", "Slow Tide (Remastered)"}, {"PerformedBy", "Marlow Quintet"}, {"Source", 1}}));
        }},
        {"loaded again", load},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, {});
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto home = [&](size_t i) { return Json(jget(jget(jget(rec[i], "state"), "props"), "home")); };
    const Json first = home(0), totals = home(2), title = home(4);
    CHECK_EQ(jget(jget(first, "listening"), "total").dump(), "4520");
    CHECK_EQ(jget(jget(first, "stats7"), "maxArtist").dump(), "120");
    CHECK_EQ(jget(jget(totals, "listening"), "total").dump(), "4599");
    CHECK_EQ(jget(jget(totals, "stats7"), "maxArtist").dump(), "133");
    CHECK_EQ(jstr(jget(jget(totals, "stats7"), "albums")[0], "title"), "Slow Tide");
    CHECK_EQ(jstr(jget(jget(title, "stats7"), "albums")[0], "title"), "Slow Tide (Remastered)");
    CHECK_EQ(jget(jget(title, "listening"), "total").dump(), "4599");
    // Everything else is what it was.
    for (const auto &[key, value] : first.items())
        if (key != "listening" && key != "stats7")
            CHECK(jget(title, key) == value);
    CHECK_EQ(title.size(), first.size());
}

// ---- loomd2 only: item menu calls by object (docs "Item menus": openArtist {oid}, tags and genres by oid / key / name,
// the queue ⋮ menu, "View parts..." on a queue row, recordings by Performance) ---------------------------------------------
//
// The fake Core gets a PerformerLite 9701 (PerformerId 77), and queue item 2610 turns into a recording of an interesting work
// with two tracks (Performance 9703 -> Work 9704, composed by 9701), both library files. Everything hangs off the queue item
// loomd holds, so the graph keeps it between steps.

TEST_CASE(loomd2ItemMenuObjects)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto extend = [api](FakeCore &core) {
        core.simpleType(api + "PartWorkLite", {{"Title", PT::String}, {"WorkId", PT::Long}, {"IsWorkInteresting", PT::Bool},
                                                 {"Composers", PT::Object}});
        core.simpleType(api + "PartTrackLite", {{"Title", PT::String}, {"TrackId", PT::Long}, {"LengthSeconds", PT::Int},
                                                  {"PartName", PT::String}, {"SectionName", PT::String}, {"Source", PT::Int},
                                                  {"Performance", PT::Object}});
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    // The scenario's tags: TagId 01 + 16 bytes counting up from `first` (5510: 0x50, 5511: 0x51).
    auto tagKey = [](int first) {
        std::string hex = "01";
        for (int i = 0; i < 16; ++i)
            hex += std::format("{:02x}", first + i);
        return hex;
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"objects pushed", nullptr, [api](FakeCore &core, const View &) {
             Bytes f = core.pushObject(9701, api + "PerformerLite", {{"PerformerId", Value(uint64_t(77))}, {"Name", "Ines Varga"}});
             f += core.pushList(9705, api + "DataList<" + api + "PerformerLite>", {9701});
             f += core.pushObject(9704, api + "PartWorkLite", {{"Title", "Suite in D"}, {"WorkId", Value(uint64_t(404))},
                                                                {"IsWorkInteresting", true}, {"Composers", ObjRef{9705}}});
             f += core.pushObject(9703, api + "PerformanceLite", {{"Work", ObjRef{9704}}});
             f += core.pushObject(9713, api + "PartTrackLite", {{"Title", "Suite in D: I. Prelude"}, {"TrackId", Value(uint64_t(8801))},
                                                                 {"LengthSeconds", 120}, {"PartName", "Prelude"}, {"Source", 1},
                                                                 {"Performance", ObjRef{9703}}});
             f += core.pushObject(9723, api + "PartTrackLite", {{"Title", "Suite in D: II. Finale"}, {"TrackId", Value(uint64_t(8802))},
                                                                 {"LengthSeconds", 180}, {"PartName", "Finale"}, {"SectionName", "Allegro"},
                                                                 {"Source", 1}, {"Performance", ObjRef{9703}}});
             f += core.pushObject(9712, api + "TransportTrack", {{"Track", ObjRef{9713}}});
             f += core.pushObject(9722, api + "TransportTrack", {{"Track", ObjRef{9723}}});
             f += core.pushList(9711, api + "DataList<" + api + "TransportTrack>", {9712, 9722});
             f += core.pushObject(2610, api + "TransportItem", {{"Tracks", ObjRef{9711}}, {"IsFromSwim", false}, {"IsThumbsUp", false}});
             // The Queue changes (as when the Core inserts a recording): loomd refetches it and fills the rows again.
             f += core.updateObject(2600, api + "Queue", {{"Count", 5}});
             core.send(f + FakeCore::flush());
         }},
        {"open artist by oid", callArgs("openArtist", Json{{"oid", "9701"}})},
        {"queue menu", callArgs("itemMenu", Json{{"kind", "queueAll"}, {"oid", ""}})},
        {"queue menu phone", callArgs("itemMenu", Json{{"kind", "queueAll"}, {"oid", ""}, {"hint", Json{{"smallscreen", true}}}})},
        {"row menu", callArgs("itemMenu", Json{{"kind", "queue"}, {"oid", "2610"}, {"hint", Json{{"context", "queue"}}}})},
        {"parts", callArgs("queueParts", Json{{"id", "2610"}})},
        {"play part", callArgs("itemAction", Json{{"kind", "queuePart"}, {"oid", "9722"}, {"action", "playFromHere"}})},
        {"recording menu", callArgs("itemMenu", Json{{"kind", "performance"}, {"oid", "9713"}, {"hint", Json{{"context", "workRecording"}}}})},
        {"recording export", callArgs("itemExport", Json{{"kind", "performance"}, {"oid", "9713"}})},
        {"tag composer", Json{{"batch", Json::array({callArgs("loadTagsFor", Json{{"kind", "composer"}, {"oid", "9701"}}),
                                                        callArgs("tagTarget", Json{{"tag", "5510"}, {"on", true}})})}}},
        {"tag artist", Json{{"batch", Json::array({callArgs("loadTagsFor", Json{{"kind", "artist"}, {"oid", "9701"}}),
                                                      callArgs("tagTarget", Json{{"tag", "5510"}, {"on", true}})})}}},
        {"recording tag refused", callArgs("loadTagsFor", Json{{"kind", "performance"}, {"oid", "9713"}})},
        {"tags list", callArgs("loadList", Json{{"name", "tags"}})},
        {"tag menu by key", callArgs("itemMenu", Json{{"kind", "tag"}, {"key", tagKey(0x51)}, {"hint", Json{{"context", "grid"}}}})},
        {"tag a tag by key", Json{{"batch", Json::array({callArgs("loadTagsFor", Json{{"kind", "tag"}, {"key", tagKey(0x50)}}),
                                                            callArgs("tagTarget", Json{{"tag", "5511"}, {"on", true}})})}}},
        {"tag itself", Json{{"batch", Json::array({callArgs("loadTagsFor", Json{{"kind", "tag"}, {"oid", "5510"}}),
                                                      callArgs("tagTarget", Json{{"tag", "5510"}, {"on", true}})})}}},
        {"delete unknown tag", callArgs("deleteTag", Json{{"key", tagKey(0x70)}})},
        {"genre", callArgs("openGenre", Json{{"name", "Jazz"}})},
        {"genre menu by name", callArgs("itemMenu", Json{{"kind", "genre"}, {"name", "Jazz"}})},
        {"tag a genre by oid", Json{{"batch", Json::array({callArgs("loadTagsFor", Json{{"kind", "genre"}, {"oid", "5530"}}),
                                                              callArgs("tagTarget", Json{{"tag", "5510"}, {"on", true}})})}}},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto labels = [](const Json &menu) {
        std::vector<std::string> out;
        for (const Json &e : jget(menu, "entries"))
            out.push_back(jstr(e, "label"));
        return join(out, " | ");
    };
    if (std::getenv("LOOM_DEBUG_MENUS"))
        std::fprintf(stderr, "%s\n", log.c_str());
    if (std::getenv("LOOM_DEBUG_MENUS"))
        for (size_t i = 0; i < steps.size(); ++i)
            std::fprintf(stderr, "%zu %s\n%s\n", i, steps[i].label.c_str(), jget(state(i), "calls").dump().c_str());

    // openArtist {oid}: the PerformerLite's PerformerId opens the page.
    CHECK_EQ(jstr(jget(props(2), "artist"), "key"), std::string("77"));
    CHECK(contains(jget(state(2), "calls").dump(), "Library::GetPerformerLite("));

    // The queue ⋮: Add to tag... because queue item 2610 now holds library tracks; Export... on the desktop only; on a phone
    // the Roon Radio switch follows.
    const Json &qm = jget(jget(props(3), "trackMenu"), "menu");
    CHECK_EQ(labels(qm), std::string("Add to a playlist... | Add to tag... | Export..."));
    CHECK_EQ(jstr(jget(qm, "header"), "title"), std::string("Queue"));
    const std::string phone = labels(jget(jget(props(4), "trackMenu"), "menu"));
    CHECK(phone.starts_with("Add to a playlist... | Add to tag... | Filter explicit content in Roon Radio"));

    // The row: View parts... applies (an interesting work's performance, two tracks); the parts dialog's rows.
    CHECK(jbool(jget(props(5), "trackMenu"), "viewParts"));
    CHECK_EQ(jint(jget(props(5), "trackMenu"), "partCount"), 2);
    const Json &parts = jget(props(6), "queueParts");
    CHECK_EQ(jstr(parts, "id"), std::string("2610"));
    CHECK_EQ(jstr(parts, "title"), std::string("Suite in D"));
    REQUIRE(jget(parts, "parts").is_array() && jget(parts, "parts").size() == 2);
    CHECK_EQ(jstr(jget(parts, "parts")[0], "title"), std::string("Prelude"));
    CHECK_EQ(jstr(jget(parts, "parts")[1], "title"), std::string("Allegro - Finale"));
    CHECK_EQ(jstr(jget(parts, "parts")[1], "id"), std::string("9722"));
    bool rowFlag = false;
    for (const Json &row : jget(jget(jget(state(6), "models"), "queue"), "rows"))
        if (jstr(row, "id") == "2610")
            rowFlag = jbool(row, "viewParts");
    CHECK(rowFlag);
    CHECK(contains(jget(state(7), "calls").dump(), "Queue::PlayFromHere(Sooloos.Broker.Api.TransportTrack)"));

    // A recording by its first track: the Performance's export flag and its typed export call.
    const Json &rm = jget(props(8), "trackMenu");
    CHECK_EQ(jstr(rm, "performanceOid"), std::string("9703"));
    CHECK_EQ(jstr(rm, "title"), std::string("Suite in D"));
    CHECK(contains(jget(state(9), "calls").dump(), "Library::GetTrackExportInfoForPerformances("));
    CHECK_EQ(jstr(jget(props(9), "exportInfo"), "title"), std::string("Suite in D"));

    // Add to tag by kind: a composer and an artist are the same PerformerLite but different lists in EditTag. The
    // EditExplicitTagParameters member (struct-schemas.json order): AddPerformers is 11 (0b), AddComposers 14 (0e); then the
    // one-element list holding 9701 (cb65).
    const std::string composerEdit = jget(state(10), "calls").dump(), artistEdit = jget(state(11), "calls").dump();
    CHECK(contains(composerEdit, "Library::EditTag("));
    CHECK(contains(artistEdit, "Library::EditTag("));
    CHECK(contains(composerEdit, "0e0301cb65"));
    CHECK(contains(artistEdit, "0b0301cb65"));
    CHECK(!contains(jget(state(12), "calls").dump(), "Library::GetAllTagLites("));

    // Tags: list rows carry their Tag object; a tag found by its TagId key; Add to tag on a tag fills AddTags (23, 0x17)
    // with it (5510: ab06), never with the tag itself; a key that matches nothing deletes nothing.
    bool rowOid = false;
    for (const Json &row : jget(jget(jget(state(13), "models"), "list:tags"), "rows"))
        if (jstr(row, "key") == tagKey(0x51))
            rowOid = jstr(row, "oid") == "5511";
    CHECK(rowOid);
    CHECK_EQ(jstr(jget(props(14), "trackMenu"), "oid"), std::string("5511"));
    CHECK(contains(labels(jget(jget(props(14), "trackMenu"), "menu")), "Delete tag"));
    CHECK(contains(jget(state(15), "calls").dump(), "170301ab06"));
    CHECK(!contains(jget(state(16), "calls").dump(), "Library::EditTag("));
    CHECK(!contains(jget(state(17), "calls").dump(), "Library::DeleteTag("));

    // Genres: the open genre carries its object; a genre found by name; Add to tag fills AddGenres (17, 0x11) with 5530 (ab1a).
    CHECK_EQ(jstr(jget(props(18), "genre"), "oid"), std::string("5530"));
    CHECK_EQ(jstr(jget(props(19), "trackMenu"), "oid"), std::string("5530"));
    CHECK(contains(jget(state(20), "calls").dump(), "110301ab1a"));
}

// ---- loomd2 only: Roon's selection bar (docs "Selection bar") ----------------------------------------------------------------
//
// Two library albums (9801, 9802: AlbumId 7801, 7802), two tracks, two artists with Roon's merge counts, two deletable
// playlists and two tags, pushed again right before each step that names them (nothing holds them, so the session's sweep
// would take them otherwise). The fake Core answers GetPerformerLites with the two artists and the album query's
// SelectAll / GetSelected / SelectNone with the two albums; everything else it doesn't know comes back NotFound, which is
// enough here: what is checked is the menus, the bar, the merge dialog and the exact Core calls loomd2 makes.

TEST_CASE(loomd2SelectionBar)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto objects = [api](FakeCore &core) {
        Bytes f;
        f += core.pushObject(9801, api + "SelAlbumLite", {{"AlbumId", Value(uint64_t(7801))}, {"Title", "Harbor Lights"}, {"Source", 1},
                                                           {"ContentSource", 1}});
        f += core.pushObject(9802, api + "SelAlbumLite", {{"AlbumId", Value(uint64_t(7802))}, {"Title", "Slow Tide"}, {"Source", 1},
                                                           {"ContentSource", 1}});
        f += core.pushObject(9811, api + "SelTrackLite", {{"TrackId", Value(uint64_t(8811))}, {"Title", "One"}, {"Source", 1}});
        f += core.pushObject(9812, api + "SelTrackLite", {{"TrackId", Value(uint64_t(8812))}, {"Title", "Two"}, {"Source", 1}});
        f += core.pushObject(9821, api + "SelPerformerLite", {{"PerformerId", Value(uint64_t(81))}, {"Name", "Ines Varga"}, {"Source", 1},
                                                               {"MainPerformerAlbumCountIncludingHidden", 3}, {"MainPerformerAlbumCount", 2},
                                                               {"WorkCount", 1}});
        f += core.pushObject(9822, api + "SelPerformerLite", {{"PerformerId", Value(uint64_t(82))}, {"Name", "Orla Penn"}, {"Source", 1},
                                                               {"MainPerformerAlbumCountIncludingHidden", 1}, {"MainPerformerAlbumCount", 1}});
        f += core.pushObject(9831, api + "SelPlaylist", {{"Name", "Slow Mornings"}, {"IsDeletable", true}});
        f += core.pushObject(9832, api + "SelPlaylist", {{"Name", "Evening Walk"}, {"IsDeletable", true}});
        f += core.pushObject(9841, api + "SelTag", {{"Name", "Late Night"}, {"IsDeletable", true}});
        f += core.pushObject(9842, api + "SelTag", {{"Name", "Rainy Day"}, {"IsDeletable", true}});
        return f;
    };
    auto refList = [](const std::vector<uint64_t> &oids) {
        BinaryWriter body;
        body.flexInt(int64_t(oids.size()));
        for (uint64_t o : oids)
            body.flexLong(o);
        return BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
    };
    auto extend = [api, objects, refList](FakeCore &core) {
        core.simpleType(api + "SelAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"Source", PT::Int}, {"ContentSource", PT::Int}});
        core.simpleType(api + "SelTrackLite", {{"TrackId", PT::Long}, {"Title", PT::String}, {"Source", PT::Int}});
        core.simpleType(api + "SelPerformerLite", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"Source", PT::Int},
                                                     {"MainPerformerAlbumCountIncludingHidden", PT::Int}, {"MainPerformerAlbumCount", PT::Int},
                                                     {"WorkCount", PT::Int}});
        core.simpleType(api + "SelPlaylist", {{"Name", PT::String}, {"IsDeletable", PT::Bool}});
        core.simpleType(api + "SelTag", {{"Name", PT::String}, {"IsDeletable", PT::Bool}});
        core.on("Library::GetPerformerLites(", [&core, objects, refList](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = objects(core);
            r.payload = refList({9821, 9822});
            r.after = FakeCore::flush();
            return r;
        });
        // The multi editor's read: two inline TrackEditInfo, the same MediaNumber (1), different IsUserHidden.
        auto reqInt = std::make_shared<InlineType>(), optBool = std::make_shared<InlineType>(), info = std::make_shared<InlineType>();
        reqInt->members = {{"Value", PT::Int}};
        reqInt->id = core.simpleType(api + "EditRequiredValInfo<int>", reqInt->members);
        optBool->members = {{"Value", PT::NullableBool}};
        optBool->id = core.simpleType(api + "EditOptionalValInfo<bool>", optBool->members);
        info->members = {{"Track", PT::Object}, {"MediaNumber", PT::Object}, {"IsUserHidden", PT::Object}};
        info->id = core.simpleType(api + "TrackEditInfo", info->members);
        core.on("Library::GetTrackEditInfo(System.Collections.Generic.IEnumerable", [&core, objects, reqInt, optBool, info](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = objects(core);
            BinaryWriter body;
            body.flexInt(2);
            for (const auto &[track, hidden] : std::vector<std::pair<uint64_t, bool>>{{9811, false}, {9812, true}})
                body.raw(inlineValue(*info, {{"Track", ObjRef{track}}, {"MediaNumber", Value(inlineValue(*reqInt, {{"Value", 1}}))},
                                             {"IsUserHidden", Value(inlineValue(*optBool, {{"Value", hidden}}))}}));
            r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
            r.after = FakeCore::flush();
            return r;
        });
        core.on("VirtualAlbumLiteQuery::SelectAll(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.on("VirtualAlbumLiteQuery::SelectNone(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        // Links by value, as a real Core answers; Library::GetAlbumLites has the objects.
        auto albumLink = std::make_shared<InlineType>();
        albumLink->members = {{"AlbumId", PT::Long}, {"Broker", PT::Object}};
        albumLink->id = core.simpleType(api + "AlbumLink", albumLink->members);
        core.on("VirtualAlbumLiteQuery::GetSelected(", [albumLink](const FakeCore::Call &) {
            BinaryWriter body;
            body.flexInt(2);
            for (const int64_t id : {101, 102})
                body.raw(inlineValue(*albumLink, {{"AlbumId", Value(id)}, {"Broker", ObjRef{0}}}));
            FakeCore::Reply r;
            r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
            return r;
        });
        core.on("Library::GetAlbumLites(System.Collections.Generic.IEnumerable", [&core, objects, refList](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = objects(core);
            r.payload = refList({9801, 9802});
            r.after = FakeCore::flush();
            return r;
        });
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto push = [objects](const std::string &label) {
        return Step{label, nullptr, [objects](FakeCore &core, const View &) { core.send(objects(core) + FakeCore::flush()); }};
    };
    const Json albums = Json::array({"9801", "9802"}), tracks = Json::array({"9811", "9812"}), artists = Json::array({"9821", "9822"});
    const std::vector<Step> steps = {
        {"connected", nullptr},
        push("objects"),                                                                                                       // 1
        {"album menu", callArgs("itemMenu", Json{{"kind", "album"}, {"oids", albums}, {"hint", Json{{"context", "grid"}, {"req", "7"}}}})},   // 2
        push("objects again"),                                                                                                 // 3
        {"ban", callArgs("itemAction", Json{{"kind", "album"}, {"oids", albums}, {"action", "ban"}})},                         // 4
        push("objects 3"),                                                                                                     // 5
        {"play albums", callArgs("playSelection", Json{{"kind", "album"}, {"oids", albums}, {"how", "next"}})},               // 6
        push("objects 4"),                                                                                                     // 7
        {"play artists", callArgs("playSelection", Json{{"kind", "artist"}, {"oids", artists}, {"how", "now"}})},             // 8
        push("objects 5"),                                                                                                     // 9
        {"delete preview", callArgs("previewDelete", Json{{"kind", "album"}, {"oids", albums}})},                              // 10
        push("objects 6"),                                                                                                     // 11
        {"merge load", callArgs("mergeLoad", Json{{"kind", "artist"}, {"oids", artists}})},                                    // 12
        {"merge", callArgs("mergeCommit", Json{{"primary", "9821"}})},                                                         // 13
        push("objects 7"),                                                                                                     // 14
        {"artists bar", callArgs("selectionBar", Json{{"surface", "artists"}, {"kind", "artist"}, {"oids", artists}})},       // 15
        push("objects 8"),                                                                                                     // 16
        {"playlists bar", callArgs("selectionBar", Json{{"surface", "playlists"}, {"kind", "playlist"},
                                                         {"oids", Json::array({"9831", "9832"})}})},                           // 17
        push("objects 9"),                                                                                                     // 18
        {"track editor", callArgs("editLoad", Json{{"kind", "track"}, {"oids", tracks}})},                                     // 19
        {"track editor save", callArgs("editSave", Json{{"kind", "track"}, {"oids", tracks},
                                                         {"fields", Json{{"hidden", true}, {"mediaNumber", 1}}},
                                                         {"importDate", "creation"}})},                                         // 20
        {"select all menu", callArgs("itemMenu", Json{{"kind", "album"}, {"page", "albums"}, {"all", true},
                                                      {"hint", Json{{"context", "grid"}}}})},                                  // 21
        push("objects 10"),                                                                                                    // 22
        {"delete tags", callArgs("deleteTags", Json{{"oids", Json::array({"9841", "9842"})}})},                                // 23
        push("objects 11"),                                                                                                    // 24
        {"track menu", callArgs("itemMenu", Json{{"kind", "track"}, {"oids", tracks}, {"hint", Json{{"context", "albumTrack"}}}})}, // 25
        {"partial", callArgs("itemAction", Json{{"kind", "album"}, {"oids", Json::array({"9801", "99999"})}, {"action", "ban"}})}, // 26
        // Settings > Play actions (docs "Play actions"): the user's list is what every play menu shows.
        {"albums actions", callArgs("setSetting", Json{{"key", "playActions"},
                                                       {"value", Json::array({Json{{"id", "albums"}, {"items", Json::array({"shuffle", "now", "radio", "nowFromHere"})}}})}})}, // 27
        {"album menu customized", callArgs("itemMenu", Json{{"kind", "album"}, {"oids", albums}, {"hint", Json{{"context", "grid"}}}})}, // 28
        {"one album menu", callArgs("itemMenu", Json{{"kind", "album"}, {"oid", "9801"}, {"hint", Json{{"context", "grid"}}}})},   // 29
        {"album track menu", callArgs("itemMenu", Json{{"kind", "track"}, {"oid", "9811"}, {"hint", Json{{"context", "albumTrack"}}}})}, // 30
        {"albums reset", callArgs("setSetting", Json{{"key", "playActions"}, {"value", Json{{"id", "albums"}, {"items", nullptr}}}})}, // 31
        {"bad category", callArgs("setSetting", Json{{"key", "playActions"}, {"value", Json::array({Json{{"id", "uncounted"}, {"items", Json::array()}}})}})}, // 32
        {"no action", callArgs("playSelection", Json{{"kind", "album"}, {"oids", albums}, {"how", "start_radio"}})},             // 33
        {"empty actions", callArgs("setSetting", Json{{"key", "playActions"}, {"value", Json::array({Json{{"id", "albums"}, {"items", Json::array({"radio"})}}})}})}, // 34
        {"albums bar empty", callArgs("selectionBar", Json{{"surface", "albums"}, {"kind", "album"}, {"oids", albums}})},      // 35
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };
    auto labels = [](const Json &list) {
        std::vector<std::string> out;
        for (const Json &e : list)
            out.push_back(jstr(e, "label"));
        return join(out, " | ");
    };
    if (std::getenv("LOOM_DEBUG_MENUS"))
        for (size_t i = 0; i < steps.size(); ++i)
            std::fprintf(stderr, "%zu %s\n%s\n%s\n", i, steps[i].label.c_str(), jget(state(i), "calls").dump().c_str(),
                         jget(state(i), "messages").dump().c_str());

    // The ⋯ for two library albums from a grid: Roon's entries for a list (no Share / Go to folder: one item only), the header
    // counts them, Ban is plural, and the play button's menu is the Albums list without Start radio (more than one item).
    const Json &am = jget(jget(props(2), "trackMenu"), "menu");
    CHECK_EQ(labels(jget(am, "entries")), std::string("Add to tag | Export... | Edit... | Ban 2 albums"));
    CHECK_EQ(jstr(jget(am, "header"), "title"), std::string("2 albums"));
    CHECK_EQ(labels(jget(am, "play")), std::string("Play now | Add next | Queue"));
    CHECK(jbool(jget(props(2), "trackMenu"), "selection"));
    CHECK_EQ(jint(jget(props(2), "trackMenu"), "count"), 2);
    CHECK_EQ(jstr(jget(props(2), "trackMenu"), "req"), std::string("7"));   // the asker knows its answer by it

    // Ban 2 albums: one FavoriteOrBan with both (albums go ten to a call).
    CHECK(contains(calls(4), "Library::FavoriteOrBan(System.Sooid, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.AlbumBase>, "
                             "Sooloos.Broker.Api.FavoriteBanState, Base.ResultCallback)"));

    // Play: albums in one PlayAlbums (both refs, in order); artists through PlaySwim.
    CHECK(contains(calls(6), "Transport::PlayAlbums(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, "
                             "System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.AlbumBase>, bool, bool, "
                             "Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
    CHECK(contains(calls(6), "cc49cc4a"));
    CHECK(contains(calls(8), "Transport::PlaySwim("));

    // Delete preview: what Roon's delete_media sends for albums, their AlbumIds (7801, 7802), in one PreviewDelete.
    CHECK(contains(calls(10), "Library::PreviewDelete(System.Collections.Generic.IEnumerable<long>"));
    CHECK(contains(calls(10), "bc79bc7a"));

    // Merge: the dialog's texts and rows, then one EditPerformerMappings: Orla Penn (9822) -> Ines Varga (9821).
    const Json &mi = jget(props(12), "mergeInfo");
    CHECK_EQ(jstr(mi, "title"), std::string("Merge artists"));
    CHECK_EQ(jstr(mi, "prompt"), std::string("Select a primary artist"));
    REQUIRE(jget(mi, "items").is_array() && jget(mi, "items").size() == 2);
    CHECK_EQ(jstr(jget(mi, "items")[0], "name"), std::string("Ines Varga"));
    CHECK_EQ(jstr(jget(mi, "items")[0], "albums"), std::string("3 albums (including 1 hidden album)"));
    CHECK_EQ(jstr(jget(mi, "items")[0], "compositions"), std::string("1 composition"));
    CHECK_EQ(jstr(jget(mi, "items")[1], "albums"), std::string("1 album"));
    CHECK(contains(calls(12), "Library::GetPerformerLites(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.PerformerBase>"));
    CHECK(contains(calls(13), "Library::EditPerformerMappings(Sooloos.Broker.Api.PerformerMappingEdit, Base.ResultCallback)"));
    CHECK(contains(calls(13), "01cc5e02cc5d"));

    // The bar on the artists browser: count, ⋯, Merge artists; nothing else. Two artists leave no play action with the
    // default "Composers and artists" list (play_button_logic: selection_count > 1 drops Play now, more than one drops
    // Start radio), so the play button doesn't show.
    const Json &ab = jget(props(15), "selectionBar");
    CHECK_EQ(jstr(ab, "countText"), std::string("2 selected"));
    CHECK_EQ(labels(jget(ab, "play")), std::string(""));
    CHECK_EQ(jstr(jget(ab, "merge"), "label"), std::string("Merge artists"));
    CHECK(jbool(ab, "more"));
    CHECK(!ab.contains("delete") && !ab.contains("remove") && !ab.contains("edit"));

    // The bar on the playlists browser: Delete with Roon's confirmation.
    const Json &pb = jget(jget(props(17), "selectionBar"), "delete");
    CHECK_EQ(jstr(pb, "label"), std::string("Delete"));
    CHECK_EQ(jstr(pb, "confirmTitle"), std::string("Delete 2 playlists"));
    CHECK_EQ(jstr(pb, "confirmText"), std::string("Are you sure you want to delete 2 playlists?\n\nDeleting playlists cannot be undone."));
    CHECK(!jget(props(17), "selectionBar").contains("merge"));

    // The multi editor: GetTrackEditInfo for both; MediaNumber is the same (1), IsUserHidden differs ("Mixed"). The save sends
    // what changed and isn't mixed any more: IsUserHidden and the import date flag, not MediaNumber (still 1), so its
    // EditRequiredVal<int> type is never even defined; one Library::Edit for both tracks.
    CHECK(contains(calls(19), "Library::GetTrackEditInfo(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>"));
    const Json &ei = jget(props(19), "editInfo");
    CHECK(jbool(ei, "multi"));
    CHECK_EQ(jstr(ei, "mode"), std::string("multi"));
    CHECK_EQ(jint(ei, "count"), 2);
    CHECK(!jbool(ei, "failed"));
    CHECK(jbool(jget(jget(ei, "fields"), "hidden"), "mixed"));
    CHECK(!jbool(jget(jget(ei, "fields"), "mediaNumber"), "mixed"));
    CHECK_EQ(jint(jget(jget(ei, "fields"), "mediaNumber"), "value"), 1);
    const std::string save = calls(20);
    CHECK(contains(save, "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(!contains(jget(state(20), "types").dump(), "EditRequiredVal<int>"));
    CHECK(contains(jget(state(20), "types").dump(), "EditOptionalVal<bool>"));
    CHECK(contains(save, "1401"));   // TrackEdit member 20, SetImportDateToFileCreationTime = true

    // Select all on My Albums: SelectAll, GetSelected, SelectNone on the album query, then the ⋯ for the two albums.
    const std::string sa = calls(21);
    CHECK(contains(sa, "VirtualAlbumLiteQuery::SelectAll(Base.ResultCallback)"));
    CHECK(contains(sa, "VirtualAlbumLiteQuery::GetSelected(Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.AlbumBase>>)"));
    CHECK(contains(sa, "VirtualAlbumLiteQuery::SelectNone(Base.ResultCallback)"));
    CHECK(sa.find("::SelectAll(") < sa.find("::GetSelected(") && sa.find("::GetSelected(") < sa.find("::SelectNone("));
    CHECK(contains(sa, "Library::GetAlbumLites("));
    CHECK_EQ(jint(jget(props(21), "trackMenu"), "count"), 2);

    // Delete tags: one Library::DeleteTags with both.
    CHECK(contains(calls(23), "Library::DeleteTags(System.Collections.Generic.IList<Sooloos.Broker.Api.TagBase>, Base.ResultCallback)"));

    // Album page track rows, two of them: Roon's list form; the play menu is Play now / Add next / Queue.
    const Json &tm = jget(jget(props(25), "trackMenu"), "menu");
    CHECK_EQ(labels(jget(tm, "entries")), std::string("Add to tag | View file info... | Export... | Edit... | Ban 2 tracks"));
    CHECK_EQ(labels(jget(tm, "play")), std::string("Play now | Add next | Queue"));
    CHECK_EQ(jstr(jget(tm, "header"), "title"), std::string("2 tracks"));

    // A selection with an item that isn't there any more is refused whole, never acted on in part.
    CHECK(!contains(calls(26), "FavoriteOrBan"));
    CHECK(contains(jget(state(26), "messages").dump(), "Some of the selected items aren't loaded any more"));

    // Play actions: the saved list, in the user's order, minus what Roon removes (Start radio for two albums), and what a
    // category doesn't allow dropped on save (Play from here isn't an Albums action).
    auto category = [&](size_t i, const std::string &id) {
        for (const Json &c : jget(jget(props(i), "playActions"), "categories"))
            if (jstr(c, "id") == id)
                return c;
        return Json();
    };
    CHECK_EQ(jget(category(26, "albums"), "items").dump(), std::string(R"(["now","next","queue","radio"])"));
    CHECK(!jbool(category(26, "albums"), "customized"));
    CHECK_EQ(jget(category(27, "albums"), "items").dump(), std::string(R"(["shuffle","now","radio"])"));
    CHECK(jbool(category(27, "albums"), "customized"));
    CHECK_EQ(labels(jget(jget(jget(props(28), "trackMenu"), "menu"), "play")), std::string("Shuffle | Play now"));
    CHECK_EQ(labels(jget(jget(jget(props(29), "trackMenu"), "menu"), "play")), std::string("Shuffle | Play now | Start radio"));
    // An album page row: "Tracks in albums", Play from here first.
    CHECK_EQ(labels(jget(jget(jget(props(30), "trackMenu"), "menu"), "play")),
             std::string("Play from here | Play now | Add next | Queue | Start radio"));
    CHECK_EQ(jget(category(31, "albums"), "items").dump(), std::string(R"(["now","next","queue","radio"])"));
    CHECK_EQ(jget(category(32, "albums"), "items").dump(), std::string(R"(["now","next","queue","radio"])"));   // refused whole
    CHECK(contains(jget(state(33), "messages").dump(), "No Play actions available - Please visit Settings to customize Play actions"));
    CHECK(jget(state(33), "calls").empty());
    // Only Start radio for Albums: two albums leave nothing, the bar has no play button.
    CHECK(jget(jget(props(35), "selectionBar"), "play").empty());
}

// Zones and outputs through Roon's Transport, the queue drag and Roon Radio's next pick (docs "Zones and outputs", "Roon
// Radio and the queue"): each call reaches the Core with Roon's signature, and grouping / transfer too.
TEST_CASE(loomd2TransportCalls)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"skip", callArgs("skip", Json::object())},                                                                // 1
        {"undo", callArgs("undo", Json::object())},                                                                // 2
        {"rename output", callArgs("outputRename", Json{{"output", "0110203040506070809000aabbccddee17"}, {"name", "Desk"}})},                  // 3
        {"standby", callArgs("standby", Json{{"output", "0110203040506070809000aabbccddee17"}})},                                               // 4
        {"transfer", callArgs("transfer", Json{{"to", kZoneIdHex}})},                                              // 5
        {"ungroup", callArgs("ungroup", Json::object())},                                                          // 6
        {"leveling target", callArgs("zoneSetting", Json{{"key", "levelingTarget"}, {"value", -18}})},             // 7
        {"leveling default", callArgs("zoneSetting", Json{{"key", "levelingDefault"}, {"value", -3}})},            // 8
        {"queue drag", callArgs("queueMoveItems", Json{{"ids", Json::array({"2611"})}, {"where", "before"}, {"relativeTo", "2610"}})}, // 9
        {"radio card", callArgs("radioRecommendation", Json{{"on", true}})},                                       // 10
        {"radio add", callArgs("radioAddToQueue", Json{{"id", "2611"}})},                                          // 11
        {"radio another", callArgs("radioPickAnother", Json{{"id", "2611"}})},                                     // 12
        {"radio popups", callArgs("setSetting", Json{{"key", "radioPopups"}, {"value", Json{{"count", 3}, {"hideRadioPopup", true}}}})}, // 13
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };
    CHECK(contains(calls(1), "Zone::Skip()"));
    CHECK(contains(calls(2), "Zone::Undo()"));
    CHECK(contains(calls(3), "Endpoint::SetName(string)"));
    CHECK(contains(calls(4), "Endpoint::ToggleStandby()"));
    CHECK(contains(calls(5), "Transport::Transfer(Sooloos.Broker.Api.Zone, Sooloos.Broker.Api.Zone, Base.ResultCallback)"));
    CHECK(!jget(jget(state(5), "props"), "zoneOp").empty());
    CHECK(contains(calls(6), "Transport::UnlinkEndpoints("));
    CHECK(contains(calls(7), "Zone::SetVolumeLevelingTargetLevel(double)"));
    CHECK(contains(calls(8), "Zone::SetVolumeLevelingDefaultAdjustment(double)"));
    CHECK(contains(calls(9), "Queue::MoveItems("));
    CHECK(contains(calls(10), "Swim::UpcomingItemsQuery("));
    CHECK(jget(jget(state(10), "props"), "radioRecommendation").is_object());
    CHECK(contains(calls(11), "Swim::AddToQueue("));
    CHECK(contains(calls(12), "Swim::PickAnother("));
    const Json &popups = jget(jget(state(13), "props"), "radioPopups");
    CHECK_EQ(jint(popups, "count"), 3);
    CHECK(jbool(popups, "hideRadioPopup"));
}

// The zones list, the playback clock and the plain transport commands, all from Transport.Zones.
TEST_CASE(loomd2Zones)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string out = "0110203040506070809000aabbccddee17", out2 = "0110203040506070809000aabbccddee18";
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto seen = std::make_shared<std::map<std::string, View>>();   // the view at the end of a step
    // An UPDATEOBJ carries the whole object: the scenario's Zone / Endpoint with some fields changed, which stay changed.
    auto now = std::make_shared<std::map<uint64_t, loom::fake::SceneFields>>();
    (*now)[20] = fieldsWith("Zone", {{"ZoneId", Value(fromHex(kZoneIdHex))}, {"DisplayName", "Living Room"}, {"Endpoints", ObjRef{21}}});
    (*now)[25] = {{"Name", "Balcony"}, {"IsAvailable", true}, {"Zone", ObjRef{20}}, {"EndpointId", Value(fromHex(out2))}, {"VolumeControlType", 5}};
    auto update = [api, now](FakeCore &core, uint64_t oid, const loom::fake::SceneFields &change) {
        loom::fake::SceneFields &f = (*now)[oid];
        for (const auto &c : change) {
            std::erase_if(f, [&](const auto &x) { return x.first == c.first; });
            f.push_back(c);
        }
        return core.updateObject(oid, api + (oid == 20 ? "Zone" : "Endpoint"), f);
    };
    auto zone = [update](loom::fake::SceneFields fields) {
        return [update, fields](FakeCore &core, const View &) { core.send(update(core, 20, fields) + FakeCore::flush()); };
    };
    auto keep = [seen](const std::string &name) {
        return Step{"keep " + name, nullptr, [seen, name](FakeCore &, const View &v) { (*seen)[name] = v; }};
    };
    auto extend = [api](FakeCore &core) {
        core.simpleType(api + "ZChannelLite", {{"Name", PT::String}});
        core.simpleType(api + "ZChannelNowPlaying", {{"TrackTitle", PT::String}, {"MainPerformerName", PT::String}, {"LengthSeconds", PT::Int}});
        core.simpleType(api + "ZChannelMedia", {{"Channel", PT::Object}, {"NowPlaying", PT::Object}});
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"playpause", callArgs("playpause", Json::object())},                                  // 1
        {"next", callArgs("next", Json{{"zone", kZoneIdHex}})},                                // 2
        {"previous", callArgs("previous", Json::object())},                                    // 3
        {"stop", callArgs("stop", Json::object())},                                            // 4
        {"seek", callArgs("seek", Json{{"seconds", 94.6}})},                                   // 5
        {"loop", callArgs("loop", Json{{"mode", "loop_one"}})},                                // 6
        {"shuffle", callArgs("shuffle", Json{{"on", true}})},                                  // 7
        {"volume", callArgs("volume", Json{{"output", out}, {"value", 41}})},                  // 8
        {"mute", callArgs("mute", Json{{"output", out}})},                                     // 9
        {"radio off", callArgs("radio", Json{{"on", false}})},                                 // 10
        {"another zone", callArgs("next", Json{{"zone", "0110203040506070809000aabbccddee99"}})},   // 11: not there, nothing sent
        {"play", nullptr, zone({{"State", 0}, {"SeekPosition", 30}})},                         // 12
        keep("play"),
        {"tick", nullptr, zone({{"SeekPosition", 31}})},                                       // 14
        keep("tick"),
        {"same second", nullptr, zone({{"Shuffle", true}})},                                   // 16
        keep("same second"),
        {"second output", nullptr, [api, now, update](FakeCore &core, const View &) {          // 18
             core.send(core.pushObject(25, api + "Endpoint", (*now)[25])
                       + core.pushList(26, api + "DataList<" + api + "Endpoint>", {22, 25})
                       + update(core, 20, {{"Endpoints", ObjRef{26}}}) + FakeCore::flush());
         }},
        keep("second output"),
        {"output gone", nullptr, [update](FakeCore &core, const View &) {                      // 20
             core.send(update(core, 25, {{"IsAvailable", false}}) + FakeCore::flush());
         }},
        keep("output gone"),
        {"live radio", nullptr, [api, update](FakeCore &core, const View &) {                  // 22
             core.send(core.pushObject(27, api + "ZChannelLite", {{"Name", "Harbor FM"}})
                       + core.pushObject(28, api + "ZChannelNowPlaying", {{"TrackTitle", "Slow Tide"}, {"MainPerformerName", "Ana Reed"}, {"LengthSeconds", 200}})
                       + core.pushObject(29, api + "ZChannelMedia", {{"Channel", ObjRef{27}}, {"NowPlaying", ObjRef{28}}})
                       + update(core, 20, {{"Mode", 1}, {"Channel", ObjRef{29}}, {"NowPlaying", ObjRef{0}}}) + FakeCore::flush());
         }},
        keep("live radio"),
        {"details", callArgs("nowPlayingDetails", Json{{"on", true}})},                        // 24
        {"a track", nullptr, zone({{"Mode", 0}, {"NowPlaying", ObjRef{2620}}})},               // 25
        keep("a track"),
        // The station again. The Core goes on naming the queue's track, which isn't what plays.
        {"live radio over a queue", nullptr, zone({{"Mode", 1}})},                             // 27
        keep("live radio over a queue"),
        {"drop", Json{{"fake", "dropBroker"}}},                                                // 29
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto calls = [&](size_t i) { return jget(jget(rec[i], "state"), "calls").dump(); };
    auto zone0 = [](const View &v) { return jat(jget(v.props, "zones"), 0); };
    CHECK(contains(calls(1), "Zone::PlayPause()"));
    CHECK(contains(calls(2), "Zone::Next()"));
    CHECK(contains(calls(3), "Zone::Previous()"));
    CHECK(contains(calls(4), "Zone::Suspend()"));
    CHECK(contains(calls(5), "Zone::Seek(int, Base.ResultCallback) " + toHex(BinaryWriter().integer(95).data())));
    CHECK(contains(calls(6), "Zone::SetLoop(Sooloos.Broker.Api.LoopMode) 02"));
    CHECK(contains(calls(7), "Zone::SetShuffle(bool) 01"));
    CHECK(contains(calls(8), "Endpoint::SetVolumeDouble(double, Base.ResultCallback) " + toHex(BinaryWriter().f64(41).data())));
    CHECK(contains(calls(9), "Endpoint::SetMute(bool) 01"));
    CHECK(contains(calls(10), "Zone::SetAutoSwim(bool) 00"));
    CHECK(jget(jget(rec[11], "state"), "calls").empty());

    // Playing: the list says so and the clock runs from the Zone's position.
    const View &play = (*seen)["play"];
    CHECK_EQ(jstr(zone0(play), "state"), std::string("playing"));
    // (`keep` runs in the next step, whose counters start empty: the events are read off the recorded steps below.)
    CHECK(jbool(zone0((*seen)["same second"]), "shuffle"));
    auto step = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    REQUIRE(jget(step(12), "positions").size() == 1);
    CHECK_EQ(jdouble(jat(jget(step(12), "positions"), 0), "sec"), 30.0);
    CHECK(jbool(jat(jget(step(12), "positions"), 0), "playing"));
    CHECK(!jbool(jat(jget(step(12), "positions"), 0), "exact"));
    // A second later: an exact tick for the clock and no zones list.
    REQUIRE(jget(step(14), "positions").size() == 1);
    CHECK_EQ(jdouble(jat(jget(step(14), "positions"), 0), "sec"), 31.0);
    CHECK(jbool(jat(jget(step(14), "positions"), 0), "exact"));
    CHECK_EQ(jint(step(14), "zoneEvents"), 0);
    // Something else of the Zone within that second: the list goes out, the running clock stays.
    CHECK_EQ(jint(step(16), "zoneEvents"), 1);
    CHECK(jget(step(16), "positions").empty());

    const Json two = zone0((*seen)["second output"]);
    CHECK_EQ(jstr(two, "name"), std::string("Living Room + 1"));
    REQUIRE(jget(two, "outputs").size() == 2);
    const Json &steps5 = jget(two, "outputs")[1];
    CHECK_EQ(jstr(steps5, "id"), out2);
    CHECK_EQ(jstr(steps5, "volumeType"), std::string("incremental"));
    CHECK(!jbool(steps5, "hasVolume"));
    const Json one = zone0((*seen)["output gone"]);
    CHECK_EQ(jstr(one, "name"), std::string("Living Room"));
    CHECK_EQ(jget(one, "outputs").size(), size_t(1));

    const Json radio = jget(zone0((*seen)["live radio"]), "nowPlaying");
    CHECK_EQ(jstr(radio, "title"), std::string("Harbor FM"));
    CHECK_EQ(jstr(radio, "artist"), std::string("Slow Tide"));
    CHECK_EQ(jstr(radio, "album"), std::string("Ana Reed"));
    CHECK_EQ(jint(radio, "length"), 200);
    const View &track = (*seen)["a track"], &over = (*seen)["live radio over a queue"];
    CHECK_EQ(jstr(jget(track.props, "nowPlayingInfo"), "oid"), std::string("2623"));
    CHECK(!jstr(jget(track.props, "nowPlayingFile"), "trackKey").empty());
    CHECK_EQ(jstr(jget(zone0(over), "nowPlaying"), "title"), std::string("Harbor FM"));
    CHECK(jget(over.props, "nowPlayingInfo").empty());
    CHECK(jget(over.props, "nowPlayingFile").empty());
    CHECK(jget(over.props, "nowPlayingArtist").empty());

    // The link drops and comes back: so do the zones, and the selected one is the same.
    const Json &back = jget(step(29), "props");
    CHECK_EQ(jget(back, "zones").size(), size_t(1));
    CHECK_EQ(jstr(back, "currentZoneId"), kZoneIdHex);
}

// ---- loomd2 only: Device Setup, Settings > Audio actions and the Settings rows that need the Core ---------------------
//
// The scenario's USB DAC (RaatServerAudioDevice 2304, endpoint 22) gets its Device ref; the fake Core answers the plain
// BeginSetup with an AudioDeviceSetup. The other steps check the wire calls (the fake Core answers them NotFound).

TEST_CASE(loomd2DeviceSetupAndSettings)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto extend = [api](FakeCore &core) {
        core.simpleType(api + "AudioDeviceSetup",
                        {{"Device", PT::Object}, {"HasUnsavedChanges", PT::Bool}, {"SupportsIsPrivate", PT::Bool}, {"IsPrivate", PT::Bool},
                         {"SupportsExclusiveMode", PT::Bool}, {"AlwaysExclusiveMode", PT::Bool}, {"ExclusiveMode", PT::Bool},
                         {"SupportsResyncDelay", PT::Bool}, {"ResyncDelay", PT::Double}, {"Squeezebox_SupportsBrightness", PT::Bool},
                         {"Squeezebox_Brightness", PT::Int}, {"RAAT_SupportsIntegerMode", PT::Bool}, {"RAAT_IntegerMode", PT::Bool},
                         {"RAAT_SupportsSyncAdjustment", PT::Bool}, {"RAAT_SyncAdjustment", PT::NullableDouble},
                         {"SupportsMQACapabilities", PT::Bool}, {"MQACapabilities", PT::String}, {"SupportsVolumeLimits", PT::Bool},
                         {"VolumeHardLimitMin", PT::Double}, {"VolumeHardLimitMax", PT::Double}, {"VolumeSoftLimit", PT::Double}});
        core.on("RaatServerAudioDevice::BeginSetup(", [&core, api](const FakeCore::Call &c) {
            FakeCore::Reply r;
            r.before += core.pushObject(9600, api + "AudioDeviceSetup",
                                        {{"Device", ObjRef{c.oid}}, {"HasUnsavedChanges", false}, {"SupportsIsPrivate", true}, {"IsPrivate", false},
                                         {"SupportsExclusiveMode", true}, {"ExclusiveMode", true}, {"SupportsResyncDelay", true},
                                         {"ResyncDelay", 0.5}, {"Squeezebox_SupportsBrightness", true}, {"Squeezebox_Brightness", -1},
                                         {"RAAT_SupportsIntegerMode", true}, {"RAAT_IntegerMode", false}, {"RAAT_SupportsSyncAdjustment", true},
                                         {"SupportsMQACapabilities", false}, {"SupportsVolumeLimits", true}, {"VolumeHardLimitMin", -60.0},
                                         {"VolumeHardLimitMax", 0.0}, {"VolumeSoftLimit", -10.0}});
            r.payload = BinaryWriter().flexLong(9600).data();
            r.after = FakeCore::flush();
            return r;
        });
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"endpoint device", nullptr, [api](FakeCore &core, const View &) {
             core.send(core.updateObject(22, api + "Endpoint", {{"Name", "DAC"}, {"IsAvailable", true}, {"Zone", ObjRef{20}}, {"Device", ObjRef{2304}},
                                                                {"MinVolumeDouble", -80.0}, {"MaxVolumeDouble", 0.0}})
                       + FakeCore::flush());
         }},
        {"device setup", callArgs("zoneSetupBeginDevice", Json{{"oid", "2304"}})},
        {"set field", callArgs("zoneSetupSet", Json{{"field", "raatIntegerMode"}, {"value", true}})},
        {"wrong kind", callArgs("zoneSetupSet", Json{{"field", "raatIntegerMode"}, {"value", "yes"}})},
        {"load defaults", callArgs("zoneSetupRestoreDefaults", Json::object())},
        {"limits reset", callArgs("zoneSetupVolumeLimitsReset", Json::object())},
        {"scan", callArgs("audioDeviceRefresh", Json{{"server", "2301"}})},
        {"retry", callArgs("retryAudioDevice", Json{{"oid", "2304"}})},
        {"streaming pref", callArgs("corePreferredStreamingService", Json{{"value", "Qobuz"}})},
        {"badge pref", callArgs("setSetting", Json{{"key", "prefs.albumVersion"}, {"value", true}})},
        {"arc port", callArgs("arcSetPort", Json{{"port", 55000}})},
        {"scrobble radio", callArgs("profileScrobbleRadio", Json{{"service", "lastfm"}, {"on", true}})},
        {"cancel", callArgs("zoneSetupCancel", Json::object())},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };

    // Settings > Audio rows: Roon's status line, the section, the menu's flags.
    const Json &groups = jget(jget(state(0), "props"), "audioDevices");
    REQUIRE(groups.is_array() && !groups.empty());
    const Json &usb = jget(jat(groups, 0), "devices")[0];
    CHECK_EQ(jstr(usb, "statusText"), std::string("Enabled"));
    CHECK_EQ(jstr(usb, "listSection"), std::string("raatServer"));
    CHECK(jbool(usb, "supportsDeviceSetup") && !jbool(usb, "canRetry"));
    CHECK_EQ(jstr(jat(groups, 0), "oid"), std::string("2301"));

    // The plain BeginSetup on the device, then every supported field in Roon's order with its texts.
    CHECK(contains(calls(2), "RaatServerAudioDevice::BeginSetup(Base.ResultCallback<Sooloos.Broker.Api.AudioDeviceSetup>)"));
    const Json &setup = jget(jget(jget(state(2), "props"), "zoneSetup"), "setup");
    CHECK(jbool(setup, "active"));
    CHECK_EQ(jstr(setup, "kind"), std::string("device"));
    const Json &fields = jget(jget(setup, "device"), "fields");
    std::vector<std::string> keys;
    for (const Json &f : fields)
        keys.push_back(jstr(f, "key"));
    CHECK_EQ(join(keys, " "), std::string("isPrivate exclusiveMode resyncDelay squeezeboxBrightness raatSyncAdjustment raatIntegerMode"));
    CHECK_EQ(jstr(fields[0], "label"), std::string("Private zone"));
    CHECK_EQ(jstr(fields[2], "label"), std::string("Resync Delay"));
    CHECK_EQ(jget(fields[2], "options").size(), size_t(15));
    CHECK_EQ(jstr(jget(fields[2], "options")[3], "label"), std::string("500ms"));
    CHECK_EQ(jstr(jget(fields[3], "options")[0], "label"), std::string("Blank"));
    CHECK_EQ(jint(fields[3], "value"), -1);
    CHECK(jget(fields[4], "value").is_null() && jstr(fields[4], "placeholder") == "0.00");
    CHECK(jbool(fields[5], "advanced") && !jbool(fields[0], "advanced"));
    CHECK(jbool(jget(setup, "volumeLimits"), "canReset"));

    // The setters as they go out, a wrong kind refused without a call.
    CHECK(contains(calls(3), "AudioDeviceSetup::RAAT_SetIntegerMode(bool, Base.ResultCallback)"));
    CHECK_MSG(contains(jget(state(3), "messages").dump(), "Roon couldn't change the device setting (NotFound)."), jget(state(3), "messages").dump());
    CHECK(!contains(calls(4), "AudioDeviceSetup::"));
    CHECK(contains(calls(5), "AudioDeviceSetup::RestoreDefaults(Base.ResultCallback)"));
    CHECK(contains(calls(6), "AudioDeviceSetup::SetVolumeLimits(double?, double?, double?, Base.ResultCallback)"));
    CHECK(contains(calls(7), "RaatServer::Refresh(Base.ResultCallback)"));
    CHECK(contains(calls(8), "RaatServerAudioDevice::Retry(Base.ResultCallback)"));
    CHECK(contains(calls(9), "Library::SetPreferredStreamingService(string, Base.ResultCallback)"));
    CHECK(jbool(jget(jget(state(10), "props"), "prefs"), "albumVersion"));
    CHECK(jget(state(10), "calls").empty());
    CHECK(contains(calls(11), "Mobile::SetCurrentPort(int?, Base.ResultCallback)"));
    CHECK(contains(calls(12), "Profile::SetScrobbleRadioTracksLastFm(bool, Base.ResultCallback)"));
    CHECK(contains(calls(13), "AudioDeviceSetup::Abort(Base.ResultCallback)"));
}
#include "tst_live2_editors.inc"
#include "tst_live2_h.inc"
#include "tst_live2_G.inc"
#include "tst_live2_I.inc"

// ---- loomd2 only: backend batches 7, 11, 13 (docs "Streaming catalogs and Live Radio pages", "Shell services",
// "Export and share") ------------------------------------------------------------------------------------------------
//
// The fake Core gets what these need: a ClientData with its DataDictionary (Roon's bookmarks), a LoadStatus that is
// upgrading the database, a NetworkStatus without internet, a Sharing service that translates a share link, nugs years and
// artists of a year, and a Soundiiz dump. Shapes follow TypeDirectory.cs (2.75).

namespace {

struct BatchTypes {
    int dictionary = 0;
    InlineType translate, partialArtists, nugsArtist, decade, dump;
};

void extendForBatches(FakeCore &core, const std::shared_ptr<BatchTypes> &t)
{
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    t->dictionary = core.simpleType(api + "DataDictionary<string, string>", {});
    core.simpleType(api + "ClientData", {{"Data", PT::Object}});
    core.simpleType(api + "LoadStatus", {{"IsStartup", PT::Bool}, {"IsTransportLoading", PT::Bool}, {"IsLibraryLoading", PT::Bool},
                                         {"IsLibraryCleaningDatabase", PT::Bool}, {"IsLibraryUpgradingDatabase", PT::Bool},
                                         {"IsLibraryLoadFailed", PT::Bool}, {"IsLibraryLoadIncompatible", PT::Bool},
                                         {"LibraryLoadIncompatibleReason", PT::Enum}, {"IsBackupInProgress", PT::Bool},
                                         {"IsDatabaseCorrupt", PT::Bool}, {"IsDatabaseStorageUnavailable", PT::Bool}});
    core.simpleType(api + "NetworkStatus", {{"IsInternetConnected", PT::Bool}});
    core.simpleType(api + "Sharing", {{"SupportsLinkSharing", PT::Bool}});
    t->translate.members = {{"AlbumId", PT::NullableLong}, {"TrackId", PT::NullableLong}, {"ArtistId", PT::NullableLong},
                            {"ResolvePriority", PT::NullableInt}, {"ResolveStatus", PT::String}};
    t->translate.id = core.simpleType(api + "TranslateShareLinkResponse", t->translate.members);
    t->nugsArtist.members = {{"ArtistId", PT::Long}, {"NumShows", PT::Int}, {"NumAlbums", PT::Int}, {"ArtistName", PT::String},
                             {"Artist", PT::Object}};
    t->nugsArtist.id = core.simpleType(api + "NugsArtist", t->nugsArtist.members);
    t->partialArtists.members = {{"Items", PT::LengthPrefixed}, {"Offset", PT::Int}, {"TotalCount", PT::Int}};
    t->partialArtists.id = core.simpleType(api + "PartialList<" + api + "NugsArtist>", t->partialArtists.members);
    t->decade.members = {{"DecadeText", PT::String}, {"Years", PT::LengthPrefixed}};
    t->decade.id = core.simpleType(api + "NugsDecade", t->decade.members);
    t->dump.members = {{"Data", PT::ByteArray}, {"FileExtension", PT::String}};
    t->dump.id = core.simpleType(api + "DumpToExcelResult", t->dump.members);

    // ClientData 8100 -> its dictionary 8101 (empty), LoadStatus 8102, NetworkStatus 8103, Sharing 8104.
    core.initial(core.pushObject(8100, api + "ClientData", {{"Data", ObjRef{8101}}}));
    core.initial(loom::intern2::encodeRequest(loom::intern2::SrvPushObj, BinaryWriter().flexLong(8101).flexInt(t->dictionary).integer(0).data(),
                                              std::nullopt));
    core.initial(core.pushObject(8102, api + "LoadStatus", {{"IsLibraryUpgradingDatabase", true}}));
    core.initial(core.pushObject(8103, api + "NetworkStatus", {{"IsInternetConnected", false}}));
    core.initial(core.pushObject(8104, api + "Sharing", {{"SupportsLinkSharing", true}}));

    // ClientData::Put(key, value): the Core stores it and pushes the whole dictionary again.
    auto entries = std::make_shared<std::vector<std::pair<std::string, std::string>>>();
    core.on("ClientData::Put(", [t, entries](const FakeCore::Call &c) {
        BinaryReader r(c.args);
        const std::string key = r.string().value_or(std::string());
        const std::string value = r.string().value_or(std::string());
        entries->push_back({key, value});
        BinaryWriter w;
        w.flexLong(8101).flexInt(t->dictionary).integer(int64_t(entries->size()));
        for (const auto &[k, v] : *entries)
            w.string(k).string(v);
        FakeCore::Reply rep;
        rep.after = loom::intern2::encodeRequest(loom::intern2::SrvUpdateObj, w.data(), std::nullopt) + FakeCore::flush();
        return rep;
    });
    core.on("Sharing::TranslateShareLink(", [t](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.payload = inlineValue(t->translate, {{"AlbumId", Value(uint64_t(7001))}, {"ResolveStatus", "Resolved"}});
        return r;
    });
    core.on("Nugs::GetArtistsByYear(", [&core, t, api](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before += core.pushObject(8201, api + "PerformerLite", {{"PerformerId", Value(uint64_t(821))}, {"Name", "Grateful Dead"}});
        BinaryWriter items;
        items.flexInt(1).raw(inlineValue(t->nugsArtist, {{"ArtistId", Value(uint64_t(821))}, {"NumShows", 12}, {"NumAlbums", 3},
                                                         {"ArtistName", "Grateful Dead"}, {"Artist", ObjRef{8201}}}));
        const Bytes list = BinaryWriter().integer(int64_t(items.size())).raw(items.data()).data();
        r.payload = inlineValue(t->partialArtists, {{"Items", Value(list)}, {"TotalCount", 1}});
        r.after = FakeCore::flush();
        return r;
    });
    core.on("Nugs::GetAllPerformanceYears(", [t](const FakeCore::Call &) {
        BinaryWriter years;
        years.flexInt(2).integer(1977).integer(1972);
        const Bytes ys = BinaryWriter().integer(int64_t(years.size())).raw(years.data()).data();
        BinaryWriter body;
        body.flexInt(1).raw(inlineValue(t->decade, {{"DecadeText", "1970s"}, {"Years", Value(ys)}}));
        FakeCore::Reply r;
        r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
        return r;
    });
    core.on("Library::DumpTracksSoundiiz(", [t](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.payload = inlineValue(t->dump, {{"Data", Value(Bytes(std::string("Title,Artist\n")))}, {"FileExtension", ".csv"}});
        return r;
    });
}

} // namespace

TEST_CASE(loomd2Batches7_11_13)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto types = std::make_shared<BatchTypes>();
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},                                                                                              // 0
        {"bookmark", callArgs("bookmarkAdd", Json{{"name", "Jazz"}, {"type", "albumbrowser"}, {"data", Json{{"x", 1}}}})},   // 1
        {"share link", Json{{"cmd", "open"}, {"shareLink", "roon://open/album?id=abc"}}},                                      // 2
        {"years", callArgs("shelf", Json{{"service", "nugs"}, {"method", "GetAllPerformanceYears"}, {"key", "nugs/years"}})},     // 3
        {"by year", callArgs("shelf", Json{{"service", "nugs"}, {"method", "GetArtistsByYear"}, {"year", 1977}, {"key", "nugs/1977"}})},   // 4
        {"song fails", callArgs("shelf", Json{{"service", "nugs"}, {"method", "GetSongReleases"}, {"song", "Scarlet"}, {"key", "nugs/song"}})},   // 5
        {"soundiiz", callArgs("spreadsheetExport", Json{{"format", "soundiiz"}, {"kind", "track"}, {"oid", "1201"}})},         // 6
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, [types](FakeCore &core) { extendForBatches(core, types); });
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };

    // Load status and the "No internet access" alert row.
    CHECK_EQ(jstr(jget(props(0), "libraryStatus"), "state"), std::string("upgrading"));
    CHECK_EQ(jstr(jget(props(0), "libraryStatus"), "title"), std::string("The new version of Roon you installed requires a database update."));
    CHECK(!jbool(jget(props(0), "libraryStatus"), "internetConnected"));
    CHECK(contains(jget(jget(props(0), "alerts"), "items").dump(), "No internet access"));
    CHECK(jbool(jget(props(0), "bookmarks"), "supported"));

    // A bookmark goes to the Core as ClientData bookmark_<id> = {mode: id, type, name, data} and comes back as a row.
    CHECK(contains(calls(1), "Sooloos.Broker.Api.ClientData::Put(string, string)"));
    const Json &bms = jget(jget(props(1), "bookmarks"), "items");
    REQUIRE(bms.is_array() && bms.size() == 1);
    CHECK_EQ(jstr(bms[0], "name"), std::string("Jazz"));
    CHECK_EQ(jstr(bms[0], "type"), std::string("albumbrowser"));
    CHECK_EQ(jint(jget(bms[0], "data"), "x"), 1);
    CHECK_EQ(jstr(bms[0], "id").size(), size_t(36));

    // roon://open/album?id=abc -> TranslateShareLink(profile, "open/album", "id=abc") -> the album key.
    CHECK(contains(calls(2), "Sharing::TranslateShareLink("));
    CHECK_EQ(jstr(jget(props(2), "shareLinkOpen"), "type"), std::string("album"));
    CHECK_EQ(jstr(jget(props(2), "shareLinkOpen"), "albumKey"), std::string("7001"));

    // nugs: the years grid and the artists of a year with their show count.
    const Json &years = rowsOf(state(3), "shelf:nugs/years");
    CHECK_EQ(jstr(jget(years, "0"), "title"), std::string("1970s"));
    CHECK_EQ(jget(jget(years, "0"), "years").dump(), std::string("[1977,1972]"));
    const Json &byYear = rowsOf(state(4), "shelf:nugs/1977");
    CHECK_EQ(jstr(jget(byYear, "0"), "title"), std::string("Grateful Dead"));
    CHECK_EQ(jint(jget(byYear, "0"), "shows"), 12);
    CHECK_EQ(jstr(jget(byYear, "0"), "showsText"), std::string("12 shows"));
    CHECK(contains(calls(4), "Nugs::GetArtistsByYear(int, "));

    // A shelf the Core refuses: modelStatus carries Roon's "Error loading content".
    const Json &st = jget(jget(props(5), "modelStatus"), "shelf:nugs/song");
    CHECK(jbool(st, "failed"));
    CHECK_EQ(jstr(st, "status"), std::string("NotFound"));
    CHECK_EQ(jstr(st, "text"), std::string("Error loading content"));

    // Soundiiz: the Core's CSV lands on the desktop as TracksForSoundiiz-<date>.csv.
    const Json &sx = jget(props(6), "spreadsheetExport");
    CHECK(contains(calls(6), "Library::DumpTracksSoundiiz("));
    CHECK(!jbool(sx, "failed"));
    CHECK(contains(jstr(sx, "path"), "/home/Desktop/TracksForSoundiiz-"));
    CHECK(jstr(sx, "path").ends_with(".csv"));
}

// The paths whose wire shapes are read from TypeDirectory.cs only: the station page (Streams / Categories / Keywords as
// IList members, MakeStreamDefault), Core messages with Roon's rule filter, Add station into the editor, a share card
// generated twice (a new temp Image each time), and a reconnect dropping what belonged to the old session.

namespace {

struct MoreTypes {
    InlineType channel, stream, category, message, templ, rule, channelData, imageShare, image;
    int templates = 0;
};

// PUSHOBJ / UPDATEOBJ of an object of one of these types: oid, type id, sparse fields (1-based member index), 0.
Bytes objectFrame(int cmd, uint64_t oid, const InlineType &t, const loom::fake::SceneFields &fields)
{
    BinaryWriter body;
    for (const auto &[name, value] : fields)
        for (size_t i = 0; i < t.members.size(); ++i)
            if (t.members[i].first == name) {
                body.flexInt(int64_t(i + 1)).raw(loom::intern2::serializeValue(int(t.members[i].second), value.isRef() ? Value(value.refOid()) : value));
                break;
            }
    body.flexInt(0);
    return loom::intern2::encodeRequest(cmd, BinaryWriter().flexLong(oid).flexInt(t.id).raw(body.data()).data(), std::nullopt);
}

// An IList<T> member: integer(bodyLen) + flexInt(count) + the elements.
Bytes listMember(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    return BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
}

void extendForMore(FakeCore &core, const std::shared_ptr<MoreTypes> &t)
{
    using PT = PropType;
    using loom::intern2::SrvPushObj;
    using loom::intern2::SrvUpdateObj;
    const std::string api = "Sooloos.Broker.Api.";
    auto def = [&](InlineType &it, const std::string &name, loom::fake::SceneMembers members) {
        it.members = std::move(members);
        it.id = core.simpleType(api + name, it.members);
    };
    // Station page (TypeDirectory.cs: Channel, ChannelStream, RadioCategory).
    def(t->channel, "Channel", {{"ChannelId", PT::Sooid}, {"Name", PT::String}, {"Location", PT::String}, {"Frequency", PT::String},
                                {"Band", PT::String}, {"Website", PT::String}, {"Description", PT::String}, {"IsExplicit", PT::NullableBool},
                                {"HasAdvertising", PT::NullableBool}, {"Categories", PT::LengthPrefixed}, {"Keywords", PT::LengthPrefixed},
                                {"Streams", PT::LengthPrefixed}, {"IsEditable", PT::Bool}});
    def(t->stream, "ChannelStream", {{"StreamId", PT::Sooid}, {"Format", PT::String}, {"Url", PT::String}, {"IsAvailable", PT::Bool},
                                     {"IsDefault", PT::Bool}});
    def(t->category, "RadioCategory", {{"CategoryId", PT::Sooid}, {"Name", PT::String}});
    // Core messages (Messaging, Message, MessageTemplate, Rule).
    core.simpleType(api + "Messaging", {{"Messages", PT::Object}});
    core.dataListType(api + "Message");
    t->templates = core.dataListType(api + "MessageTemplate");
    def(t->message, "Message", {{"Templates", PT::Object}, {"Rule", PT::Object}, {"Status", PT::Enum}});
    def(t->templ, "MessageTemplate", {{"Key", PT::String}, {"TemplateJson", PT::String}});
    def(t->rule, "Rule", {{"Op", PT::String}, {"Field", PT::String}, {"Value", PT::String}, {"Rules", PT::LengthPrefixed}});
    // Add station, share cards.
    def(t->channelData, "ChannelData", {{"ChannelId", PT::Sooid}, {"Name", PT::String}, {"MediaUrls", PT::LengthPrefixed}});
    core.simpleType(api + "Radio", {});
    core.simpleType(api + "Sharing", {{"SupportsLinkSharing", PT::Bool}});
    def(t->image, "TempImageForTest", {{"Url", PT::String}});
    def(t->imageShare, "ImageShare", {{"Image", PT::Object}});

    const Bytes stationId = fromHex("01a0a1a2a3a4a5a6a7a8a9aaabacadaeaf");
    const Bytes s1 = fromHex("01b0b1b2b3b4b5b6b7b8b9babbbcbdbebf"), s2 = fromHex("01c0c1c2c3c4c5c6c7c8c9cacbcccdcecf");
    core.initial(core.pushObject(8500, api + "Radio", {}));
    core.initial(core.pushObject(8501, api + "Sharing", {{"SupportsLinkSharing", false}}));
    // Two messages: one for "Roon" (shown), one for "RoonMobile" (filtered out by its rule).
    auto rule = [&](const std::string &product) {
        return Value(inlineValue(t->rule, {{"Op", "=="}, {"Field", "roonProduct"}, {"Value", product}}));
    };
    auto templates = [&](uint64_t oid, const std::string &title) {
        BinaryWriter w;
        w.flexLong(oid).flexInt(t->templates).integer(1)
            .raw(inlineValue(t->templ, {{"Key", "notification"},
                                        {"TemplateJson", "{\"title\":\"" + title + "\",\"body\":\"Hello\",\"actionLabel\":\"Read\",\"actionUrl\":\"https://example.com\"}"}}));
        return loom::intern2::encodeRequest(SrvPushObj, w.data(), std::nullopt);
    };
    core.initial(templates(8511, "For desktop"));
    core.initial(templates(8513, "For phones"));
    core.initial(objectFrame(SrvPushObj, 8510, t->message, {{"Templates", ObjRef{8511}}, {"Rule", rule("Roon")}, {"Status", 0}}));
    core.initial(objectFrame(SrvPushObj, 8512, t->message, {{"Templates", ObjRef{8513}}, {"Rule", rule("RoonMobile")}, {"Status", 0}}));
    core.initial(core.pushList(8514, api + "DataList<" + api + "Message>", {8510, 8512}));
    core.initial(core.pushObject(8515, api + "Messaging", {{"Messages", ObjRef{8514}}}));
    core.on("Messaging::GetMessages(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });

    // Radio::GetChannel: the station with two streams (the first the default) and one category.
    auto streamFrames = [t, s1, s2](int cmd, bool secondDefault) {
        return objectFrame(cmd, 8521, t->stream, {{"StreamId", Value(s1)}, {"Format", "MP3 128kbps"}, {"Url", "http://a.example/s1"},
                                                  {"IsAvailable", true}, {"IsDefault", !secondDefault}})
               + objectFrame(cmd, 8522, t->stream, {{"StreamId", Value(s2)}, {"Format", "AAC 64kbps"}, {"Url", "http://a.example/s2"},
                                                    {"IsAvailable", false}, {"IsDefault", secondDefault}});
    };
    core.on("Radio::GetChannel(", [t, stationId, streamFrames](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before = streamFrames(SrvPushObj, false)
                   + objectFrame(SrvPushObj, 8523, t->category, {{"CategoryId", Value(fromHex("01d0d1d2d3d4d5d6d7d8d9dadbdcdddedf"))}, {"Name", "Jazz"}})
                   + objectFrame(SrvPushObj, 8520, t->channel,
                                 {{"ChannelId", Value(stationId)}, {"Name", "Night Jazz"}, {"Location", "Exampleton"}, {"Frequency", "88.1"},
                                  {"Band", "FM"}, {"IsExplicit", false}, {"HasAdvertising", false},
                                  {"Categories", Value(listMember({BinaryWriter().flexLong(8523).data()}))},
                                  {"Keywords", Value(listMember({BinaryWriter().string("jazz").data(), BinaryWriter().string("night").data()}))},
                                  {"Streams", Value(listMember({BinaryWriter().flexLong(8521).data(), BinaryWriter().flexLong(8522).data()}))}});
        r.payload = BinaryWriter().flexLong(8520).data();
        r.after = FakeCore::flush();
        return r;
    });
    // MakeStreamDefault: the Core flips IsDefault on both streams.
    core.on("Radio::MakeStreamDefault(", [streamFrames](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before = streamFrames(SrvUpdateObj, true) + FakeCore::flush();
        return r;
    });
    core.on("Radio::AddChannelByUrl(", [t](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.payload = inlineValue(t->channelData, {{"ChannelId", Value(fromHex("01e0e1e2e3e4e5e6e7e8e9eaebecedeeef"))}, {"Name", "Found Radio"},
                                                 {"MediaUrls", Value(listMember({BinaryWriter().string("http://found.example/live").data()}))}});
        return r;
    });
    // Share cards: NewImageShare -> ImageShare 8530; every Generate*Image makes a new temp Image.
    auto generation = std::make_shared<int>(0);
    core.on("Sharing::NewImageShare(", [t](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.before = objectFrame(SrvPushObj, 8530, t->imageShare, {});
        r.payload = BinaryWriter().flexLong(8530).data();
        return r;
    });
    core.on("ImageShare::Generate", [t, generation](const FakeCore::Call &) {
        const int n = ++*generation;
        FakeCore::Reply r;
        r.before = objectFrame(SrvPushObj, 8530 + uint64_t(n), t->image, {{"Url", std::format("broker:///tempimage/card{}.png", n)}})
                   + objectFrame(SrvUpdateObj, 8530, t->imageShare, {{"Image", ObjRef{8530 + uint64_t(n)}}}) + FakeCore::flush();
        return r;
    });
}

} // namespace

TEST_CASE(loomd2Batches7_11_13Pages)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto types = std::make_shared<MoreTypes>();
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::string station = "01a0a1a2a3a4a5a6a7a8a9aaabacadaeaf";
    const std::vector<Step> steps = {
        {"connected", nullptr},                                                                                   // 0
        {"seen", callArgs("messageSeen", Json{{"oid", "8510"}})},                                                  // 1
        {"station", callArgs("radioStationOpen", Json{{"key", station}})},                                         // 2
        {"make default", callArgs("radioStreamDefault", Json{{"oid", "8522"}})},                                   // 3
        {"add station", callArgs("liveRadioStationAdd", Json{{"url", "http://found.example/live"}})},              // 4
        {"card", callArgs("shareCardOpen", Json{{"kind", "album"}, {"oid", "2000"}})},                             // 5
        {"generate", callArgs("shareCardGenerate", Json{{"albumTitle", "Kind of Blue"}})},                         // 6
        {"generate again", callArgs("shareCardGenerate", Json{{"albumTitle", "Kind of Blue"}, {"quote", "again"}})},   // 7
        {"reconnect", Json{{"fake", "dropBroker"}}},                                                                // 8
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, [types](FakeCore &core) { extendForMore(core, types); });
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };

    // The message for "Roon" passes its rule, the "RoonMobile" one doesn't.
    const Json &cm = jget(props(0), "coreMessages");
    REQUIRE(jget(cm, "items").size() == 1);
    CHECK_EQ(jstr(jget(jget(cm, "items")[0], "notification"), "title"), std::string("For desktop"));
    CHECK(jbool(cm, "hasMessages"));
    CHECK(jbool(cm, "unread"));
    CHECK(jbool(jget(props(0), "shareSupport"), "soundiiz"));
    CHECK(!jbool(jget(props(0), "shareSupport"), "linkSharing"));
    CHECK(contains(calls(1), "Sooloos.Broker.Api.Message::NotifySeen()"));

    // Station page: streams, categories, keywords from IList members.
    const Json &st = jget(props(2), "radioStation");
    CHECK_EQ(jstr(st, "name"), std::string("Night Jazz"));
    CHECK_EQ(jstr(st, "frequencyBand"), std::string("88.1 FM"));
    CHECK(jbool(st, "adFree"));
    CHECK_EQ(jget(st, "keywords").dump(), std::string("[\"jazz\",\"night\"]"));
    REQUIRE(jget(st, "categories").size() == 1);
    CHECK_EQ(jstr(jget(st, "categories")[0], "title"), std::string("Jazz"));
    REQUIRE(jget(st, "streams").size() == 2);
    CHECK(jbool(jget(st, "streams")[0], "default"));
    CHECK_EQ(jstr(jget(st, "streams")[0], "label"), std::string("Default stream"));
    CHECK_EQ(jstr(jget(st, "streams")[1], "unavailableText"), std::string("This stream is unavailable in your country"));
    // Make default: the call, then the Core's update shows on the page.
    CHECK(contains(calls(3), "Radio::MakeStreamDefault(Sooloos.Broker.Api.Channel, Sooloos.Broker.Api.ChannelStream, Base.ResultCallback)"));
    CHECK(jbool(jget(jget(props(3), "radioStation"), "streams")[1], "default"));
    CHECK(!jbool(jget(jget(props(3), "radioStation"), "streams")[0], "default"));

    // Add station: the Core's ChannelData opens the editor in create mode.
    const Json &ed = jget(jget(props(4), "liveRadio"), "stationEdit");
    CHECK_EQ(jstr(ed, "mode"), std::string("create"));
    CHECK_EQ(jstr(ed, "title"), std::string("Add station"));
    CHECK_EQ(jstr(ed, "name"), std::string("Found Radio"));
    CHECK_EQ(jget(ed, "urls").dump(), std::string("[\"http://found.example/live\"]"));

    // Share card: each generate shows its own picture.
    CHECK(jbool(jget(props(5), "shareCard"), "ready"));
    CHECK(jstr(jget(props(6), "shareCard"), "imageUrl").ends_with("/tempimage/card1.png"));
    CHECK(jstr(jget(props(7), "shareCard"), "imageUrl").ends_with("/tempimage/card2.png"));
    CHECK(contains(calls(7), "ImageShare::GenerateAlbumImage("));

    // A new session: the old session's station page and card are gone, and no call went to their old oids.
    CHECK(jget(props(8), "radioStation").empty());
    CHECK(jget(props(8), "shareCard").empty());
    CHECK(!contains(calls(8), "ImageShare::Destroy"));
}

// parity round 2, agent F: the artist and composition pages' browsers, nugs shows, the album page's nugs boxes, disc versions
#include "tst_live2_F.inc"
#include "tst_live2_account.inc"
#include "tst_live2_profile.inc"
#include "tst_live2_features.inc"

HARNESS_MAIN()
