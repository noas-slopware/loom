// Port of src/daemon/LiveSource.cpp lines 1220-2302: start, discover, connectTo, onReady, the zone
// lookup and play(), the artist page and its head (fetchArtistHead), the album review, Now Playing's
// details, trackAction, the OneBox helpers, entityText and untilComplete.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "roon2/intern/Localization.h"
#include "roon2/intern/Wire.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include "daemon2/Ipc.h"

#include <unordered_map>
#include <algorithm>
#include <cstdlib>
#include <format>
#include <memory>
#include <regex>
#include <utility>

namespace loom::daemon2::live {

// Transport PlayParameters: Priority 0 now, 3 next, 4 queue (deep-roon control.ts); Shuffle.
Bytes playParameters(loom::intern2::Remoting &rem, const std::string &how)
{
    loom::intern2::Fields m;
    // Roon's "... from here" actions (client ConvertParameters): the priority of the plain action and IsFromHere (the
    // Core keeps the first track first when shuffling, Queue.InsertEndForPlayNow). The client's ClickElement is not in
    // the Core's PlayParameters schema (struct-schemas.json), so it is not sent.
    if (how.ends_with("FromHere")) {
        const std::string base = how.substr(0, how.size() - 8);
        if (base == "next")
            m.push_back({"Priority", Value(3)});
        else if (base == "queue")
            m.push_back({"Priority", Value(4)});
        m.push_back({"IsFromHere", Value(true)});
        return loom::intern2::buildStruct(rem, "Sooloos.Broker.Api.PlayParameters", m);
    }
    if (how == "next")
        m.push_back({"Priority", Value(3)});
    else if (how == "queue")
        m.push_back({"Priority", Value(4)});
    if (how == "shuffle")
        m.push_back({"Shuffle", Value(true)});
    return loom::intern2::buildStruct(rem, "Sooloos.Broker.Api.PlayParameters", m);
}

} // namespace loom::daemon2::live

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jat;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jstr;

namespace {

// QVariantMap::value("key") == key for the string keys the pages are opened with.
bool keyIs(const Json &obj, const std::string &key)
{
    const Json &v = jget(obj, "key");
    return v.is_string() && v.get_ref<const std::string &>() == key;
}

// A collection's decoded items; none when the object has not arrived (QVariantList{}).
const ValueList &itemsOf(const RoonObject *o)
{
    static const ValueList none;
    return o ? o->items : none;
}

// connect(&graph, &ObjectGraph::flushed, this, ...) with the conn pointer the Qt code leaked and deleted
// itself: calls done() on every FLUSH until it returns true, then disconnects. done() carries each
// site's own try counter.
void whileFlushed(loom::base::Signal<> &flushed, loom::base::Guard alive, std::function<bool()> done)
{
    struct State {
        loom::base::ScopedConnection conn;
    };
    auto st = std::make_shared<State>();
    st->conn = flushed.scoped([st, alive = std::move(alive), done = std::move(done)] {
        if (!alive)
            return;
        if (done())
            st->conn.disconnect();
    });
}

// QVariantMap a; for (it in add) a.insert(it.key(), it.value()).
void mergeInto(Json &a, const Json &add)
{
    if (!a.is_object())
        a = Json::object();
    if (add.is_object())
        for (const auto &[k, v] : add.items())
            a[k] = v;
}

} // namespace

void LiveSource2::start()
{
    {
        loom::base::IniSettings settings(m_state.settingsFile());
        if (!settings.contains("names/languages")) {   // first run: keep what we imported
            Json langs = m_roon.nameLanguages();
            if (!langs.is_array())
                langs = Json::array();
            settings.setBytes("names/languages", loom::base::dumpJsonQtCompact(langs));
        }
    }
    g_nameLanguages = m_roon.enabledNameLanguages();
    applyPrefs();
    m_roon.setAlbumsModel(m_albums.get());
    m_roon.setArtistsModel(m_artists.get());
    m_roon.setLibraryModel("composers", m_composers.get());
    m_roon.setLibraryModel("tracks", m_tracks.get());
    m_roon.setLibraryModel("works", m_works.get());
    m_roon.setLibraryModel("history", m_history.get());
    // The genre page's library rows and its MORE grids (pages bind to these before any genre opens).
    m_genreAlbums = std::make_unique<PagedQuery2>("Album", kAlbumRoles, albumRow, m_loop);
    m_genreArtists = std::make_unique<PagedQuery2>("Performer", kArtistRoles, artistRow, m_loop);
    m_roon.setLibraryModel("genreAlbums", m_genreAlbums.get());
    m_roon.setLibraryModel("genreArtists", m_genreArtists.get());
    m_history->setNames("VirtualHistoryQuery", "VirtualHistoryPlayQuery", "HistoryQueryCriteria", false);
    setupFolders();
    discover();
    startNetworkDevices();   // LiveLink2.cpp
}

void LiveSource2::discover()
{
    m_roon.setConnection("", "searching");
    std::vector<std::string> hosts;
    const std::string manual = m_roon.manualCoreHost();
    if (!manual.empty())
        hosts.push_back(manual);
    m_sood.query(2500, hosts);
}

void LiveSource2::connectTo(const roon2::CoreInfo &core)
{
    if (m_session) {
        m_sessionConns.clear();
        m_loop.deleteLater(std::move(m_session));
        // A replaced session takes its objects along (see onClosed).
        m_folderOid = 0;
        m_listRoots.clear();
        m_openPages.erase("openPlaylist");   // named by an object of that session
        resetGapState();
        dropZones();
    }
    m_roon.setArtBase("http://" + core.host + ":" + std::to_string(core.httpPort));
    m_roon.setCoreName(core.name);
    m_roon.setInternalLink("connecting");
    resetAccountState();
    m_session = std::make_unique<Session>(m_loop);
    Session *s = m_session.get();
    m_dspConfigOid = 0;
    m_dspSubtree.clear();
    m_dspLoading = false;
    m_dspZoneKey.clear();
    m_autoPairAttempted.clear();
    m_autoAuthAttempted.clear();
    publishCorePrefs();   // the old Core's values go; the new one's arrive with onReady
    loadListenLaterPrefs();
    publishDisplays();
    publishAudioDevices();
    publishExtensions();
    publishZoneDsp();
    m_sessionConns.push_back(s->ready.scoped([this] { onReady(); }));
    m_sessionConns.push_back(s->closed.scoped([this](const std::string &reason) { onClosed(reason); }));
    watchConnectVersion(s);   // LiveLink2.cpp
    s->open(core.host, core.uniqueId);
}

namespace {

// What onReady() follows by type. Every object of the library passes there once, so a type name is read once and its
// answer kept by the name's address (the graph's names are never freed).
enum Followed : uint32_t {
    FollowServices = 1, FollowCoreSettings = 2, FollowLibrary = 4, FollowZone = 8, FollowDisplays = 16, FollowAudioDevices = 32,
    FollowExtensions = 64, FollowMuse = 128, FollowUpdates = 256, FollowStorage = 512, FollowQueue = 1024, FollowPlaylists = 2048,
};

uint32_t followedKinds(const std::string &type)
{
    static std::unordered_map<const std::string *, uint32_t> known;
    const auto [it, fresh] = known.try_emplace(&type, 0);
    if (!fresh)
        return it->second;
    const auto ends = [&](std::initializer_list<std::string_view> names) {
        return std::ranges::any_of(names, [&](std::string_view n) { return type.ends_with(n); });
    };
    const auto has = [&](std::string_view text) { return type.find(text) != std::string::npos; };
    uint32_t k = 0;
    if (ends({".Tidal", ".Qobuz", ".KKBox", ".Nugs"}))
        k |= FollowServices;
    // Settings tabs, service logins, backups, device setup (LiveCoreSettings.cpp).
    if (ends({".Settings", ".Mobile", ".Accounts", ".Account", ".Transport", ".Backups", ".AutomaticBackupDestination", ".BackupStatus",
              ".ImmediateBackupDestination", ".RestoreStatus", ".Tidal", ".Qobuz", ".KKBox", ".Nugs", ".Dropbox", ".Profile", ".Endpoint",
              ".AudioDeviceSetup", ".BackgroundWork", "Status", ".Location"})
        || has("BumpMachine"))
        k |= FollowCoreSettings;
    if (ends({".Library"}))
        k |= FollowLibrary;
    if (ends({".Zone", ".TransportItem", ".TransportTrack"}))
        k |= FollowZone;
    if (ends({".ZoneDisplay", ".Transport"}))
        k |= FollowDisplays;
    if (has("AudioDevice") || ends({".RaatServer", ".Endpoint", ".Zone", ".Transport"}))
        k |= FollowAudioDevices;
    if (ends({".RoonApi", ".RoonApiExtension", ".RoonApiAuthorization"}) || has("RoonApiExtension>") || has("RoonApiAuthorization>"))
        k |= FollowExtensions;
    if (ends({".Swim", ".Queue", ".DspConfig", ".SignalPath"}) || has("SignalPathElement"))   // museObjectChanged()
        k |= FollowMuse;
    if (ends({".Updates"}))
        k |= FollowUpdates;
    if (ends({".Location", ".StorageConfig"}) || has("DataList<Sooloos.Broker.Api.Location>"))
        k |= FollowStorage;
    if (ends({".Queue"}))
        k |= FollowQueue;
    if (ends({".Playlists", ".Playlist"}) || has("DataList<Sooloos.Broker.Api.Playlist>"))
        k |= FollowPlaylists;
    it->second = k;
    return k;
}

} // namespace

void LiveSource2::onReady()
{
    m_attempt = 0;
    m_roon.setInternalLink("connected");
    const Bytes savedProfile = loom::base::fromHex(loom::base::IniSettings(m_state.settingsFile()).bytesValue("core/profile"));
    if (!savedProfile.empty())
        m_session->setProfileOverride(savedProfile);
    publishCores();
    publishProfiles();
    publishCorePrefs();
    loadListenLaterPrefs();
    publishDisplays();
    publishAudioDevices();
    publishExtensions();
    museFollowZone();
    publishArtistLibrarySort();
    publishStorage();
    publishUpdates();
    m_coreSettingsTimer.start();
    m_alertToasts.clear();
    watchAlertEvents();
    watchShell();   // bookmarks, Core messages, load status, share links (LiveShell2.cpp)
    if (!m_pendingShareLink.empty())
        openShareLink(std::exchange(m_pendingShareLink, std::string()));
    publishWaveform();
    // Settings can change while DuxRoon is still connecting, when prefsChanged / languagesChanged
    // can't rerun any query, so every (re)connect starts the library with what is set now.
    g_nameLanguages = m_roon.enabledNameLanguages();
    applyPrefs();
    updateServices();
    // LoginStatus changes (sign in/out in Roon's settings) arrive as UPDATEOBJ;
    // zone updates move the track and position that lyrics follow.
    m_serviceConn = m_session->graph().objectChanged.scoped([this](uint64_t oid, const std::string &type, bool) {
        const uint32_t kind = followedKinds(type);
        // The playing track itself changed (its heart, its credits).
        if (oid && oid == m_lyricsTrack) {
            if (!m_followZoneTimer.isActive())
                m_followZoneTimer.start();
        }
        if (kind & FollowServices)
            updateServices();
        // Settings tabs, service logins, backups, device setup (LiveCoreSettings.cpp).
        if ((kind & FollowCoreSettings) || (oid && oid == m_setupOid))
            m_coreSettingsTimer.start();
        // The waveform list itself changed (a new track's data): the zone's own once-a-second updates don't touch it.
        if (oid && oid == m_waveList) {
            m_waveCount = -1;
            publishWaveform();
        }
        if (kind & FollowLibrary)
            publishCorePrefs();
        if (kind & FollowZone) {
            if (!m_followZoneTimer.isActive())
                m_followZoneTimer.start();
        }
        if (kind & FollowDisplays)
            publishDisplays();
        if (kind & FollowAudioDevices) {
            if (!m_audioDevicesTimer.isActive())
                m_audioDevicesTimer.start();
        }
        if (kind & FollowExtensions)
            publishExtensions();
        if ((kind & FollowMuse) || m_dspSubtree.contains(oid))
            museObjectChanged(oid, type);
        if (oid && oid == m_extSettingsObject)
            publishExtensionSettings();   // the extension changed its settings layout
        if (oid && oid == m_albumOid)
            refreshAlbumFlags();
        if (oid && oid == m_artistOid)
            refreshArtistFlags();   // hide / pick / rating / heart edits arrive as updates of the open Album
        if (kind & FollowUpdates)
            publishUpdates();
        if (kind & FollowStorage)
            m_storageTimer.start();
        // Only the Queue: the playing Zone updates every second (position), and refetching the
        // queue on each of those kept the queue view moving on its own.
        if (kind & FollowQueue)
            m_queueRefresh.start();   // a burst of updates -> one GetItems
        // The list itself, or one playlist's fields (a rename, tracks added, ModificationTime).
        if (kind & FollowPlaylists)
            publishPlaylists();
    });
    // A folder's heart and counts change by UPDATEOBJ on the Folder itself.
    watchTransport();   // the zones, and with the selected one its queue (LiveTransport2.cpp)
    m_folderConn = m_session->graph().objectChanged.scoped([this](uint64_t oid, const std::string &, bool) {
        if (oid && oid == m_folderOid)
            publishFolder();
    });
    m_npFlushConn = m_session->graph().flushed.scoped([this] {
        if (m_npIncomplete)
            followZone();
    });
    followZone();
    // The library and the pages have a turn of their own.
    m_loop.invokeLater([this] {
        if (m_session && m_session->state() == Session::State::Ready)
            loadPages();
    }, m_life.guard());
}

// The other half of onReady(): what the open pages show.
void LiveSource2::loadPages()
{
    restartLibrary();
    publishPlaylists();
    loadHome();   // Home asks on open too, but at startup it opens before the Core answers
    if (!m_artistOid && !jstr(m_roon.artist(), "key").empty())
        openArtist(jstr(m_roon.artist(), "key"));   // an artist page opened before the link was up
    if (!jstr(m_roon.work(), "key").empty())
        openWork(jstr(m_roon.work(), "key"));   // a work page opened before the link was up
    // Pages opened while connecting asked for their lists (and a tag) too early: ask now.
    for (auto it = m_pendingLists.cbegin(); it != m_pendingLists.cend(); ++it)
        loadList(it->first, it->second);
    m_pendingLists.clear();
    if (!m_pendingTag.empty())
        openTag(std::exchange(m_pendingTag, std::string()));
    // The search page may have opened before the link was up (or across a reconnect).
    if (m_recentsWanted)
        loadRecentSearches();
    if (!m_pendingSearch.empty())
        search(std::exchange(m_pendingSearch, std::string()));
}

// The zone DuxRoon controls, in the internal graph: public zone_id is the hex of
// the internal ZoneId sooid. Its current TransportTrack is what lyrics belong to
// (the same pick Roon's own zone display makes, TransportService.UpdateLyrics).
// The zone the player bar shows, as an internal Zone object: the public zone_id is
// the hex of the internal ZoneId; the display name is the fallback.
std::vector<const RoonObject *> LiveSource2::liveZones() const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return {};
    const ObjectGraph &g = m_session->graph();
    const RoonObject *transport = g.object(m_session->serviceOid("Transport"));
    std::vector<const RoonObject *> zones = g.resolveItems(transport ? g.object(transport->ref("Zones")) : nullptr);
    if (zones.empty()) {
        // No list (yet): every Zone object, newest first, so a replaced zone loses to its successor.
        zones = g.byType("Zone");
        std::ranges::reverse(zones);
    }
    return zones;
}

const RoonObject *LiveSource2::internalZone() const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return nullptr;
    const std::string wanted = m_roon.currentZoneId();
    for (const RoonObject *z : liveZones()) {
        if (loom::base::toHex(z->field("ZoneId").toByteArray()) == wanted)
            return z;
    }
    return nullptr;
}

// IList<T> of refs as a struct member (propType 23): int(bodyLen) + flexInt(n) + flexLong(oid)...
loom::base::Bytes LiveSource2::refListMember(const std::vector<uint64_t> &oids)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(oids.size()));
    for (uint64_t o : oids)
        inner.flexLong(o);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

// Transport::<method>(Zone zone, Sooid profileid, PlayParameters parameters, <extra...>, ResultCallback<PlayFeedback>).
void LiveSource2::play(const std::string &method, const std::vector<std::string> &extraTypes, const Bytes &extraArgs, const std::string &how,
                       const std::string &what)
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon.notify(kNoZoneText);
        return;
    }
    Remoting &rem = m_session->remoting();
    Bytes args = Args().ref(zone->oid).sooid(m_session->profileId()).data();
    std::vector<std::string> types{"Zone", "Sooid", "PlayParameters"};
    args += playParameters(rem, how);
    types.insert(types.end(), extraTypes.begin(), extraTypes.end());
    types.push_back("ResultCallback<PlayFeedback>");
    args += extraArgs;
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Transport"), "Transport", method, types, args, [this, alive, what, how](const CallResult &r) {
        if (alive && !r.success)
            m_roon.notify(std::format("Roon couldn't play {} ({}).", what, r.status));
        else if (alive)
            showPlayFeedback(how, r, {});
    }, 15000);
}

std::vector<uint64_t> LiveSource2::albumTrackOids() const
{
    std::vector<uint64_t> out;
    if (!m_session || !m_albumOid)
        return out;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *al = g.object(m_albumOid);
    for (const RoonObject *t : g.resolveItems(al ? g.object(al->ref("Tracks")) : nullptr))
        out.push_back(t->oid);
    return out;
}

// Library::BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec) -> PerformerAlbumsBrowser;
// fills artist[field] with [{type, title, albums}] once every group's items carry an Album.
// Spec = the official client's FilterablePerformerAlbumsBrowser.BuildSpec (DiscographyVersion 2,
// UiLanguage, LanguagePreferences, Ordering Popularity, OrderingIsAscending false, IncludeHidden false).
// prop artistLibrarySort {sort, ascending}: the saved "Albums in my library" order (Popularity descending by default).
void LiveSource2::publishArtistLibrarySort()
{
    const loom::base::IniSettings st(m_state.settingsFile());
    std::string sort = st.stringValue("artist/librarySort");
    if (sort != "ReleaseDate" && sort != "Title")
        sort = "Popularity";
    const std::string flip = st.stringValue("artist/librarySortFlip");
    m_roon.props().set("artistLibrarySort", Json{{"sort", sort}, {"ascending", flip.empty() ? sort != "Popularity" : flip == "Ascending"}});
}

void LiveSource2::performerAlbums(uint64_t lite, const std::string &key, const std::string &field, bool requireInLibrary, bool disableEquivalence)
{
    const auto alive = m_life.guard();
    const uint64_t library = m_session->serviceOid("Library");
    // "Albums in my library" (libraryGroups) is sorted on the Core: Roon's settings.artist_library_albums_sort
    // (Popularity | ReleaseDate | Title) and _flip (Descending | Ascending) become the spec's Ordering /
    // OrderingIsAscending and the list reloads (artistdetails.broo:4390-4434, reload_library_discography). Kept in
    // loomd's settings like Roon's client setting; `artistLibrarySort` changes it.
    std::string ordering = "Popularity";
    bool ascending = false;
    if (field == "libraryGroups") {
        const loom::base::IniSettings st(m_state.settingsFile());
        const std::string saved = st.stringValue("artist/librarySort");
        if (saved == "ReleaseDate" || saved == "Title")
            ordering = saved;
        const std::string flip = st.stringValue("artist/librarySortFlip");
        ascending = flip.empty() ? ordering != "Popularity" : flip == "Ascending";
    }
    Fields filter;
    if (requireInLibrary)
        filter.push_back({"RequireInLibrary", Value(true)});
    const Bytes spec = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.AlbumBrowserSpec",
        {{"UiLanguage", Value(std::string("en"))}, {"DiscographyVersion", Value(2)},
         {"LanguagePreferences", Value(stringListMember(g_nameLanguages))},
         {"Grouping", Value(std::string("Auto"))}, {"Ordering", Value(ordering)},
         {"OrderingIsAscending", Value(ascending)}, {"IncludeHidden", Value(false)},
         {"DisableEquivalenceBasedDuplicateHandling", Value(disableEquivalence)},
         {"Filter", Value(buildStruct(m_session->remoting(), "Sooloos.Broker.Api.AlbumBrowserFilter", filter))}});
    m_session->call(library, "Library", "BrowsePerformerAlbums",
                    {"Profile", "PerformerLite", "AlbumBrowserSpec", "ResultCallback<PerformerAlbumsBrowser>"},
                    Args().ref(profileObjectOid()).ref(lite).raw(spec).data(), [this, alive, key, field](const CallResult &r) {
        if (!alive || !r.success)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (!v.isRef())
            return;
        const uint64_t browser = v.refOid();
        m_session->retain(browser);
        // Groups hand over only their first items; the rest come with
        // PerformerAlbumsGroup::Load(int offset, int count, ResultCallback) (catalog name, verified live).
        struct Group {
            std::string type, title;
            size_t rows = 0;
        };
        struct Groups {
            std::vector<Group> list;
            std::map<uint64_t, bool> loaded;   // asked for the rest: whether it has answered
            std::vector<bool> settled;         // by row: its group has answered
            std::function<void()> again;
        };
        const auto groups = std::make_shared<Groups>();
        RowFill fill;
        fill.wanted = [this, alive, key] { return alive && keyIs(m_roon.artist(), key); };
        fill.list = [this, browser, groups](std::vector<uint64_t> &ids) {
            const ObjectGraph &g = m_session->graph();
            const RoonObject *b = g.object(browser);
            if (!b || !g.object(b->ref("Groups")))
                return false;
            static const std::map<std::string, std::string> names{{"MainAlbums", "Main albums"},
                                                                  {"OtherAlbums", "Singles & EPs"},
                                                                  {"AppearanceAlbums", "Appearances"},
                                                                  {"Compilations", "Compilations"}};
            groups->list.clear();
            groups->settled.clear();
            for (const RoonObject *grp : g.resolveItems(g.object(b->ref("Groups")))) {
                const RoonObject *il = g.object(grp->ref("Items"));
                if (groups->loaded.try_emplace(grp->oid, false).second)
                    m_session->call(grp->oid, "PerformerAlbumsGroup", "Load", {"int", "int", "ResultCallback"},
                                    Args().integer(0).integer(il ? int32_t(std::max<size_t>(il->items.size(), 1)) : 100).data(),
                                    [groups, oid = grp->oid](const CallResult &) { groups->loaded[oid] = true, groups->again(); }, 20000);
                Group group{grp->str("Type"), {}, 0};
                const auto known = names.find(group.type);
                std::string &title = group.title;
                if (known != names.end())
                    title = known->second;
                else   // unknown group types: split the CamelCase name
                    for (size_t i = 0; i < group.type.size(); ++i) {
                        if (i > 0 && group.type[i - 1] >= 'a' && group.type[i - 1] <= 'z' && group.type[i] >= 'A' && group.type[i] <= 'Z')
                            title += ' ';
                        title += group.type[i];
                    }
                if (!grp->str("CollaboratorName").empty())
                    title += " with " + grp->str("CollaboratorName");
                for (const RoonObject *item : g.resolveItems(il)) {
                    ids.push_back(item->oid);
                    groups->settled.push_back(groups->loaded[grp->oid]);
                    ++group.rows;
                }
                groups->list.push_back(std::move(group));
            }
            return true;
        };
        fill.row = [this, groups](size_t at, uint64_t id) -> std::optional<Json> {
            const ObjectGraph &g = m_session->graph();
            const RoonObject *item = g.object(id);
            const uint64_t album = item ? item->ref("Album") : 0;
            const RoonObject *al = g.object(album);
            if (al && !al->str("Title").empty())
                return albumRow(g, *al);
            return !album && groups->settled[at] ? std::optional<Json>(Json()) : std::nullopt;   // the Core has some without an album
        };
        fill.show = [this, key, field, groups](std::vector<Json> rows, bool) {
            Json out = Json::array();
            size_t at = 0;
            for (const Group &group : groups->list) {
                Json albums = Json::array();
                for (const size_t end = at + group.rows; at < end; ++at)
                    if (!rows[at].is_null())
                        albums.push_back(std::move(rows[at]));
                if (!albums.empty())
                    out.push_back(Json{{"type", group.type}, {"title", group.title}, {"albums", std::move(albums)}});
            }
            Json add = Json::object();
            add[field] = std::move(out);
            mergeArtist(key, std::move(add));
        };
        groups->again = fillRows(std::move(fill));
    }, 20000);
}

// Artist page: Library::GetPerformerLite(long) -> GetPerformer(PerformerBase) for the
// header, the Overview sections and the DISCOGRAPHY / library groups (performerAlbums).
void LiveSource2::openArtist(const std::string &key)
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        // Opened before the Core answered (a bookmark or a composer link at startup): onReady asks again.
        m_roon.setArtist(Json::object({{"key", key}}));
        return;
    }
    for (uint64_t *o : {&m_artistOid, &m_artistFull, &m_artistWorksBrowser, &m_artistLibraryWorks})
        if (*o) {
            m_session->release(*o);
            *o = 0;
        }
    ++m_artistWorksSeq;
    m_roon.setArtist(withLoadStatus("artist", Json::object({{"key", key}}), "InProgress", 0));   // "Loading artist..."
    const auto alive = m_life.guard();
    auto wanted = [this, alive, key, seq = ++m_artistSeq] { return alive && seq == m_artistSeq && keyIs(m_roon.artist(), key); };
    auto merge = [this, wanted](const Json &add) {
        if (wanted())
            m_roon.props().merge("artist", add);
    };
    fetchArtistHead(key, wanted, [this, alive, key](uint64_t lite) {
        m_artistOid = lite;   // retained by fetchArtistHead, released on the next openArtist
        // COMPOSITIONS tab, and the composer overview for classical composers (the Core's own test
        // for composer facets: IsClassicalComposer || Classicalness > 0.8, WorkTracksBrowser.Compute).
        loadArtistWorks();
        loadArtistMore(key, lite);   // heyday, also from, featured collaboration / covered (LiveDetail2.cpp)
        untilComplete([this, alive, key, lite] {
            if (!alive || !keyIs(m_roon.artist(), key))
                return true;
            const RoonObject *p = m_session->graph().object(lite);
            if (!p || p->str("Name").empty())
                return false;
            refreshArtistFlags();   // hero heart / Listen Later know their state at open
            if (p->field("IsClassicalComposer").toBool() || p->field("Classicalness").toDouble() > 0.8)
                loadComposerSections(key, lite);
            return true;
        }, 10);
        // Overview sections (verified live with tools/callprobe): recommended / latest albums,
        // similar artists, band members. Each fills artist[<section>] when its objects land.
        auto section = [this, alive, key, lite](const std::string &method, const std::string &ret, OneBoxRead read) {
            oneBox(method, "PerformerLite", lite, ret, read, [this, alive, key](const Json &add) {
                if (alive)
                    mergeArtist(key, add);
            });
        };
        auto albumsIn = [](const ObjectGraph &g, uint64_t list, bool *complete) {
            Json rows = Json::array();
            for (const RoonObject *al : g.resolveItems(g.object(list))) {
                if (al->str("Title").empty()) { *complete = false; continue; }
                Json row = albumRow(g, *al);
                row["kind"] = "album";
                rows.push_back(row);
            }
            return rows;
        };
        // DISCOGRAPHY tab: Library::BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec) ->
        // PerformerAlbumsBrowser {Groups: [PerformerAlbumsGroup {Type, Items: [AlbumBrowserItem {Album}]}]}
        // with the official client's spec (FilterablePerformerAlbumsBrowser.BuildSpec): equivalence-based
        // duplicate handling on, so a streaming copy can stand in for the library one (Neko Hacker:
        // "Neko Hacker III: Atarashi"). Verified: this spec reproduces the lab's DISCOGRAPHY group counts
        // (wotoha 6/27/14/2, Mitsukiyo 2/11/9/2, choko Main 24); DisableEquivalence... does not.
        loadDiscography();        // ... with the page's sort, filter and Focus (LiveDiscography2.cpp)
        loadArtistShows(false);   // nugs: the Shows tab and its strip (LiveDiscography2.cpp)
        // Overview "Albums in my library" + "More from my library": the same call with
        // Filter.RequireInLibrary and DisableEquivalenceBasedDuplicateHandling (the client's
        // artistdetails sets disable_equivalence_based_duplicate_handling; Roon.Broker.Mobile ArtistPage
        // "library_albums" sends the same pair). Library copies only: "Neko Hacker Ⅲ: あたらしい".
        // Verified: MainAlbums = the lab's Overview rows in order (wotoha: jelly girl, WotoHacker
        // The Best, 再現星, にもーさく; Neko Hacker: Neko Hacker, II: Stray, WotoHacker, Ⅲ: あたらしい, ...).
        performerAlbums(lite, key, "libraryGroups", true, true);
        // Overview "Tracks": POPULAR | MY LIBRARY (client artist_detail.toptracks_tab_*).
        section("GetOneBoxPerformerTopTracksV2", "ResultCallback<PerformerTopTracks>",
                [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            auto tracksIn = [&](const std::string &field) {
                Json rows = Json::array();
                for (const RoonObject *t : g.resolveItems(g.object(v[field].refOid()))) {
                    if (t->str("Title").empty()) { *complete = false; continue; }
                    rows.push_back(trackRow(g, *t));
                }
                return rows;
            };
            Json popular = tracksIn("Popular");
            Json inLibrary = tracksIn("InLibrary");
            Json out = Json::object();
            out["popularTracks"] = popular;
            out["libraryTracks"] = inLibrary;
            return out;
        });
        section("GetOneBoxPerformerNewReleases", "ResultCallback<DataList<AlbumWithExtras>>",
                [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json rows = Json::array();
            const RoonObject *list = g.object(v.refOid());
            for (const Value &x : itemsOf(list)) {
                const RoonObject *a = g.object(x["Album"].refOid());
                if (!a || a->str("Title").empty()) { *complete = false; continue; }
                Json row = albumCard(g, *a);
                row["review"] = loom::base::simplified(plainCredits(x["Review"]["Text"].toString()));
                rows.push_back(row);   // all of them: the strip's view-all page shows the whole list
            }
            Json out = Json::object();
            out["newReleases"] = rows;
            return out;
        });
        section("GetOneBoxPerformerRecommendedAlbums", "ResultCallback<PerformerRecommendedAlbums>",
                [albumsIn](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json out = Json::object();
            out["recommended"] = albumsIn(g, v["RecommendedAlbums"].refOid(), complete);
            out["latest"] = albumsIn(g, v["LatestAlbums"].refOid(), complete);
            out["appearsOn"] = albumsIn(g, v["AppearsOnAlbums"].refOid(), complete);
            return out;
        });
        section("GetOneBoxSimilarPerformers", "ResultCallback<DataList<PerformerWithExtras>>",
                [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json rows = Json::array();
            const RoonObject *list = g.object(v.refOid());
            for (const Value &w : itemsOf(list)) {   // PerformerWithExtras {Performer, Touchstones, ...}
                const RoonObject *p = g.object(w["Performer"].refOid());
                if (!p || p->str("Name").empty()) { *complete = false; continue; }
                Json row = artistRow(g, *p);
                const Json nm = jget(row, "name");
                row["title"] = nm;
                std::vector<std::string> like;
                const RoonObject *touch = g.object(w["Touchstones"].refOid());
                if (!touch && w["Touchstones"].refOid())
                    *complete = false;
                for (const Value &t : itemsOf(touch))
                    if (!t.toString().empty() && like.size() < 3)
                        like.push_back(t.toString());
                if (!like.empty())
                    row["subtitle"] = "If you like "
                        + (like.size() == 1 ? like.front()
                           : like.size() == 2 ? like.front() + " and " + like.back()
                           : loom::base::join(std::vector<std::string>(like.begin(), like.end() - 1), ", ") + ", and " + like.back());
                rows.push_back(row);
            }
            Json out = Json::object();
            out["similar"] = rows;
            return out;
        });
        section("GetOneBoxPerformerNotableBandMembers", "ResultCallback<DataList<PerformerLite>>",
                [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json rows = Json::array();
            for (const RoonObject *p : g.resolveItems(g.object(v.refOid()))) {
                if (p->str("Name").empty()) { *complete = false; continue; }
                Json row = artistRow(g, *p);
                const Json nm = jget(row, "name");
                row["title"] = nm;
                rows.push_back(row);
            }
            Json out = Json::object();
            out["members"] = rows;
            return out;
        });
    }, merge, [this](uint64_t oid) {
        if (m_artistOid)   // the PerformerLite comes first
            m_artistFull = oid;
    });
}

// Library::GetPerformerLite(long) -> GetPerformer(PerformerBase): the artist header (name, native
// name, photo/banner/avatar, facts) and the bio in the user's editorial-source order. Shared by the
// artist page and Now Playing. Every piece goes to sink() while wanted() still holds; onLite() gets
// the PerformerLite for callers that load more (the artist page's sections). Both objects are
// retained and handed to retained() so the caller can give them back.
void LiveSource2::fetchArtistHead(const std::string &key, std::function<bool()> wanted, std::function<void(uint64_t)> onLite,
                                  std::function<void(const Json &)> sink, std::function<void(uint64_t)> retained)
{
    const auto alive = m_life.guard();
    const uint64_t library = m_session->serviceOid("Library");
    m_session->call(library, "Library", "GetPerformerLite", {"long", "ResultCallback<PerformerLite>"},
                    Args().int64(loom::base::parseUInt64(key).value_or(0)).data(),
                    [this, alive, key, library, wanted, onLite, sink, retained](const CallResult &r) {
        if (!alive || !wanted())
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {   // Roon's performer_status texts (docs "Detail pages")
            sink(withLoadStatus("artist", Json::object(), r.success ? std::string("NotFound") : r.status, 0));
            return;
        }
        const uint64_t lite = v.refOid();
        m_session->retain(lite);
        retained(lite);
        onLite(lite);
        m_session->call(library, "Library", "GetPerformer", {"PerformerBase", "ResultCallback<Performer>"}, Args().ref(lite).data(),
                        [this, alive, key, wanted, sink, retained](const CallResult &r2) {
            if (!alive || !wanted())
                return;
            const Value pv = r2.success ? m_session->graph().decodeReturnValue(r2.payload) : Value();
            if (!pv.isRef()) {
                sink(withLoadStatus("artist", Json::object(), r2.success ? std::string("NotFound") : r2.status, 0));
                return;
            }
            const uint64_t oid = pv.refOid();
            m_session->retain(oid);
            retained(oid);
            // Bio: Library::GetLocalizedEntityText(Sooid? external, long id, "biography", sources) with the
            // user's editorial sources in order (artist kinds only); the first text Roon has wins.
            std::vector<std::string> sources;
            for (const std::string &s : m_roon.editorialSources())
                if (s.starts_with("Wikipedia:") || s.starts_with("Rovi-artists:"))
                    sources.push_back(s);
            auto askBio = [this, alive, key, oid, sources, wanted, sink] {
                if (!wanted())
                    return true;
                const RoonObject *p = m_session->graph().object(oid);
                const Bytes external = p ? p->field("ExternalPerformerId").toByteArray() : Bytes();
                if (external.empty())
                    return false;
                entityText(external, loom::base::parseUInt64(key).value_or(0), "biography", sources, [wanted, sink](const Json &texts) {
                    if (wanted()) {
                        Json bio = jat(texts, 0);
                        if (!bio.is_object())
                            bio = Json::object();
                        Json add = Json::object();
                        add["bio"] = bio;
                        add["bioSources"] = texts;
                        sink(add);
                    }
                });
                return true;
            };
            if (!askBio()) {
                auto tries = std::make_shared<int>(0);
                whileFlushed(m_session->graph().flushed, alive, [askBio, tries] { return askBio() || ++*tries > 10; });
            }
            auto fill = [this, key, oid, wanted, sink] {
                if (!wanted())
                    return true;
                const ObjectGraph &g = m_session->graph();
                const RoonObject *p = g.object(oid);
                if (!p || p->str("Name").empty())
                    return false;
                std::string image = imageKeyOf(g, *p, "Photo");
                if (image.empty())
                    image = imageKeyOf(g, *p, "Avatar");
                Json head = Json::object();
                head["key"] = key;
                head["name"] = performerName(*p);
                {
                    const std::string native = nativeName(p->field("LocalizedName"));
                    head["nativeName"] = native == performerName(*p) ? std::string() : native;
                }
                head["image"] = image;
                // Roon's artist header: the 16:7 Photo as a banner, the Avatar as the circle.
                head["banner"] = imageKeyOf(g, *p, "Photo");
                head["avatar"] = imageKeyOf(g, *p, "Avatar");
                head["country"] = p->str("Country");
                head["from"] = p->str("BirthPlace");
                // Roon's facts row: Born/Formed, Also known as, Member of, Around the web.
                {
                    std::string born;
                    const Bytes b = p->field("BirthDate").toByteArray();
                    if (!b.empty()) {
                        BinaryReader dr(b);
                        const uint32_t n = dr.flexInt();
                        const loom::base::Date d{int(n >> 16), int((n >> 8) & 255), int(n & 255)};
                        born = d.isValid() ? loom::base::localeDateFormat(d, "d MMMM yyyy")
                               : (n >> 16) > 1000 ? std::to_string(n >> 16) : std::string();
                    }
                    head["born"] = born;
                }
                // Roon's composer facts: "Died 14 April 1759 (aged 74)" + place.
                {
                    std::string died;
                    const Ymd d = ymdOf(p->field("DeathDate"));
                    if (d.y > 0) {
                        const Ymd b = ymdOf(p->field("BirthDate"));
                        died = monthYear(d);
                        if (b.y > 0) {
                            int age = d.y - b.y;
                            if (b.m > 0 && d.m > 0 && (d.m < b.m || (d.m == b.m && d.d > 0 && b.d > 0 && d.d < b.d)))
                                --age;
                            died += std::format(" (aged {})", age);
                        }
                    }
                    head["died"] = died;
                }
                head["diedPlace"] = p->str("DeathPlace");
                // artistdetails.broo:2864 `agedtext`: " (aged N)" after Born / Died, for an Individual with a birth date.
                {
                    const int age = performerAge(*p);
                    head["age"] = age;
                    head["agedText"] = age >= 0 ? std::format(" (aged {})", age) : std::string();
                }
                // artist_detail.tag_genre_row: the performer's tags (PerformerLite.PerformerTags; ComposerTags for the composer
                // page), and roon_performer_id.
                head["tags"] = tagChips(g, p->ref("PerformerTags"));
                head["composerTags"] = tagChips(g, p->ref("ComposerTags"));
                head["roonPerformerId"] = p->field("RoonPerformerId").isValid() && p->field("RoonPerformerId").toLongLong() != 0
                                              ? p->field("RoonPerformerId").toString() : std::string();
                {
                    const RoonObject *members = g.object(p->ref("Members"));
                    head["isGroup"] = p->field("Ensembleness").toDouble() > 0.5 || (members && !members->items.empty());
                }
                {
                    std::vector<std::string> names;
                    for (const RoonObject *o : g.resolveItems(g.object(p->ref("AlsoPerformedAs"))))
                        if (!o->str("Name").empty())
                            names.push_back(performerName(*o));
                    head["aka"] = loom::base::join(names, ", ");
                }
                {
                    Json rows = Json::array();
                    for (const RoonObject *o : g.resolveItems(g.object(p->ref("MemberOf"))))
                        if (!o->str("Name").empty())
                            rows.push_back(Json{{"key", std::to_string(o->field("PerformerId").toULongLong())},
                                                {"name", performerName(*o)}});
                    head["memberOf"] = rows;
                }
                {
                    Json rows = Json::array();
                    const RoonObject *l = g.object(p->ref("RelatedUrls"));
                    for (const Value &u : itemsOf(l)) {
                        const std::string url = (u.isMap() && !u.mapRef().empty()) ? u["Url"].toString() : u.toString();
                        if (url.starts_with("http"))
                            rows.push_back(url);
                    }
                    head["links"] = rows;
                }
                {
                    Json rows = Json::array();
                    std::vector<std::string> seen;
                    const RoonObject *gl = g.object(p->ref("Genres"));
                    for (const Value &gv : itemsOf(gl)) {
                        const std::string s = loom::base::trimmed(gv.toString());
                        if (!s.empty() && std::find(seen.begin(), seen.end(), s) == seen.end()) {
                            seen.push_back(s);
                            rows.push_back(s);
                        }
                    }
                    head["genres"] = rows;
                }
                artistRelatives(g, *p, head);   // relatives, related artists, status (LiveDetail2.cpp)
                sink(head);
                return false;
            };
            // For as long as somebody looks at it: the Core answers with what it has, and the rest (pictures, relatives) comes
            // when it does, seconds later for an artist nobody has opened in a while.
            auto reads = std::make_shared<std::vector<ObjectGraph::Read>>();
            const auto run = [this, fill, reads] {
                const ObjectGraph::ReadLog log(m_session->graph(), reads.get());
                return fill();
            };
            if (!run())
                whileFlushed(m_session->graph().flushed, alive, [this, run, reads, wanted] {
                    return !wanted() || (!m_session->graph().current(*reads) && run());
                });
        }, 15000);
    }, 15000);
}

// An Album's review: GetLocalizedEntityText(ExternalAlbumId, AlbumId, "review") with the album-kind
// editorial sources in her order. false = no external id (yet), nothing was asked.
bool LiveSource2::albumReview(const RoonObject &album, std::function<void(const Json &)> done)
{
    const Bytes external = album.field("ExternalAlbumId").toByteArray();
    if (external.empty())
        return false;
    std::vector<std::string> sources;
    for (const std::string &src : m_roon.editorialSources())
        if (src.starts_with("Wikipedia:") || src.starts_with("Rovi-albums:"))
            sources.push_back(src);
    entityText(external, album.field("AlbumId").toULongLong(), "review", sources, std::move(done));
    return true;
}

// Run ask() now and after each FLUSH until it reports done (at most `tries` times).
void LiveSource2::untilDone(std::function<bool()> ask, int tries)
{
    if (ask())
        return;
    auto left = std::make_shared<int>(tries);
    whileFlushed(m_session->graph().flushed, m_life.guard(), [ask, left] { return ask() || --*left <= 0; });
}

void LiveSource2::setNowPlayingDetails(bool on)
{
    m_npDetails = on;
    if (on)
        followZone();
}

// Now Playing's Artist photo / Bio (the artist head), Review (the album's) and Composition
// (the work's description) for what plays. Read-only calls only.
void LiveSource2::loadNowPlayingDetails(uint64_t track, const std::string &artistKey)
{
    const auto alive = m_life.guard();
    const uint64_t library = m_session->serviceOid("Library");
    if (artistKey != jstr(m_roon.nowPlayingArtist(), "key")) {
        for (uint64_t o : m_npArtistRetained)
            m_session->release(o);
        m_npArtistRetained.clear();
        m_roon.setNowPlayingArtist(artistKey.empty() ? Json::object() : Json::object({{"key", artistKey}}));
        if (!artistKey.empty()) {
            auto wanted = [this, alive, artistKey] { return alive && keyIs(m_roon.nowPlayingArtist(), artistKey); };
            fetchArtistHead(artistKey, wanted, [](uint64_t) {}, [this, wanted](const Json &add) {
                if (!wanted())
                    return;
                Json a = m_roon.nowPlayingArtist();
                mergeInto(a, add);
                m_roon.setNowPlayingArtist(a);
            }, [this, alive](uint64_t oid) {
                if (alive)
                    m_npArtistRetained.push_back(oid);
            });
        }
    }
    if (track == m_npDetailsTrack)
        return;
    for (uint64_t o : m_npTrackRetained)
        m_session->release(o);
    m_npTrackRetained.clear();
    m_npExtra = Json::object();
    m_npDetailsTrack = track;
    loadNowPlayingFile();   // prop nowPlayingFile (LiveDetail2.cpp)
    const ObjectGraph &g = m_session->graph();
    const RoonObject *t = g.object(track);
    if (!t)
        return;
    auto put = [this, alive, track](const std::string &k, const Json &v) {
        if (!alive || m_npDetailsTrack != track)
            return;
        m_npExtra[k] = v;
        Json info = m_roon.nowPlayingInfo();
        if (!info.is_object())
            info = Json::object();
        info[k] = v;
        m_roon.setNowPlayingInfo(info);
    };
    // Library::<method>(<arg> lite, cb<full>) -> retain the full object, then ask(oid) on FLUSHes.
    auto full = [this, alive, track, library](const std::string &method, const std::string &argType, const std::string &ret, uint64_t lite,
                                              std::function<bool(uint64_t)> ask) {
        m_session->call(library, "Library", method, {argType, ret}, Args().ref(lite).data(),
                        [this, alive, track, ask](const CallResult &r) {
            if (!alive || !r.success || m_npDetailsTrack != track)
                return;
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            if (!v.isRef())
                return;
            const uint64_t oid = v.refOid();
            m_session->retain(oid);
            m_npTrackRetained.push_back(oid);
            untilDone([this, alive, track, ask, oid] { return !alive || m_npDetailsTrack != track || ask(oid); }, 10);
        }, 15000);
    };
    // Review: the album page's path (GetAlbum -> Album.ExternalAlbumId -> "review").
    if (const RoonObject *album = g.object(t->ref("Album")))
        full("GetAlbum", "AlbumBase", "ResultCallback<Album>", album->oid, [this, put](uint64_t oid) {
            const RoonObject *al = m_session->graph().object(oid);
            return al && albumReview(*al, [put](const Json &texts) { put("review", texts); });
        });
    // Composition: TrackLite.Performance -> PerformanceLite.Work -> GetWork(WorkBase) -> Work
    // {ExternalWorkId, WorkId} -> GetLocalizedEntityText(..., "description", sources), as Roon's
    // client asks (brooexposure_BROKERWork.method_get_localized_description, with every enabled
    // editorial source). From the decompiled client; not yet seen answered on the wire.
    const RoonObject *perf = g.object(t->ref("Performance"));
    if (const RoonObject *work = perf ? g.object(perf->ref("Work")) : nullptr) {
        const std::string title = work->str("Title");
        full("GetWork", "WorkBase", "ResultCallback<Work>", work->oid, [this, put, title](uint64_t oid) {
            const RoonObject *w = m_session->graph().object(oid);
            const Bytes external = w ? w->field("ExternalWorkId").toByteArray() : Bytes();
            if (external.empty())
                return false;
            entityText(external, w->field("WorkId").toULongLong(), "description", m_roon.editorialSources(),
                       [put, title](const Json &texts) {
                if (!texts.empty()) {
                    Json comp = Json::object();
                    comp["title"] = title;
                    comp["texts"] = texts;
                    put("composition", comp);
                }
            });
            return true;
        });
    }
}

void LiveSource2::trackAction(uint64_t oid, const std::string &action)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *t = g.object(oid);
    if (!t) {
        m_roon.notify("That track isn't loaded any more; open it again.");
        return;
    }
    const std::string title = t->str("Title");
    const uint64_t library = m_session->serviceOid("Library");
    const auto alive = m_life.guard();
    auto done = [this, alive](const std::string &ok, const std::string &failed) {
        return [this, alive, ok, failed](const CallResult &r) {
            if (alive)
                m_roon.notify(r.success ? ok : loom::base::replaceAll(failed, "%1", r.status));
        };
    };

    if (action == "menu") {
        itemMenu("track", oid, Json::object());
        return;
    }
    if (action == "now" || action == "next" || action == "queue") {
        play("PlayTrack", std::vector<std::string>{"TrackBase"}, Args().ref(oid).data(), action, title);
        return;
    }
    if (action == "radio") {
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon.notify(kNoZoneText);
            return;
        }
        const Bytes swim = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.SwimParameters",
                                       {{"Tracks", Value(refListMember({oid}))}});
        m_session->call(m_session->serviceOid("Transport"), "Transport", "PlaySwim",
                        {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
                        Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim,
                        [this, alive, title](const CallResult &r) {
            if (alive && !r.success)
                m_roon.notify(std::format("Roon couldn't start radio from {} ({}).", title, r.status));
        }, 15000);
        return;
    }
    if (action == "favorite" || action == "unfavorite") {
        // FavoriteOrBan(Sooid, IEnumerable<TrackBase>, FavoriteBanState) with a TrackLink
        // {TrackId, Broker, Source} per item, as deep-roon's working roon_favorite sends it.
        Fields link{{"TrackId", t->field("TrackId")},
                    {"Broker", Value(m_session->serviceOid("Broker"))}};
        if (t->fields.contains("Source"))
            link.push_back({"Source", t->field("Source")});
        const Bytes item = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.TrackLink", link);
        const bool on = action == "favorite";
        m_session->call(library, "Library", "FavoriteOrBan",
                        {"Sooid", "IEnumerable<TrackBase>", "FavoriteBanState", "ResultCallback"},
                        Args().sooid(m_session->profileId()).collection(std::vector<Bytes>{item}).enumValue(on ? 1 : 0).data(),
                        [this, alive, oid, on, title](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon didn't change the heart ({}).", r.status));
                return;
            }
            const std::string oidStr = std::to_string(oid);
            // Update the heart in the open album's track list (flat rows and work-grouped rows).
            Json al = m_roon.album();
            Json tracks = loom::daemon2::asArray(jget(al, "tracks"));
            bool alChanged = false;
            for (Json &tv : tracks) {
                Json tm = loom::daemon2::asObject(tv);
                if (jstr(tm, "oid") == oidStr) {
                    tm["favorite"] = on;
                    tv = tm;
                    alChanged = true;
                } else if (jhas(tm, "rows")) {
                    Json rows = loom::daemon2::asArray(jget(tm, "rows"));
                    bool groupChanged = false;
                    for (Json &rv : rows) {
                        Json rm = loom::daemon2::asObject(rv);
                        if (jstr(rm, "oid") == oidStr) {
                            rm["favorite"] = on;
                            rv = rm;
                            groupChanged = true;
                        }
                    }
                    if (groupChanged) {
                        tm["rows"] = rows;
                        tv = tm;
                        alChanged = true;
                    }
                }
            }
            if (alChanged) {
                al["tracks"] = tracks;
                m_roon.setAlbum(al);
            }
            // Update the heart on Now Playing if this is the playing track.
            Json np = m_roon.nowPlayingInfo();
            if (jstr(np, "oid") == oidStr || (m_lyricsTrack && m_lyricsTrack == oid)) {
                np["favorite"] = on;
                if (on)
                    np["banned"] = false;
                m_roon.setNowPlayingInfo(np);
            }
            m_roon.notify(on ? std::format("Added {} to favourites.", title)
                             : std::format("Removed {} from favourites.", title));
        }, 15000);
        return;
    }
    if (action == "listenLater") {
        // SetListenLaterState(Sooid, TrackBase, ListenLaterState Pending = 1)
        m_session->call(library, "Library", "SetListenLaterState",
                        {"Sooid", "TrackBase", "ListenLaterState", "ResultCallback"},
                        Args().sooid(m_session->profileId()).ref(oid).enumValue(1).data(),
                        done(std::format("Added {} to Listen Later.", title), "Roon didn't add it to Listen Later (%1)."), 15000);
        return;
    }
    if (action == "lyrics") {
        m_session->call(library, "Library", "GetLyrics",
                        {"TrackBase", "ResultCallback<Lyrics>"}, Args().ref(oid).data(),
                        [this, alive, title](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon has no lyrics for {}.", title));
                return;
            }
            const Value m = m_session->graph().decodeReturnValue(r.payload);
            std::string text = m["Text"].toString();
            if (text.empty()) {   // only timed lyrics: drop the [mm:ss.xx] stamps
                static const std::regex stamp(R"(\[[0-9:.]+\])");
                text = loom::base::trimmed(std::regex_replace(m["LRC"].toString(), stamp, ""));
            }
            Json sheet = Json::object();
            sheet["kind"] = "lyrics";
            sheet["title"] = title;
            sheet["text"] = text;
            sheet["footer"] = m["Author"].toString();
            // win_lyrics: the byline "-" author " (" publisher ")" and LyricFind's credit (docs "Detail pages").
            const std::string author = m["Author"].toString(), publisher = m["Publisher"].toString();
            sheet["author"] = author;
            sheet["publisher"] = publisher;
            sheet["byline"] = author.empty() ? std::string() : "-" + author + (publisher.empty() ? std::string() : " (" + publisher + ")");
            sheet["licensedBy"] = "Lyrics Licensed & Provided by LyricFind";
            sheet["licenseUrl"] = "http://www.lyricfind.com";
            m_roon.setTrackSheet(sheet);
        }, 15000);
        return;
    }
    if (action == "credits") {
        Json credits = Json::array();
        if (const RoonObject *list = g.object(t->ref("Credits")))
            for (const Value &c : list->items) {
                const RoonObject *p = g.object(c["Performer"].refOid());
                if (!p)
                    continue;
                // win_track_credits: "Composers and performers" and "Production" (CreditType Production = 6) apart.
                const int type = c["Type"].toInt();
                credits.push_back(Json{{"key", std::to_string(p->field("PerformerId").toULongLong())},
                                       {"oid", std::to_string(p->oid)},
                                       {"name", performerName(*p)},
                                       {"role", c["Role"].toString()},
                                       {"type", type},
                                       {"section", type == 6 ? "Production" : "Composers and performers"}});
            }
        Json sheet = Json::object();
        sheet["kind"] = "credits";
        sheet["title"] = title;
        sheet["credits"] = credits;
        // "Track credits for" + title, "on " + album, "by" + main performers; "Release information" (labels, and the album
        // page's country / product code / catalog number when it is the open album).
        if (const RoonObject *al = g.object(t->ref("Album"))) {
            sheet["albumKey"] = std::to_string(al->field("AlbumId").toULongLong());
            sheet["albumTitle"] = albumTitle(*al);
            Json release = Json::array();
            std::vector<std::string> labels;
            if (const RoonObject *ll = g.object(al->ref("Labels")))
                for (const Value &l : ll->items)
                    if (!l.toString().empty())
                        labels.push_back(l.toString());
            for (const std::string &l : labels)
                release.push_back(Json{{"role", "Label"}, {"name", l}, {"label", true}});
            const RoonObject *full = m_albumOid ? g.object(m_albumOid) : nullptr;
            if (full && full->field("AlbumId").toULongLong() == al->field("AlbumId").toULongLong()) {
                const std::pair<const char *, const char *> facts[] = {{"Country", "Country"}, {"ProductCode", "Product code"},
                                                                       {"CatalogNumber", "Catalog number"}};
                for (const auto &[field, role] : facts)
                    if (!full->str(field).empty())
                        release.push_back(Json{{"role", role}, {"name", full->str(field)}});
            }
            sheet["releaseInformation"] = release;
        }
        bool creditsComplete = true;
        sheet["mainPerformers"] = jget(creditsOf(g, *t, &creditsComplete), "mainPerformers");
        m_roon.setTrackSheet(sheet);
        return;
    }
}

// Queue::GetItems(ResultCallback<IList<TransportItem>>) on the zone's Queue object
// (deep-roon zones.ts): int + flexInt(n) + n flexLong oids; CurrentItemIndex on the Queue.
void LiveSource2::oneBox(const std::string &method, const std::string &argType, uint64_t target, const std::string &ret, OneBoxRead read,
                         std::function<void(const Json &)> apply)
{
    oneBoxCall(method, std::vector<std::string>{argType, "Sooid", ret}, Args().ref(target).sooid(m_session->profileId()).data(), read, apply);
}

void LiveSource2::oneBoxCall(const std::string &method, const std::vector<std::string> &types, const Bytes &args, OneBoxRead read,
                             std::function<void(const Json &)> apply)
{
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", method, types,
                    args, [this, alive, read, apply](const CallResult &r) {
        if (!alive || !r.success)
            return;
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        if (v.isRef())
            m_session->retain(v.refOid());
        else if (v.isMap())
            for (const auto &entry : v.mapRef())
                if (entry.second.isRef())
                    m_session->retain(entry.second.refOid());
        auto fill = [this, read, apply, v] {
            bool complete = true;
            apply(read(m_session->graph(), v, &complete));
            return complete;
        };
        if (!fill()) {
            auto tries = std::make_shared<int>(0);
            whileFlushed(m_session->graph().flushed, alive, [fill, tries] { return fill() || ++*tries > 20; });
        }
    }, 20000);
}

void LiveSource2::entityText(const Bytes &external, uint64_t id, const std::string &kind, const std::vector<std::string> &sources,
                             std::function<void(const Json &)> done)
{
    std::vector<Bytes> list;
    for (const std::string &src : sources)
        list.push_back(Args().str(src).data());
    const std::map<std::string, std::string> names = m_roon.editorialSourceNames();
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetLocalizedEntityText",
                    {"Sooid?", "long", "string", "IList<string>", "ResultCallback<LocalizedDescriptionContainer>"},
                    Args().sooid(external).int64(id).str(kind).collection(list).data(),
                    [this, alive, sources, names, done](const CallResult &r) {
        if (!alive || !r.success)
            return;
        const ObjectGraph &g = m_session->graph();
        // LocalizedDescriptionContainer comes inline: {Blobs: @list, Images}; the blobs are inline
        // LocalizedDescriptionText {Language, Source, SourceUrl, Text (markdown)}.
        const Value v = g.decodeReturnValue(r.payload);
        uint64_t blobs = 0;
        if (v.isRef()) {
            if (const RoonObject *c = g.object(v.refOid()))
                blobs = c->ref("Blobs");
        } else {
            blobs = v["Blobs"].refOid();
        }
        std::vector<std::pair<int, Json>> ranked;
        const RoonObject *listObj = g.object(blobs);
        for (const Value &b : itemsOf(listObj)) {
            const std::string text = loom::base::trimmed(b["Text"].toString());
            if (text.empty())
                continue;
            const std::string src = b["Source"].toString();
            const std::string lang = b["Language"].toString();
            const std::string idStr = src + ':' + lang;
            int rank = -1;
            for (size_t i = 0; i < sources.size(); ++i)
                if (sources[i] == idStr) {
                    rank = int(i);
                    break;
                }
            for (int i = 0; rank < 0 && i < int(sources.size()); ++i)   // Rovi-* sources answer as e.g. "Rovi"
                if (sources[i].starts_with(src) && sources[i].ends_with(':' + lang))
                    rank = i;
            const auto found = names.find(rank >= 0 ? sources[rank] : idStr);
            std::string name = found != names.end() ? found->second : std::string();
            if (name.empty())
                name = src.starts_with("Rovi") ? std::string("TiVo") : idStr;
            Json entry = Json::object();
            entry["text"] = markdownCredits(text);
            entry["source"] = name;
            entry["url"] = b["SourceUrl"].toJson();
            entry["author"] = b["Author"].toJson();
            // Roon's localized text picker ("About this album" languages) and "Mentioned in this review" (docs "Detail pages").
            entry["language"] = lang;
            entry["sourceId"] = idStr;
            entry["mentions"] = textMentions(text);
            entry["links"] = textLinks(text);   // the in-text links, works included (translate_work_link)
            ranked.push_back({rank < 0 ? 1000 : rank, std::move(entry)});
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        Json out = Json::array();
        for (const auto &e : ranked)
            out.push_back(e.second);
        done(out);
    }, 15000);
}

void LiveSource2::untilComplete(std::function<bool()> fill, int maxTries)
{
    auto reads = std::make_shared<std::vector<ObjectGraph::Read>>();
    const auto run = [fill = std::move(fill), reads, graph = &m_session->graph()] {
        const ObjectGraph::ReadLog log(*graph, reads.get());
        return fill();
    };
    if (run())
        return;
    whileFlushed(m_session->graph().flushed, m_life.guard(), [run, reads, graph = &m_session->graph(), tries = 0, maxTries]() mutable {
        return (!graph->current(*reads) && run()) || ++tries > maxTries;
    });
}

void LiveSource2::mergeArtist(const std::string &key, Json add)
{
    if (keyIs(m_roon.artist(), key))
        m_roon.props().merge("artist", std::move(add));
}

std::function<void()> LiveSource2::fillRows(RowFill fill)
{
    struct State {
        RowFill fill;
        std::vector<uint64_t> ids;
        std::unordered_map<uint64_t, Json> made;
        std::vector<ObjectGraph::Read> waiting;   // what the list and the rows that aren't here were looked for in
        const ObjectGraph *graph = nullptr;
        size_t at = 0;
        int flushes = 0;
        bool missing = false, inPass = false, queued = false, again = false, done = false;
        loom::base::ScopedConnection conn;
        std::function<void()> queue;

        void end()
        {
            done = true;
            conn.disconnect();
        }
        void look()   // which rows there are; making them is for a turn
        {
            again = missing = false;
            at = 0;
            ids.clear();
            const ObjectGraph::ReadLog log(*graph, &waiting);
            inPass = fill.list(ids);
            if (inPass)
                queue();
        }
        void show(bool complete, bool last)
        {
            std::vector<Json> rows(ids.size());
            for (size_t i = 0; i < ids.size(); ++i) {
                const auto it = made.find(ids[i]);
                if (it != made.end())
                    rows[i] = last ? std::move(it->second) : it->second;
                else if (fill.inOrder)
                    break;
            }
            fill.show(std::move(rows), complete);
        }
    };
    const auto st = std::make_shared<State>();
    st->fill = std::move(fill);
    const auto life = m_life.guard();
    const ObjectGraph *graph = &m_session->graph();
    const auto turn = [this, graph](const std::shared_ptr<State> &st) {
        st->queued = false;
        if (st->done)
            return;
        if (!m_session || &m_session->graph() != graph || !st->fill.wanted()) {
            st->end();
            return;
        }
        if (!st->inPass) {
            st->look();
            return;
        }
        const uint64_t until = loom::base::Loop::nowUsec() + 30000;
        for (bool first = true; st->at < st->ids.size(); ++st->at) {
            const uint64_t id = st->ids[st->at];
            if (st->made.contains(id))
                continue;
            if (!std::exchange(first, false) && loom::base::Loop::nowUsec() >= until) {
                st->queue();
                return;
            }
            if (std::optional<Json> row = st->fill.row(st->at, id)) {
                st->made.emplace(id, std::move(*row));
                continue;
            }
            st->missing = true;
            std::vector<ObjectGraph::Read> reads;
            {
                const ObjectGraph::ReadLog log(*graph, &reads);
                st->fill.row(st->at, id);
            }
            st->waiting.insert(st->waiting.end(), reads.begin(), reads.end());
            if (st->fill.inOrder)
                break;
        }
        st->inPass = false;
        const bool complete = !st->missing;
        if (!complete && (st->again || !graph->current(st->waiting))) {   // some came while this was at work
            st->queue();
            return;
        }
        st->show(complete, complete);
        if (complete)
            st->end();
    };
    // What waits for a FLUSH or for its turn keeps the state, nothing else does.
    st->queue = [this, turn, life, weak = std::weak_ptr(st)] {
        if (const auto st = weak.lock(); st && !std::exchange(st->queued, true))
            m_loop.invokeLater([turn, st] { turn(st); }, life);
    };
    st->graph = graph;
    st->conn = m_session->graph().flushed.scoped([st, life, graph] {
        if (!life || st->inPass || st->queued)
            return;
        if (!st->fill.wanted()) {
            const auto hold = st;
            hold->end();
        } else if (!graph->current(st->waiting)) {
            st->look();
        } else if (++st->flushes == 40 && !st->ids.empty()) {
            st->show(true, false);   // what isn't here by now may never come: no spinner for it
        }
    });
    st->look();
    return [weak = std::weak_ptr(st), life] {
        const auto st = weak.lock();
        if (!life || !st || st->done)
            return;
        st->again = true;
        st->queue();
    };
}

} // namespace loom::daemon2
