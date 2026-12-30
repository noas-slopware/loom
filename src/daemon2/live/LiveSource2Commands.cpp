// LiveSource::handleCommand without Qt (src/daemon/LiveSource.cpp lines 4730-6221): the dispatcher for
// every command the frontends send. The order of the tests is the Qt order, the first match wins; the
// commands other files own (focus, views, more, edit, core settings, discover, storage, radio, updates,
// folders, muse) are tried at the same places.
#include "LiveSource2.h"
#include "LiveEditors2.h"
#include "LiveNpEssentials2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/LibraryPrefs.h"
#include "roon2/intern/PlaylistCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/TagCalls.h"
#include "roon2/intern/Wire.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Loop.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <set>

namespace loom::daemon2 {
using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::IniSettings;
using loom::base::Json;
using loom::base::Timer;

namespace {

// args.value(key).toString().toULongLong(): the oid strings of the IPC.
uint64_t oidArg(const Json &args, std::string_view key)
{
    return loom::base::parseUInt64(loom::base::jstr(args, key)).value_or(0);
}

bool hasSuffix(const std::string &s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool hasText(const std::string &s, std::string_view needle)
{
    return s.find(needle) != std::string::npos;
}

// QString::arg(status) on the "...(%1)." texts the failure messages are written as.
std::string withStatus(const std::string &text, const std::string &status)
{
    return loom::base::replaceAll(text, "%1", status);
}

} // namespace

void LiveSource2::rememberPage(const std::string &command, const Json &args)
{
    static const std::set<std::string> pages{"openAlbum", "openArtist", "openWork", "openGenre", "openPlaylist", "openTag", "openFolder",
                                             "search", "genreAlbums", "genreArtists", "discoverLoad", "loadTags"};
    using loom::base::jstr;
    if (command == "discoverClear")
        m_openPages.erase("discoverLoad");
    else if (command == "loadList")
        m_openPages[command + ":" + jstr(args, "name")] = {command, args};
    else if (pages.contains(command))
        m_openPages[command] = {command, args};
}

// The playlist that was open on the connection before this one, as soon as the Core has sent it.
void LiveSource2::reopenPlaylist()
{
    if (!m_playlistWait.isActive())
        return;
    for (const RoonObject *p : m_session->graph().byType("Playlist"))
        if (loom::base::toHex(p->field("PlaylistId").toByteArray()) == m_playlistId) {
            const bool onlyDuplicates = loom::base::jbool(m_roon.playlistInfo(), "onlyDuplicates");
            const std::string was = loom::base::jstr(m_roon.playlistInfo(), "oid");
            handleCommand("openPlaylist", Json{{"oid", std::to_string(p->oid)}, {"onlyDuplicates", onlyDuplicates}});
            m_roon.props().merge("playlistInfo", Json{{"was", was}});   // for a page that remembers the number it was opened by
            return;
        }
}

void LiveSource2::reloadPages()
{
    using loom::base::jstr;
    if (!m_session || m_session->state() != Session::State::Ready)
        return;   // onReady asks for the pages opened meanwhile
    const auto open = m_openPages;   // each one is remembered again as it goes
    for (const auto &[id, page] : open) {
        Json args = page.second;
        // Asked for by object: by its key now, for the object may be gone.
        if (page.first == "openArtist" && jstr(args, "key").empty())
            args = Json{{"key", jstr(m_roon.artist(), "key")}};
        else if (page.first == "openGenre" && jstr(args, "name").empty())
            args = Json{{"name", jstr(m_roon.genre(), "name")}};
        else if (page.first == "openPlaylist" && !m_playlistOid && !m_playlistId.empty()) {
            m_roon.props().merge("playlistInfo", Json{{"status", "InProgress"}, {"statusText", ""}});
            m_playlistWait.start(10000);
            reopenPlaylist();
            continue;
        }
        else if (page.first == "openPlaylist" && m_playlistOid && jstr(args, "oid") != std::to_string(m_playlistOid))
            continue;
        if ((page.first == "openArtist" && jstr(args, "key").empty()) || (page.first == "openGenre" && jstr(args, "name").empty()))
            continue;
        if (page.first == "openGenre")
            m_genreName.clear();   // its album or artist grid, asked for before it, has set the name: openGenre would take the page as loaded
        handleCommand(page.first, args);
    }
    if (m_folderOid)
        publishFolder();   // the same folder only runs its query again: its heart is the profile's too
}

void LiveSource2::handleCommand(const std::string &command, const Json &args)
{
    using loom::base::jbool;
    using loom::base::jget;
    using loom::base::jhas;
    using loom::base::jint;
    using loom::base::jstr;
    using loom::base::jstrOr;
    using loom::base::trimmed;

    rememberPage(command, args);
    // The editors of batch 8 / 14 (LiveEditors2.h): their own commands, and editLoad / editSave of artists, composers, works.
    if (EditorsImpl::handle(*this, command, args) || NpEssentialsImpl::handle(*this, command, args))
        return;
    // Parity batches 4 to 6 (LiveBrowse2.cpp, LiveHomeMore2.cpp, LiveDetail2.cpp): only their own names, and albumAction's
    // ban / unban / removeListenLater / addLibrary.
    if (handleBrowseCommand(command, args) || handleHomeMoreCommand(command, args) || handleDetailCommand(command, args))
        return;
    if (handleDiscographyCommand(command, args))   // artist / composition page browsers, nugs shows (LiveDiscography2.cpp)
        return;
    // Selections first: they take `oids` (or a browser's Select all) on commands that otherwise take one `oid`.
    if (handleTransportCommand(command, args))   // zones and outputs through Roon's Transport (LiveTransport2.cpp)
        return;
    if (handleSelectionCommand(command, args))
        return;
    if (handleFocusCommand(command, args))
        return;
    // Backend batches 7, 11, 13 (LiveCatalog2.cpp, LiveShell2.cpp, LiveShare2.cpp).
    if (handleCatalogCommand(command, args) || handleShellCommand(command, args) || handleShareCommand(command, args)
        || handleYearOnRecordCommand(command, args) || handleFeatureCommand(command, args))
        return;
    // Parity round 2, agent H (LiveLink2.cpp, LiveImport2.cpp, LiveExport2.cpp).
    if (handleLinkCommand(command, args) || handleImportCommand(command, args) || handleExportCommand(command, args)
        || handleBookmarkPageCommand(command, args))
        return;
    if (handleViewCommand(command, args) || handleMoreCommand(command, args))
        return;
    if (handleEditCommand(command, args) || handleDeviceSetupCommand(command, args) || handleSettingsMoreCommand(command, args)
        || handleCoreSettingsCommand(command, args) || handleAccountCommand(command, args)
        || handleDiscoverCommand(command, args))
        return;
    if (command == "rescan") {
        std::vector<std::string> hosts;
        const std::string manual = m_roon.manualCoreHost();
        if (!manual.empty())
            hosts.push_back(manual);
        m_sood.query(2500, hosts);
        return;
    }
    if (command == "connectManualCore" || command == "disconnectCore") {
        // disconnectCore: the Server card's "Disconnect" (settings_server_disconnect): Roon removes the broker, clears
        // brokerchoice_lastchoice and shows the Core chooser. loomd drops both links, forgets the chosen Core and keeps
        // discovering for the chooser (`cores`) without connecting until chooseCore / connectManualCore.
        const bool drop = command == "disconnectCore";
        if (jhas(args, "host") && !drop) {
            const std::string h = trimmed(jstr(args, "host"));
            m_roon.setManualCoreHost(h);
            IniSettings(m_state.settingsFile()).remove("core/uniqueId");
        }
        if (drop) {
            IniSettings(m_state.settingsFile()).remove("core/uniqueId");
        }
        m_choosingCore = drop;
        m_retry.stop();
        m_attempt = 0;
        m_haveCore = false;
        dropSession();
        discover();
        if (drop) {
            m_roon.setConnection(std::string(), "disconnected");
            publishCores();
        }
        return;
    }
    // artistLibrarySort {sort: Popularity | ReleaseDate | Title, ascending?}: "Albums in my library"'s Sort by and direction
    // (Roon: Popularity descending, the others ascending by default); the open artist's list reloads in that order.
    if (command == "artistLibrarySort") {
        const std::string sort = jstr(args, "sort");
        if (sort != "Popularity" && sort != "ReleaseDate" && sort != "Title")
            return;
        {
            loom::base::IniSettings st(m_state.settingsFile());
            st.setValue("artist/librarySort", sort);
            st.setValue("artist/librarySortFlip", std::string(!jhas(args, "ascending") ? "" : jbool(args, "ascending") ? "Ascending" : "Descending"));
        }
        publishArtistLibrarySort();
        if (m_session && m_session->state() == Session::State::Ready && m_artistOid) {
            const std::string artistKey = jstr(m_roon.artist(), "key");
            if (!artistKey.empty())
                performerAlbums(m_artistOid, artistKey, "libraryGroups", true, true);
        }
        return;
    }
    if (command == "chooseCore") {
        m_choosingCore = false;
        const std::string id = jstr(args, "id");
        const std::vector<roon2::CoreInfo> cores = m_sood.cores();
        for (const roon2::CoreInfo &c : cores)
            if (c.uniqueId == id) {
                m_core = c;
                m_haveCore = true;
                IniSettings(m_state.settingsFile()).setValue("core/uniqueId", id);
                IniSettings(m_state.settingsFile()).remove("core/profile");
                connectTo(c);
                publishCores();
            }
        return;
    }
    if (command == "reconnect") {
        if (m_haveCore)
            connectTo(m_core);
        return;
    }
    if (command == "prefsChanged") {
        // Sort, hidden-items and album-display prefs. Taken in before the Ready check: a pref
        // changed while connecting is applied now, and onReady() runs the library with it.
        applyPrefs();
        const std::string key = jstr(args, "key");
        static const std::set<std::string> drawnOnly{"albumCompilation", "albumPick", "albumRating", "albumListenLater", "albumFavorite",
                                                     "albumBanned", "albumQobuz", "albumKkbox", "albumNugs", "albumMqa", "albumLive",
                                                     "albumBootleg", "albumVersion", "dropsCreationSuggestions", "radioNotifications",
                                                     "nowPlayingRotateArt", "nowPlayingRotateArtSpeed"};
        if (drawnOnly.contains(key))
            return;   // badges / stars / notices are drawn from prefs by the frontends; rows don't change
        if (!m_session || m_session->state() != Session::State::Ready)
            return;
        restartLibrary();
        if (m_artistOid) {
            const std::string artistKey = jstr(m_roon.artist(), "key");
            if (!artistKey.empty()) {
                loadDiscography();   // with the page's sort, filter and Focus (LiveDiscography2.cpp)
                performerAlbums(m_artistOid, artistKey, "libraryGroups", true, true);
            }
        }
        if (m_genreAlbums && !m_genreName.empty()) {
            Fields criteria;
            criteria.emplace_back("RequireGenres", Value(stringListMember({m_genreName})));
            m_genreAlbums->start(m_session.get(), withPrefs("Album", std::move(criteria)));
        }
        if (key == "albumFormat" || key == "albumLoudness")
            loadHome();   // Home's album cards carry the same line
        return;
    }
    // The search page can open before the link is up: these two wait for it (onReady).
    if (command == "search") {
        search(jstr(args, "terms"));
        return;
    }
    if (command == "loadRecentSearches") {
        loadRecentSearches();
        return;
    }
    // Work and artist pages can open before the Core answers (bookmark, startup): they keep the key for onReady.
    if (command == "openWork") {
        openWork(jstr(args, "key"));
        return;
    }
    if (command == "openArtist") {
        // {key} (the PerformerId) or {oid} (a menu's "Go to <name>" entry, a credit link: a PerformerLite).
        std::string key = jstr(args, "key");
        if (key.empty() && !jstr(args, "oid").empty()) {
            key = performerKeyOf(oidArg(args, "oid"));
            if (key.empty()) {
                m_roon.notify("That artist isn't loaded any more; open it again.");
                return;
            }
        }
        openArtist(key);
        loadArtistExtras(key);   // Essentials + upcoming concerts (LiveDiscover.cpp)
        return;
    }
    // Page loads wait for the session themselves (onReady asks again), so they pass the guard.
    if (command == "loadList") {
        loadList(jstr(args, "name"), args);
        return;
    }
    if (command == "openTag") {
        openTag(jstr(args, "id"));
        return;
    }
    // Streaming shelves wait for the link themselves (loadShelf parks them until then).
    if (command == "shelf") {
        loadShelf(args);
        return;
    }
    if (command == "nowPlayingDetails") {   // kept while there is no Core: followZone loads them once it is there
        setNowPlayingDetails(jbool(args, "on"));
        return;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (folderCommand(command, args))
        return;
    if (command == "playAlbum") {
        const std::string how = jstr(args, "how");
        const std::string key = jstr(args, "key");
        std::string title = jstr(m_roon.album(), "title");
        // The open album, or (a cover's play button in a grid or shelf) the AlbumLite that cell
        // shows: PlayAlbum takes any AlbumBase (deep-roon's play passes the AlbumLite).
        uint64_t albumOid = m_albumOid && key == jstr(m_roon.album(), "key") ? m_albumOid : 0;
        if (!albumOid) {
            for (const RoonObject *a : m_session->graph().byType("AlbumLite"))
                if (a->loaded && std::to_string(a->field("AlbumId").toULongLong()) == key) {
                    albumOid = a->oid;
                    title = albumTitle(*a);
                    break;
                }
        }
        if (!albumOid && how != "radio") {
            // Not in the graph yet (e.g. a shelf/grid cover): ask the Library for the AlbumLite.
            const auto life = m_life.guard();
            m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbumLite", {"long", "ResultCallback<AlbumLite>"},
                            Args().int64(loom::base::parseUInt64(key).value_or(0)).data(), [this, life, how](const CallResult &r) {
                if (!life || !r.success)
                    return;
                const Value v = m_session->graph().decodeReturnValue(r.payload);
                const RoonObject *a = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
                if (!a) {
                    m_roon.notify("Roon couldn't find that album.");
                    return;
                }
                play("PlayAlbum", {"AlbumBase", "bool", "bool"}, Args().ref(a->oid).boolean(false).boolean(false).data(), how,
                     albumTitle(*a));
            });
            return;
        }
        if (!albumOid) {
            m_roon.notify("The album is still loading.");
            return;
        }
        if (how == "radio") {
            // Roon Radio seeded by this album: Transport::PlaySwim(Zone, Sooid, SwimParameters{Albums}).
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon.notify(kNoZoneText);
                return;
            }
            Fields swimFields;
            swimFields.emplace_back("Albums", Value(refListMember({albumOid})));
            const Bytes swim = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.SwimParameters", swimFields);
            const auto life = m_life.guard();
            m_session->call(m_session->serviceOid("Transport"), "Transport", "PlaySwim",
                            {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
                            Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [this, life, title](const CallResult &r) {
                if (life && !r.success)
                    m_roon.notify(std::format("Roon couldn't start radio from {} ({}).", title, r.status));
            }, 15000);
            return;
        }
        // PlayAlbum(..., AlbumBase album, bool favoritesonly, bool includehidden)
        play("PlayAlbum", {"AlbumBase", "bool", "bool"}, Args().ref(albumOid).boolean(false).boolean(false).data(), how, title);
        return;
    }
    if (command == "clearQueue" || command == "removeQueueItem") {
        // deep-roon control.ts queueClear: Queue::RemoveAll() or RemoveItems(IEnumerable<TransportItem>).
        if (!m_queueOid)
            return;
        if (command == "clearQueue" && jbool(args, "all")) {
            m_session->callNoReply(m_queueOid, "Queue", "RemoveAll", {}, {});
        } else {
            std::vector<uint64_t> remove;
            if (command == "removeQueueItem") {
                remove.push_back(oidArg(args, "id"));
            } else {
                const RoonObject *q = m_session->graph().object(m_queueOid);
                const int at = q ? q->field("CurrentItemIndex").toInt() : 0;
                // QList::mid(at + 1): the whole list for a negative start, nothing past the end.
                const size_t from = size_t(std::max(at + 1, 0));
                if (from < m_queueItems.size())
                    remove.assign(m_queueItems.begin() + std::ptrdiff_t(from), m_queueItems.end());
            }
            if (!remove.empty())
                m_session->callNoReply(m_queueOid, "Queue", "RemoveItems", {"IEnumerable<TransportItem>"},
                                       Args().refCollection(remove).data());
        }
        m_queueRefresh.start();
        return;
    }
    if (command == "queueFrom") {
        // Queue::PlayFromHere(TransportItem) answers nothing (deep-roon sends it without a reply).
        if (m_queueOid)
            m_session->callNoReply(m_queueOid, "Queue", "PlayFromHere", {"TransportItem"}, Args().ref(oidArg(args, "id")).data());
        return;
    }
    if (command == "activateRow") {
        const std::string kind = jstr(args, "kind");
        if (kind == "station") {
            // Transport::PlayChannel(Zone, Sooid, Channel, ResultCallback<PlayFeedback>)
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon.notify(kNoZoneText);
                return;
            }
            const std::string title = jstr(args, "title");
            const auto life = m_life.guard();
            m_session->call(m_session->serviceOid("Transport"), "Transport", "PlayChannel",
                            {"Zone", "Sooid", "Channel", "ResultCallback<PlayFeedback>"},
                            Args().ref(zone->oid).sooid(m_session->profileId()).ref(oidArg(args, "oid")).data(),
                            [this, life, title](const CallResult &r) {
                if (life && !r.success)
                    m_roon.notify(std::format("Roon couldn't play {} ({}).", title, r.status));
            }, 15000);
        } else if (kind == "track") {
            trackAction(oidArg(args, "oid"), "now");
        }
        return;
    }
    if (command == "corePref") {
        // Core-side: Library::SetPreferEditedVersions(bool) / SetMqaPreference(string). The Core
        // pushes the changed Library object back, which publishCorePrefs() shows.
        if (!m_session || m_session->state() != Session::State::Ready || !jbool(m_roon.corePrefs(), "supported"))
            return;   // Roon shows the section only when is_streaming_content_preferences_supported_v2
        const auto c = corePrefCall(jstr(args, "key"), jget(args, "value"));
        if (!c)
            return;
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Library"), "Library", c->method, c->types, c->args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon didn't take that setting ({}).", r.status));
            publishCorePrefs();
        });
        return;
    }
    if (command == "listenLaterThreshold") {
        const std::string key = jstr(args, "key");
        const Json val = jget(args, "value");
        const auto c = key == "duration"
            ? listenLaterDurationCall(m_session->profileId(), jint(val))
            : key == "percent" ? listenLaterPercentCall(m_session->profileId(), loom::base::jdouble(val))
                               : std::nullopt;
        if (!c)
            return;
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Library"), "Library", c->method, c->types, c->args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon didn't take that setting ({}).", r.status));
            loadListenLaterPrefs();
        });
        return;
    }
    if (command == "setDisplayActive") {
        const uint64_t oid = oidArg(args, "oid");
        const bool active = jbool(args, "active");
        const RoonObject *zone = internalZone();
        if (!oid || (active && !zone))
            return;
        const Call c = active ? calls::zoneDisplayActivate(zone->oid) : calls::zoneDisplayDeactivate();
        const auto life = m_life.guard();
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't change the display ({}).", r.status));
            publishDisplays();
        }, 10000);
        return;
    }
    // enableAudioDevice (AirPlay password / code, the real device type) is LiveDeviceSetup2.cpp's.
    if (command == "disableAudioDevice" || command == "resetAudioDevice") {
        const uint64_t oid = oidArg(args, "oid");
        const std::string devType = jstr(args, "deviceType");
        if (!oid || devType.empty() || !m_session || m_session->state() != Session::State::Ready)
            return;
        const auto life = m_life.guard();
        if (command == "disableAudioDevice") {
            m_session->call(oid, devType, "Disable", {"ResultCallback"}, {}, [this, life](const CallResult &r) {
                if (!life) return;
                if (!r.success)
                    m_roon.notify(std::format("Couldn't disable audio device ({}).", r.status));
                publishAudioDevices();
            }, 10000);
        } else {
            m_session->call(oid, devType, "Disable", {"ResultCallback"}, {}, [this, life, oid, devType](const CallResult &) {
                if (!life) return;
                Timer::singleShot(800, [this, life, oid, devType] {
                    if (!life || !m_session || m_session->state() != Session::State::Ready)
                        return;
                    m_session->call(oid, devType, "Enable", {"ResultCallback<Endpoint>"}, {}, [this, life](const CallResult &r) {
                        if (!life) return;
                        if (!r.success)
                            m_roon.notify(std::format("Couldn't re-enable audio device ({}).", r.status));
                        publishAudioDevices();
                    }, 10000);
                }, life, m_loop);
            }, 10000);
        }
        return;
    }
    if (command == "renameAudioZone") {
        const uint64_t zoneOid = oidArg(args, "zoneOid");
        const std::string name = trimmed(jstr(args, "name"));
        if (!zoneOid || name.empty() || !m_session || m_session->state() != Session::State::Ready)
            return;
        m_session->callNoReply(zoneOid, "Zone", "SetName", {"string"}, Args().str(name).data());
        m_audioDevicesTimer.start();
        return;
    }
    if (command == "autoApproveChanged") {
        if (jbool(args, "on")) {
            m_autoPairAttempted.clear();
            m_autoAuthAttempted.clear();
            publishExtensions();
        }
        return;
    }
    if (command == "authorizeExtension" || command == "deauthorizeExtension" || command == "pairExtension"
        || command == "revokeAuthorization") {
        const uint64_t oid = oidArg(args, "oid");
        if (!oid)
            return;
        const RoonObject *obj = m_session->graph().object(oid);
        const std::string extId = obj ? obj->str("ExtensionId") : std::string();
        const bool removing = command == "deauthorizeExtension" || command == "revokeAuthorization";
        // Remember what the user turned off (by extension id, across reconnects and restarts) so
        // auto-approve leaves it alone; turning it back on forgets that.
        if (!extId.empty()) {
            if (removing)
                m_userDisabledExtensions.insert(extId);
            else
                m_userDisabledExtensions.erase(extId);
            IniSettings(m_state.settingsFile())
                .setValue("extensions/userDisabled",
                          Json(std::vector<std::string>(m_userDisabledExtensions.cbegin(), m_userDisabledExtensions.cend())));
        }
        const Call c = command == "authorizeExtension" ? calls::extensionAuthorize()
                     : command == "deauthorizeExtension" ? calls::extensionDeauthorize()
                     : command == "pairExtension" ? calls::extensionPair()
                     : calls::authorizationDeauthorize();
        const auto life = m_life.guard();
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't update that extension ({}).", r.status));
            publishExtensions();
        }, 10000);
        return;
    }
    if (command == "museDump") {   // dev: the raw DspConfig tree as a message event
        const uint64_t oid = loom::base::juint64(args, "oid");
        const RoonObject *z = jbool(args, "zone") ? internalZone() : nullptr;
        const std::string svc = jstr(args, "service");
        const uint64_t svcOid = svc.empty() ? 0 : m_session->serviceOid(svc);
        const int depth = jhas(args, "depth") ? jint(args, "depth") : 8;
        m_roon.notify(loom::base::dumpJsonQtCompact(museDump(svcOid ? svcOid : z ? z->oid : oid ? oid : m_dspConfigOid, depth)));
        return;
    }
    if (handleMuseCommand(command, args))
        return;
    if (handleRadioCommand(command, args))
        return;
    if (handleStorageCommand(command, args))
        return;
    if (handleUpdatesCommand(command, args))
        return;
    if (command == "languagesChanged") {
        g_nameLanguages = m_roon.enabledNameLanguages();
        restartLibrary();   // rows map names again
        loadHome();
        return;
    }
    if (command == "editorialChanged") {
        loadHome();   // New Releases for You asks for its texts by source; the other pages read the list when they open
        return;
    }
    if (command == "zoneSetting") {
        // Zone methods (client Roon.Broker.Api.Zone): SetName(string), SetCrossFade(int),
        // SetVolumeLeveling(VolumeLeveling), SetSleepTimer(bool?, int?, ResultCallback).
        const RoonObject *zone = internalZone();
        if (!zone)
            return;
        const std::string key = jstr(args, "key");
        const Json v = jget(args, "value");
        if (key == "name")
            m_session->callNoReply(zone->oid, "Zone", "SetName", {"string"}, Args().str(jstr(v)).data());
        else if (key == "crossfade")
            m_session->callNoReply(zone->oid, "Zone", "SetCrossFade", {"int"}, Args().integer(jint(v)).data());
        else if (key == "leveling")
            m_session->callNoReply(zone->oid, "Zone", "SetVolumeLeveling", {"VolumeLeveling"}, Args().enumValue(jint(v)).data());
        else if (key == "sleep") {
            // deep-roon zones.ts sleep(): optionalBoolean(on) + boolean(on)[+ integer(minutes)].
            const int minutes = jint(v);
            BinaryWriter w;
            w.optionalBoolean(minutes > 0).boolean(minutes > 0);
            if (minutes > 0)
                w.integer(minutes);
            const auto life = m_life.guard();
            m_session->call(zone->oid, "Zone", "SetSleepTimer", {"bool?", "int?", "ResultCallback"}, w.data(),
                            [this, life, minutes](const CallResult &r) {
                if (life)
                    m_roon.notify(!r.success ? std::format("Roon refused the sleep timer ({}).", r.status)
                                  : minutes > 0 ? std::format("Sleep timer set: {} minutes.", minutes) : std::string("Sleep timer off."));
            }, 15000);
        }
        return;
    }
    if (command == "loadHome") {
        loadHome();
        return;
    }
    if (command == "homeStatsPeriod") {
        loadHomeStats();
        return;
    }
    if (command == "playHome") {
        const std::string kind = jstr(args, "kind");
        const std::string how = jstr(args, "how").empty() ? std::string("now") : jstr(args, "how");
        const uint64_t oid = oidArg(args, "oid");
        if (kind == "mix") {
            // PlayMix(Zone, Sooid, PlayParameters, Mix, int from_index) (deep-roon mixes.ts). `from`: a mixItems row's
            // `index` (mix_detail "tap plays from here", from_mix= / from_mixitem=); 0 = the start.
            play("PlayMix", {"Mix", "int"}, Args().ref(oid).integer(std::max(0, jint(args, "from"))).data(), how, "the mix");
        } else if (kind == "playlist") {
            play("PlayPlaylist", {"Playlist", "PlaylistItem"}, Args().ref(oid).ref(0).data(), how, "the playlist");
        } else if (kind == "tracks") {
            std::vector<uint64_t> oids;
            for (const std::string &s : loom::base::split(jstr(args, "oid"), ','))
                oids.push_back(loom::base::parseUInt64(s).value_or(0));
            play("PlayTracks", {"IEnumerable<TrackBase>"}, Args().refCollection(oids).data(), how, "these tracks");
        }
        return;
    }
    if (command == "openPlaylist") {
        // Playlist::GetItems(ResultCallback<Query<PlaylistItem>>) on the playlist (deep-roon more.ts).
        const uint64_t p = oidArg(args, "oid");
        const RoonObject *pl = m_session->graph().object(p);
        // "Only show duplicates" stays on through the page's own reloads (rename, remove, updateSmartPlaylist).
        const bool onlyDuplicates = jhas(args, "onlyDuplicates") ? jbool(args, "onlyDuplicates")
                                    : jstr(m_roon.playlistInfo(), "oid") == std::to_string(p) && jbool(m_roon.playlistInfo(), "onlyDuplicates");
        if (!p)
            return;
        if (!pl) {
            // component_playlist_details: the playlist is gone (desktopplaylistdetails.broo, componentlibrary.broo:35091).
            m_roon.setPlaylistInfo(Json{{"oid", std::to_string(p)}, {"status", "Deleted"},
                                        {"statusText", "This playlist has been deleted. Please select another."}});
            return;
        }
        m_playlistWait.stop();
        if (m_playlistOid)
            m_session->release(m_playlistOid);
        m_playlistOid = p;
        m_session->retain(p);
        m_roon.listModel("playlist")->setRows(Json::array());
        const int trCount = pl->field("TrackCount").toInt() > 0 ? pl->field("TrackCount").toInt() : pl->field("ItemCount").toInt();
        const int64_t lenSec = pl->field("LengthSeconds").toLongLong();
        const int plType = pl->field("Type").toInt();
        const bool editable = !pl->field("IsReadOnly").toBool() && plType == 5;
        const Json info{
            {"oid", std::to_string(p)},
            {"title", trimmed(pl->str("Name"))},
            {"tracks", trCount},
            {"length", lenSec},
            {"subtitle", playlistSubtitle(trCount, lenSec)},
            {"editable", editable},
            {"smart", plType == 15},
            {"onlyDuplicates", onlyDuplicates},
            {"status", "InProgress"},
            {"statusText", ""},
        };
        m_roon.setPlaylistInfo(info);
        if (const RoonObject *ih = m_session->graph().object(pl->ref("ImproverHelper"))) {
            const ObjectGraph &gg = m_session->graph();
            auto icount = [&](const char *f) {
                const RoonObject *imp = gg.object(ih->ref(f));
                return imp ? imp->field("ImproveCount").toInt() : 0;
            };
            m_roon.setPlaylistImprover(Json{
                {"oid", std::to_string(p)},
                {"loading", ih->field("IsLoading").toBool()},
                {"total", ih->field("NotificationBadgeCount").toInt()},
                {"unavailable", icount("MatchUnavailable")},
                {"quality", icount("UpgradeQuality")},
                {"duplicates", icount("RemoveDuplicates")},
                {"library", icount("MatchToLibrary")},
            });
        } else {
            m_roon.setPlaylistImprover(Json{{"oid", std::to_string(p)}, {"loading", false}, {"total", 0}});
        }
        const auto life = m_life.guard();
        auto got = [this, life, p, counted = trCount > 0 || onlyDuplicates](const CallResult &r) {
            if (!life || m_playlistOid != p)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef()) {
                // playlist.items_load_failed: "There was an error loading your playlist (<error>)." with "Go back".
                Json info = m_roon.playlistInfo();
                info["status"] = "Error";
                info["statusText"] = std::format("There was an error loading your playlist ({}).", r.success ? std::string("NotFound") : r.status);
                m_roon.setPlaylistInfo(info);
                return;
            }
            {
                m_roon.props().merge("playlistInfo", Json{{"status", "Loaded"}, {"statusText", ""}});
            }
            const uint64_t q = v.refOid();
            const Bytes profile = m_session->profileId();
            fillItems("playlist", q, [profile](const ObjectGraph &gr, const RoonObject &item, size_t at, bool *complete) {
                const RoonObject *t = gr.object(item.ref("Track"));
                if (!t || t->str("Title").empty()) {
                    *complete = false;
                    return Json();
                }
                Json row = trackRow(gr, *t);
                if (jbool(row, "_incomplete") || (t->ref("Credits") && !gr.object(t->ref("Credits"))))
                    *complete = false;
                row.erase("_incomplete");
                row["key"] = std::to_string(item.oid);   // the PlaylistItem: "play from here"
                // playlist_spreadsheet_menu's columns (desktopplaylistdetails.broo:1541-1556): Album artist, Composer,
                // Release date (`date`), Date added, Dynamic range, Format, Plays, Last played, Path.
                row["albumArtist"] = jget(row, "subtitle");
                row["album"] = jget(row, "detail");
                row["format"] = t->str("Format");
                Json cols = liveTrackColumns(gr, *t, profile, true);
                for (const char *k : {"composer", "composers", "dateAdded", "dateAddedMs", "dynamicRange", "dynamicRangeValue",
                                      "plays", "lastPlayed", "lastPlayedMs", "path"})
                    row[k] = std::move(cols[k]);
                for (const char *k : {"favorite", "banned", "listenLater", "service", "isLive", "available", "corrupt", "hasLyrics", "hasLrc"})
                    if (cols.contains(k))
                        row[k] = std::move(cols[k]);
                row["subtitle"] = std::format("{}. {}", at + 1, jstr(row, "subtitle"));
                return row;
            }, [this, p, counted](const Json &rows) {
                // TIDAL's mixes come without a TrackCount and a length: those of the tracks that came.
                if (counted || rows.empty() || m_playlistOid != p)
                    return;
                int64_t length = 0;
                for (const Json &r : rows)
                    length += jint(r, "length");
                m_roon.props().merge("playlistInfo", Json{{"tracks", int(rows.size())}, {"length", length},
                                                          {"subtitle", playlistSubtitle(int(rows.size()), length)}});
            });
        };
        if (onlyDuplicates) {
            // "Only show duplicates" (playlist_spreadsheet_menu): PlaylistItemFocus.ToQueryCriteria's RequireDuplicates on
            // Playlist::GetItems(Sooid, PlaylistItemQueryCriteria, ResultCallback<Query<PlaylistItem>>).
            const Bytes crit = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.PlaylistItemQueryCriteria",
                                           {{"Ordering", Value(buildStruct(m_session->remoting(), "Sooloos.Broker.Api.PlaylistItemQueryOrdering", {}))},
                                            {"RequireDuplicates", Value(true)},
                                            {"LanguagePreferences", Value(stringListMember(g_nameLanguages))}});
            m_session->call(p, "Playlist", "GetItems",
                            {"Sooid", "PlaylistItemQueryCriteria", "ResultCallback<Query<PlaylistItem>>"},
                            Args().sooid(m_session->profileId()).data() + crit, got, 15000);
        } else {
            m_session->call(p, "Playlist", "GetItems", {"ResultCallback<Query<PlaylistItem>>"}, {}, got, 15000);
        }
        return;
    }
    if (command == "playPlaylist") {
        // PlayPlaylist(Zone, Sooid, PlayParameters, Playlist, PlaylistItem from (null = start))
        const uint64_t pl = jstr(args, "playlist").empty() ? m_playlistOid : oidArg(args, "playlist");
        if (!pl)
            return;
        const std::string how = jstr(args, "how");
        const RoonObject *plo = m_session->graph().object(pl);
        play("PlayPlaylist", {"Playlist", "PlaylistItem"}, Args().ref(pl).ref(oidArg(args, "from")).data(), how,
             plo ? trimmed(plo->str("Name")) : jstr(m_roon.playlistInfo(), "title"));
        return;
    }
    if (command == "createPlaylist" || command == "renamePlaylist" || command == "deletePlaylist") {
        // The official client's calls on a Core with SupportsPlaylistParameters (hers: true);
        // encodings checked byte for byte in tst_intern playlistEditEncoding.
        const ObjectGraph &g = m_session->graph();
        const RoonObject *svc = g.first("Playlists");
        if (!svc)
            return;
        const std::string name = jstr(args, "name");
        const uint64_t pl = oidArg(args, "oid");
        const RoonObject *plo = g.object(pl);
        const std::string oldName = plo ? trimmed(plo->str("Name")) : std::string();
        PlaylistCall c;
        if (command == "createPlaylist") {
            // New playlists go to `folder`, or to the root folder (PlaylistParameters.PlaylistFolderId; the
            // client's CreatePlaylist dereferences it, so it is never null).
            const RoonObject *rootFolder = g.object(svc->ref("RootFolder"));
            const Bytes folderId = !jstr(args, "folder").empty() ? loom::base::fromHex(jstr(args, "folder"))
                                   : rootFolder ? rootFolder->field("PlaylistFolderId").toByteArray() : Bytes();
            if (folderId.empty()) {
                m_roon.notify("Couldn't create the playlist: Roon hasn't sent its playlist folders yet.");
                return;
            }
            c = createPlaylistCall(m_session->remoting(), profileObjectOid(), name, folderId);
        } else if (!plo) {
            return;
        } else if (command == "renamePlaylist") {
            c = renamePlaylistCall(pl, name);
        } else {
            c = deletePlaylistCall(pl);
        }
        const auto life = m_life.guard();
        const std::string oid = std::to_string(pl);
        m_session->call(svc->oid, "Playlists", c.method, c.paramTypes, c.args,
                        [this, life, command, name, oldName, oid](const CallResult &r) {
            if (!life)
                return;
            if (command == "createPlaylist")
                m_roon.notify(r.success ? std::format("Created playlist \"{}\"", name)
                              : r.status == "Duplicate" ? std::string("Playlist already exists")
                              : std::format("Couldn't create the playlist ({}).", r.status));
            else if (command == "renamePlaylist") {
                if (!r.success)
                    m_roon.notify(r.status == "Duplicate" ? "Playlist already exists" : "Couldn't save changes. Please try again.");
                else if (jstr(m_roon.playlistInfo(), "oid") == oid) {
                    Json info = m_roon.playlistInfo();
                    info["title"] = name;
                    m_roon.setPlaylistInfo(info);
                }
            } else {
                m_roon.notify(r.success ? std::format("Deleted playlist \"{}\"", oldName) : std::string("Error deleting playlist"));
                if (r.success)
                    m_roon.emitPlaylistDeleted(oid);
            }
        }, 15000);
        return;
    }
    if (command == "createPlaylistFolder" || command == "renamePlaylistFolder" || command == "deletePlaylistFolder"
        || command == "movePlaylist" || command == "setPlaylistOwner" || command == "createTrackSmartPlaylist"
        || command == "loadPlaylistImprover" || command == "releasePlaylistImprover") {
        const ObjectGraph &g = m_session->graph();
        const RoonObject *svc = g.first("Playlists");
        if (!svc)
            return;
        const RoonObject *rootFolder = g.object(svc->ref("RootFolder"));
        const Bytes rootId = rootFolder ? rootFolder->field("PlaylistFolderId").toByteArray() : Bytes();
        // dialog_new_folder_or_rename stays open on a failure and shows Roon's banner (desktopplaylistbrowser.broo:515-526):
        // prop callResult {call, ok, status, text}, as the storage dialogs have it.
        auto folderCall = [this, &svc](const std::string &call, const Call &c, const std::string &ok, const std::string &failed) {
            const auto life = m_life.guard();
            m_session->call(svc->oid, c.service, c.method, c.types, c.args, [this, life, call, ok, failed](const CallResult &r) {
                if (!life)
                    return;
                Json prop;
                const std::string text = r.success ? std::string() : playlistFolderErrorText(r.status);
                publishCallResult(prop, call, r.success, r.success ? std::string() : r.status, text);
                m_roon.props().set("callResult", prop);
                m_roon.notify(r.success ? ok : loom::base::replaceAll(failed, "%1", r.status));
            }, 15000);
        };
        if (command == "createPlaylistFolder") {
            const std::string name = trimmed(jstr(args, "name"));
            const std::string pidHex = jstr(args, "parentId");
            const Bytes parentId = pidHex.empty() ? rootId : loom::base::fromHex(pidHex);
            if (name.empty() || parentId.empty())
                return;
            folderCall(command, calls::playlistNewFolder(name, parentId), std::format("Created folder \"{}\".", name),
                       "Couldn't create folder (%1).");
        } else if (command == "renamePlaylistFolder") {
            const Bytes fid = loom::base::fromHex(jstr(args, "folderId"));
            const std::string name = trimmed(jstr(args, "name"));
            if (fid.empty() || name.empty())
                return;
            folderCall(command, calls::playlistRenameFolder(fid, name), std::format("Renamed folder to \"{}\".", name),
                       "Couldn't rename folder (%1).");
        } else if (command == "deletePlaylistFolder") {
            const Bytes fid = loom::base::fromHex(jstr(args, "folderId"));
            if (fid.empty())
                return;
            sendCall(svc->oid, calls::playlistDeleteFolder(fid), "Deleted folder.", "Couldn't delete folder (%1).");
        } else if (command == "movePlaylist") {
            const uint64_t pl = oidArg(args, "oid");
            const std::string fidHex = jstr(args, "folderId");
            const Bytes destId = fidHex.empty() ? rootId : loom::base::fromHex(fidHex);
            if (!pl || destId.empty())
                return;
            sendCall(svc->oid, calls::playlistMove(pl, destId), "Moved playlist.", "Couldn't move playlist (%1).");
        } else if (command == "setPlaylistOwner") {
            const uint64_t pl = oidArg(args, "oid");
            const uint64_t prof = oidArg(args, "profileOid");
            if (!pl)
                return;
            sendCall(svc->oid, calls::playlistSetProfile(pl, prof),
                     prof ? "Updated playlist owner." : "Playlist is now shared.",
                     "Couldn't change playlist owner (%1).");
        } else if (command == "createTrackSmartPlaylist") {
            const std::string name = trimmed(jstr(args, "name"));
            if (name.empty())
                return;
            Fields crit;
            crit.emplace_back("UiLanguage", Value(std::string("en")));
            const std::string filter = trimmed(jstr(args, "filter"));
            if (!filter.empty())
                crit.emplace_back("TextFilter", Value(filter));
            if (jbool(args, "favorites"))
                crit.emplace_back("RequireIsFavorite", Value(true));
            const Bytes a = trackSmartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, crit);
            const auto life = m_life.guard();
            m_session->call(svc->oid, "Playlists", "CreatePlaylistFromParameters", smartPlaylistParamTypes(), a,
                            [this, life, name](const CallResult &r) {
                if (!life)
                    return;
                m_roon.notify(r.success ? std::format("Created smart playlist \"{}\".", name)
                                        : std::format("Couldn't create smart playlist ({}).", r.status));
            }, 15000);
        } else if (command == "loadPlaylistImprover") {
            const uint64_t pl = oidArg(args, "oid");
            if (!pl)
                return;
            m_roon.setPlaylistImprover(Json{{"oid", std::to_string(pl)}, {"loading", true}, {"total", 0}});
            const auto life = m_life.guard();
            sendCall(svc->oid, calls::playlistGenerateImprover(pl), {}, "Couldn't run playlist improver (%1).", [this, life, pl] {
                if (!life)
                    return;
                Timer::singleShot(500, [this, life, pl] {
                    if (!life)
                        return;
                    const ObjectGraph &gg = m_session->graph();
                    const RoonObject *plo = gg.object(pl);
                    const RoonObject *ih = plo ? gg.object(plo->ref("ImproverHelper")) : nullptr;
                    if (!ih) {
                        m_roon.setPlaylistImprover(Json{{"oid", std::to_string(pl)}, {"loading", false}, {"total", 0}});
                        return;
                    }
                    auto icount = [&](const char *f) {
                        const RoonObject *imp = gg.object(ih->ref(f));
                        return imp ? imp->field("ImproveCount").toInt() : 0;
                    };
                    m_roon.setPlaylistImprover(Json{
                        {"oid", std::to_string(pl)},
                        {"loading", ih->field("IsLoading").toBool()},
                        {"total", ih->field("NotificationBadgeCount").toInt()},
                        {"unavailable", icount("MatchUnavailable")},
                        {"quality", icount("UpgradeQuality")},
                        {"duplicates", icount("RemoveDuplicates")},
                        {"library", icount("MatchToLibrary")},
                    });
                }, life, m_loop);
            }, [this, life, pl] {
                if (life)
                    m_roon.setPlaylistImprover(Json{{"oid", std::to_string(pl)}, {"loading", false}, {"failed", true}, {"total", 0}});
            });
        } else if (command == "releasePlaylistImprover") {
            const uint64_t pl = oidArg(args, "oid");
            if (pl)
                sendCall(svc->oid, calls::playlistReleaseImprover(pl), {}, {});
        }
        return;
    }
    if (command == "renameTag" || command == "setTagOwner" || command == "deleteTag") {
        const uint64_t lib = m_session->serviceOid("Library");
        // {oid} (the Tag object) or {key} (its TagId hex, list:tags rows); neither = the open tag page's. One that is
        // given but doesn't resolve never falls back to the open tag (Delete tag would delete the wrong one).
        const bool named = !jstr(args, "oid").empty() || !jstr(args, "key").empty();
        const uint64_t tagOid = named ? tagObjectFor(args) : m_tagOid;
        if (named && !tagOid) {
            m_roon.notify("That tag isn't loaded any more; open the tags again.");
            return;
        }
        if (!lib || !tagOid)
            return;
        const auto life = m_life.guard();
        if (command == "renameTag") {
            const std::string name = trimmed(jstr(args, "name"));
            if (name.empty())
                return;
            const TagCall c = renameTagCall(m_session->remoting(), tagOid, name);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [this, life, name](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't rename the tag ({}).", r.status));
                    return;
                }
                Json info = m_roon.tagInfo();
                info["name"] = name;
                m_roon.setTagInfo(info);
                m_roon.notify(std::format("Renamed tag to \"{}\".", name));
            }, 15000);
        } else if (command == "setTagOwner") {
            const uint64_t prof = oidArg(args, "profileOid");
            const TagCall c = setTagOwnerCall(m_session->remoting(), tagOid, prof);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [this, life, prof](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't update the tag ({}).", r.status));
                    return;
                }
                Json info = m_roon.tagInfo();
                info["shared"] = prof == 0;
                m_roon.setTagInfo(info);
                m_roon.notify(prof ? "Updated tag owner." : "Tag is now shared.");
            }, 15000);
        } else {
            const TagCall c = deleteTagCall(tagOid);
            m_session->call(lib, c.service, c.method, c.paramTypes, c.args, [this, life](const CallResult &r) {
                if (!life)
                    return;
                m_roon.notify(r.success ? std::string("Deleted tag.") : std::format("Roon didn't delete the tag ({}).", r.status));
            }, 15000);
        }
        return;
    }
    if (command == "goToFolder") {
        const std::string kind = jstr(args, "kind");
        const uint64_t target = menuTarget(kind, oidArg(args, "oid"));
        const uint64_t lib = m_session->serviceOid("Library");
        if (!lib || !target)
            return;
        const Call c = kind == "album" ? calls::getFolderForAlbum(target) : calls::getFolderForTrack(target);
        const auto life = m_life.guard();
        m_session->call(lib, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Couldn't open folder ({}).", r.status));
                return;
            }
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            const RoonObject *f = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
            if (!f) {
                m_roon.notify("This item has no local folder.");
                return;
            }
            const Value loc = f->field("ContentLocation");
            const std::string locHex = loom::base::toHex(loc["LocationId"].toByteArray());
            const std::string relPath = loc["RelativePath"].toString();
            if (locHex.empty()) {
                m_roon.notify("This item has no local folder.");
                return;
            }
            m_roon.emitFolderResolved(locHex, relPath);
        }, 15000);
        return;
    }
    if (command == "previewDelete") {
        const std::string kind = jstr(args, "kind");
        const uint64_t oid = oidArg(args, "oid");
        if (kind == "album" && oid && oid != m_albumOid
            && !(m_session->graph().object(oid) && hasSuffix(m_session->graph().object(oid)->typeName, ".Album"))) {
            const auto life = m_life.guard();
            resolveAlbum(oid, [this, life, args](uint64_t album) {
                if (!life || !album)
                    return;
                Json a = args;
                a["oid"] = std::to_string(album);
                handleCommand("previewDelete", a);
            });
            return;
        }
        const std::vector<uint64_t> ids = trackIdsOf(kind, oid, Json::object());
        const uint64_t lib = m_session->serviceOid("Library");
        if (!lib || ids.empty()) {
            m_roon.notify("Nothing to remove.");
            return;
        }
        const Call c = calls::previewDelete(ids);
        const std::string title = jstr(m_roon.trackMenu(), "title");
        const auto life = m_life.guard();
        const int seq = ++m_deleteSeq;   // the newest preview wins (a selection's, LiveSelection2.cpp, bumps it too)
        m_session->call(lib, c.service, c.method, c.types, c.args, [this, life, seq, kind, oid, title](const CallResult &r) {
            if (!life || seq != m_deleteSeq)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Couldn't check removal ({}).", r.status));
                return;
            }
            // Roon's win_delete: one row per DeletePreview (DeleteAction: DeleteFile 0, ITunesTrackCantDelete 1,
            // NotFoundCantDelete 2, RemoveFromTidal 3, RemoveFromQobuz 4, RemoveFromKKBox 5); rows 1/2 can't be ticked.
            const ObjectGraph &g = m_session->graph();
            // IList<DeletePreview>: int(bodyLen) + flexInt(count) + inline structs.
            const ValueList items = g.decodeListReturn(r.payload);
            m_pendingDeletes = Json::array();
            Json rows = Json::array();
            int local = 0, tidal = 0, qobuz = 0, kkbox = 0, blocked = 0;
            for (const Value &v : items) {
                const int action = v["Action"].toInt();
                const uint64_t tOid = v["Track"].refOid();
                const uint64_t aOid = v["Album"].refOid();
                const RoonObject *t = g.object(tOid);
                const RoonObject *al = g.object(aOid);
                const bool can = action == 0 || action >= 3;
                if (action == 0) ++local; else if (action == 3) ++tidal; else if (action == 4) ++qobuz; else if (action == 5) ++kkbox; else ++blocked;
                const int index = int(m_pendingDeletes.size());
                m_pendingDeletes.push_back(Json{
                    {"action", action}, {"trackOid", tOid},
                    {"albumOid", aOid}, {"selected", can}});
                rows.push_back(Json{
                    {"index", index}, {"action", action}, {"selectable", can},
                    {"selected", can},
                    {"title", t ? t->str("Title") : std::string()},
                    {"album", al ? al->str("Title") : std::string()},
                    {"reason", action == 1 ? std::string("In iTunes: delete it from iTunes")
                              : action == 2 ? std::string("File not found") : std::string()}});
                rows.back().update(deleteViewItem(g, t, al));   // ED-057: kind, artist, source, kindLabel
            }
            if (rows.empty()) {
                m_roon.notify("Nothing here can be deleted.");
                return;
            }
            m_roon.setDeletePreview(Json{
                {"open", true}, {"kind", kind}, {"oid", std::to_string(oid)},
                {"title", title}, {"items", rows},
                {"counts", Json{{"local", local}, {"tidal", tidal},
                                {"qobuz", qobuz}, {"kkbox", kkbox},
                                {"blocked", blocked}}},
                {"count", local + tidal + qobuz + kkbox},
                {"summary", deleteSummary(local, tidal, qobuz, kkbox)},
            });
        }, 15000);
        return;
    }
    if (command == "clearDeletePreview") {   // the dialog closed: nothing may be deleted later
        m_pendingDeletes = Json::array();
        ++m_deleteSeq;   // and a selection's preview still running doesn't open it again (LiveSelection2.cpp)
        return;
    }
    if (command == "setDeleteSelection") {
        // {indexes:[int]} the rows ticked in "View items"; the rest stay out of Library::Delete.
        std::set<int> on;
        for (const Json &v : asArray(jget(args, "indexes")))
            on.insert(jint(v));
        int local = 0, tidal = 0, qobuz = 0, kkbox = 0;
        Json dp = m_roon.deletePreview();
        Json rows = asArray(jget(dp, "items"));
        for (int i = 0; i < int(m_pendingDeletes.size()); ++i) {
            Json pm = asObject(m_pendingDeletes[size_t(i)]);
            const int action = jint(pm, "action");
            const bool sel = on.contains(i) && (action == 0 || action >= 3);
            pm["selected"] = sel;
            m_pendingDeletes[size_t(i)] = pm;
            if (i < int(rows.size())) {
                Json rm = asObject(rows[size_t(i)]);
                rm["selected"] = sel;
                rows[size_t(i)] = rm;
            }
            if (sel) {
                if (action == 0) ++local; else if (action == 3) ++tidal; else if (action == 4) ++qobuz; else ++kkbox;
            }
        }
        const Json blocked = jget(asObject(jget(dp, "counts")), "blocked");
        dp["items"] = rows;
        dp["counts"] = Json{{"local", local}, {"tidal", tidal},
                            {"qobuz", qobuz}, {"kkbox", kkbox},
                            {"blocked", blocked}};
        dp["count"] = local + tidal + qobuz + kkbox;
        dp["summary"] = deleteSummary(local, tidal, qobuz, kkbox);
        m_roon.setDeletePreview(dp);
        return;
    }
    if (command == "confirmDelete") {
        const uint64_t lib = m_session->serviceOid("Library");
        std::vector<calls::DeletePreviewItem> items;
        for (const Json &pm : m_pendingDeletes) {
            if (!jbool(pm, "selected"))
                continue;
            items.push_back({jint(pm, "action"), loom::base::juint64(pm, "trackOid"), loom::base::juint64(pm, "albumOid")});
        }
        m_pendingDeletes = Json::array();
        m_roon.setDeletePreview(Json::object());
        if (!lib || items.empty())
            return;
        // Library::Delete -> IList<DeleteResult{Preview, Status}>; DeleteStatus: Deleted 0, FailedPermissions 1,
        // FailedITunes 2, FailedOther 3, FailedNotAvailable 4, FailedNotFound 5, FailedInUse 6 (Api/DeleteStatus.cs).
        const Call c = calls::commitDelete(m_session->remoting(), items);
        const auto life = m_life.guard();
        m_session->call(lib, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Unknown error while attempting to delete ({}).", r.status));
                return;
            }
            const ObjectGraph &g = m_session->graph();
            const ValueList results = g.decodeListReturn(r.payload);   // IList<DeleteResult>
            int ok = 0;
            Json failed = Json::array();
            Json itunesTracks = Json::array();
            for (const Value &m : results) {
                const int status = m["Status"].toInt();
                if (status == 0) {
                    ++ok;
                    continue;
                }
                const Value prev = m["Preview"];
                const int action = prev["Action"].toInt();
                const RoonObject *t = g.object(prev["Track"].refOid());
                const RoonObject *album = t ? g.object(t->ref("Album")) : nullptr;
                // win_delete_results (edit.broo:785-788): the error column in Roon's words, "Permisson denied" (sic) included.
                const std::string why = action == 3 ? "TIDAL failure" : action == 4 ? "Qobuz failure"
                            : action == 5 ? "KKBOX failure"
                            : status == 1 ? "Permisson denied" : status == 4 ? "File not available"
                            : status == 6 ? "File in use" : status == 5 ? "File not found" : "Unknown error";
                Json row{{"title", t ? t->str("Title") : std::string()},
                         {"artist", t && !t->str("PerformedBy").empty() ? plainCredits(t->str("PerformedBy"))
                                                                         : album ? plainCredits(album->str("PerformedBy")) : std::string()},
                         {"status", status}, {"reason", why}};
                if (status == 2) {   // FailedITunes: the iTunes branch, not a table row
                    row.erase("reason");
                    itunesTracks.push_back(row);
                    continue;
                }
                failed.push_back(row);
            }
            const bool noneFailed = failed.empty() && itunesTracks.empty();
            Json result{{"ok", ok}, {"failed", failed}};
            if (!noneFailed) {
                result["title"] = "Some tracks were not deleted";
                result["okLabel"] = "Ok";
                result["columns"] = Json::array({"Track name", "Artist", "Error"});
            }
            if (!failed.empty())
                result["text"] = "These tracks could not be deleted because they were either not found, or because you don't have "
                                 "permission to delete files from the hard drive.";
            if (const size_t n = itunesTracks.size(); n > 0)
                result["itunes"] = Json{{"count", int(n)},
                                        {"text", n == 1 ? std::string("1 track from iTunes couldn't be deleted.")
                                                        : std::format("{} tracks from iTunes couldn't be deleted.", n)},
                                        {"hint", "To remove these tracks from your library, delete them from iTunes."},
                                        {"link", "iTunes track"}, {"tracks", itunesTracks}};
            m_roon.setDeleteResult(result);
            if (noneFailed)
                m_roon.notify(ok == 1 ? std::string("Deleted 1 item.") : std::format("Deleted {} items.", ok));
        }, 30000);
        return;
    }
    if (command == "createProfile" || command == "renameProfile" || command == "deleteProfile") {
        if (command == "createProfile") {
            const uint64_t account = m_session->serviceOid("Account");
            const std::string name = trimmed(jstr(args, "name"));
            const std::string birthDate = trimmed(jstr(args, "birthDate"));
            if (!account || name.empty())
                return;
            sendCall(account, calls::createProfile(m_session->remoting(), name, birthDate),
                     std::format("Created profile \"{}\".", name), "Couldn't create profile (%1).");
        } else if (command == "renameProfile") {
            const uint64_t prof = oidArg(args, "oid");
            const std::string name = trimmed(jstr(args, "name"));
            if (!prof || name.empty())
                return;
            sendCall(prof, calls::editProfile(m_session->remoting(), name),
                     std::format("Renamed profile to \"{}\".", name), "Couldn't rename profile (%1).");
        } else {
            const uint64_t prof = oidArg(args, "oid");
            if (!prof)
                return;
            sendCall(prof, calls::deleteProfile(), "Deleted profile.", "Couldn't delete profile (%1).");
        }
        return;
    }
    if (command == "albumsView") {
        m_albums->start(m_session.get(), albumsCriteria());
        if (m_focusWatched)
            queryFocus();
        return;
    }
    if (command == "playAlbumsView") {
        // PlayAlbumQuery(Zone, Sooid, PlayParameters, AlbumQueryCriteria)
        Fields c = albumsCriteria();
        c.insert(c.begin(), std::make_pair(std::string("UiLanguage"), Value(std::string("en"))));
        play("PlayAlbumQuery", {"AlbumQueryCriteria"},
             buildStruct(m_session->remoting(), "Sooloos.Broker.Api.AlbumQueryCriteria", c),
             jstr(args, "how"), "your albums");
        return;
    }
    if (command == "openGenre") {
        openGenre(genreNameFor(args));   // {name} or {oid} (a genre row's GenreLite)
        return;
    }
    if (command == "genreAlbums") {
        // The genre's MORE grid: VirtualAlbumQuery{RequireGenres: [name]} (deep-roon focusMembers).
        m_genreName = jstr(args, "name");
        Fields criteria;
        criteria.emplace_back("RequireGenres", Value(stringListMember({m_genreName})));
        m_genreAlbums->start(m_session.get(), withPrefs("Album", std::move(criteria)));
        return;
    }
    if (command == "genreArtists") {
        // Artists in your library for a genre: main performers, like My Artists.
        const std::string name = jstr(args, "name");
        Fields criteria;
        criteria.emplace_back("RequireIsMainPerformer", Value(true));
        criteria.emplace_back("RequireGenres", Value(stringListMember({name})));
        m_genreArtists->start(m_session.get(), withPrefs("Performer", std::move(criteria)));
        return;
    }
    if (command == "playGenre") {
        // Roon's play_genres: Transport::PlaySwim(Zone, Sooid, SwimParameters{Genres: [name], ...}).
        const std::string name = jstr(args, "name");
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon.notify(kNoZoneText);
            return;
        }
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
        const Bytes swim = swimParameters(m_session->remoting(), "Genres", stringListMember({name}),
                                          broker ? broker->field("BrokerId").toByteArray() : Bytes(),
                                          jstr(args, "how"), showHidden());
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Transport"), "Transport", "PlaySwim",
                        {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
                        Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [this, life, name](const CallResult &r) {
            if (life && !r.success)
                m_roon.notify(std::format("Roon couldn't play {} ({}).", name, r.status));
        }, 15000);
        return;
    }
    if (command == "loadGenreEdit") {
        loadGenreEdit(genreNameFor(args));   // {name} or {oid}
        return;
    }
    if (command == "saveGenreEdit") {
        saveGenreEdit(args);
        return;
    }
    if (command == "composersView") {
        startBrowser("composers");
        return;
    }
    if (command == "loadTags") {
        // target: "album" (the open album, the default) or "genre" (the open genre page).
        m_tagTarget = jstr(args, "target") == "genre" ? m_genreOid : 0;
        m_tagTargetKind = jstr(args, "target") == "genre" ? "genre" : "album";
        m_tagTargets.clear();
        loadTags();
        return;
    }
    if (command == "loadTagsFor") {
        // The tag picker opened from a ⋯ menu (or genre page): check the tags of that item.
        // kind: album track artist composer work playlist tag genre queue (a queue row's track) queueAll; the item by {oid}
        // (a tag also by {key}, a genre also by {name}); no oid = the open page's album / artist / work / playlist / tag /
        // genre. The kind picks EditExplicitTagParameters' list in tagTarget (Roon's TagBase.method_add_<kind>).
        const std::string kind = jstr(args, "kind");
        static const std::set<std::string> kinds = {"album", "track", "artist", "composer", "work", "playlist", "tag", "genre",
                                                    "queue", "queueAll"};
        if (!kinds.contains(kind)) {
            // Roon's add_menu offers Add to tag on none other (EditExplicitTagParameters has no list for recordings,
            // stations or mixes).
            m_roon.notify("Roon can't tag that.");
            return;
        }
        m_tagTargets.clear();
        m_tagTargetKind = kind == "queue" || kind == "queueAll" ? "track" : kind;
        if (kind == "queueAll") {
            // The queue's own ⋮: "Add to tag" for previously queued / upcoming / all items (the tracks of those queue items).
            m_tagTargets = queueTrackObjects(jstrOr(args, "scope", "all"));
            m_tagTarget = 0;
            if (m_tagTargets.empty()) {
                m_roon.notify("Nothing to tag.");
                return;
            }
        } else if (kind == "genre") {
            m_tagTarget = !jstr(args, "oid").empty() || !jstr(args, "name").empty() ? genreObjectFor(args) : m_genreOid;
        } else if (kind == "tag") {
            m_tagTarget = !jstr(args, "oid").empty() || !jstr(args, "key").empty() ? tagObjectFor(args) : m_tagOid;
        } else {
            uint64_t target = menuTarget(kind, oidArg(args, "oid"));
            if (kind == "queue")
                if (const RoonObject *t = queueTrack(m_session->graph(), target))
                    target = t->oid;
            m_tagTarget = kind == "album" && !oidArg(args, "oid") ? 0 : target;
        }
        if (kind != "queueAll" && kind != "album" && !m_tagTarget) {
            m_roon.notify("That isn't loaded any more; open it again.");
            return;
        }
        loadTags();
        return;
    }
    if (command == "tagAlbum" || command == "tagTarget" || command == "tagItem") {
        // EditTag(TagBase, EditTagParameters{EditExplicitTag: EditExplicitTagParameters{Add|Remove<Albums|Tracks|
        // Performers|Playlists|Genres>}}) (official client brooexposure_BROKERTagBase.method_add_*).
        const uint64_t tag = oidArg(args, "tag");
        const bool on = jbool(args, "on");
        const uint64_t subject = !m_tagTargets.empty() ? m_tagTargets.front() : m_tagTarget ? m_tagTarget : m_albumOid;
        const RoonObject *so = m_session->graph().object(subject);
        if (!so || !tag)
            return;
        std::vector<uint64_t> subjects = m_tagTargets.empty() ? std::vector<uint64_t>{subject} : m_tagTargets;
        // The list Roon's TagBase.method_add_<kind> / method_remove_<kind> fills, by the kind loadTagsFor was given: a
        // composer goes in Composers (not Performers), a tag in Tags (never the tag itself: method_add_tags drops it).
        // The album page's own picker (no loadTagsFor target) keeps reading the object's type.
        static const std::map<std::string, std::string> lists = {
            {"album", "Albums"}, {"track", "Tracks"}, {"artist", "Performers"}, {"composer", "Composers"}, {"work", "Works"},
            {"playlist", "Playlists"}, {"genre", "Genres"}, {"tag", "Tags"}};
        std::string what;
        if (const auto it = lists.find(m_tagTargetKind); it != lists.end() && (m_tagTarget || !m_tagTargets.empty())) {
            what = it->second;
        } else {
            what = (hasSuffix(so->typeName, "Track") || hasSuffix(so->typeName, "TrackLite")) ? "Tracks"
                 : hasText(so->typeName, "Performer") ? "Performers"
                 : hasSuffix(so->typeName, "Playlist") ? "Playlists"
                 : hasText(so->typeName, "Work") ? "Works"
                 : hasText(so->typeName, "Genre") ? "Genres"
                 : hasText(so->typeName, "Tag") ? "Tags" : "Albums";
        }
        if (what == "Tags") {
            const RoonObject *to = m_session->graph().object(tag);
            std::erase_if(subjects, [&](uint64_t o) {
                const RoonObject *x = m_session->graph().object(o);
                return o == tag || (to && x && x->field("TagId") == to->field("TagId"));
            });
            if (subjects.empty())
                return;
        }
        Remoting &rem = m_session->remoting();
        Fields explicitFields;
        explicitFields.emplace_back(std::string(on ? "Add" : "Remove") + what, Value(refListMember(subjects)));
        const Bytes explicitEdit = buildStruct(rem, "Sooloos.Broker.Api.EditExplicitTagParameters", explicitFields);
        Fields editFields;
        editFields.emplace_back("EditExplicitTag", Value(explicitEdit));
        const Bytes edit = buildStruct(rem, "Sooloos.Broker.Api.EditTagParameters", editFields);
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Library"), "Library", "EditTag",
                        {"TagBase", "EditTagParameters", "ResultCallback<EditTagResult>"},
                        Args().ref(tag).data() + edit, [this, life](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon refused the tag change ({}).", r.status));
            Timer::singleShot(400, [this, life] { if (life) loadTags(); }, life, m_loop);   // read back what the Core has now
        }, 15000);
        return;
    }
    if (command == "createTag") {
        // RootBase.method_create_tag: CreateTag(CreateTagParameters{Profile, Name}) -> CreateTagResult
        // {NewTag | DuplicatedTag}. forAlbum (the album page's picker) then tags the open album/target.
        const std::string name = trimmed(jstr(args, "name"));
        const bool forAlbum = jbool(args, "forAlbum");
        if (name.empty())
            return;
        const TagCall c = createTagCall(m_session->remoting(), profileObjectOid(), name);
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.paramTypes, c.args,
                        [this, life, name, forAlbum](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon refused to create {} ({}).", name, r.status));
                return;
            }
            const Value res = m_session->graph().decodeReturnValue(r.payload);
            if (res["DuplicatedTag"].refOid() && !res["NewTag"].refOid()) {
                m_roon.notify(std::format("There is already a tag called “{}”.", name));
                return;
            }
            if (!forAlbum) {
                m_roon.notify(std::format("Created tag “{}”.", name));
                loadList("tags", Json::object());
                return;
            }
            // Then tag the open album (or target) with it, once the tag list shows it.
            Timer::singleShot(300, [this, life, name] {
                if (!life)
                    return;
                loadTags([this, life, name] {
                    Timer::singleShot(300, [this, life, name] {
                        if (!life)
                            return;
                        for (const Json &v : asArray(m_roon.tags()))
                            if (loom::base::compareCaseInsensitive(jstr(v, "name"), name) == 0)
                                handleCommand("tagTarget", Json{{"tag", jget(v, "oid")}, {"on", true}});
                    }, life, m_loop);
                });
            }, life, m_loop);
        }, 15000);
        return;
    }
    if (command == "playTag") {
        // brooexposure_BROKERZone.method_play_tags: PlaySwim with SwimParameters{Tags [tag], ...}.
        const RoonObject *zone = internalZone();
        if (!zone) {
            m_roon.notify(kNoZoneText);
            return;
        }
        if (!m_tagOid)
            return;
        const std::string title = jstr(m_roon.tagInfo(), "name");
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
        const TagCall c = playTagCall(m_session->remoting(), zone->oid, m_session->profileId(),
                                      broker ? broker->field("BrokerId").toByteArray() : Bytes(), m_tagOid,
                                      jstr(args, "how"), jbool(m_roon.prefs(), "showHidden"));
        const auto life = m_life.guard();
        m_session->call(m_session->serviceOid("Transport"), c.service, c.method, c.paramTypes, c.args, [this, life, title](const CallResult &r) {
            if (life && !r.success)
                m_roon.notify(std::format("Roon couldn't play {} ({}).", title, r.status));
        }, 15000);
        return;
    }
    if (command == "albumAction") {
        const std::string action = jstr(args, "action");
        const RoonObject *al = m_albumOid ? m_session->graph().object(m_albumOid) : nullptr;
        if (!al) {
            m_roon.notify("The album is still loading.");
            return;
        }
        const std::string title = al->str("Title");
        const uint64_t library = m_session->serviceOid("Library");
        const auto life = m_life.guard();
        auto done = [this, life](const std::string &ok, const std::string &failed) {
            return [this, life, ok, failed](const CallResult &r) {
                if (life)
                    m_roon.notify(r.success ? ok : withStatus(failed, r.status));
            };
        };
        if (action == "favorite" || action == "unfavorite") {
            // FavoriteOrBan(Sooid, IEnumerable<AlbumBase>, FavoriteBanState) with an AlbumLink
            // {AlbumId, Broker, Source}, as deep-roon's roon_favorite sends it.
            Fields link;
            link.emplace_back("AlbumId", al->field("AlbumId"));
            link.emplace_back("Broker", Value(m_session->serviceOid("Broker")));
            if (al->fields.contains("Source"))
                link.emplace_back("Source", al->field("Source"));
            const Bytes item = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.AlbumLink", link);
            const bool on = action == "favorite";
            m_session->call(library, "Library", "FavoriteOrBan",
                            {"Sooid", "IEnumerable<AlbumBase>", "FavoriteBanState", "ResultCallback"},
                            Args().sooid(m_session->profileId()).collection({item}).enumValue(on ? 1 : 0).data(),
                            [this, life, on, title](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't change the heart ({}).", r.status));
                    return;
                }
                m_roon.props().merge("album", Json{{"favorite", on}});
                m_roon.notify(on ? std::format("Added {} to favourites.", title) : std::format("Removed {} from favourites.", title));
            }, 15000);
            return;
        }
        if (action == "listenLater") {
            m_session->call(library, "Library", "SetListenLaterState",
                            {"Sooid", "AlbumBase", "ListenLaterState", "ResultCallback"},
                            Args().sooid(m_session->profileId()).ref(m_albumOid).enumValue(1).data(),
                            done(std::format("Added {} to Listen Later.", title), "Roon didn't add it to Listen Later (%1)."), 15000);
            return;
        }
        return;
    }
    if (command == "itemMenu") {
        // A tag also by {key} (its TagId hex), a genre also by {name}.
        const std::string kind = jstr(args, "kind");
        uint64_t oid = oidArg(args, "oid");
        if (!oid && kind == "tag" && !jstr(args, "key").empty())
            oid = tagObjectFor(args);
        else if (!oid && kind == "genre" && !jstr(args, "name").empty())
            oid = genreObjectFor(args);
        itemMenu(kind, oid, asObject(jget(args, "hint")));
        return;
    }
    if (command == "itemAction") {
        itemAction(jstr(args, "kind"), oidArg(args, "oid"), jstr(args, "action"), asObject(jget(args, "args")));
        return;
    }
    if (command == "moveQueueItem") {
        moveQueueItem(oidArg(args, "id"), oidArg(args, "on"));
        return;
    }
    if (command == "movePlaylistItem") {
        const uint64_t item = oidArg(args, "item");
        const uint64_t on = oidArg(args, "on");
        const uint64_t svc = m_session->serviceOid("Playlists");
        if (!svc || !m_playlistOid || !item || !on || item == on)
            return;
        Model *model = m_roon.list("playlist");
        int from = -1, to = -1;
        for (int i = 0; model && i < model->count(); ++i) {
            const uint64_t k = loom::base::parseUInt64(jstr(model->get(i), "key")).value_or(0);
            if (k == item)
                from = i;
            if (k == on)
                to = i;
        }
        const Insertion where = (from >= 0 && to >= 0 && to > from) ? Insertion::After : Insertion::Before;
        const uint64_t pl = m_playlistOid;
        const Call c = calls::playlistMoveItems(pl, {item}, where, on);
        const auto life = m_life.guard();
        m_session->call(svc, c.service, c.method, c.types, c.args, [this, life, pl](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon didn't move that track ({}).", r.status));
            if (m_playlistOid == pl)
                handleCommand("openPlaylist", Json{{"oid", std::to_string(pl)}});
        }, 15000);
        return;
    }
    if (command == "removeListenLater") {
        const uint64_t library = m_session->serviceOid("Library");
        const uint64_t itemOid = oidArg(args, "itemOid");
        const uint64_t targetOid = oidArg(args, "oid");
        const std::string kind = jstr(args, "kind");
        const std::string title = jstr(args, "title");
        if (!library)
            return;
        Call c;
        if (itemOid) {
            // A Listen Later row's id is the album / track / artist its item points at (ListenLaterItem is by value, it
            // has no oid to send back): the typed overload for that item's kind, as the bulk actions do.
            const auto rootIt = m_listRoots.find("listenlater");
            const RoonObject *root = rootIt == m_listRoots.end() ? nullptr : m_session->graph().object(rootIt->second);
            std::string itemBase;
            for (const ListenLaterEntry &e : listenLaterEntries(m_session->graph(), root))
                if (e.target == itemOid)
                    itemBase = e.base;
            if (itemBase.empty())
                return;
            c = calls::setListenLater(m_session->profileId(), itemBase, itemOid, 0);
        } else if (targetOid) {
            const std::string base = kind == "album" ? "AlbumBase"
                                   : kind == "artist" ? "PerformerBase"
                                   : "TrackBase";
            c = calls::setListenLater(m_session->profileId(), base, targetOid, 0);
        } else {
            return;
        }
        const auto life = m_life.guard();
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, title](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon didn't remove it from Listen Later ({}).", r.status));
                return;
            }
            m_roon.notify(title.empty() ? std::string("Removed from Listen Later.")
                                        : std::format("Removed {} from Listen Later.", title));
            loadList("listenlater", Json::object());
        }, 15000);
        return;
    }
    if (command == "addRadioStation") {
        const uint64_t radio = m_session->serviceOid("Radio");
        const std::string url = trimmed(jstr(args, "url"));
        const std::string name = trimmed(jstr(args, "name"));
        const std::string desc = trimmed(jstr(args, "description"));
        if (!radio || url.empty())
            return;
        const auto life = m_life.guard();
        auto create = [this, life, radio](const std::string &stName, const std::string &stUrl, const std::string &stDesc) {
            if (!life || !m_session)
                return;
            const Call c = calls::radioCreateStation(m_session->remoting(), stName.empty() ? stUrl : stName, stUrl, stDesc);
            m_session->call(radio, c.service, c.method, c.types, c.args, [this, life, stName, stUrl](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't add the station ({}).", r.status));
                    return;
                }
                m_roon.notify(std::format("Added {} to My Live Radio.", stName.empty() ? stUrl : stName));
                loadList("myliveradio", Json::object());
            }, 20000);
        };
        if (!name.empty()) {
            create(name, url, desc);
        } else {
            const Call c = calls::radioAddChannelByUrl(url);
            m_session->call(radio, c.service, c.method, c.types, c.args, [this, life, url, desc, create](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon couldn't resolve that station URL ({}).", r.status));
                    return;
                }
                const Value ch = m_session->graph().decodeReturnValue(r.payload);
                const std::string resolvedName = trimmed(ch["Name"].toString());
                const std::string resolvedDesc = desc.empty() ? trimmed(ch["Description"].toString()) : desc;
                create(resolvedName.empty() ? url : resolvedName, url, resolvedDesc);
            }, 20000);
        }
        return;
    }
    if (command == "trackAction") {
        trackAction(oidArg(args, "oid"), jstr(args, "action"));
        return;
    }
    if (command == "workView") {
        m_roon.props().merge("work", Json{{"view", args}});
        loadWorkBrowser();
        return;
    }
    if (command == "workMore") {
        moreWork();
        return;
    }
    if (command == "playWork") {
        // Transport::PlayWork(Zone, Sooid, PlayParameters, WorkBase, bool includehidden,
        // bool includeallperformances, ResultCallback<PlayFeedback>) (catalog + Core Transport/Module.cs).
        const uint64_t given = oidArg(args, "oid");
        const RoonObject *wo = given ? m_session->graph().object(given) : nullptr;
        const uint64_t work = wo ? given : m_workOid;
        if (!work) {
            m_roon.notify("The composition is still loading.");
            return;
        }
        play("PlayWork", {"WorkBase", "bool", "bool"}, Args().ref(work).boolean(false).boolean(false).data(), jstr(args, "how"),
             wo ? wo->str("Title") : jstr(m_roon.work(), "title"));
        return;
    }
    if (command == "playRecording") {
        const int index = jint(args, "index");
        Json row = Json::object();
        for (const Json &r : asArray(jget(m_roon.work(), "rows")))
            if (jint(r, "index") == index)
                row = asObject(r);
        std::vector<uint64_t> oids;
        for (const Json &o : asArray(jget(row, "oids")))
            oids.push_back(loom::base::parseUInt64(jstr(o)).value_or(0));
        if (oids.empty()) {
            m_roon.notify("That recording isn't loaded any more; open the composition again.");
            return;
        }
        play("PlayTracks", {"IEnumerable<TrackBase>"}, Args().refCollection(oids).data(), jstr(args, "how"), jstr(row, "title"));
        return;
    }
    if (command == "artistWorksView") {
        m_roon.props().merge("artist", Json{{"worksView", args}});
        loadArtistWorks();
        return;
    }
    if (command == "artistWorksMore") {
        moreArtistWorks();
        return;
    }
    if (command == "playArtist") {
        const std::string how = jstr(args, "how");
        const std::string name = jstr(m_roon.artist(), "name");
        if (!m_artistOid) {
            m_roon.notify("The artist is still loading.");
            return;
        }
        if (how == "radio") {
            const RoonObject *zone = internalZone();
            if (!zone) {
                m_roon.notify(kNoZoneText);
                return;
            }
            Fields swimFields;
            swimFields.emplace_back("Performers", Value(refListMember({m_artistOid})));
            const Bytes swim = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.SwimParameters", swimFields);
            const auto life = m_life.guard();
            m_session->call(m_session->serviceOid("Transport"), "Transport", "PlaySwim",
                            {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
                            Args().ref(zone->oid).sooid(m_session->profileId()).data() + swim, [this, life, name](const CallResult &r) {
                if (life && !r.success)
                    m_roon.notify(std::format("Roon couldn't start radio from {} ({}).", name, r.status));
            }, 15000);
            return;
        }
        // PlayPerformer(..., PerformerBase performer, bool includehidden)
        play("PlayPerformer", {"PerformerBase", "bool"}, Args().ref(m_artistOid).boolean(false).data(), how, name);
        return;
    }
    if (command == "playAlbumDisc") {
        const int disc = jint(args, "disc");
        const std::string how = jstrOr(args, "how", "now");
        const ObjectGraph &g = m_session->graph();
        std::vector<uint64_t> discTracks;
        for (uint64_t oid : albumTrackOids()) {
            const RoonObject *t = g.object(oid);
            if (!t)
                continue;
            const int m = t->field("MediaNumber").toInt();
            if ((m > 0 ? m : 1) != disc)
                continue;
            if (profileFlag(t->field("IsBanned"), m_session->profileId()))
                continue;
            discTracks.push_back(oid);
        }
        if (discTracks.empty()) {
            m_roon.notify(std::format("No playable tracks on Disc {}.", disc));
            return;
        }
        play("PlayTracks", {"IEnumerable<TrackBase>"}, Args().refCollection(discTracks).data(), how, std::format("Disc {}", disc));
        return;
    }
    if (command == "playAlbumTrack") {
        const std::vector<uint64_t> tracks = albumTrackOids();
        const int index = jint(args, "index");
        if (index < 0 || index >= int(tracks.size())) {
            m_roon.notify("The album is still loading.");
            return;
        }
        const std::string how = jstr(args, "how");
        const std::string title = m_session->graph().object(tracks.at(size_t(index)))->str("Title");
        if (how == "from")   // this track, then the rest of the album
            play("PlayTracks", {"IEnumerable<TrackBase>"},
                 Args().refCollection(std::vector<uint64_t>(tracks.begin() + index, tracks.end())).data(), "now", title);
        else if (how.ends_with("FromHere"))   // Roon's "Play from here" / "Add next from here" / "Queue from here" (tracks_from_here)
            play("PlayTracks", {"IEnumerable<TrackBase>"},
                 Args().refCollection(std::vector<uint64_t>(tracks.begin() + index, tracks.end())).data(), how, title);
        else if (how == "radio")   // play_tracks with start_radio: PlaySwim seeded by the track
            playSelection("track", {tracks.at(size_t(index))}, "radio");
        else
            play("PlayTrack", {"TrackBase"}, Args().ref(tracks.at(size_t(index))).data(), how, title);
        return;
    }
    if (command == "profile") {
        const Bytes id = loom::base::fromHex(jstr(args, "id"));
        const Bytes before = m_session->profileId();
        IniSettings(m_state.settingsFile()).setValue("core/profile", jstr(args, "id"));
        m_session->setProfileOverride(id);
        publishProfiles();
        if (m_session->profileId() == before)
            return;   // the profile in use, picked again: what is on show stays
        loadListenLaterPrefs();
        m_genreName.clear();   // another profile gets other genre picks: the open genre is asked for again below
        restartLibrary();
        resetRecents();   // recents are per profile
        // Everything on show follows at once, as in Roon (home_reload runs on a profile change): Home, the playlists, what plays
        // (its heart), the scrobblers, and each page a frontend has open.
        resetHome();
        loadHome();
        publishPlaylists();
        followZone();
        m_coreSettingsTimer.start();
        if (m_continueOn) {   // the other profile's tile goes at once
            dropContinueListening();
            publishContinueListening();
            m_continueTimer.start();
        }
        reloadPages();
        return;
    }
    if (command == "addRecentSearch") {
        addRecentSearch(args);
        return;
    }
    if (command == "removeRecentSearch") {
        removeRecentSearches({jstr(args, "id")});
        return;
    }
    if (command == "clearRecentSearches") {
        std::vector<std::string> ids;
        for (const Json &v : asArray(m_roon.recentSearches()))
            ids.push_back(jstr(v, "id"));
        removeRecentSearches(ids);
        return;
    }
    if (command == "openAlbum")
        openAlbum(jstr(args, "key"), jstr(args, "performer"));
}

// The PerformerId openArtist takes for an object a menu or a credit link carries: a PerformerLite / Performer (album main
// performers, work composers, track and now-playing credits), or anything that refs one as `Performer`.
std::string LiveSource2::performerKeyOf(uint64_t oid) const
{
    if (!m_session || !oid)
        return {};
    const ObjectGraph &g = m_session->graph();
    const RoonObject *o = g.object(oid);
    if (o && !o->field("PerformerId").isValid())
        o = g.object(o->ref("Performer"));
    if (!o || !o->field("PerformerId").isValid())
        return {};
    return std::to_string(o->field("PerformerId").toULongLong());
}

// A tag for {oid} (the Tag object) or {key} (TagId hex, list:tags rows); 0 when neither resolves.
uint64_t LiveSource2::tagObjectFor(const Json &args) const
{
    if (!m_session)
        return 0;
    const ObjectGraph &g = m_session->graph();
    if (const uint64_t oid = oidArg(args, "oid"); oid && g.object(oid))
        return oid;
    const std::string key = loom::base::jstr(args, "key");
    if (key.empty())
        return 0;
    const Bytes id = loom::base::fromHex(key);
    for (const char *type : {"TagLite", "ExplicitTagLite", "SmartTagLite", "Tag", "ExplicitTag", "SmartTag"})
        for (const RoonObject *t : g.byType(type))
            if (t->field("TagId").toByteArray() == id)
                return t->oid;
    return 0;
}

// A genre for {oid} (a GenreLite / BrowserGenre) or {name}; 0 when neither resolves.
uint64_t LiveSource2::genreObjectFor(const Json &args) const
{
    if (!m_session)
        return 0;
    const ObjectGraph &g = m_session->graph();
    if (const uint64_t oid = oidArg(args, "oid"); oid && g.object(oid))
        return oid;
    const std::string name = loom::base::jstr(args, "name");
    if (name.empty())
        return 0;
    if (m_genreOid)
        if (const RoonObject *open = g.object(m_genreOid); open && open->str("Name") == name)
            return m_genreOid;
    for (const char *type : {"GenreLite", "BrowserGenre", "Genre"})
        for (const RoonObject *o : g.byType(type))
            if (o->str("Name") == name)
                return o->oid;
    return 0;
}

// The genre name the genre page and editor take: {name}, else the {oid}'s Name.
std::string LiveSource2::genreNameFor(const Json &args) const
{
    if (const std::string name = loom::base::jstr(args, "name"); !name.empty())
        return name;
    const RoonObject *o = m_session ? m_session->graph().object(oidArg(args, "oid")) : nullptr;
    return o ? o->str("Name") : std::string();
}

} // namespace loom::daemon2
