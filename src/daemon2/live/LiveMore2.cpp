// LiveSource2: displays (Roon's three modes and rename), queue "Export" and "Add to tag", the top bar alerts, the Discover page
// and the Home statistics modals, share links, Essentials settings and saved daily mixes. Port of src/daemon/LiveMore.cpp.
// See docs/ipc-protocol.md "Displays", "Queue tags and export", "Alerts", "Discover", "Home statistics lists", "Share link",
// "Round 3 additions".
#include "LiveSource2.h"
#include "ExportNaming2.h"
#include "FeatureTexts2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"
#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <chrono>
#include <ctime>
#include <algorithm>
#include <format>
#include <functional>
#include <optional>
#include <regex>
#include <set>
#include <set>
#include <utility>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jstr;
using loom::base::jstrOr;
using loom::base::jint;
using loom::base::jget;
namespace media = loom::daemon2::media;

namespace {

int64_t dotnetMs(const Value &v)
{
    if (!v.isValid())
        return 0;
    const int64_t ticks = int64_t(v.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
    const int64_t epoch = 621355968000000000LL;
    return ticks > epoch ? (ticks - epoch) / 10000 : 0;
}

uint64_t oidOf(const Value &v)
{
    return v.isRef() ? v.refOid() : 0;
}

std::string csvCell(const std::string &s)
{
    if (s.find(',') == std::string::npos && s.find('"') == std::string::npos && s.find('\n') == std::string::npos)
        return s;
    return "\"" + loom::base::replaceAll(s, "\"", "\"\"") + "\"";
}

// QVariantMap::value(key) on a ValueMap: an invalid Value when absent.
const Value &mapValue(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

// An IDictionary<string, string> LengthPrefixed blob (Alert.TextParameters, Nag.AlertText): flexInt(n), then n key / value strings
// (inferred from the other length-prefixed lists on this wire; an unreadable blob gives an empty map).
Json stringDictionary(const Value &blob)
{
    Json out = Json::object();
    const Bytes b = blob.toByteArray();
    if (b.empty())
        return out;
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    for (uint32_t i = 0; i < n && r.ok(); ++i) {
        const auto k = r.string();
        const auto v = r.string();
        if (!k || !v)
            break;
        out[*k] = *v;
    }
    return out;
}

} // namespace

bool LiveSource2::handleMoreCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{
        "setDisplayMode", "renameDisplay", "setDisplayEnabled", "setDisplayLyrics",
        "queueExport", "queueExportClear", "alertsSnooze", "discoverLoad",
        "discoverClear", "homeStatsMore", "homeStatsMoreClear", "shareLink",
        "essentialsShowAll", "essentialsHiddenCount", "saveDailyMix",
        // item menus (loomd2 only; docs "Item menus")
        "itemExport", "albumImages", "albumImagesClear", "albumSetMainImage", "reportJunk", "stationLibrary",
        "queueParts", "queuePartsClear",
    };
    if (!mine.contains(command))
        return false;
    if (command == "queueParts") {
        loadQueueParts(loom::base::parseUInt64(jstr(args, "id")).value_or(0));
        return true;
    }
    if (command == "queuePartsClear") {
        m_roon.setQueueParts(Json::object());
        return true;
    }
    if (command == "itemExport") {
        exportItem(jstr(args, "kind"), loom::base::parseUInt64(jstr(args, "oid")).value_or(0));
        return true;
    }
    if (command == "albumImages") {
        const uint64_t oid = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        if (oid || m_albumOid)
            loadAlbumImages(oid ? oid : m_albumOid);
        return true;
    }
    if (command == "albumImagesClear") {
        ++m_albumImagesSeq;
        if (m_albumImagesHeld && m_session && m_albumImagesHeld != m_albumOid)
            m_session->release(m_albumImagesHeld);
        m_albumImagesHeld = 0;
        m_roon.setAlbumImages(Json::object());
        return true;
    }
    if (command == "albumSetMainImage" || command == "reportJunk" || command == "stationLibrary") {
        const ObjectGraph &g = m_session->graph();
        const uint64_t oid = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        const uint64_t library = m_session->serviceOid("Library");
        if (command == "albumSetMainImage") {
            // The album the gallery was loaded for (its full Album), else the given one; `image` is an albumImages row id.
            const uint64_t image = loom::base::parseUInt64(jstr(args, "image")).value_or(0);
            const uint64_t album = loom::base::parseUInt64(jstr(m_roon.albumImages(), "album")).value_or(0);
            const uint64_t target = album && jstr(m_roon.albumImages(), "oid") == std::to_string(oid) ? album : (oid ? oid : m_albumOid);
            if (!target || !image)
                return true;
            const auto life = m_life.guard();
            sendCall(library, calls::setMainImage(target, image), "Set as album cover.", "Roon didn't change the album cover (%1).",
                     [this, life, target] {
                if (life && m_albumImagesHeld == target)
                    loadAlbumImages(loom::base::parseUInt64(jstr(m_roon.albumImages(), "oid")).value_or(target));
            });
            return true;
        }
        if (command == "reportJunk") {
            const uint64_t album = oid ? oid : m_albumOid;
            if (album)
                sendCall(library, calls::reportJunkContent({album}), "Reported Junk Content", "Roon couldn't report it (%1).");
            return true;
        }
        // stationLibrary {oid, add}: a station row's Channel (or the open station page's).
        const RoonObject *ch = g.object(oid);
        if (!ch) {
            m_roon.notify("That station isn't loaded any more.");
            return true;
        }
        const bool add = !loom::base::jhas(args, "add") || loom::base::jbool(args, "add");
        const std::string name = loom::base::trimmed(ch->str("Name"));
        const auto life = m_life.guard();
        sendCall(m_session->serviceOid("Radio"), calls::radioLibrary(add, {oid}),
                 add ? std::format("Added {} to My Live Radio.", name) : std::format("Removed {} from your library.", name),
                 add ? "Roon didn't add the station (%1)." : "Roon didn't remove the station (%1).", [this, life] {
            if (life)
                loadList("myliveradio", Json::object());
        });
        return true;
    }
    if (command == "queueExportClear") {
        ++m_exportSeq;
        for (uint64_t o : std::exchange(m_exportHeld, std::vector<uint64_t>{}))
            if (m_session)
                m_session->release(o);
        m_roon.setExportInfo(Json::object());
        return true;
    }
    if (command == "discoverClear") {
        ++m_discoverSeq;
        if (m_discoverOid && m_session && m_session->state() == Session::State::Ready) {
            const Call c = calls::discoverResultDispose();
            m_session->callNoReply(m_discoverOid, c.service, c.method, c.types, c.args);
            m_session->release(m_discoverOid);
        }
        m_discoverOid = 0;
        m_roon.setDiscover(Json::object());
        return true;
    }
    if (command == "homeStatsMoreClear") {
        ++m_statsMoreSeq;
        if (m_statsMoreOid && m_session && m_session->state() == Session::State::Ready) {
            const Call c = calls::profileStatsDiscard();
            m_session->callNoReply(m_statsMoreOid, c.service, c.method, c.types, c.args);
            m_session->release(m_statsMoreOid);
        }
        m_statsMoreOid = 0;
        m_roon.setHomeStatsMore(Json::object());
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const auto g = m_life.guard();

    if (command == "setDisplayMode" || command == "renameDisplay" || command == "setDisplayEnabled" || command == "setDisplayLyrics") {
        const uint64_t oid = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        if (!oid || !m_session->graph().object(oid))
            return true;
        Call c;
        if (command == "renameDisplay") {
            const std::string name = loom::base::trimmed(jstr(args, "name"));
            if (name.empty())
                return true;
            c = calls::zoneDisplaySetName(name);
        } else if (command == "setDisplayEnabled") {
            c = calls::zoneDisplaySetIsEnabled(loom::base::jbool(args, "enabled"));
        } else if (command == "setDisplayLyrics") {
            c = calls::zoneDisplaySetEnableLyrics(loom::base::jbool(args, "enabled"));
        } else {
            const std::string mode = jstr(args, "mode");
            const RoonObject *zone = internalZone();
            if (mode == "stop") {
                c = calls::zoneDisplayDeactivate();
            } else if (zone && mode == "now") {
                c = calls::zoneDisplayActivate(zone->oid);
            } else if (zone && mode == "start") {
                c = calls::zoneDisplayAddAutomaticZone(zone->oid);
            } else if (zone && mode == "manual") {
                c = calls::zoneDisplayRemoveAutomaticZone(zone->oid);
            } else {
                m_roon.notify(zone ? "Unknown display mode." : "Pick a zone first.");
                return true;
            }
        }
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, g](const CallResult &r) {
            if (!g)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't change the display ({}).", r.status));
            publishDisplays();
        }, 10000);
        return true;
    }

    if (command == "alertsSnooze") {
        // BackgroundWork::SnoozeAlert() (no callback): "Remind Me Later" on the stale background work notice.
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid("Broker"));
        if (const uint64_t bw = broker ? broker->ref("BackgroundWork") : 0)
            m_session->callNoReply(bw, "BackgroundWork", "SnoozeAlert", {}, Bytes());
        return true;
    }

    if (command == "queueExport") {
        exportQueue(jstrOr(args, "scope", "all"));
    } else if (command == "discoverLoad") {
        loadDiscover(jint(args, "birthYear"), jint(args, "maxCount"));
    } else if (command == "homeStatsMore") {
        loadHomeStatsMore(jstr(args, "kind"), jstr(args, "period"));
    } else if (command == "shareLink") {
        // Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase, ResultCallback<string>).
        const std::string kind = jstr(args, "kind");
        const uint64_t oid = menuTarget(kind, loom::base::parseUInt64(jstr(args, "oid")).value_or(0));
        const std::string base = kind == "album" ? "AlbumBase" : kind == "artist" ? "PerformerBase"
                               : kind == "track" ? "TrackBase" : std::string();
        const uint64_t sharing = m_session->serviceOid("Sharing");
        if (base.empty() || !oid || !sharing) {
            m_roon.setShareLink(Json::object({{"kind", kind}, {"failed", true}}));
            return true;
        }
        const std::string oidText = std::to_string(oid);
        m_roon.setShareLink(Json::object({{"kind", kind}, {"oid", oidText}, {"loading", true}}));
        const Call c = calls::getShareLink(m_session->profileId(), base, oid);
        m_session->call(sharing, c.service, c.method, c.types, c.args, [this, g, kind, oidText](const CallResult &r) {
            if (!g)
                return;
            std::string url;
            if (r.success) {
                BinaryReader rd(r.payload);
                url = rd.string().value_or(std::string());
            }
            m_roon.setShareLink(Json::object({{"kind", kind}, {"oid", oidText}, {"url", url}, {"failed", url.empty()}, {"status", r.status}}));
        }, 15000);
    } else if (command == "essentialsShowAll" || command == "essentialsHiddenCount") {
        // Settings: "Show Essentials for all artists" (ShowDiscoveryStripForAllPerformers) and GetHiddenDiscoveryStripCount.
        const bool showAll = command == "essentialsShowAll";
        const Call c = showAll ? calls::showDiscoveryStripForAll(m_session->profileId()) : calls::getHiddenDiscoveryStripCount(m_session->profileId());
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, g, showAll](const CallResult &r) {
            if (!g)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon couldn't change Essentials ({}).", r.status));
                return;
            }
            int count = 0;
            if (!showAll) {
                BinaryReader rd(r.payload);
                count = rd.integer();
            }
            m_extras["essentialsHiddenCount"] = count;
            m_roon.setArtistExtras(m_extras);
            if (showAll)
                m_roon.notify("Essentials show for all artists again.");
        }, 15000);
    } else if (command == "saveDailyMix") {
        // Mix::GetItems -> every MixItem's tracks -> Playlists::CreatePlaylistFromMediaIds named "Daily Mix: <genre>" (the client's
        // mix_name_for_playlist string; a performer mix uses the performer's name the same way: inferred).
        const uint64_t mix = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        const RoonObject *mo = m_session->graph().object(mix);
        if (!mo)
            return true;
        const ValueMap genre = mo->field("GenreMixDescription").toMap();
        const ValueMap person = mo->field("PerformerMixDescription").toMap();
        std::string subject = !genre.empty() ? mapValue(genre, "GenreName").toString() : mapValue(person, "PerformerName").toString();
        std::string name = loom::base::trimmed(jstr(args, "name"));
        if (name.empty())
            name = "Daily Mix: " + subject;
        const Call c = calls::mixGetItems();
        m_session->call(mix, c.service, c.method, c.types, c.args, [this, g, name](const CallResult &r) {
            if (!g)
                return;
            const uint64_t list = r.success ? oidOf(m_session->graph().decodeReturnValue(r.payload)) : 0;
            if (!list) {
                m_roon.notify(std::format("Roon didn't send the mix ({}).", r.status));
                return;
            }
            m_session->retain(list);
            untilComplete([this, list, name] {
                const ObjectGraph &gr = m_session->graph();
                const RoonObject *l = gr.object(list);
                if (!l || !l->loaded)
                    return false;
                std::vector<uint64_t> ids;
                bool complete = true;
                for (const RoonObject *item : gr.resolveItems(l)) {
                    const RoonObject *tl = gr.object(item->ref("Tracks"));
                    if (!tl || !tl->loaded) {
                        complete = false;
                        continue;
                    }
                    for (const RoonObject *t : gr.resolveItems(tl))
                        if (t->field("TrackId").isValid())
                            ids.push_back(t->field("TrackId").toULongLong());
                }
                if (!complete)
                    return false;
                m_session->release(list);
                if (ids.empty()) {
                    m_roon.notify("That mix has no tracks.");
                    return true;
                }
                const Call create = calls::playlistCreate(profileObjectOid(), name, ids);
                sendCall(m_session->serviceOid("Playlists"), create, "Saved " + name + ".", "Roon didn't save the mix (%1).");
                return true;
            }, 20);
        }, 15000);
    }
    return true;
}

// ---- queue export ------------------------------------------------------------------------------------------------------------

// exportInfo {scope, loading, failed, count, tracks:[{trackId, oid, title, artist, album, albumArtist, trackNumber, mediaNumber, format,
// source, remote, filePath, httpPath, outputPath, tags:[{key, value}], duplicates}], manifestCsv}. Roon's Export copies the audio files
// (a local Core: FilePath, a remote one: HttpPath over HTTP) into a folder the user picks, re-tags them with FileTags, and names them
// `outputPath`; none of that happens here, loomd only asks the Core for the same TrackExportInfo and the same naming.
void LiveSource2::exportQueue(const std::string &scope)
{
    const std::vector<uint64_t> tracks = queueTrackObjects(scope);
    if (tracks.empty()) {
        ++m_exportSeq;
        for (uint64_t o : std::exchange(m_exportHeld, std::vector<uint64_t>{}))
            m_session->release(o);
        m_roon.setExportInfo(Json::object({{"scope", scope}, {"count", 0}, {"tracks", Json::array()}}));
        m_roon.notify("Nothing to export.");
        return;
    }
    startExport(scope, std::string(), calls::getTrackExportInfoForTracks(tracks), int(tracks.size()));
}

// One export: the Core's TrackExportInfo list for `c`, into exportInfo (queueExport and itemExport). `title` (the item's name)
// goes into the prop when not empty; `count` (the queue's track count) into the loading state when known.
void LiveSource2::startExport(const std::string &scope, const std::string &title, const Call &c, int count)
{
    const int seq = ++m_exportSeq;
    for (uint64_t o : std::exchange(m_exportHeld, std::vector<uint64_t>{}))
        m_session->release(o);
    Json loading = Json::object({{"scope", scope}, {"loading", true}});
    if (count >= 0)
        loading["count"] = count;
    if (!title.empty())
        loading["title"] = title;
    m_roon.setExportInfo(loading);
    const auto g = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, g, seq, scope, title](const CallResult &r) {
        if (!g || seq != m_exportSeq)
            return;
        if (!r.success) {
            Json failed = Json::object({{"scope", scope}, {"failed", true}, {"status", r.status}});
            if (!title.empty())
                failed["title"] = title;
            m_roon.setExportInfo(failed);
            m_roon.notify(std::format("Roon couldn't prepare the export ({}).", r.status));
            return;
        }
        const ValueList infos = m_session->graph().decodeListReturn(r.payload);
        std::vector<uint64_t> held;
        for (const Value &v : infos)
            if (const uint64_t t = oidOf(v.get("Track")))
                held.push_back(t);
        for (uint64_t o : held)
            m_session->retain(o);
        m_exportHeld = held;
        untilComplete([this, seq, scope, title, infos] {
            if (seq != m_exportSeq)
                return true;
            const ObjectGraph &gr = m_session->graph();
            bool complete = true;
            Json rows = Json::array();
            std::vector<std::string> csv{"Output path,Source file,Download path,Format"};
            for (const Value &x : infos) {
                const RoonObject *t = gr.object(oidOf(x.get("Track")));
                if (!t || !t->loaded || t->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                const RoonObject *album = gr.object(t->ref("Album"));
                // FileTags: IList<Tuple<string, string>> (ExportTrack builds MusicTags from them); the tag names are the file's own.
                Json tags = Json::array();
                std::map<std::string, std::string> byKey;
                media::TagPairs pairs;
                for (const auto &[k, val] : ObjectGraph::decodeStringPairs(x.get("FileTags").toByteArray())) {
                    pairs.emplace_back(k, val);
                    if (k.empty())
                        continue;
                    tags.push_back(Json::object({{"key", k}, {"value", val}}));
                    byKey[loom::base::toLowerUnicode(k)] = val;
                }
                // outputPath: the name ExportTrack gives the file (ExportNaming2: the file's own tags only, the album's Version, MQA,
                // the extension of the served path), the one the export writes under its destination.
                const std::string filePath = x.get("FilePath").toString(), httpPath = x.get("HttpPath").toString();
                const bool remote = filePath.empty() && !httpPath.empty();
                const media::ExportName en = media::exportName(pairs, album ? album->str("Version") : std::string(),
                                                               x.get("MQAOriginalSampleRate").isValid(), media::exportSourcePath(httpPath, filePath));
                const std::string output = media::exportJoin(en.dir, en.file);
                // The row's display fields: the file's tags, else the library's names and numbers.
                auto byKeyValue = [&byKey](const std::string &k, const std::string &def = std::string()) {
                    const auto it = byKey.find(k);
                    return it == byKey.end() ? def : it->second;
                };
                const std::string albumRowArtist = album ? jstr(liveAlbumRow(gr, *album), "artist") : std::string();
                const std::optional<std::string> albumArtistN = en.albumArtist ? en.albumArtist : std::optional<std::string>(albumRowArtist);
                const std::optional<std::string> albumTitleN = en.album ? en.album : std::optional<std::string>(album ? jstr(liveAlbumRow(gr, *album), "title") : std::string());
                const std::optional<std::string> titleN = en.title ? en.title : std::optional<std::string>(t->str("Title"));
                const int number = en.trackNumber.value_or(t->field("TrackNumber").toInt());
                const int mediaNumber = en.mediaNumber.value_or(t->field("MediaNumber").toInt());
                const std::string fileArtist = byKeyValue("artist");
                rows.push_back(Json::object({{"trackId", std::to_string(t->field("TrackId").toULongLong())},
                                             {"oid", std::to_string(t->oid)}, {"title", titleN.value_or(std::string())},
                                             {"artist", fileArtist}, {"album", albumTitleN.value_or(std::string())},
                                             {"albumArtist", albumArtistN.value_or(std::string())}, {"trackNumber", number}, {"mediaNumber", mediaNumber},
                                             {"format", x.get("Format").toJson()}, {"remote", remote},
                                             {"filePath", filePath}, {"httpPath", httpPath}, {"outputPath", output},
                                             {"tags", tags}}));
                csv.push_back(loom::base::join({csvCell(output), csvCell(filePath), csvCell(httpPath), x.get("Format").toString()}, ","));
            }
            Json info = Json::object({{"scope", scope}, {"loading", !complete}, {"count", int(rows.size())},
                                      {"tracks", rows}, {"manifestCsv", loom::base::join(csv, "\n")}});
            if (!title.empty())
                info["title"] = title;
            // dialog_export_to_folder (sync.broo:343-360): "<N> <kind>(s) will be exported" for the items the export was
            // opened with (one item from a menu; the queue's tracks).
            {
                static const std::set<std::string> items{"album", "artist", "composer", "work", "performance", "track", "playlist", "mix"};
                const bool one = items.contains(scope);
                const int n = one ? 1 : int(rows.size());
                const std::string kind = one ? scope : std::string("track");
                info["itemCount"] = n;
                info["itemKind"] = kind;
                info["itemsText"] = exportItemsText(kind, n);
            }
            m_roon.setExportInfo(info);
            return complete;
        }, 20);
    }, 30000);
}

// ---- item menus: Export..., album images, Report Junk Content, stations in the library ---------------------------------------

// Export... on one item (Roon.Client.Models.Export): the typed GetTrackExportInfoFor<Kind> call; a playlist's or a daily
// mix's own tracks (Playlist::GetItems / Mix::GetItems) through GetTrackExportInfoForTracks.
void LiveSource2::exportItem(const std::string &kind, uint64_t oid)
{
    const ObjectGraph &g = m_session->graph();
    uint64_t target = kind == "queue" ? 0 : menuTarget(kind, oid);
    if (kind == "queue")
        if (const RoonObject *t = queueTrack(g, oid))
            target = t->oid;
    // A recording: the work page row's oid is its first Track (Roon's trackperformances); the export takes its Performance.
    if (kind == "performance") {
        const RoonObject *perf = performanceOf(g, oid);
        target = perf ? perf->oid : 0;
    }
    const RoonObject *o = g.object(target);
    if (!o) {
        m_roon.notify("That isn't loaded any more; open it again.");
        return;
    }
    const RoonObject *perfWork = kind == "performance" ? g.object(o->ref("Work")) : nullptr;   // a recording: its work's title
    const std::string title = kind == "album" ? albumTitle(*o)
                              : (kind == "artist" || kind == "composer") ? performerName(*o)
                              : perfWork ? perfWork->str("Title")
                              : loom::base::trimmed(o->str(o->fields.contains("Name") ? "Name" : "Title"));
    static const std::map<std::string, std::string> typed = {{"track", "Tracks"}, {"queue", "Tracks"}, {"album", "Albums"},
                                                             {"artist", "Performers"}, {"composer", "Composers"},
                                                             {"work", "Works"}, {"performance", "Performances"}};
    if (const auto it = typed.find(kind); it != typed.end()) {
        startExport(kind, title, calls::getTrackExportInfoFor(it->second, {target}));
        return;
    }
    if (kind != "playlist" && kind != "mix") {
        m_roon.notify("Roon has no export for that.");
        return;
    }
    // A playlist: Query<PlaylistItem> -> each item's Track. A mix: DataList<MixItem> -> each item's Tracks list.
    const int seq = ++m_exportSeq;
    m_roon.setExportInfo(Json::object({{"scope", kind}, {"loading", true}, {"title", title}}));
    const auto life = m_life.guard();
    const bool mix = kind == "mix";
    auto got = [this, life, seq, kind, title, mix](const CallResult &r) {
        if (!life || seq != m_exportSeq)
            return;
        const uint64_t list = r.success ? oidOf(m_session->graph().decodeReturnValue(r.payload)) : 0;
        if (!list) {
            m_roon.setExportInfo(Json::object({{"scope", kind}, {"failed", true}, {"status", r.status}, {"title", title}}));
            m_roon.notify(std::format("Roon couldn't prepare the export ({}).", r.status));
            return;
        }
        m_session->retain(list);
        untilComplete([this, seq, kind, title, mix, list] {
            const ObjectGraph &gr = m_session->graph();
            const RoonObject *l = gr.object(list);
            if (seq != m_exportSeq || !l || !l->loaded)
                return seq != m_exportSeq;
            std::vector<uint64_t> tracks;
            for (const RoonObject *item : gr.resolveItems(l)) {
                if (mix) {
                    const RoonObject *tl = gr.object(item->ref("Tracks"));
                    if (!tl || !tl->loaded)
                        return false;
                    for (const RoonObject *t : gr.resolveItems(tl))
                        tracks.push_back(t->oid);
                } else if (const uint64_t t = item->ref("Track")) {
                    tracks.push_back(t);
                }
            }
            m_session->release(list);
            if (tracks.empty()) {
                m_roon.setExportInfo(Json::object({{"scope", kind}, {"count", 0}, {"tracks", Json::array()}, {"title", title}}));
                m_roon.notify("Nothing to export.");
                return true;
            }
            startExport(kind, title, calls::getTrackExportInfoForTracks(tracks), int(tracks.size()));
            return true;
        }, 20);
    };
    if (mix) {
        const Call c = calls::mixGetItems();
        m_session->call(target, c.service, c.method, c.types, c.args, got, 15000);
    } else {
        m_session->call(target, "Playlist", "GetItems", {"ResultCallback<Query<PlaylistItem>>"}, {}, got, 15000);
    }
}

// albumImages {oid, loading, failed, supportsSetMain, images:[{id, url, title, subtitle, width, height}]}: Album.AssociatedImages
// (Roon's album gallery). `url` is the Core's /auxfile/<AuxFileId> (RemoteBroker.GetAuxFileUrl; add ?scale=<px>sq).
void LiveSource2::loadAlbumImages(uint64_t oid)
{
    const int seq = ++m_albumImagesSeq;
    m_roon.setAlbumImages(Json::object({{"oid", std::to_string(oid)}, {"loading", true}}));
    const auto life = m_life.guard();
    resolveAlbum(oid, [this, life, seq, oid](uint64_t album) {
        if (!life || seq != m_albumImagesSeq)
            return;
        if (m_albumImagesHeld && m_albumImagesHeld != m_albumOid)
            m_session->release(m_albumImagesHeld);
        m_albumImagesHeld = album;
        m_session->retain(album);
        untilComplete([this, life, seq, oid, album] {
            if (!life || seq != m_albumImagesSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *a = g.object(album);
            if (!a || !a->loaded)
                return false;
            const RoonObject *list = g.object(a->ref("AssociatedImages"));
            if (a->ref("AssociatedImages") && (!list || !list->loaded))
                return false;
            const RoonObject *lib = g.object(m_session->serviceOid("Library"));
            Json images = Json::array();
            bool complete = true;
            for (const RoonObject *x : g.resolveItems(list)) {
                if (!x->loaded) {
                    complete = false;
                    continue;
                }
                if (!x->str("Type").empty() && x->str("Type") != "image")
                    continue;
                const uint64_t id = x->field("AuxFileId").toULongLong();
                const Value props = x->field("ImageProperties");
                Json img = Json::object({{"id", std::to_string(x->oid)}, {"auxFileId", std::to_string(id)},
                                         {"url", std::format("{}/auxfile/{}", m_roon.artBase(), id)},
                                         {"title", x->str("Title")}, {"subtitle", x->str("Subtitle")},
                                         {"width", props.get("Width").toInt()}, {"height", props.get("Height").toInt()}});
                // popup_image_info: the file's relative path, "<format> <w> x <h> <bpp>bpp"; dialog_album_gallery
                // (albumdetails.broo:1577): "This image is too large to use as a cover" when it has image properties, its
                // file_size > app.max_cover_bytes (ImageLimits.MaxCoverBytes 16777216) and it is the front cover
                // (image_properties.type "frontcover") or the album's only image.
                static const char *kFormats[] = {"Unknown", "Jpeg", "Png", "Gif", "Bmp", "Tiff", "Dxt1", "Dxt2", "Dxt3", "Dxt4", "Dxt5", "BrooRaw"};
                const int fmt = props.get("Format").toInt();
                const int64_t size = x->field("FileSize").isValid() ? x->field("FileSize").toLongLong() : -1;
                const std::string type = props.get("Type").toString();
                img["fileSize"] = size;
                img["relativePath"] = x->field("ContentLocation").get("RelativePath").toString();
                img["format"] = props.isValid() && fmt >= 0 && fmt < int(std::size(kFormats)) ? kFormats[fmt] : "";
                img["bpp"] = props.get("Bpp").toInt();
                img["imageType"] = type;
                img["frontCover"] = type == "frontcover";
                img["tooLarge"] = props.isValid() && !props.isNull() && size > 16777216
                                  && (type == "frontcover" || (list && list->items.size() == 1));
                images.push_back(img);
            }
            m_roon.setAlbumImages(Json::object({{"oid", std::to_string(oid)}, {"album", std::to_string(album)}, {"loading", !complete},
                                                {"supportsSetMain", lib && lib->field("SupportsSetMainImage").toBool()},
                                                {"images", images}}));
            return complete;
        }, 20);
    });
}

// queueParts {id, title, image, composers, performers, parts:[{id, trackOid, title, mainPerformers, length, available, corrupt,
// playing}]}: Roon's win_queue_parts for a queue row with "View parts..." (queue.broo:5160-5266). The header is the first
// track's Performance's work title with the track's composers and performers; one row per TransportTrack (ti.tracks) named
// by PartName ("SectionName - PartName" when both, the track's Title when it has no part name). `id` of a part is the
// TransportTrack, what itemAction {kind: "queuePart"} plays. Rebuilt by fillQueue while it is open (the playing marker).
void LiveSource2::loadQueueParts(uint64_t itemOid)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *item = g.object(itemOid);
    if (!item || std::find(m_queueItems.begin(), m_queueItems.end(), itemOid) == m_queueItems.end()) {
        m_roon.setQueueParts(Json::object({{"id", std::to_string(itemOid)}, {"gone", true}, {"parts", Json::array()}}));
        return;
    }
    const QueueParts qp = queueParts(g, *item);
    const RoonObject *work = qp.performance ? g.object(qp.performance->ref("Work")) : nullptr;
    const std::string playing = jstr(m_roon.nowPlayingInfo(), "trackKey");
    auto people = [](const Json &list) { return asArray(list); };   // [{key, oid, name}] (creditsOf)
    Json parts = Json::array();
    Json composers = Json::array(), performers = Json::array();
    std::string image;
    bool complete = qp.complete;
    bool first = true;
    for (const RoonObject *tt : g.resolveItems(g.object(item->ref("Tracks")))) {
        const RoonObject *t = g.object(tt->ref("Track"));
        if (!t || t->str("Title").empty()) {
            complete = false;
            continue;
        }
        bool creditsComplete = true;
        const Json credits = creditsOf(g, *t, &creditsComplete);
        if (!creditsComplete)
            complete = false;
        if (first) {
            const RoonObject *album = g.object(t->ref("Album"));
            image = album ? imageKeyOf(g, *album) : std::string();
            if (image.empty())
                image = imageKeyOf(g, *t);
            composers = people(jget(credits, "composedBy"));
            performers = people(jget(credits, "performedBy"));
            first = false;
        }
        const std::string part = t->str("PartName"), section = t->str("SectionName");
        const std::string title = part.empty() ? t->str("Title") : section.empty() ? part : section + " - " + part;
        const std::string trackKey = std::to_string(t->field("TrackId").toULongLong());
        parts.push_back(Json::object({{"id", std::to_string(tt->oid)}, {"trackOid", std::to_string(t->oid)}, {"title", title},
                                      {"mainPerformers", people(jget(credits, "mainPerformers"))},
                                      {"length", t->field("LengthSeconds").toInt()},
                                      {"available", !t->field("IsAvailable").isValid() || t->field("IsAvailable").toBool()},
                                      {"corrupt", t->field("IsCorrupt").toBool()},
                                      {"playing", !playing.empty() && trackKey == playing}}));
    }
    m_roon.setQueueParts(Json::object({{"id", std::to_string(itemOid)}, {"loading", !complete},
                                       {"title", work ? work->str("Title") : std::string()}, {"image", image},
                                       {"composers", composers}, {"performers", performers}, {"parts", parts}}));
}

// ---- Home statistics lists ---------------------------------------------------------------------------------------------------------

// homeStatsMore {kind: artists | albums | genres, period, periods, loading, max, rows}: its own GetProfileStats call, so the Home card's
// period isn't touched. The Core caps TopPerformers and TopAlbums at 50 each, Genres is uncapped (all ordered by play time); counts are minutes.
void LiveSource2::loadHomeStatsMore(const std::string &kind, const std::string &periodArg)
{
    const std::string period = periodArg.empty() ? m_roon.homeStatsPeriod() : periodArg;
    static const std::map<std::string, std::string> fields = {{"artists", "TopPerformers"}, {"albums", "TopAlbums"}, {"genres", "Genres"}};
    if (!fields.contains(kind))
        return;
    const int seq = ++m_statsMoreSeq;
    m_statsMoreKind = kind;
    m_roon.setHomeStatsMore(Json::object({{"kind", kind}, {"period", period}, {"loading", true}}));
    const Call c = calls::getProfileStats(profileObjectOid(), period);
    const auto g = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, g, seq, kind, period](const CallResult &r) {
        if (!g)
            return;
        const uint64_t stats = r.success ? oidOf(m_session->graph().decodeReturnValue(r.payload)) : 0;
        if (seq != m_statsMoreSeq) {
            if (stats) {
                const Call d = calls::profileStatsDiscard();
                m_session->callNoReply(stats, d.service, d.method, d.types, d.args);
            }
            return;
        }
        if (!stats) {
            m_roon.setHomeStatsMore(Json::object({{"kind", kind}, {"period", period}, {"failed", true}}));
            m_roon.notify(std::format("Roon couldn't load your listening stats ({}).", r.status));
            return;
        }
        m_session->retain(stats);
        if (const uint64_t old = std::exchange(m_statsMoreOid, stats)) {
            const Call d = calls::profileStatsDiscard();
            m_session->callNoReply(old, d.service, d.method, d.types, d.args);
            m_session->release(old);
        }
        untilComplete([this, seq, stats, kind] {
            if (seq != m_statsMoreSeq)
                return true;
            const ObjectGraph &gr = m_session->graph();
            const RoonObject *st = gr.object(stats);
            if (!st || !st->loaded)
                return false;
            const std::string field = kind == "artists" ? "TopPerformers" : kind == "albums" ? "TopAlbums" : "Genres";
            bool complete = true;
            Json rows = Json::array();
            const RoonObject *l = gr.object(st->ref(field));
            if (!l)
                complete = false;
            if (l) {
                for (const Value &hi : l->items) {
                    const RoonObject *o = gr.object(oidOf(hi.get("Value")));
                    if (!o || !liveHasName(*o)) {
                        complete = false;
                        continue;
                    }
                    Json row = kind == "artists" ? liveArtistRow(gr, *o) : kind == "albums" ? liveAlbumRow(gr, *o)
                        : Json::object({{"key", o->str("Name")}, {"oid", std::to_string(o->oid)},
                                        {"title", o->str("Name")}, {"image", liveImageKey(gr, *o)}});
                    row["minutes"] = hi.get("Count").toInt();
                    rows.push_back(row);
                }
            }
            Json periods = Json::array();
            if (const RoonObject *vp = gr.object(st->ref("ValidPeriods")))
                for (const Value &p : vp->items)
                    periods.push_back(p.toString());
            m_roon.setHomeStatsMore(Json::object({{"kind", kind}, {"period", st->str("Period")},
                                                  {"periods", periods}, {"loading", !complete}, {"rows", rows},
                                                  {"max", st->field(kind == "artists" ? "MaxPerformerPlayTimeMinutes"
                                                                                       : "MaxAlbumPlayTimeMinutes").toInt()}}));
            return complete;
        }, 20);
    }, 20000);
}

// ---- Discover ---------------------------------------------------------------------------------------------------------------------------

// discover {loading, failed, birthYear, shelves: {works, mainPerformers, releasedInThePast, recentlyImported, recentlyReleased, blastFromPast,
// fromMuchPlayedStyle, trackCollaborations, collaborators, labels, styleDecades, labelDecades, styles, decades, hotTracks}}. Rows are the usual
// row maps (album / artist / work / track) plus the shelf's own members: review, biography, period, style, label, decade, genre, genreImage,
// people. Roon's texts: "Discover", "Blast from your past", "Born today in <year>", "Hot Track" (docs). BirthYear (the profile's
// BirthDate year, 0 when it has none) and MaxCount (default 12) come from the client script, which isn't readable: both are inferred.
void LiveSource2::loadDiscover(int birthYearArg, int maxCountArg)
{
    const int seq = ++m_discoverSeq;
    int birthYear = birthYearArg;
    if (birthYear <= 0)
        if (const RoonObject *p = m_session->graph().object(profileObjectOid()))
            birthYear = loom::base::parseInt32(loom::base::utf16Left(p->str("BirthDate"), 4)).value_or(0);
    // Roon's Discover page: the profile's birth year only when it is at least 25 years ago, else 0;
    // ten items per shelf.
    if (birthYear > 0) {
        const auto today = std::chrono::year_month_day(std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
        if (int(today.year()) - birthYear < 25)
            birthYear = 0;
    }
    const int maxCount = maxCountArg > 0 ? maxCountArg : 10;
    m_roon.setDiscover(Json::object({{"loading", true}, {"birthYear", birthYear}}));
    const Call c = calls::getDiscoverData(m_session->remoting(), m_session->profileId(), birthYear, maxCount);
    const auto g = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, g, seq, birthYear](const CallResult &r) {
        if (!g)
            return;
        const uint64_t res = r.success ? oidOf(m_session->graph().decodeReturnValue(r.payload)) : 0;
        if (seq != m_discoverSeq) {
            if (res) {
                const Call d = calls::discoverResultDispose();
                m_session->callNoReply(res, d.service, d.method, d.types, d.args);
            }
            return;
        }
        if (!res) {
            m_roon.setDiscover(Json::object({{"failed", true}, {"status", r.status}, {"birthYear", birthYear}}));
            m_roon.notify(std::format("Roon couldn't load Discover ({}).", r.status));
            return;
        }
        m_session->retain(res);
        if (const uint64_t old = std::exchange(m_discoverOid, res)) {
            const Call d = calls::discoverResultDispose();
            m_session->callNoReply(old, d.service, d.method, d.types, d.args);
            m_session->release(old);
        }
        untilComplete([this, seq, res, birthYear] {
            if (seq != m_discoverSeq)
                return true;
            const ObjectGraph &gr = m_session->graph();
            const RoonObject *dr = gr.object(res);
            if (!dr || !dr->loaded)
                return false;
            bool complete = true;
            auto obj = [&](const Value &v) { return gr.object(oidOf(v)); };
            auto albumOf = [&](const Value &featured) -> Json {
                const RoonObject *a = obj(featured.get("Album"));
                if (!a || !liveHasName(*a)) {
                    complete = false;
                    return Json::object();
                }
                Json row = liveAlbumRow(gr, *a);
                const std::string review = featured.get("Review").toString();
                if (!review.empty())
                    row["review"] = review;
                // AlbumLite.ImportDate: Roon labels recently imported albums "Added Today" / "Added Yesterday".
                if (const uint64_t imported = a->field("ImportDate").toULongLong())
                    row["importedMs"] = loom::base::dotnetBinaryToMsSinceEpoch(imported);
                return row;
            };
            auto shelf = [&](const char *field, const std::function<Json(const Value &)> &row) -> Json {
                Json out = Json::array();
                const RoonObject *l = gr.object(dr->ref(field));
                if (!l || !l->loaded) {
                    complete = false;
                    return out;
                }
                for (const Value &item : l->items) {
                    Json m = row(item);
                    if (!m.empty())
                        out.push_back(m);
                }
                return out;
            };
            auto withAlbum = [&](const Value &m, const Json &extra) -> Json {
                Json row = albumOf(m.get("FeaturedAlbum"));
                if (row.empty())
                    return row;
                for (auto it = extra.begin(); it != extra.end(); ++it)
                    row[it.key()] = it.value();
                return row;
            };
            auto genreOf = [&](const Value &m, Json *extra) {
                const Value &fg = m.get("FeaturedGenre");
                if (const RoonObject *gen = obj(fg.get("Genre")))
                    (*extra)["genre"] = gen->str("Name");
                if (const RoonObject *im = obj(fg.get("Image"))) {
                    static const std::regex keyRe("^broker:///image/([^.]+)\\.");
                    const std::string url = im->str("Url");
                    std::smatch km;
                    if (std::regex_search(url, km, keyRe))
                        (*extra)["genreImage"] = km[1].str();
                }
            };
            Json shelves = Json::object();
            shelves["works"] = shelf("Works", [&](const Value &m) -> Json {
                const RoonObject *w = obj(m.get("Work"));
                if (!w || !liveHasName(*w)) { complete = false; return Json::object(); }
                return liveWorkRow(gr, *w);
            });
            auto performer = [&](const Value &m) -> Json {
                const RoonObject *p = obj(m.get("Performer"));
                if (!p || !liveHasName(*p)) { complete = false; return Json::object(); }
                Json row = liveArtistRow(gr, *p);
                row["biography"] = m.get("Biography").toString();
                row["classicalBiography"] = m.get("ClassicalBiography").toString();
                // The performer's birth year (PerformerLite.BirthDate, a NullDate); left out when the Core has none.
                if (const int year = yearOfBlob(p->field("BirthDate")); year > 0)
                    row["year"] = year;
                return row;
            };
            shelves["mainPerformers"] = shelf("MainPerformers", performer);
            shelves["collaborators"] = shelf("Collaborators", performer);
            shelves["releasedInThePast"] = shelf("AlbumsReleasedInThePast", [&](const Value &m) -> Json {
                const int period = m.get("Period").toInt();   // AlbumReleaseInThePastPeriod: Week 0, Month 1
                Json row = albumOf(m.get("FeaturedAlbum"));
                if (!row.empty())
                    row["period"] = period == 1 ? "month" : "week";
                return row;
            });
            for (const auto &[key, field] : {std::pair{"recentlyImported", "RecentlyImportedAlbums"}, std::pair{"recentlyReleased", "RecentlyReleasedAlbums"},
                                              std::pair{"blastFromPast", "BlastFromPastAlbums"}})
                shelves[key] = shelf(field, [&](const Value &m) -> Json { return albumOf(m); });
            shelves["fromMuchPlayedStyle"] = shelf("AlbumsFromMuchPlayedStyle", [&](const Value &m) -> Json {
                return withAlbum(m, Json::object({{"style", m.get("Style").toString()}}));
            });
            shelves["labels"] = shelf("Labels", [&](const Value &m) -> Json {
                return withAlbum(m, Json::object({{"label", m.get("Label").toString()}}));
            });
            shelves["styleDecades"] = shelf("StyleDecades", [&](const Value &m) -> Json {
                Json extra = Json::object({{"decade", m.get("Decade").toInt()}});
                genreOf(m, &extra);
                return withAlbum(m, extra);
            });
            shelves["labelDecades"] = shelf("LabelDecades", [&](const Value &m) -> Json {
                return withAlbum(m, Json::object({{"label", m.get("Label").toString()}, {"decade", m.get("Decade").toInt()}}));
            });
            shelves["styles"] = shelf("Styles", [&](const Value &m) -> Json {
                Json extra = Json::object();
                genreOf(m, &extra);
                return withAlbum(m, extra);
            });
            shelves["decades"] = shelf("Decades", [&](const Value &m) -> Json {
                return withAlbum(m, Json::object({{"decade", m.get("Decade").toInt()}}));
            });
            auto trackOf = [&](const Value &featured) -> Json {
                const RoonObject *t = obj(featured.get("Track"));
                if (!t || t->str("Title").empty()) { complete = false; return Json::object(); }
                return liveTrackRow(gr, *t);
            };
            shelves["hotTracks"] = shelf("HotTracks", [&](const Value &m) -> Json { return trackOf(m); });
            shelves["trackCollaborations"] = shelf("TrackCollaborations", [&](const Value &m) -> Json {
                Json row = trackOf(m.get("FeaturedTrack"));
                if (row.empty())
                    return row;
                Json people = Json::array();
                for (const RoonObject *p : gr.resolveItems(obj(m.get("Performers"))))
                    if (liveHasName(*p))
                        people.push_back(liveArtistRow(gr, *p));
                row["people"] = people;
                return row;
            });
            discoverCaptions(gr, shelves);   // Roon's box captions (LiveHomeMore2.cpp)
            m_roon.setDiscover(Json::object({{"loading", !complete}, {"birthYear", birthYear}, {"shelves", shelves}}));
            return complete;
        }, 20);
    }, 30000);
}

// ---- alerts ---------------------------------------------------------------------------------------------------------------------------------

// The warning triangle's list. There is no list call: Roon's script builds it from the Core's BackgroundWork status objects
// (topbar.background_work -> dialog_bgwork), the automatic backups' status and Account.Nag; Broker::AlertIssued events are the toasts.
// Which row shows when is the script's logic, which isn't readable: the conditions below are inferred (docs: Alerts).
void LiveSource2::publishAlerts()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setAlerts(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const RoonObject *bw = broker ? g.object(broker->ref("BackgroundWork")) : nullptr;
    Json items = Json::array();
    auto add = [&items](const std::string &id, const std::string &kind, const std::string &severity, const std::string &title, const std::string &text,
                        const std::string &detail = {}, const Json &progress = Json::object(), const Json &action = Json::object(), bool complete = false) {
        Json m = Json::object({{"id", id}, {"kind", kind}, {"severity", severity}, {"title", title},
                               {"text", text}, {"complete", complete}});
        if (!detail.empty())
            m["detail"] = detail;
        if (!progress.empty())
            m["progress"] = progress;
        if (!action.empty())
            m["action"] = action;
        items.push_back(m);
    };
    auto progressOf = [](const RoonObject *status, const char *done) {
        return Json::object({{"done", status ? status->field(done).toInt() : 0},
                             {"total", status ? status->field("TotalItems").toInt() : 0}});
    };
    auto working = [](const RoonObject *s) { return s && (s->field("IsWorking").toBool() || s->field("IsInitializing").toBool()); };
    if (bw) {
        const RoonObject *imp = g.object(bw->ref("Import"));
        if (imp && (working(imp) || imp->field("TotalItems").toInt() > 0)) {
            const int total = imp->field("TotalItems").toInt(), added = imp->field("ImportedItems").toInt();
            const int identified = imp->field("IdentifiedItems").toInt();
            const bool busy = working(imp);
            add("import", "import", busy ? "progress" : "info", "Adding music to library",
                busy ? std::format("Of {} tracks, {} added, {} identified", total, added, identified) : std::string("Complete"),
                "Adding music to your library involves locating your music files and organizing them into albums. It then identifies the metadata "
                "for your albums, and retrieves reviews, biographies, lyrics, credits, covers, photos, and other metadata.",
                busy ? Json::object({{"done", added}, {"total", total}}) : Json::object(), Json::object(), !busy);
        }
        struct Op { const char *field; const char *id; const char *title; const char *text; const char *done; };
        for (const Op &op : {Op{"ReTagExtract", "rescan", "Rescanning files", "Your files and folders are being re-scanned to extract metadata and locate artwork.", "CompletedItems"},
                             Op{"ReIdentify", "reidentify", "Re-identifying", "Matching your files to Roon's database again.", "CompletedItems"},
                             Op{"MetadataUpdate", "metadataUpdate", "Updating metadata", "Roon is updating the metadata of your library.", "CompletedItems"},
                             Op{"AudioAnalysis", "analysis", "Analyzing audio", "Your files are being analyzed for volume leveling, crossfade and waveform displays.", "CompletedItems"},
                             Op{"AdditionalImageRetrieval", "images", "Retrieving images", "Roon is fetching additional images for your library.", "CompletedItems"}}) {
            const RoonObject *st = g.object(bw->ref(op.field));
            if (working(st))
                add(op.id, op.id, "progress", op.title, op.text, {},
                    st->field("TotalItems").toInt() > 0 ? progressOf(st, op.done) : Json::object());
        }
        if (const RoonObject *mi = g.object(bw->ref("MetadataImprovement"))) {
            if (mi->field("IsStalledOnNetwork").toBool())
                add("improver", "improver", "warning", "Metadata improver",
                    "Roon is having trouble verifying your connection with our servers, so metadata improvement has been paused. Check your internet "
                    "connection and make sure that you're running the latest version of Roon.");
            else if (working(mi))
                add("improver", "improver", "progress", "Metadata improver", "Working", {},
                    mi->field("TotalItems").toInt() > 0 ? progressOf(mi, "CompletedItems") : Json::object());
        }
        for (const auto &[field, service] : {std::pair{"TidalLibrarySync", "TIDAL"}, std::pair{"QobuzLibrarySync", "Qobuz"}, std::pair{"KKBoxLibrarySync", "KKBOX"}}) {
            const RoonObject *st = g.object(bw->ref(field));
            if (working(st))
                add(std::string("sync-") + field, "sync", "progress",
                    std::format("Matching tracks to your {} playlists", service), "Syncing");
        }
        // "Time for background work: Scheduled metadata updates haven't run in 7+ days." (label__bgwork_halted / bgwork stale dialog).
        const int64_t lastRun = dotnetMs(bw->field("LastSuccessfulMaintenanceRun"));
        if (bw->field("BackgroundWorkSchedulingEnabled").toBool() && !bw->field("IsAlertSnoozed").toBool() && lastRun > 0
            && loom::base::currentMSecsSinceEpoch() - lastRun > int64_t(7) * 24 * 3600 * 1000)
            add("bgwork-stale", "bgworkStale", "warning", "Time for background work",
                "Scheduled metadata updates haven't run in 7+ days.", {}, Json::object(),
                Json::object({{"label", "View Details"}, {"target", "settings/library"}}));
    }
    // Automatic backups: the last attempt failed after the last success.
    if (const RoonObject *bk = broker ? g.object(broker->ref("Backups")) : nullptr) {
        for (const RoonObject *d : g.resolveItems(g.object(bk->ref("AutomaticBackups")))) {
            const RoonObject *st = g.object(d->ref("Status"));
            if (!st)
                continue;
            const int64_t failed = dotnetMs(st->field("LastFailedBackupTimeUtc"));
            const int64_t ok = std::max(dotnetMs(st->field("LastSuccessfulAutoBackupTimeUtc")), dotnetMs(st->field("LastSuccessfulBackupTimeUtc")));
            if (failed > 0 && failed > ok) {
                add(std::format("backup-{}", d->oid), "backup", "error", "Automatic backups",
                    "Scheduled backup failed",
                    "An automatic backup task you've previously scheduled was attempted, but failed to complete successfully. View your Automatic backups to Learn more.",
                    Json::object(), Json::object({{"label", "View automatic backups"}, {"target", "settings/backups"}}));
                break;
            }
        }
    }
    // Storage locations that are enabled but offline (library.storage_offline).
    if (const RoonObject *locs = broker ? g.object(broker->ref("Locations")) : nullptr) {
        // Storage problems nobody has put off: one row for all of them.
        Json problems = Json::array(), keys = Json::array();
        bool critical = false;
        for (const Value &i : g.decodeInlineList(locs->field("StorageIssues").toByteArray())) {
            const features::StorageProblem p = features::storageProblem(i);
            if (p.snoozed || p.key.empty())
                continue;
            problems.push_back(features::storageProblemRow(p));
            keys.push_back(p.key);
            critical |= p.critical;
        }
        if (!problems.empty()) {
            const bool one = problems.size() == 1;
            add("storage-problems", "storageProblems", critical ? "error" : "warning",
                one ? jstr(problems[0], "title") : std::format("{} problems", problems.size()),
                one ? jstr(problems[0], "text") : std::string("View details to see each one."), {}, Json::object(),
                Json{{"label", "View details"}, {"target", "settings/storage"}});
            items.back()["snooze"] = Json{{"label", "Remind me tomorrow"},
                                          {"call", Json{{"command", "storageIssueSnooze"}, {"args", Json{{"keys", keys}}}}}};
        }
        for (const RoonObject *l : g.resolveItems(g.object(locs->ref("Locations")))) {
            if (l->field("Category").toInt() == 100 && l->field("IsEnabled").toBool() && l->field("IsOnline").isValid()
                && !l->field("IsOnline").toBool()) {
                add("storage-offline", "storage", "warning", "Storage",
                    "It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected.", {}, Json::object(),
                    Json::object({{"label", "Storage settings"}, {"target", "settings/storage"}}));
                break;
            }
        }
    }
    // A service whose login failed or whose plan can't stream (the alert bar's tidal_login_failed ... nugs_subscription_invalid).
    for (const Json &row : m_roon.serviceLogins()) {
        const std::string status = jstr(row, "status"), name = jstr(row, "name");
        const bool plan = status == "InvalidSubscription", scrobbler = jstr(row, "connectedTo") == "profile";
        if ((plan && !scrobbler) || status == "LoginFailed" || status == "AttemptExpired")
            add("service-" + jstr(row, "id"), "service", "warning", name, plan ? "Upgrade your " + name + " account" : name + " login failed", {}, Json::object(),
                Json::object({{"label", plan ? name + " Settings" : std::string("Edit")}, {"target", "settings/services"}}));
    }
    // Account.Nag (topbar_nag_alert): Severity, AlertText per language, Url.
    const RoonObject *accounts = broker ? g.object(broker->ref("Accounts")) : nullptr;
    const RoonObject *account = accounts ? g.object(accounts->ref("Account")) : nullptr;
    const ValueMap nag = account ? account->field("Nag").toMap() : ValueMap();
    if (!nag.empty() && !mapValue(nag, "Severity").toString().empty()) {
        const Json text = stringDictionary(mapValue(nag, "AlertText"));
        const std::string t = text.contains("en") ? jstr(jget(text, "en")) : text.empty() ? std::string() : jstr(text.begin().value());
        const std::string nagUrl = mapValue(nag, "Url").toString();
        add("nag", "nag", mapValue(nag, "Severity").toString(), "Account", t, {}, Json::object(),
            nagUrl.empty() ? Json::object() : Json::object({{"label", "Learn more"}, {"url", nagUrl}}));
    }
    appendShellAlerts(items);   // "No internet access" (LiveShell2.cpp)
    Json toasts = Json::array();
    for (const Json &t : m_alertToasts)
        toasts.push_back(t);
    // count: the rows that need attention (warning, error); total: every row, including finished and in-progress work.
    // working: what Roon's icon spins for (topbar.broo:431-466): imports, rescans and playlist syncs (exports: exportRun).
    // The metadata improver, audio analysis and the like run for days: they have their row, not the spinner.
    int attention = 0;
    bool spinning = false;
    for (const Json &it : items) {
        const std::string sev = jstr(it, "severity"), kind = jstr(it, "kind");
        spinning |= sev == "progress" && (kind == "import" || kind == "rescan" || kind == "sync");
        attention += sev == "warning" || sev == "error";
    }
    Json out = Json::object({{"items", items}, {"toasts", toasts}, {"count", attention}, {"total", int(items.size())}, {"working", spinning}});
    // dialog_bgwork (topbar.broo:1477) "Next scheduled: Starting at <h> (in N hours)." and dialog_background_work_stale
    // "Next Scheduled: starting at <h> (in N hours)": hours_until_next_scheduled (topbar.broo:1560-1576) from the current
    // hour and Settings.background_work_scheduled_start_hour (BackgroundWorkScheduledStartSecondsAfterMidnight / 3600).
    // Computed when the prop is published; `hours` counts from that hour.
    if (const RoonObject *settings = broker ? g.object(broker->ref("Settings")) : nullptr) {
        const int start = settings->field("BackgroundWorkScheduledStartSecondsAfterMidnight").toInt() / 3600;
        const std::time_t now = std::time(nullptr);
        std::tm lt{};
        ::localtime_r(&now, &lt);
        const int hour = lt.tm_hour;
        const int hours = hour < start ? start - hour : hour > start ? 24 - hour + start : 24;
        const std::string when = formatBackgroundWorkHour(start);
        const std::string unit = hours == 1 ? "hour" : "hours";
        out["nextScheduled"] = Json::object({
            {"startHour", start}, {"hours", hours}, {"startText", when},
            {"text", std::format("Next scheduled: Starting at {} (in {} {}).", when, hours, unit)},
            {"staleText", std::format("Next Scheduled: starting at {} (in {} {})", when, hours, unit)},
            {"schedulingDisabled", settings->field("BackgroundWorkSchedulingDisabled").toBool()}});
    }
    m_roon.setAlerts(out);
}

// Broker::AlertIssued(Alert): Roon's toasts (the alert bar). Kept as a short history in alerts.toasts: {id, type: info|error, sender, name,
// textKey, parameters, text, atMs}; text is Roon's words for the key (alertToastText, AlertTexts2.cpp). The event argument is the Alert value struct; its decoding is inferred (the same inline struct form as a call argument).
void LiveSource2::watchAlertEvents()
{
    if (!m_session)
        return;
    // Qt connected per session (onReady) without storing the connection, so it went away with the session's graph: the port
    // keeps it in m_sessionConns the same way (m_alertConn stays unused).
    const auto g = m_life.guard();
    m_sessionConns.push_back(m_session->graph().eventReceived.scoped([this, g](uint64_t, const std::string &name, const Bytes &argBytes) {
        if (!g)
            return;
        static const std::string suffix = "::AlertIssued";
        if (name.size() < suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0 || !m_session)
            return;
        const ObjectGraph &g = m_session->graph();
        const ValueMap a = g.decodeReturnValue(argBytes).toMap();
        if (a.empty() || mapValue(a, "TextKey").toString().empty())
            return;
        const std::string textKey = mapValue(a, "TextKey").toString();
        const Json parameters = stringDictionary(mapValue(a, "TextParameters"));
        // Roon (Alerts.ev_add): an alert for another zone than the selected one is not shown.
        if (const Bytes zoneId = mapValue(a, "ZoneId").toByteArray(); !zoneId.empty() && loom::base::toHex(zoneId) != m_roon.currentZoneId())
            return;
        // ... and one that repeats a shown alert (same sender, text, type and subject: ip_address, access) is dropped,
        // while the same AlertId replaces its entry.
        const std::string sender = mapValue(a, "Sender").toString();
        const std::string type = mapValue(a, "Type").toInt() == 1 ? "error" : "info";
        const std::string alertId = loom::base::toHex(mapValue(a, "AlertId").toByteArray());
        for (const Json &t : m_alertToasts)
            if (jstr(t, "sender") == sender && jstr(t, "textKey") == textKey && jstr(t, "type") == type
                && jstr(jget(t, "parameters"), "ip_address") == jstr(parameters, "ip_address")
                && jstr(jget(t, "parameters"), "access") == jstr(parameters, "access"))
                return;
        std::erase_if(m_alertToasts, [&](const Json &t) { return jstr(t, "id") == alertId; });
        // airplay_device_for_alert: the AirPlay devices with the alert's ip_address, a disabled one first.
        AirPlayAlertDevice device;
        if (const std::string ip = jstr(parameters, "ip_address"); !ip.empty()) {
            const RoonObject *tr = g.first("Transport");
            const RoonObject *pick = nullptr;
            for (const RoonObject *d : g.resolveItems(tr ? g.object(tr->ref("AirPlayAudioDevices")) : nullptr)) {
                if (d->str("IPAddress") != ip)
                    continue;
                if (!pick || (pick->field("IsEnabled").toBool() && !d->field("IsEnabled").toBool()))
                    pick = d;
            }
            if (pick)
                device = {true, pick->str("Name"), pick->field("RequiresVerification").toBool()};
        }
        m_alertToasts.push_back(Json::object({{"id", loom::base::toHex(mapValue(a, "AlertId").toByteArray())},
                                              {"type", mapValue(a, "Type").toInt() == 1 ? "error" : "info"},
                                              {"sender", mapValue(a, "Sender").toString()}, {"name", mapValue(a, "Name").toString()},
                                              {"textKey", textKey},
                                              {"parameters", parameters},
                                              {"text", alertToastText(textKey, parameters, device)},
                                              {"atMs", loom::base::currentMSecsSinceEpoch()}}));
        while (m_alertToasts.size() > 20)
            m_alertToasts.erase(m_alertToasts.begin());
        publishAlerts();
    }));
}

} // namespace loom::daemon2
