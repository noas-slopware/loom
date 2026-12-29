// LiveSource2: the rest of Roon's detail pages (docs/roon-parity.md backend batch 6, docs/ipc-protocol.md "Detail pages"):
// what Library::GetAlbum's Album carries beyond the page's first version (version, recording dates, catalog / product /
// country, explicit, identified, documents, per-disc image and album, per-track people, location and date), the load states
// of the album, artist and work props, Library::GetExtendedTrackInfo on the file info sheet and on Now Playing, the mix page
// (Library::GetMix, Mix::GetItems), the playlist page's folder, cover, improver commit and duplicate check, tag counts and
// the artist page's one-boxes and view-all lists. Everything here reads, except the calls the user's click runs (save a mix,
// commit improvements, add to library, favourite / ban, listen later).
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "RowExtras2.h"
#include "ItemMenu2.h"
#include "PageProps2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jint;
using loom::base::jstr;
using loom::base::jstrOr;

namespace {

// A NullDate as Roon's page shows it: "5 December 2022", "December 2022" or "2022" ("" when unknown).
std::string dateWords(const Value &v)
{
    const Ymd d = ymdOf(v);
    if (d.y <= 0)
        return {};
    const loom::base::Date full{d.y, d.m, d.d};
    if (d.m > 0 && d.d > 0 && full.isValid())
        return loom::base::localeDateFormat(full, "d MMMM yyyy");
    if (d.m > 0 && d.m <= 12)
        return std::format("{} {}", loom::base::englishMonthName(d.m), d.y);
    return std::to_string(d.y);
}

std::string imageKeyOfValue(const ObjectGraph &g, const Value &v)
{
    const RoonObject *im = g.object(v.refOid());
    if (!im)
        return {};
    const std::string url = im->str("Url");
    static const std::string prefix = "broker:///image/";
    if (url.starts_with(prefix)) {
        const size_t dot = url.find('.', prefix.size());
        return dot == std::string::npos ? std::string() : url.substr(prefix.size(), dot - prefix.size());
    }
    return url.starts_with("http://") || url.starts_with("https://") ? url : std::string();
}

Json person(const RoonObject &p)
{
    return Json::object({{"key", std::to_string(p.field("PerformerId").toULongLong())}, {"oid", std::to_string(p.oid)},
                         {"name", performerName(p)}});
}

// MediaSource bits (Local 1, Tidal 128, Qobuz 256, KKBox 2048) -> Roon's source key.
std::string sourceKey(int src)
{
    return (src & 0x80) ? "tidal" : (src & 0x100) ? "qobuz" : (src & 0x800) ? "kkbox" : (src & 0x1000) ? "nugs" : (src & 1) ? "local" : "";
}

} // namespace

// The Album fields Roon's album page reads that the page's first version left out (albumdetails.broo `albummetadata`,
// `album_details_disc_header`, the Images / PDFs links, the "View complete album on" banners). `album` is the page's prop.
void LiveSource2::albumDetailExtras(const RoonObject &al, const std::vector<const RoonObject *> &tracks, Json &album) const
{
    const ObjectGraph &g = m_session->graph();
    // album_detail.genre_tag: the album's tags before its genres (AlbumLite.Tags).
    album["tags"] = tagChips(g, al.ref("Tags"));
    album["version"] = al.str("Version");
    album["releaseDate"] = dateWords(al.field("ReleaseDate"));
    album["originalReleaseDate"] = dateWords(al.field("OriginalReleaseDate"));
    album["recordingStartDate"] = dateWords(al.field("RecordingStartDate"));
    album["recordingEndDate"] = dateWords(al.field("RecordingEndDate"));
    album["catalogNumber"] = al.str("CatalogNumber");
    album["productCode"] = al.str("ProductCode");
    album["country"] = al.str("Country");
    album["labels"] = Json::array();
    if (const RoonObject *labels = g.object(al.ref("Labels")))
        for (const Value &l : labels->items)
            if (!l.toString().empty())
                album["labels"].push_back(l.toString());
    album["explicit"] = al.field("ContainsExplicitContent").toBool();
    album["identified"] = al.field("IsIdentified").toBool();
    album["available"] = !al.field("IsAvailable").isValid() || al.field("IsAvailable").toBool();
    album["isLive"] = al.field("IsLive").toBool();
    album["isBootleg"] = al.field("IsBootleg").toBool();
    album["isCompilation"] = al.field("IsCompilation").toBool() || al.field("Type").toInt() == 2;
    album["isShow"] = al.field("Type").toInt() == 7;
    album["isVariousArtists"] = al.field("IsVariousArtists").toBool();
    album["type"] = al.field("Type").toInt();
    album["loudnessRange"] = al.field("LoudnessRange").isValid() ? Json(al.field("LoudnessRange").toDouble()) : Json(nullptr);
    {
        const int src = (al.fields.contains("ContentSource") ? al.field("ContentSource") : al.field("Source")).toInt();
        album["source"] = sourceKey(src);
    }
    // Roon's "Type" line (albummetadata): Show, Single, Soundtrack, EP, Other, then Live, Bootleg, Compilation, joined ", ".
    {
        std::vector<std::string> types;
        switch (al.field("Type").toInt()) {
        case 7: types.push_back("Show"); break;
        case 1: types.push_back("Single"); break;
        case 6: types.push_back("Soundtrack"); break;
        case 5: types.push_back("EP"); break;
        case 3: types.push_back("Other"); break;
        default: break;
        }
        if (al.field("IsLive").toBool())
            types.push_back("Live");
        if (al.field("IsBootleg").toBool())
            types.push_back("Bootleg");
        if (jbool(album, "isCompilation"))
            types.push_back("Compilation");
        album["typeLine"] = loom::base::join(types, ", ");
    }
    // The heart: favourite and ban for this profile (Roon cycles favourite -> banned -> none with global bans).
    album["banned"] = profileFlag(al.field("IsBanned"), m_session->profileId());
    album["listenLater"] = profileFlag(al.field("IsListenLater"), m_session->profileId());
    album["inLibrary"] = al.field("LibraryAlbumId").isValid() && al.field("LibraryAlbumId").toULongLong() != 0;
    // "View complete album on TIDAL / Qobuz / KKBOX": a library album that is part of a streaming one (IsMissingTracks).
    {
        Json complete = Json::array();
        if (al.field("IsMissingTracks").toBool()) {
            const std::pair<const char *, const char *> services[] = {{"TidalAlbumId", "TIDAL"}, {"QobuzAlbumId", "Qobuz"}, {"KKBoxAlbumId", "KKBOX"}};
            for (const auto &[field, name] : services)
                if (al.field(field).isValid() && al.field(field).toULongLong())
                    complete.push_back(Json::object({{"service", name}, {"id", std::to_string(al.field(field).toULongLong())},
                                                     {"text", std::string("View complete album on ") + name}}));
        }
        album["missingTracks"] = al.field("IsMissingTracks").toBool();
        album["completeAlbum"] = complete;
    }
    // Images and PDFs links: Album.AssociatedImages / AssociatedDocuments (AuxFile; url /auxfile/<AuxFileId>).
    {
        auto auxRows = [&](const char *field, const char *type, bool *complete) {
            Json rows = Json::array();
            for (const RoonObject *x : g.resolveItems(g.object(al.ref(field)))) {
                if (!x->loaded) {
                    *complete = false;
                    continue;
                }
                if (!x->str("Type").empty() && x->str("Type") != type)
                    continue;
                const uint64_t id = x->field("AuxFileId").toULongLong();
                const std::string path = x->str("PathName");
                const size_t slash = path.find_last_of("/\\");
                rows.push_back(Json::object({{"id", std::to_string(x->oid)}, {"auxFileId", std::to_string(id)},
                                             {"url", std::format("{}/auxfile/{}", m_roon.artBase(), id)},
                                             {"title", x->str("Title")}, {"subtitle", x->str("Subtitle")},
                                             {"fileName", slash == std::string::npos ? path : path.substr(slash + 1)},
                                             {"relativePath", path}}));
            }
            return rows;
        };
        bool complete = true;
        const Json images = auxRows("AssociatedImages", "image", &complete);
        album["imageCount"] = int(images.size());
        album["documents"] = auxRows("AssociatedDocuments", "document", &complete);
    }
    // Disc headers: the disc's own cover (Disc.Image), its date, and the album a disc of a box set is (MemberAlbumId: the
    // "Other versions" link of `album_details_disc_header`).
    if (const RoonObject *discList = g.object(al.ref("Discs"))) {
        Json headers = jget(album, "discHeaders");
        if (!headers.is_object())
            headers = Json::object();
        for (const Value &dm : discList->items) {
            const int num = dm.get("MediaNumber").toInt();
            if (num <= 0)
                continue;
            const std::string k = std::to_string(num);
            Json h = headers.contains(k) ? headers[k] : Json::object({{"number", num}});
            h["image"] = imageKeyOfValue(g, dm.get("Image"));
            h["date"] = dateWords(dm.get("ReleaseDate"));
            h["year"] = dm.get("Year").isValid() ? Json(dm.get("Year").toInt()) : Json(nullptr);
            const Value member = dm.get("MemberAlbumId");
            h["memberAlbumKey"] = member.isValid() && member.toULongLong() ? std::to_string(member.toULongLong()) : std::string();
            h["memberAlbumTitle"] = dm.get("MemberAlbumTitle").toString();
            h["memberAlbumArtist"] = plainCredits(dm.get("MemberAlbumArtist").toString());
            headers[k] = h;
        }
        album["discHeaders"] = headers;
    }
    (void)tracks;
}

// Per track: the people and facts of Roon's `$albumdetails_unique_tracks_info` lines beyond composers, arrangers, lyricists
// and performers (librettists, conductors, ensembles, location, date) and the row marks (Live, explicit, lyrics, LRC,
// available, corrupt, banned, listen later, the lossy bitrate of mixed-format albums).
void LiveSource2::trackDetailExtras(const RoonObject &t, Json &row) const
{
    const ObjectGraph &g = m_session->graph();
    Json librettists = Json::array(), conductors = Json::array(), ensembles = Json::array();
    if (const RoonObject *list = g.object(t.ref("Credits")))
        for (const Value &c : list->items) {
            const RoonObject *p = g.object(c.get("Performer").refOid());
            if (!p || p->str("Name").empty())
                continue;
            const Json who = person(*p);
            auto add = [&who](Json &to) {
                if (std::find(to.begin(), to.end(), who) == to.end())
                    to.push_back(who);
            };
            const std::string role = c.get("Role").toString();
            const int type = c.get("Type").toInt();
            if (loom::base::containsCaseInsensitive(role, "Librett"))
                add(librettists);
            if (type == 2)
                add(conductors);
            if (type == 5)
                add(ensembles);
        }
    row["librettistsBy"] = librettists;
    row["conductedBy"] = conductors;
    row["ensembles"] = ensembles;
    row["location"] = t.str("PerformanceLocation");
    row["performanceDate"] = dateWords(t.field("PerformanceStartDate"));
    row["performanceEndDate"] = dateWords(t.field("PerformanceEndDate"));
    row["isLive"] = t.field("IsLive").toBool();
    row["explicit"] = t.field("ContainsExplicitContent").toBool();
    row["hasLyrics"] = t.field("HasLyrics").toBool();
    row["hasLrc"] = t.field("HasLRC").toBool();
    row["available"] = !t.field("IsAvailable").isValid() || t.field("IsAvailable").toBool();
    row["playable"] = !t.field("IsPlayable").isValid() || t.field("IsPlayable").toBool();
    row["corrupt"] = t.field("IsCorrupt").toBool();
    row["banned"] = profileFlag(t.field("IsBanned"), m_session->profileId());
    row["listenLater"] = profileFlag(t.field("IsListenLater"), m_session->profileId());
    row["source"] = sourceKey((t.fields.contains("ContentSource") ? t.field("ContentSource") : t.field("Source")).toInt());
    row["kbps"] = t.field("LossyBitRate").isValid() ? Json(t.field("LossyBitRate").toInt()) : Json(nullptr);
    row["sectionName"] = t.str("SectionName");
    row["partName"] = t.str("PartName");
}

// ---- Roon texts: "Mentioned in this review", the load states ----------------------------------------------------------------

Json live::textMentions(const std::string &text)
{
    return textLinksOf(text, false);
}

Json live::textLinks(const std::string &text)
{
    return textLinksOf(text, true);
}

Json live::textLinksOf(const std::string &text, bool works)
{
    // [[<digits>|<name>]] (Roon's credit / text links); the low byte of the id is its Sooid type.
    Json out = Json::array();
    std::set<std::string> seen;
    size_t pos = 0;
    while ((pos = text.find("[[", pos)) != std::string::npos) {
        size_t i = pos + 2;
        const size_t idStart = i;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9')
            ++i;
        if (i == idStart || i >= text.size() || text[i] != '|') {
            pos += 2;
            continue;
        }
        const std::string id = text.substr(idStart, i - idStart);
        const size_t close = text.find("]]", i);
        if (close == std::string::npos)
            break;
        const std::string name = text.substr(i + 1, close - i - 1);
        pos = close + 2;
        const uint64_t n = loom::base::parseUInt64(id).value_or(0);
        const unsigned type = unsigned(n & 0xFF);
        static const std::set<unsigned> performerTypes = {191, 167, 201, 206, 220, 49, 122, 172, 94, 99};
        static const std::set<unsigned> albumTypes = {195, 166, 200, 205, 219, 47, 121, 171, 62};
        // Utils.IsWorkId: RoonWork 193, BrokerWork 116, RoviWork 124, MusicBrainzWork 174, MungedWork 100.
        static const std::set<unsigned> workTypes = {193, 116, 124, 174, 100};
        const char *kind = performerTypes.contains(type) ? "artist" : albumTypes.contains(type) ? "album"
                         : works && workTypes.contains(type) ? "work" : nullptr;
        if (!kind || !seen.insert(id).second)
            continue;
        out.push_back(Json::object({{"kind", kind}, {"key", id}, {"name", name}}));
    }
    return out;
}

namespace {

// Roon's page texts for album_status / performer_status / work_status (albumdetails.broo, artistdetails.broo, workdetails.broo).
std::string loadStatusText(const std::string &kind, const std::string &status, bool show)
{
    const std::string noun = show ? "show" : "album";
    if (kind == "album") {
        if (status == "InProgress")
            return show ? "Loading show..." : "Loading album...";
        if (status == "NotFound")
            return "This " + noun + " was not found.";
        if (status == "NetworkError")
            return "There was a Network error in accessing this " + noun + ". Please check your internet and try again.";
        if (status == "NotLoggedIn")
            return show ? "Show unavailable. Check your Internet connection or your streaming services settings."
                        : "Album unavailable. Check your Internet connection or your streaming services settings.";
        if (status == "Deleted")
            return "This album has been deleted.";
        return "Unexpected error loading " + noun + ". Please try again later. (" + status + ")";
    }
    if (kind == "artist") {
        if (status == "InProgress")
            return "Loading artist...";
        if (status == "NotFound")
            return "This performer was not found";
        if (status == "NetworkError")
            return "There was a Network error in accessing this performer. Please check your internet and try again";
        if (status == "NotLoggedIn")
            return "Performer unavailable. Check your Internet connection or your streaming services settings.";
        if (status == "Deleted")
            return "This artist has been deleted";
        return "Unexpected error loading artist. Please try again later. (" + status + ")";
    }
    // work
    if (status == "InProgress")
        return "Loading composition...";
    if (status == "NotFound")
        return "This composition was not found";
    if (status == "NetworkError")
        return "There was a Network error in accessing this work. Please check your internet and try again";
    if (status == "NotLoggedIn")
        return "This composition was not found.";
    if (status == "Deleted")
        return "This composition has been deleted";
    return "Unexpected error loading work. Please try again later. (" + status + ")";
}

// Which Roon error the page reports (library.album_not_found, album_load_network, album_unavailable, album_load_unexpected).
std::string loadStatusKey(const std::string &status)
{
    if (status == "InProgress" || status == "Loaded" || status == "NotFound" || status == "NetworkError" || status == "NotLoggedIn"
        || status == "Deleted")
        return status;
    if (status.empty() || status == "Success")
        return "Loaded";
    return "Error";
}

const char *improverLabel(const std::string &type)
{
    // improver_overlay row labels (playlistdetails.broo) by PlaylistImproverHelper member.
    if (type == "MatchUnavailable")
        return "Missing track found";
    if (type == "UpgradeQuality")
        return "Upgrade quality";
    if (type == "RemoveDuplicates")
        return "Duplicate track will be removed";
    return "Matched to library";
}

} // namespace

Json LiveSource2::withLoadStatus(const std::string &kind, Json prop, const std::string &status, uint64_t oid) const
{
    if (!prop.is_object())
        prop = Json::object();
    bool show = false;
    if (kind == "album" && m_session)
        if (const RoonObject *a = m_session->graph().object(oid))
            show = a->field("Type").toInt() == 7;
    const std::string key = loadStatusKey(status);
    prop["status"] = key;
    prop["statusText"] = key == "Loaded" ? std::string() : loadStatusText(kind, key == "Error" ? status : key, show);
    return prop;
}

// ---- state ---------------------------------------------------------------------------------------------------------------

struct LiveSource2::DetailState {
    // the mix page (prop mix, list:mixItems)
    uint64_t mixOid = 0;        // the full Mix (GetMix), retained
    uint64_t mixItems = 0;      // its DataList<MixItem>, retained
    int mixSeq = 0;
    // Now Playing's file facts (prop nowPlayingFile)
    uint64_t npFileTrack = 0;
    uint64_t npFileInfo = 0;
    uint64_t npAlbum = 0;       // the full Album of what plays (disc image, documents, metadata block)
    int npFileSeq = 0;
    // the playlist page's extras (prop playlistExtras)
    uint64_t playlistFolder = 0;
    int playlistSeq = 0;
    int duplicateSeq = 0;
    int pickerSeq = 0;
    std::vector<uint64_t> pickerHeld;
};

LiveSource2::DetailState &LiveSource2::detail()
{
    if (!m_detail)
        m_detail = std::make_shared<DetailState>();
    return *m_detail;
}

// ---- commands ----------------------------------------------------------------------------------------------------------------

bool LiveSource2::handleDetailCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine = {
        "albumAction", "openStreamingAlbum", "openMix", "mixClear", "saveMix", "playlistExtras", "playlistCover",
        "clonePlaylistToLocal", "playlistImproverItems", "commitImprovements", "checkPlaylistDuplicates", "clearPlaylistDuplicates",
        "artistPicker", "artistPickerClear", "dismissRecommendations", "nowPlayingFile",
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return command != "albumAction";
    DetailState &d = detail();
    const ObjectGraph &g = m_session->graph();
    const uint64_t library = m_session->serviceOid("Library");
    const auto life = m_life.guard();
    auto oidArg = [&args](const char *k) { return loom::base::parseUInt64(jstr(args, k)).value_or(0); };

    // The album page's heart, Listen Later and Add to Library (albumdetails.broo: album_detail.favorite / listen_later /
    // add_to_library). favorite / unfavorite / listenLater stay with the first version (LiveSource2Commands.cpp).
    if (command == "albumAction") {
        const std::string action = jstr(args, "action");
        if (action != "ban" && action != "unban" && action != "removeListenLater" && action != "addLibrary")
            return false;
        const RoonObject *al = m_albumOid ? g.object(m_albumOid) : nullptr;
        if (!al) {
            m_roon.notify("The album is still loading.");
            return true;
        }
        const std::string title = al->str("Title");
        const std::string key = jstr(m_roon.album(), "key");
        auto patch = [this, life, key](const char *field, bool value) {
            if (!life || jstr(m_roon.album(), "key") != key)
                return;
            Json add{{field, value}};
            if (std::string(field) == "banned" && value)
                add["favorite"] = false;
            m_roon.props().merge("album", std::move(add));
        };
        if (action == "ban" || action == "unban") {
            const bool on = action == "ban";
            const Call c = calls::favoriteOrBanOne(m_session->profileId(), "AlbumBase", m_albumOid, on ? FavBan::Ban : FavBan::None);
            m_session->call(library, c.service, c.method, c.types, c.args, [this, life, on, patch](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't change the heart ({}).", r.status));
                    return;
                }
                patch("banned", on);
            }, 15000);
        } else if (action == "removeListenLater") {
            const Call c = calls::setListenLater(m_session->profileId(), "AlbumBase", m_albumOid, 0);
            m_session->call(library, c.service, c.method, c.types, c.args, [this, life, title, patch](const CallResult &r) {
                if (!life)
                    return;
                if (!r.success) {
                    m_roon.notify(std::format("Roon didn't remove it from Listen Later ({}).", r.status));
                    return;
                }
                patch("listenLater", false);
                m_roon.notify(std::format("Removed {} from Listen Later.", title));
            }, 15000);
        } else {
            // Library::AddToLibrary(Profile, AlbumBase): no callback; the Album's LibraryAlbumId follows.
            const Call c = calls::addToLibrary(profileObjectOid(), "AlbumBase", m_albumOid);
            m_session->callNoReply(library, c.service, c.method, c.types, c.args);
            patch("inLibrary", true);
            m_roon.notify(std::format("Added {} to your library.", title));
        }
        return true;
    }

    // "View complete album on TIDAL / Qobuz": the streaming album by its id (Album.TidalAlbumId / QobuzAlbumId).
    if (command == "openStreamingAlbum") {
        const std::string service = jstr(args, "service");
        const std::string svc = loom::base::toLowerAscii(service) == "tidal" ? "Tidal" : loom::base::toLowerAscii(service) == "qobuz" ? "Qobuz" : "";
        const uint64_t id = oidArg("id");
        const uint64_t svcOid = svc.empty() ? 0 : m_session->serviceOid(svc);
        if (!svcOid || !id) {
            m_roon.setAlbum(withLoadStatus("album", Json::object(), "NotLoggedIn", 0));
            return true;
        }
        const Call c = calls::streamingAlbum(svc, id);
        m_roon.setAlbum(withLoadStatus("album", Json::object(), "InProgress", 0));
        m_session->call(svcOid, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
            if (!life)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            const RoonObject *a = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
            if (!a) {
                m_roon.setAlbum(withLoadStatus("album", Json::object(), r.success ? "NotFound" : r.status, 0));
                return;
            }
            showAlbum(a->oid, albumRow(m_session->graph(), *a));
        }, 20000);
        return true;
    }

    // ---- Daily Mix page (mixdetails.broo): prop mix + list:mixItems ----
    if (command == "openMix" || command == "mixClear") {
        ++d.mixSeq;
        for (uint64_t *held : {&d.mixOid, &d.mixItems})
            if (*held) {
                m_session->release(*held);
                *held = 0;
            }
        m_roon.listModel("mixItems")->setRows(Json::array());
        if (command == "mixClear") {
            pset(m_roon, "mix", Json::object());
            return true;
        }
        const uint64_t mix = oidArg("oid");
        const RoonObject *mo = g.object(mix);
        const Bytes mixId = mo ? mo->field("MixId").toByteArray() : Bytes();
        pset(m_roon, "mix", Json::object({{"oid", std::to_string(mix)}, {"loading", true}, {"status", "InProgress"}}));
        if (mixId.empty()) {
            pset(m_roon, "mix", Json::object({{"oid", std::to_string(mix)}, {"loading", false}, {"status", "NotFound"},
                                        {"error", "There was an error loading your mix."}}));
            return true;
        }
        std::vector<std::string> languages = m_roon.enabledNameLanguages();
        languages.push_back(">en");
        const Call c = calls::getMix(mixId, languages);
        const int seq = d.mixSeq;
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, seq, mix](const CallResult &r) {
            if (!life || seq != detail().mixSeq)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef()) {
                pset(m_roon, "mix", Json::object({{"oid", std::to_string(mix)}, {"loading", false}, {"status", r.success ? "NotFound" : r.status},
                                            {"error", "There was an error loading your mix."}}));
                return;
            }
            detail().mixOid = v.refOid();
            m_session->retain(v.refOid());
            const uint64_t full = v.refOid();
            const Call items = calls::mixGetItems();
            m_session->call(full, items.service, items.method, items.types, items.args, [this, seq, full, mix](const CallResult &ir) {
                if (seq != detail().mixSeq)
                    return;
                const Value lv = ir.success ? m_session->graph().decodeReturnValue(ir.payload) : Value();
                if (!lv.isRef()) {
                    Json m = pget(m_roon, "mix");
                    m["loading"] = false;
                    m["itemsError"] = std::format("There was an error loading your mix's tracks ({}).", ir.status);
                    pset(m_roon, "mix", m);
                    return;
                }
                detail().mixItems = lv.refOid();
                m_session->retain(lv.refOid());
                const auto life2 = m_life.guard();
                untilComplete([this, life2, seq, full, mix] {
                    if (!life2 || seq != detail().mixSeq)
                        return true;
                    const ObjectGraph &gr = m_session->graph();
                    const RoonObject *mo2 = gr.object(full);
                    const RoonObject *list = gr.object(detail().mixItems);
                    if (!mo2 || !list || !list->loaded)
                        return false;
                    bool complete = true;
                    ValueMap desc = mo2->field("PerformerMixDescription").toMap();
                    const bool genre = desc.empty();
                    if (genre)
                        desc = mo2->field("GenreMixDescription").toMap();
                    auto mv = [&desc](const char *k) {
                        const auto it = desc.find(k);
                        return it == desc.end() ? Value() : it->second;
                    };
                    const std::string subject = genre ? mv("GenreName").toString() : mv("PerformerName").toString();
                    std::vector<std::string> touch;
                    if (const RoonObject *tl = gr.object(mv("Touchstones").refOid()))
                        for (const Value &t : tl->items)
                            touch.push_back(t.toString());
                    std::vector<std::string> images;
                    for (const char *f : {"Photo", "Avatar"})
                        if (const std::string k = imageKeyOfValue(gr, mv(f)); !k.empty())
                            images.push_back(k);
                    if (const RoonObject *ims = gr.object(mv("Images").refOid()))
                        for (const Value &im : ims->items)
                            if (const std::string k = imageKeyOfValue(gr, im); !k.empty())
                                images.push_back(k);
                    Json rows = Json::array();
                    int total = 0, seconds = 0;
                    int index = 0;
                    for (const RoonObject *item : gr.resolveItems(list)) {
                        const RoonObject *tl = gr.object(item->ref("Tracks"));
                        const auto tracks = gr.resolveItems(tl);
                        if (!tl || !tl->loaded || int(tracks.size()) != tl->count || tracks.empty()) {
                            complete = false;
                            ++index;
                            continue;
                        }
                        const RoonObject *t = tracks.front();
                        if (t->str("Title").empty()) {
                            complete = false;
                            ++index;
                            continue;
                        }
                        Json row = trackRow(gr, *t);
                        row.erase("_incomplete");
                        trackDetailExtras(*t, row);
                        row["mixItemOid"] = std::to_string(item->oid);
                        row["index"] = index++;
                        row["favorite"] = profileFlag(t->field("IsFavorite"), m_session->profileId());
                        int len = 0;
                        for (const RoonObject *p : tracks)
                            len += p->field("LengthSeconds").toInt();
                        row["length"] = len;
                        row["parts"] = int(tracks.size());   // Roon: N + " parts" for a multi-part performance
                        row["trailing"] = tracks.size() > 1 ? std::format("{} parts", tracks.size()) : clock(len);
                        seconds += len;
                        ++total;
                        rows.push_back(row);
                    }
                    m_roon.listModel("mixItems")->setRows(rows);
                    Json m = Json::object();
                    m["oid"] = std::to_string(mix);
                    m["loading"] = !complete;
                    m["status"] = "Loaded";
                    m["kind"] = genre ? "genre" : "performer";
                    m["subject"] = subject;
                    m["label"] = "Daily Mix";
                    m["title"] = subject + " Mix";
                    m["saveName"] = "Daily Mix: " + subject;   // popup_save_mix's default name (mix_name_for_playlist)
                    m["touchstones"] = touch;
                    m["images"] = images;
                    m["image"] = images.empty() ? std::string() : images.front();
                    m["trackCount"] = total;
                    m["lengthSeconds"] = seconds;
                    m["counts"] = std::format("{} {}", total, total == 1 ? "track" : "tracks");
                    pset(m_roon, "mix", m);
                    return complete;
                }, 30);
            }, 20000);
        }, 20000);
        return true;
    }
    // popup_save_mix: "Save" with a name and a folder (Mix::GetItems -> CreatePlaylistFromMediaIds, then MovePlaylist).
    if (command == "saveMix") {
        const uint64_t mix = oidArg("oid");
        std::string name = loom::base::trimmed(jstr(args, "name"));
        const std::string folderHex = jstr(args, "folder");
        if (name.empty()) {
            pset(m_roon, "mix", [&] { Json m = pget(m_roon, "mix"); m["saveError"] = "Enter a valid name"; return m; }());
            return true;
        }
        const RoonObject *mo = g.object(mix);
        if (!mo)
            return true;
        const Call c = calls::mixGetItems();
        m_session->call(mix, c.service, c.method, c.types, c.args, [this, life, name, folderHex](const CallResult &r) {
            if (!life)
                return;
            const Value lv = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!lv.isRef()) {
                Json m = pget(m_roon, "mix");
                m["saveError"] = "There was an Unexpected error: " + r.status;
                pset(m_roon, "mix", m);
                return;
            }
            const uint64_t list = lv.refOid();
            m_session->retain(list);
            untilComplete([this, life, list, name, folderHex] {
                if (!life)
                    return true;
                const ObjectGraph &gr = m_session->graph();
                const RoonObject *l = gr.object(list);
                if (!l || !l->loaded)
                    return false;
                std::vector<uint64_t> ids;
                for (const RoonObject *item : gr.resolveItems(l)) {
                    const RoonObject *tl = gr.object(item->ref("Tracks"));
                    if (!tl || !tl->loaded)
                        return false;
                    for (const RoonObject *t : gr.resolveItems(tl))
                        if (t->field("TrackId").isValid())
                            ids.push_back(t->field("TrackId").toULongLong());
                }
                m_session->release(list);
                const Call create = calls::playlistCreate(profileObjectOid(), name, ids);
                const uint64_t playlists = m_session->serviceOid("Playlists");
                m_session->call(playlists, create.service, create.method, create.types, create.args,
                                [this, life, name, folderHex, playlists](const CallResult &cr) {
                    if (!life)
                        return;
                    Json m = pget(m_roon, "mix");
                    if (!cr.success) {
                        m["saveError"] = "There was an Unexpected error: " + cr.status;
                        pset(m_roon, "mix", m);
                        return;
                    }
                    m["saveError"] = "";
                    m["saved"] = name;
                    pset(m_roon, "mix", m);
                    const Value pv = m_session->graph().decodeReturnValue(cr.payload);
                    if (pv.isRef() && !folderHex.empty())
                        sendCall(playlists, calls::playlistMove(pv.refOid(), loom::base::fromHex(folderHex)), {}, "Roon didn't move the playlist (%1).",
                                 [this] { publishPlaylists(); });
                    else
                        publishPlaylists();
                    m_roon.notify("Saved " + name + ".");
                }, 30000);
                return true;
            }, 20);
        }, 15000);
        return true;
    }

    // ---- the playlist page: its folder (Playlists::GetPlaylistFolder), cover state, Save a local copy ----
    if (command == "playlistExtras") {
        const uint64_t pl = oidArg("oid");
        const int seq = ++d.playlistSeq;
        const RoonObject *p = g.object(pl);
        if (!p) {
            pset(m_roon, "playlistExtras", Json::object());
            return true;
        }
        const RoonObject *svc = g.first("Playlists");
        Json x = Json::object();
        x["oid"] = std::to_string(pl);
        x["hasCustomCover"] = p->ref("CoverImage") != 0;
        x["cover"] = imageKeyOf(g, *p, "CoverImage");
        x["supportsCover"] = svc && svc->field("SupportsPlaylistCoverImages").toBool();
        x["supportsImprover"] = svc && svc->field("SupportsPlaylistImprover").toBool();
        x["supportsSmart"] = svc && svc->field("SupportsSmartPlaylistsV2").toBool();
        x["readOnly"] = p->field("IsReadOnly").toBool();
        const std::string type = p->str("Type");
        x["type"] = p->field("Type").toJson();
        // The read-only note of dialog_playlist_edit_playlist_tag.
        {
            const int t = p->field("Type").toInt();
            std::string why;
            if (p->field("IsReadOnly").toBool())
                // PlaylistType: ITunes 1, Tidal 10, Qobuz 12.
                why = t == 1 ? "You can't make changes to iTunes playlists." : t == 10 ? "You can't make changes to TIDAL playlists."
                    : t == 12 ? "You can't make changes to Qobuz playlists."
                              : "You can't make changes to this playlist because it comes from an external source.";
            x["readOnlyNote"] = why.empty() ? std::string() : why + " To edit this playlist, you can make a copy of it first.";
        }
        // The editorial layout (component_editorialplaylist_details, PlaylistType RoonEditorial 13): description, "more info"
        // link (ExternalLink), curator and genre chips.
        {
            x["editorial"] = p->field("Type").toInt() == 13;
            x["description"] = p->str("Description");
            x["externalLink"] = p->str("ExternalLink");
            x["curatedBy"] = p->str("CuratedBy");
            Json genres = Json::array();
            if (const RoonObject *gl = g.object(p->ref("Genres")))
                for (const Value &gv : gl->items)
                    if (!gv.toString().empty())
                        genres.push_back(gv.toString());
            x["genres"] = genres;
        }
        x["folder"] = nullptr;
        pset(m_roon, "playlistExtras", x);
        const Bytes folderId = p->field("PlaylistFolderId").toByteArray();
        if (folderId.empty() || !svc)
            return true;
        const Call c = calls::getPlaylistFolder(folderId);
        m_session->call(svc->oid, c.service, c.method, c.types, c.args, [this, life, seq, pl](const CallResult &r) {
            if (!life || seq != detail().playlistSeq)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef())
                return;
            if (detail().playlistFolder)
                m_session->release(detail().playlistFolder);
            detail().playlistFolder = v.refOid();
            m_session->retain(v.refOid());
            untilComplete([this, life, seq, pl, folder = v.refOid()] {
                if (!life || seq != detail().playlistSeq)
                    return true;
                const RoonObject *f = m_session->graph().object(folder);
                if (!f || !f->loaded)
                    return false;
                Json x = pget(m_roon, "playlistExtras");
                if (jstr(x, "oid") != std::to_string(pl))
                    return true;
                // The root folder shows no link (playlist_detail.folder_row).
                const bool root = !f->ref("Parent");
                x["folder"] = root ? Json(nullptr)
                                   : Json::object({{"id", loom::base::toHex(f->field("PlaylistFolderId").toByteArray())},
                                                   {"oid", std::to_string(f->oid)}, {"name", f->str("Name")},
                                                   {"roonFolder", f->field("IsRoonFolder").toBool()}});
                pset(m_roon, "playlistExtras", x);
                return true;
            }, 10);
        }, 15000);
        return true;
    }
    // Playlist image: {oid, path} sets it (Images::AddImage + UpdatePlaylist CoverImageId), {oid, remove: true} clears it.
    if (command == "playlistCover") {
        const uint64_t pl = oidArg("oid");
        const RoonObject *svc = g.first("Playlists");
        if (!pl || !svc)
            return true;
        auto result = [this, life, pl](const std::string &code) {
            if (!life)
                return;
            Json x = pget(m_roon, "playlistExtras");
            x["coverResult"] = code;   // CoverOk CoverInvalidImage CoverFailed (brooexposure_Playlists)
            x["coverError"] = code == "CoverInvalidImage" ? "That image couldn't be used. Please choose a PNG or JPEG file."
                            : code == "CoverFailed" ? "Couldn't save changes. Please try again." : "";
            pset(m_roon, "playlistExtras", x);
            if (code == "CoverOk")
                handleDetailCommand("playlistExtras", Json::object({{"oid", std::to_string(pl)}}));
        };
        auto update = [this, life, pl, svc = svc->oid, result](const Fields &params) {
            const Call c = calls::updatePlaylist(m_session->remoting(), pl, params);
            m_session->call(svc, c.service, c.method, c.types, c.args, [life, result](const CallResult &r) {
                if (life)
                    result(r.success ? "CoverOk" : r.status == "InvalidArgument" ? "CoverInvalidImage" : "CoverFailed");
            }, 20000);
        };
        if (jbool(args, "remove")) {
            update({{"ClearCoverImage", Value(true)}});
            return true;
        }
        const auto data = loom::base::readFile(jstr(args, "path"));
        if (!data || data->empty()) {
            result("CoverInvalidImage");
            return true;
        }
        const Call add = calls::addImage(*data);
        m_session->call(m_session->serviceOid("Images"), add.service, add.method, add.types, add.args, [this, life, update, result](const CallResult &r) {
            if (!life)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            const RoonObject *im = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
            const Value id = im ? im->field("ImageId") : v.get("ImageId");
            if (!id.isValid()) {
                result(r.status == "NotSupported" ? "CoverInvalidImage" : "CoverFailed");
                return;
            }
            update({{"CoverImageId", id}});
        }, 30000);
        return true;
    }
    // "Save a local copy" (Playlists.ClonePlaylistToLocal: CreatePlaylistFromPlaylist(profile, pl.Name, null, overwrite false, pl)).
    if (command == "clonePlaylistToLocal") {
        const uint64_t pl = oidArg("oid");
        const RoonObject *p = g.object(pl);
        const RoonObject *svc = g.first("Playlists");
        if (!p || !svc)
            return true;
        const std::string name = p->str("Name");
        const Call c = calls::playlistCopy(profileObjectOid(), name, pl);
        m_session->call(svc->oid, c.service, c.method, c.types, c.args, [this, life, name](const CallResult &r) {
            if (!life)
                return;
            if (r.success || r.status == "Duplicate") {
                m_roon.notify(r.success ? std::format("Saved a local copy of {}.", name) : std::format("{} is already saved.", name));
                publishPlaylists();
                const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
                if (v.isRef())
                    handleCommand("openPlaylist", Json::object({{"oid", std::to_string(v.refOid())}}));
                return;
            }
            m_roon.notify("There was an error saving the playlist");
        }, 30000);
        return true;
    }
    // The improver overlay's rows (PlaylistImproverHelper.<type>.ImprovedItems) and "Save N improvements".
    if (command == "playlistImproverItems") {
        const uint64_t pl = oidArg("oid");
        untilComplete([this, life, pl] {
            if (!life)
                return true;
            const ObjectGraph &gr = m_session->graph();
            const RoonObject *p = gr.object(pl);
            const RoonObject *ih = p ? gr.object(p->ref("ImproverHelper")) : nullptr;
            if (!ih)
                return false;
            Json items = Json::array();
            bool complete = true;
            for (const char *type : {"MatchUnavailable", "UpgradeQuality", "RemoveDuplicates", "MatchToLibrary"}) {
                const RoonObject *imp = gr.object(ih->ref(type));
                if (!imp)
                    continue;
                for (const RoonObject *it : gr.resolveItems(gr.object(imp->ref("ImprovedItems")))) {
                    const RoonObject *oldItem = gr.object(it->ref("OldItem"));
                    const RoonObject *newItem = gr.object(it->ref("NewItem"));
                    const RoonObject *oldTrack = oldItem ? gr.object(oldItem->ref("Track")) : nullptr;
                    const RoonObject *newTrack = newItem ? gr.object(newItem->ref("Track")) : nullptr;
                    if ((it->ref("OldItem") && !oldTrack) || (it->ref("NewItem") && !newTrack))
                        complete = false;
                    Json row = Json::object();
                    row["id"] = std::to_string(it->oid);
                    row["improver"] = type;
                    row["improverOid"] = std::to_string(imp->oid);
                    row["label"] = improverLabel(type);
                    row["index"] = it->field("Index").toInt();
                    row["playlistItemId"] = std::to_string(it->field("PlaylistItemId").toULongLong());
                    row["old"] = oldTrack ? trackRow(gr, *oldTrack) : Json(nullptr);
                    row["new"] = newTrack ? trackRow(gr, *newTrack) : Json(nullptr);
                    items.push_back(row);
                }
            }
            pset(m_roon, "playlistImproverItems", Json::object({{"oid", std::to_string(pl)}, {"items", items}, {"loading", !complete}}));
            return complete;
        }, 20);
        return true;
    }
    if (command == "commitImprovements") {
        // items: the ImprovedItem ids to keep; each PlaylistImprover gets its own CommitImprovements with its chosen ones.
        std::map<uint64_t, std::vector<uint64_t>> byImprover;
        for (const Json &row : asArray(jget(pget(m_roon, "playlistImproverItems"), "items"))) {
            const std::string id = jstr(row, "id");
            for (const Json &want : asArray(jget(args, "items")))
                if (jstr(want) == id)
                    byImprover[loom::base::parseUInt64(jstr(row, "improverOid")).value_or(0)].push_back(
                        loom::base::parseUInt64(id).value_or(0));
        }
        const int n = int(asArray(jget(args, "items")).size());
        for (const auto &[imp, items] : byImprover) {
            if (!imp)
                continue;
            const Call c = calls::commitImprovements(items);
            sendCall(imp, c, {}, "Roon didn't save the improvements (%1).");
        }
        if (!byImprover.empty())
            m_roon.notify(n == 1 ? std::string("Saved 1 improvement.") : std::format("Saved {} improvements.", n));
        return true;
    }
    // dialog_playlist_duplicate_warning: Playlists::CheckDuplicate before adding {playlist, kind: media | performers | composers |
    // performances | playlists, oids (track ids for media)} -> prop playlistDuplicates.
    if (command == "checkPlaylistDuplicates" || command == "clearPlaylistDuplicates") {
        const int seq = ++d.duplicateSeq;
        if (command == "clearPlaylistDuplicates") {
            pset(m_roon, "playlistDuplicates", Json::object());
            return true;
        }
        const uint64_t pl = oidArg("playlist");
        const RoonObject *p = g.object(pl);
        const RoonObject *svc = g.first("Playlists");
        const std::string kind = jstrOr(args, "kind", "media");
        // Roon passes the Core's own ids for media (album_id / track_id / work_id, addmenu.broo:1003, 1066, 1176) and the
        // objects for the others. Frontends send object oids as everywhere else; loomd maps them. The Core never answers a
        // CheckDuplicate whose media ids are not real ids, so an oid without one is dropped, never sent as an id.
        std::vector<uint64_t> items;
        for (const Json &o : asArray(jget(args, "oids"))) {
            const uint64_t v = loom::base::parseUInt64(jstr(o)).value_or(0);
            const RoonObject *x = v ? g.object(v) : nullptr;
            if (!x)
                continue;
            if (kind != "media") {
                items.push_back(v);
                continue;
            }
            for (const char *idField : {"TrackId", "AlbumId", "WorkId"})
                if (const int64_t id = x->field(idField).toLongLong()) {
                    items.push_back(uint64_t(id));
                    break;
                }
        }
        // A new playlist (`newPlaylist` with its `name`, no `playlist` yet): the selection is checked against itself.
        const bool forNew = jbool(args, "newPlaylist") && !p;
        const std::string name = p ? p->str("Name") : loom::base::trimmed(jstr(args, "name"));
        // Every check gets an answer (`seq` makes each one a change, even when it says the same as the last): with nothing
        // the Core can check (no playlist, no Playlists service, no ids for the items) it says so, and the add goes on.
        if ((!p && !forNew) || !svc || items.empty()) {
            pset(m_roon, "playlistDuplicates", Json::object({{"playlist", p ? std::to_string(pl) : std::string()}, {"name", name},
                                                              {"status", "NotChecked"}, {"total", 0}, {"duplicates", 0}, {"source", 0},
                                                              {"seq", seq}}));
            return true;
        }
        const Call c = calls::checkDuplicate(m_session->remoting(), pl, kind, items);
        m_session->call(svc->oid, c.service, c.method, c.types, c.args, [this, life, seq, pl, name, newPlaylist = jbool(args, "newPlaylist")](const CallResult &r) {
            if (!life || seq != detail().duplicateSeq)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            const RoonObject *o = v.isRef() ? m_session->graph().object(v.refOid()) : nullptr;
            auto field = [&](const char *k) { return o ? o->field(k) : v.get(k); };
            const int total = field("TotalTrackCount").toInt();
            const int dups = field("DuplicateTrackCount").toInt();
            const int source = field("DuplicateSource").toInt();   // None Playlist Selection Both
            Json out = Json::object({{"playlist", pl ? std::to_string(pl) : std::string()}, {"name", name}, {"status", r.success ? "ok" : r.status},
                                     {"total", total}, {"duplicates", dups}, {"source", source},
                                     {"seq", seq}});
            if (r.success && dups > 0) {
                // dialog_playlist_duplicate_warning (addmenu.broo:3816-3819): all = duplicate_count == total_tracks, single =
                // all and one duplicate, selection = duplicate_source Selection or Both, is_new_playlist from the opener.
                const bool all = dups == total, single = all && dups == 1, selection = source == 2 || source == 3;
                const std::string q = "\"" + name + "\"";
                out["title"] = single ? "Duplicate track found" : "Duplicate tracks found";
                out["text"] = newPlaylist || selection ? "Your selection includes tracks that would create duplicates in your " + q + " playlist."
                            : single ? "This track is already in your " + q + " playlist."
                            : all ? "These tracks are already in your " + q + " playlist."
                                  : "Some of these tracks are already in your " + q + " playlist.";
                out["detail"] = dups == 1 ? std::string("including 1 duplicate") : std::format("including {} duplicates", dups);
                // The buttons per case: `add` = the add as asked, `addNew` = the same add with excludeDuplicates (itemAction
                // playlist {excludeDuplicates: true}), `cancel` = nothing. The phone layout swaps the last pair's order.
                auto button = [](const char *label, const char *action) { return Json{{"label", label}, {"action", action}}; };
                out["buttons"] = newPlaylist || selection ? Json::array({button("Add anyway", "add"), button("Skip duplicates", "addNew")})
                               : single || all ? Json::array({button("Don't add", "cancel"), button("Add anyway", "add")})
                                               : Json::array({button("Add all tracks", "add"), button("Add only new tracks", "addNew")});
            }
            pset(m_roon, "playlistDuplicates", out);
        }, 15000);
        return true;
    }
    // popup_artist_picker: Library::GetPerformersByKeyNameMatchRequest(filter) -> prop artistPicker {filter, rows}.
    if (command == "artistPicker" || command == "artistPickerClear") {
        const int seq = ++d.pickerSeq;
        for (uint64_t o : std::exchange(d.pickerHeld, {}))
            m_session->release(o);
        const std::string filter = loom::base::trimmed(jstr(args, "filter"));
        if (command == "artistPickerClear" || filter.empty()) {
            pset(m_roon, "artistPicker", Json::object({{"filter", filter}, {"rows", Json::array()}}));
            return true;
        }
        pset(m_roon, "artistPicker", Json::object({{"filter", filter}, {"loading", true}, {"rows", Json::array()}}));
        const Call c = calls::performersByKeyName(filter);
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, seq, filter](const CallResult &r) {
            if (!life || seq != detail().pickerSeq)
                return;
            std::vector<uint64_t> oids;
            if (r.success)
                for (const Value &v : m_session->graph().decodeListReturn(r.payload))
                    if (v.isRef()) {
                        oids.push_back(v.refOid());
                        m_session->retain(v.refOid());
                    }
            detail().pickerHeld = oids;
            untilComplete([this, life, seq, filter, oids] {
                if (!life || seq != detail().pickerSeq)
                    return true;
                Json rows = Json::array();
                bool complete = true;
                for (uint64_t o : oids) {
                    const RoonObject *p = m_session->graph().object(o);
                    if (!p || p->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    Json row = personRow(m_session->graph(), *p);
                    row["name"] = row["title"];   // the editors take a performer {id, name, image}
                    rows.push_back(std::move(row));
                }
                pset(m_roon, "artistPicker", Json::object({{"filter", filter}, {"loading", !complete}, {"rows", rows}}));
                return complete;
            }, 10);
        }, 15000);
        return true;
    }
    // "Dismiss from this list" (item menu #31): Library::DismissRecommendations(list, albums). The Core drops the albums from
    // that list for 180 days (LibraryApi.DismissRecommendations: Database.DismissRecommendation(..., Now + 180 days)).
    if (command == "dismissRecommendations") {
        const std::string list = recommendationListKey(jstr(args, "list"));
        std::vector<uint64_t> oids;
        for (const Json &o : asArray(jget(args, "oids")))
            if (const uint64_t v = loom::base::parseUInt64(jstr(o)).value_or(0))
                oids.push_back(v);
        if (list.empty() || oids.empty())
            return true;
        const Call c = calls::dismissRecommendations(list, oids);
        sendCall(library, c, {}, "Roon didn't dismiss it (%1).", [this, list] {
            if (list == "NewReleasesForYou")
                loadHome();
        });
        return true;
    }
    if (command == "nowPlayingFile") {
        detail().npFileTrack = 0;   // ask again for what plays now
        loadNowPlayingFile();
        return true;
    }
    return false;
}

// ---- File info (dialog_extended_track_info) and Now Playing's file facts -----------------------------------------------------

Json LiveSource2::extendedFileInfo(const RoonObject &x, const RoonObject *t) const
{
    static const char *const formats[] = {"Unknown", "FLAC", "AAC", "ALAC", "MP3", "WAV", "OGG", "AIFF", "WMA", "", "", "",
                                          "TIDAL", "DSF", "DFF", "Qobuz", "", "KKBox"};
    const int fmt = x.field("Format").toInt();
    Json f = Json::object();
    f["source"] = sourceKey(x.field("ContentSource").toInt());
    f["inLibrary"] = t && t->field("LibraryTrackId").isValid() && t->field("LibraryTrackId").toULongLong() != 0;
    f["viewOnServiceUrl"] = x.str("ViewOnServiceUrl");
    const Value path = x.field("PathInfo");
    f["path"] = path.get("UserVisiblePath").toString().empty() ? x.str("UserVisiblePath") : path.get("UserVisiblePath").toString();
    f["localPath"] = path.get("LocalPath").toString();
    f["directory"] = x.str("UserVisibleDirectory");
    f["format"] = fmt >= 0 && fmt < int(std::size(formats)) ? std::string(formats[fmt]) : std::string();
    f["formatText"] = t ? t->str("Format") : std::string();
    auto optInt = [&x](const char *k) { return x.field(k).isValid() ? Json(x.field(k).toInt()) : Json(nullptr); };
    f["sampleRate"] = optInt("SampleRate");
    f["bitsPerSample"] = optInt("BitsPerSample");
    f["channels"] = optInt("Channels");
    f["bitrate"] = optInt("Bitrate");
    f["mqaSampleRate"] = optInt("MQASampleRate");
    f["lossless"] = x.field("IsLossless").toBool();
    f["corrupt"] = x.field("IsCorrupt").toBool();
    f["loudnessRange"] = x.field("LoudnessRange").isValid() ? Json(x.field("LoudnessRange").toDouble()) : Json(nullptr);
    auto when = [&x](const char *k) {
        const int64_t v = x.field(k).toLongLong();
        return v ? Json(loom::base::dateTimeToJsonString(loom::base::fromDotnetTicks(v))) : Json(nullptr);
    };
    f["created"] = when("CreationTime");
    f["modified"] = when("ModificationTime");
    f["added"] = when("ImportDate");
    // "Volume leveling (file tags)" / "(legacy Roon analyzer)" / "(R128)" by VolumeNormalizationData.Source, then the gains.
    {
        const Value vn = x.field("VolumeNormalizationData");
        const int source = vn.get("Source").toInt();
        static const char *const labels[] = {"", "Volume leveling (file tags)", "Volume leveling (legacy Roon analyzer)",
                                             "Volume leveling (R128)"};
        Json lv = Json::object();
        lv["label"] = source > 0 && source < 4 ? labels[source] : "";
        const std::pair<const char *, const char *> gains[] = {{"TrackGainDb", "trackGainDb"}, {"AlbumGainDb", "albumGainDb"},
                                                               {"TrackPeakDb", "trackPeakDb"}, {"AlbumPeakDb", "albumPeakDb"}};
        for (const auto &[k, name] : gains)
            lv[name] = vn.contains(k) ? Json(vn.get(k).toDouble()) : Json(nullptr);
        f["volumeLeveling"] = lv;
    }
    // "File tags" (dialog_file_tags): FileTagsMulti (Tuple<string, string>), and "File comment" from its comment tag.
    {
        Json tags = Json::array();
        std::string comment;
        for (const auto &[k, v] : ObjectGraph::decodeStringPairs(x.field("FileTagsMulti").toByteArray())) {
            if (k.empty())
                continue;
            tags.push_back(Json::object({{"key", k}, {"value", v}}));
            if (comment.empty() && loom::base::toLowerAscii(k) == "comment")
                comment = v;
        }
        f["fileTags"] = tags;
        f["comment"] = comment;
    }
    return f;
}

void LiveSource2::loadNowPlayingFile()
{
    DetailState &d = detail();
    const uint64_t track = m_npDetailsTrack;
    if (!m_session || !track || track == d.npFileTrack)
        return;
    d.npFileTrack = track;
    const int seq = ++d.npFileSeq;
    for (uint64_t *held : {&d.npFileInfo, &d.npAlbum})
        if (*held) {
            m_session->release(*held);
            *held = 0;
        }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *t = g.object(track);
    if (!t) {
        pset(m_roon, "nowPlayingFile", Json::object());
        return;
    }
    const auto life = m_life.guard();
    auto publish = [this, life, seq, track] {
        if (!life || seq != detail().npFileSeq)
            return true;
        const ObjectGraph &gr = m_session->graph();
        const RoonObject *tr = gr.object(track);
        if (!tr)
            return true;
        bool complete = true;
        Json out = Json::object();
        out["trackKey"] = std::to_string(tr->field("TrackId").toULongLong());
        out["source"] = sourceKey((tr->fields.contains("ContentSource") ? tr->field("ContentSource") : tr->field("Source")).toInt());
        out["isLive"] = tr->field("IsLive").toBool();
        // NP-29 / NP-31: the show line and "In my library" (track.library_album_id).
        if (const RoonObject *lite = gr.object(tr->ref("Album"))) {
            out["albumKey"] = std::to_string(lite->field("AlbumId").toULongLong());
            out["isShow"] = lite->field("Type").toInt() == 7;
            out["albumInLibrary"] = lite->field("LibraryAlbumId").isValid() && lite->field("LibraryAlbumId").toULongLong() != 0;
            out["showDate"] = dateWords(lite->field("ShowPerformanceDate"));
            std::vector<std::string> where;
            for (const char *k : {"ShowVenueName", "ShowVenueCity", "ShowVenueState", "ShowVenueCountry"})
                if (!lite->str(k).empty())
                    where.push_back(lite->str(k));
            out["showLocation"] = loom::base::join(where, ", ");
            // Roon's second label under a show (queue.broo:3031-3037, `showlocationdate`): date_as_words(album.date) (the
            // album's original release date, else its release date, else the show's date) and show_as_location(album, ' ')
            // (ui.broo:388-401: city + ' ' + state, else city + ' ' + country, else country, else state, else city), joined
            // with " · " when both are there.
            std::string date;
            for (const char *k : {"OriginalReleaseDate", "ReleaseDate", "ShowPerformanceDate"})
                if (date.empty() && lite->field(k).isValid())
                    date = dateWords(lite->field(k));
            const std::string city = lite->str("ShowVenueCity"), state = lite->str("ShowVenueState"), country = lite->str("ShowVenueCountry");
            const std::string place = !city.empty() && !state.empty()     ? city + " " + state
                                      : !city.empty() && !country.empty() ? city + " " + country
                                      : !country.empty()                  ? country
                                      : !state.empty()                    ? state
                                                                          : city;
            out["showLine"] = !date.empty() && !place.empty() ? date + " · " + place : !date.empty() ? date : place;
        }
        // NP-34 / NP-35: the format line from the file (the album's values until it lands).
        if (const RoonObject *x = gr.object(detail().npFileInfo))
            out["file"] = extendedFileInfo(*x, tr);
        else
            complete = false;
        // NP-39 / NP-42: the track's people with their pictures, and every credit with its role (Production apart).
        {
            Json people = Json::array(), credits = Json::array();
            std::set<uint64_t> seen;
            if (const RoonObject *cl = gr.object(tr->ref("Credits")))
                for (const Value &c : cl->items) {
                    const RoonObject *p = gr.object(c.get("Performer").refOid());
                    if (!p || p->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    const int type = c.get("Type").toInt();
                    Json row = person(*p);
                    row["role"] = c.get("Role").toString();
                    row["type"] = type;
                    row["section"] = type == 6 ? "Production" : "Composers and performers";
                    credits.push_back(row);
                    if ((type == 3 || type == 4 || type == 5) && seen.insert(p->oid).second) {
                        Json who = person(*p);
                        who["photo"] = imageKeyOf(gr, *p, "Photo");
                        who["avatar"] = imageKeyOf(gr, *p, "Avatar");
                        people.push_back(who);
                    }
                }
            out["credits"] = credits;
            out["performers"] = people;
        }
        // NP-38 / NP-40 / NP-45: the full Album's disc image, documents, metadata block and "Release information".
        if (const RoonObject *al = gr.object(detail().npAlbum)) {
            Json album = Json::object();
            album["oid"] = std::to_string(al->oid);   // for its pictures
            albumDetailExtras(*al, {}, album);
            const int disc = std::max(1, tr->field("MediaNumber").toInt());
            out["discNumber"] = disc;
            out["discImage"] = jstr(jget(jget(album, "discHeaders"), std::to_string(disc)), "image");
            album.erase("discHeaders");
            album["rating"] = al->field("Rating").isValid() ? al->field("Rating").toInt() : -1;
            album["profileRating"] = profileRatingFor(al->field("ProfileRating").toByteArray(), m_session->profileId());
            album["isPick"] = al->field("IsPick").toBool();
            album["isDuplicate"] = al->field("IsDuplicate").toBool();
            int secs = 0;
            for (const RoonObject *at : gr.resolveItems(gr.object(al->ref("Tracks"))))
                secs += at->field("LengthSeconds").toInt();
            album["lengthSeconds"] = secs;
            if (const int64_t imported = al->field("ImportDate").toLongLong())
                album["added"] = loom::base::localeDateFormat(fromTicks(imported).date, "d MMMM yyyy");
            Json release = Json::array();
            auto fact = [&release](const char *label, const std::string &v) {
                if (!v.empty())
                    release.push_back(Json::object({{"label", label}, {"value", v}}));
            };
            fact("Label", loom::base::join(loom::base::jstringList(jget(album, "labels")), ", "));
            fact("Country", jstr(album, "country"));
            fact("Product code", jstr(album, "productCode"));
            fact("Catalog number", jstr(album, "catalogNumber"));
            out["releaseInformation"] = release;
            out["album"] = album;
        } else {
            complete = false;
        }
        pset(m_roon, "nowPlayingFile", out);
        return complete;
    };
    const Call c = calls::extendedTrackInfo({track});
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, seq, publish](const CallResult &r) {
        if (!life || seq != detail().npFileSeq)
            return;
        if (r.success)
            for (const Value &v : m_session->graph().decodeListReturn(r.payload))
                if (v.isRef()) {
                    detail().npFileInfo = v.refOid();
                    m_session->retain(v.refOid());
                    break;
                }
        untilComplete(publish, 20);
    }, 15000);
    if (const RoonObject *album = g.object(t->ref("Album")))
        m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbum", {"AlbumBase", "ResultCallback<Album>"},
                        Args().ref(album->oid).data(), [this, life, seq, publish](const CallResult &r) {
            if (!life || seq != detail().npFileSeq)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (v.isRef()) {
                detail().npAlbum = v.refOid();
                m_session->retain(v.refOid());
            }
            untilComplete(publish, 20);
        }, 15000);
    publish();
}

// ---- the artist page: relatives, related artists, its one-boxes; the composition page: conductors, ensembles, parts, tags --

// Roon's artistmetadata relatives (Married to, Grandchild of, ..., Member of, Members of) and the related artists view-all
// (onebox_related: Influences, Followers, Collaborated with, Associated with, Studied with, conducted, founded, founders),
// from the full Performer's lists. Section order and headings as artistdetails.broo lists them.
void live::artistRelatives(const ObjectGraph &g, const RoonObject &p, Json &head)
{
    auto people = [&g, &p](const char *field) {
        Json rows = Json::array();
        for (const RoonObject *o : g.resolveItems(g.object(p.ref(field))))
            if (!o->str("Name").empty()) {
                Json r = Json::object({{"key", std::to_string(o->field("PerformerId").toULongLong())}, {"oid", std::to_string(o->oid)},
                                       {"name", performerName(*o)}, {"image", imageKeyOf(g, *o, "Avatar")}});
                rows.push_back(r);
            }
        return rows;
    };
    const std::string name = performerName(p);
    Json relatives = Json::array();
    const std::pair<const char *, std::string> rel[] = {
        {"MarriedTo", "Married to"}, {"GrandchildOf", "Grandchild of"}, {"GrandparentOf", "Grandparent of"},
        {"ParentOf", "Parent of"}, {"ChildOf", "Child of"}, {"SiblingOf", "Sibling of"}, {"RelativeOf", "Relative of"},
        {"StudiedWith", "Studied with"}, {"MemberOf", "Member of"}, {"Members", "Members of " + name}};
    for (const auto &[field, heading] : rel) {
        const Json rows = people(field);
        if (!rows.empty())
            relatives.push_back(Json::object({{"field", field}, {"heading", heading}, {"people", rows}}));
    }
    head["relatives"] = relatives;
    Json related = Json::array();
    // Performer.Followed: whom the artist followed. Influenced: who came after.
    const std::pair<const char *, std::string> relt[] = {
        {"Followed", "Influences"}, {"Influenced", "Followers"}, {"CollaboratorWith", "Collaborated with " + name},
        {"IsAssociatedWith", "Associated with " + name}, {"StudiedWith", "Studied with " + name}, {"Conducted", name + " conducted"},
        {"Founded", name + " founded"}, {"Founders", name + " founders"}};
    for (const auto &[field, heading] : relt) {
        const Json rows = people(field);
        if (!rows.empty())
            related.push_back(Json::object({{"field", field}, {"heading", heading}, {"people", rows}}));
    }
    head["related"] = related;
    head["status"] = "Loaded";
    head["statusText"] = "";
}

// The artist page's one-boxes the first version doesn't ask for (artistdetails.broo): "In their prime" (heyday_albums),
// "Groups formed in" / "Artists born in" (performer_also_from), the featured collaboration and "Performing the music of"
// (performer_featured_collaboration, performer_featured_covered_performer).
void LiveSource2::loadArtistMore(const std::string &key, uint64_t lite)
{
    const auto alive = m_life.guard();
    auto apply = [this, alive, key](const Json &add) {
        if (!alive || jstr(m_roon.artist(), "key") != key)
            return;
        m_roon.props().merge("artist", add);
    };
    oneBox("GetOneBoxHeydayAlbums", "PerformerLite", lite, "ResultCallback<OneBox_HeydayAlbums>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        Json rows = Json::array();
        for (const Value &x : g.object(v["Albums"].refOid()) ? g.object(v["Albums"].refOid())->items : ValueList()) {
            const RoonObject *a = g.object(x["Album"].refOid());
            if (!a || a->str("Title").empty()) {
                *complete = false;
                continue;
            }
            rows.push_back(albumCard(g, *a));
        }
        const int from = v["StartYear"].toInt(), to = v["EndYear"].toInt();
        return Json::object({{"heyday", Json::object({{"title", "In their prime"}, {"startYear", from}, {"endYear", to},
                                                      {"subtitle", from > 0 ? std::format("{} - {}", from, to) : std::string()},
                                                      {"albums", rows}})}});
    }, apply);
    oneBox("GetOneBoxPerformerAlsoFrom", "PerformerLite", lite, "ResultCallback<OneBox_PerformerAlsoFrom>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        const std::string where = v["Location"].toString();
        const bool groups = v["IsGroupsOnly"].toBool();
        return Json::object({{"alsoFrom", Json::object({{"location", where}, {"groupsOnly", groups},
                                                        {"title", (groups ? "Groups formed in " : "Artists born in ") + where},
                                                        {"people", alsoFromPeople(g, v["Performers"].refOid(), groups, complete)}})}});
    }, apply);
    oneBox("GetOneBoxPerformerFeaturedCollaboration", "PerformerLite", lite, "ResultCallback<OneBox_FeaturedCollaboration>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        Json tracks = Json::array();
        for (const RoonObject *t : g.resolveItems(g.object(v["Tracks"].refOid()))) {
            if (t->str("Title").empty()) {
                *complete = false;
                continue;
            }
            Json row = trackRow(g, *t);
            row.erase("_incomplete");
            tracks.push_back(row);
        }
        return Json::object({{"featuredCollaboration", Json::object({{"people", peopleIn(g, v["Performers"].refOid(), complete)},
                                                                     {"tracks", tracks}})}});
    }, apply);
    oneBox("GetOneBoxPerformerFeaturedCoveredPerformer", "PerformerLite", lite, "ResultCallback<OneBox_FeaturedCoveredPerformer>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        const RoonObject *p = g.object(v["Performer"].refOid());
        if (!p)
            return Json::object();
        Json tracks = Json::array();
        for (const RoonObject *t : g.resolveItems(g.object(v["Tracks"].refOid()))) {
            if (t->str("Title").empty()) {
                *complete = false;
                continue;
            }
            Json row = trackRow(g, *t);
            row.erase("_incomplete");
            tracks.push_back(row);
        }
        Json who = personRow(g, *p);
        return Json::object({{"coveredPerformer", Json::object({{"title", "Performing the music of " + performerName(*p)},
                                                                {"performer", who}, {"tracks", tracks}})}});
    }, apply);
}

void LiveSource2::loadAlbumMore(uint64_t album, std::function<void(const Json &)> apply)
{
    // album_more_from_collaborators (view all: component_view_all_collaboration_albums) and album_similar_performers.
    oneBox("GetOneBoxAlbumMoreFromCollaborators", "AlbumLite", album, "ResultCallback<OneBox_MoreFromCollaborators>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        Json albums = Json::array();
        for (const RoonObject *a : g.resolveItems(g.object(v["Albums"].refOid()))) {
            if (a->str("Title").empty()) {
                *complete = false;
                continue;
            }
            albums.push_back(albumRow(g, *a));
        }
        return Json::object({{"moreFromCollaborators", Json::object({{"people", peopleIn(g, v["Performers"].refOid(), complete)},
                                                                      {"albums", albums}})}});
    }, apply);
    oneBox("GetOneBoxAlbumSimilarPerformers", "AlbumLite", album, "ResultCallback<DataList<PerformerWithExtras>>",
           [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
        return Json::object({{"similarPerformers", peopleIn(g, v.refOid(), complete)}});
    }, apply);
    loadAlbumSections(album, apply);   // more_from_genre and the nugs boxes (LiveDiscography2.cpp)
}

// The composition page's other strips (workdetails.broo work_top_conductors, work_top_ensembles), its Parts and tags.
void LiveSource2::loadWorkMore(int seq, uint64_t lite)
{
    const auto life = m_life.guard();
    auto apply = [this, life, seq](const Json &add) {
        if (life)
            mergeWork(seq, add);
    };
    oneBox("GetOneBoxWorkTopConductors", "WorkLite", lite, "ResultCallback<DataList<PerformerWithExtras>>",
           [](const ObjectGraph &g, const Value &v, bool *complete) { return Json{{"topConductors", peopleIn(g, v.refOid(), complete)}}; },
           apply);
    oneBox("GetOneBoxWorkTopEnsembles", "WorkLite", lite, "ResultCallback<DataList<PerformerWithExtras>>",
           [](const ObjectGraph &g, const Value &v, bool *complete) { return Json{{"topEnsembles", peopleIn(g, v.refOid(), complete)}}; },
           apply);
    // Parts (Work.Parts: Part {Section, SequenceNumber, Title, IsAlternate, FirstLine, Role}) and tags (WorkLite.Tags) once the
    // full Work (GetWork, m_workFull) has landed.
    untilComplete([this, life, seq, lite] {
        if (!life || seq != m_workSeq)
            return true;
        const ObjectGraph &g = m_session->graph();
        const RoonObject *w = g.object(m_workFull);
        const RoonObject *wl = g.object(lite);
        if (!w || !wl)
            return false;
        bool complete = true;
        Json parts = Json::array();
        for (const RoonObject *pt : g.resolveItems(g.object(w->ref("Parts")))) {
            if (!pt->loaded) {
                complete = false;
                continue;
            }
            const Value section = pt->field("Section");
            const RoonObject *so = section.isRef() ? g.object(section.refOid()) : nullptr;
            parts.push_back(Json::object({{"title", pt->str("Title")}, {"role", pt->str("Role")}, {"firstLine", pt->str("FirstLine")},
                                          {"sequence", pt->field("SequenceNumber").toInt()}, {"alternate", pt->field("IsAlternate").toBool()},
                                          {"section", so ? so->str("Title") : section.get("Title").toString()}}));
        }
        Json tags = Json::array();
        for (const RoonObject *t : g.resolveItems(g.object(wl->ref("Tags"))))
            if (!t->str("Name").empty())
                tags.push_back(Json::object({{"key", loom::base::toHex(t->field("TagId").toByteArray())}, {"oid", std::to_string(t->oid)},
                                             {"name", t->str("Name")}}));
        mergeWork(seq, Json{{"parts", parts}, {"tags", tags}});
        return complete;
    }, 20);
}

} // namespace loom::daemon2
