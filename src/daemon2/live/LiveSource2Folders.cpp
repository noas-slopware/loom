// LiveSource.cpp lines 7071-8054 without Qt: the Folders page (My Library > Folders), the ⋯ menus and
// the queue drag-to-reorder. The liveXxxRow exports at the end of the Qt file are inline in LiveRows2.h.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "ItemMenu2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Calls.h"
#include "roon2/intern/FolderCalls.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/PlaylistCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Wire.h"

#include "base/Bytes.h"
#include "base/Locale.h"
#include "base/Strings.h"

#include <algorithm>
#include <cstdio>
#include <format>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

namespace {
// QString::number(v, 'f', 1) / QString::arg(v, 0, 'f', 1): the C locale.
std::string fixed1(double v)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}
} // namespace

namespace live {

// --- Folders (My Library > Folders) ---------------------------------------------------
// Roon's folder browser: storage roots and favourite folders, then one folder at a time
// as a VirtualFolderItemQuery (subfolders, tracks, other files). Calls: intern2/FolderCalls.h.

// Roon's folder table columns (folderbrowser_col_*): number, name, length, albumArtist, artist,
// composer, album, format, date, added, modified, size, plays, lastPlayed.
const std::vector<std::string> kFolderRoles = {"key", "oid", "kind", "title", "subtitle", "detail", "image", "trailing",
                                               "albumKey", "trackKey", "location", "path", "number", "name", "length",
                                               "albumArtist", "artist", "composer", "album", "format", "date", "added",
                                               "modified", "size", "plays", "lastPlayed", "listenLater", "service"};

// Sizes the way Roon prints them on a folder page: decimal units, one decimal ("110.6 MB").
std::string fileSizeText(int64_t bytes)
{
    if (bytes <= 0)
        return {};
    static const char *units[] = {"KB", "MB", "GB", "TB"};
    if (bytes < 1000)
        return std::format("{} bytes", bytes);
    double v = double(bytes) / 1000;
    int u = 0;
    while (v >= 1000 && u < 3) {
        v /= 1000;
        ++u;
    }
    return fixed1(v) + " " + units[u];
}
std::string trackCountText(int n)
{
    return n == 1 ? std::string("1 track") : std::format("{} tracks", n);
}
// FolderItem.ContentLocation {LocationId (Guid), RelativePath}: what names a folder or file.
std::string locationHex(const RoonObject &o)
{
    return loom::base::toHex(o.field("ContentLocation").get("LocationId").toByteArray());
}
std::string relativePath(const RoonObject &o)
{
    return o.field("ContentLocation").get("RelativePath").toString();
}
// path.split(QRegularExpression("[/\\\\]"), Qt::SkipEmptyParts)
std::vector<std::string> pathParts(const std::string &path)
{
    std::vector<std::string> out;
    std::string part;
    for (const char c : path) {
        if (c == '/' || c == '\\') {
            if (!part.empty())
                out.push_back(std::move(part));
            part.clear();
        } else {
            part.push_back(c);
        }
    }
    if (!part.empty())
        out.push_back(std::move(part));
    return out;
}

// FolderItem.AddedTime / ModificationTime (DateTime?): a short date, blank when missing.
std::string folderDate(const RoonObject &o, const std::string &field)
{
    const int64_t raw = o.field(field).toLongLong();
    return raw > 0 ? loom::base::localeDateShort(fromTicks(raw).date) : std::string();
}
// What every FolderItem has: its name in the folder, size and dates.
Json folderItemBase(const RoonObject &o, const std::string &kind)
{
    const std::string size = fileSizeText(o.field("FileSize").toLongLong());
    Json row = Json::object();
    row["key"] = locationHex(o) + "/" + relativePath(o);
    row["oid"] = std::to_string(o.oid);
    row["kind"] = kind;
    row["title"] = o.str("PathName");
    row["name"] = o.str("PathName");
    row["size"] = size;
    row["trailing"] = size;
    row["added"] = folderDate(o, "AddedTime");
    row["modified"] = folderDate(o, "ModificationTime");
    row["location"] = locationHex(o);
    row["path"] = relativePath(o);
    return row;
}

Json folderRow(const ObjectGraph &g, const RoonObject &f)
{
    Json row = folderItemBase(f, "folder");
    row["subtitle"] = trackCountText(f.field("TrackCount").toInt());
    // Folder.Image: the cover Roon found for it (album folders); QML shows it when
    // "Folder browser shows cover art" is on.
    row["image"] = imageKeyOf(g, f);
    return row;
}

// One row of a folder: Folder | TrackLite (a library track, played like one) | AuxFile /
// SkippedFileFolderItem (booklets, scans, files Roon didn't import: listed, not playable).
Json folderItemRow(const ObjectGraph &g, const RoonObject &o, const Bytes &profileId)
{
    if (o.typeName.ends_with(".Folder"))
        return folderRow(g, o);
    if (o.fields.contains("TrackId")) {
        Json row = trackRow(g, o);
        // The artist, composer and album links of Roon's folder track rows (LB-117): the composers come from the same
        // columns as My Tracks' (the artists and album key are on trackRow already).
        if (const Json more = liveTrackColumns(g, o, profileId, false); more.contains("composers"))
            row["composers"] = more["composers"];
        const Json base = folderItemBase(o, "track");
        for (const char *k : {"name", "size", "added", "modified", "location", "path"})
            row[k] = jget(base, k);
        const int number = o.field("TrackNumber").toInt();
        row["number"] = number > 0 ? std::to_string(number) : std::string();
        row["length"] = clock(o.field("LengthSeconds").toInt());
        {
            const Json v = jget(row, "subtitle");
            row["albumArtist"] = v;
        }
        {
            const Json v = jget(row, "detail");
            row["album"] = v;
        }
        row["format"] = o.str("Format");
        // Artist / Composer columns: the track's main performers and composers (Credit.Type 3/5, 1).
        bool complete = true;
        const Json credits = creditsOf(g, o, &complete);
        auto names = [](const Json &people) {
            std::vector<std::string> out;
            if (people.is_array())
                for (const Json &p : people)
                    out.push_back(jstr(p, "name"));
            return loom::base::join(out, ", ");
        };
        row["artist"] = names(jget(credits, "performedBy"));
        row["composer"] = names(jget(credits, "composedBy"));
        if (!complete)
            row["_incomplete"] = true;
        // Release Date: the album's (the album page's date, ReleaseDate then OriginalReleaseDate).
        if (const RoonObject *album = g.object(o.ref("Album"))) {
            const Json date = jget(albumCard(g, *album), "date");
            row["date"] = date;
        }
        const Bytes play = o.field("PlayInfo").toByteArray();
        const int plays = playCountFor(play, profileId);
        row["plays"] = plays > 0 ? std::to_string(plays) : std::string();
        const int64_t last = lastPlayedFor(play, profileId);
        row["lastPlayed"] = last > 0 ? loom::base::localeDateShort(fromTicks(last).date) : std::string();
        {
            const Json v = jget(row, "length");
            row["trailing"] = v;
        }
        // The row's heart (favourite / ban) and marks (folderbrowser.broo track rows, docs "Library browsers").
        row["favorite"] = profileFlag(o.field("IsFavorite"), profileId);
        row["banned"] = profileFlag(o.field("IsBanned"), profileId);
        // The Listen Later mark and the source icon (TrackLite.IsListenLater, ContentSource), as the My Tracks rows have them.
        row["listenLater"] = profileFlag(o.field("IsListenLater"), profileId);
        row["service"] = serviceOf((o.fields.contains("ContentSource") ? o.field("ContentSource") : o.field("Source")).toInt());
        row["isLive"] = o.field("IsLive").toBool();
        row["available"] = !o.field("IsAvailable").isValid() || o.field("IsAvailable").toBool();
        row["corrupt"] = o.field("IsCorrupt").toBool();
        row["hasLyrics"] = o.field("HasLyrics").toBool();
        row["hasLrc"] = o.field("HasLRC").toBool();
        return row;
    }
    const bool skipped = o.typeName.ends_with(".SkippedFileFolderItem");
    Json row = folderItemBase(o, skipped ? "skipped" : "file");
    if (skipped) {
        const std::string reason = o.str("Reason");
        row["subtitle"] = reason.empty() ? std::string("Not imported") : std::string("Not imported: ") + reason;
        // Roon's red line (library.skipped_file_reason): the Core's skipped_reason key in Roon's words.
        static const std::pair<const char *, const char *> reasons[] = {
            {"io_failure", "I/O failure"}, {"corrupt_file", "File is corrupt"}, {"file_not_found", "File not found"},
            {"external_decoder_failed", "External decoder failed"}, {"unexpected_error", "Unexpected error"},
            {"audio_stream_format_not_supported", "Audio stream format not supported"}, {"failed_to_extract_tags", "Tag extraction failed"},
            {"unable_to_load_playlist", "Unreadable playlist file"}, {"unable_to_load_image", "Unreadable image file"},
            {"file_type_not_supported", "File type not supported"}};
        row["reason"] = reason;
        row["reasonText"] = reason;
        for (const auto &[key, text] : reasons)
            if (reason == key)
                row["reasonText"] = text;
    } else {
        // AuxFile: booklets and scans; Title/Subtitle when Roon read them from the file.
        std::vector<std::string> shown;
        for (const std::string &s : {o.str("Title"), o.str("Subtitle")})
            if (std::any_of(s.begin(), s.end(), [](char c) { return !loom::base::isAsciiSpace(c); }))   // QRegularExpression("\\S")
                shown.push_back(s);
        row["subtitle"] = loom::base::join(shown, " · ");
        // "Open file" / the image viewer: the Core's /auxfile/<AuxFileId> under artBase (as albumImages' urls).
        row["auxFileId"] = std::to_string(o.field("AuxFileId").toULongLong());
        row["auxType"] = o.str("Type");   // image | document | ...
    }
    return row;
}

// --- ⋯ menus ------------------------------------------------------------------------------
// Sooloos.Broker.Api.MediaSource bits: Local 1, Tidal 128, Qobuz 256, KKBox 2048.
std::string serviceOf(int source)
{
    if (source & 128)
        return "TIDAL";
    if (source & 256)
        return "Qobuz";
    if (source & 2048)
        return "KKBOX";
    return {};
}
const RoonObject *queueTrack(const ObjectGraph &g, uint64_t item)
{
    const RoonObject *it = g.object(item);
    const auto tracks = g.resolveItems(it ? g.object(it->ref("Tracks")) : nullptr);
    return tracks.empty() ? nullptr : g.object(tracks.front()->ref("Track"));
}

QueueParts queueParts(const ObjectGraph &g, const RoonObject &item)
{
    QueueParts p;
    const auto tracks = g.resolveItems(g.object(item.ref("Tracks")));
    p.count = int(tracks.size());
    const RoonObject *t = tracks.empty() ? nullptr : g.object(tracks.front()->ref("Track"));
    if (!t)
        return p;
    // ftrack.performance.work.is_work_interesting ? ftrack.performance : undef
    const uint64_t perfRef = t->ref("Performance");
    const RoonObject *perf = g.object(perfRef);
    if (perfRef && (!perf || !perf->loaded)) {
        p.complete = false;
        return p;
    }
    const uint64_t workRef = perf ? perf->ref("Work") : 0;
    const RoonObject *work = g.object(workRef);
    if (workRef && (!work || !work->loaded)) {
        p.complete = false;
        return p;
    }
    if (perf && work && work->field("IsWorkInteresting").toBool())
        p.performance = perf;
    p.viewParts = p.performance && p.count > 1;
    return p;
}

const RoonObject *performanceOf(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *o = g.object(oid);
    if (!o)
        return nullptr;
    if (o->typeName.find("Performance") != std::string::npos)
        return o;
    return g.object(o->ref("Performance"));
}

} // namespace live

void LiveSource2::setupFolders()
{
    m_folderItems = std::make_unique<PagedQuery2>("FolderItem", kFolderRoles, [this](const ObjectGraph &g, const RoonObject &o) {
        return folderItemRow(g, o, m_session ? m_session->profileId() : Bytes());
    }, m_loop);
    m_folderItems->setNames("VirtualFolderItemQuery", "VirtualFolderItemQuery", "FolderItemQueryCriteria", false);
    m_roon.setLibraryModel("folderItems", m_folderItems.get());
}

// Where a folder lives, the way Roon's Folders page writes it under a root:
// "<Core> › <drive root> › <storage path...> › <relative path...>".
std::string LiveSource2::folderPathText(const RoonObject &folder) const
{
    const ObjectGraph &g = m_session->graph();
    const Bytes id = folder.field("ContentLocation").get("LocationId").toByteArray();
    std::vector<std::string> parts{m_core.name};
    for (const RoonObject *l : g.byType("Location")) {
        if (l->field("LocationId").toByteArray() != id)
            continue;
        // Location.Config (StorageConfig).Location (FileSystemEntry): DisplayPath "/Music" on drive root "/".
        const RoonObject *cfg = g.object(l->ref("Config"));
        const RoonObject *entry = cfg ? g.object(cfg->ref("Location")) : nullptr;
        const RoonObject *drive = entry ? g.object(entry->ref("Drive")) : nullptr;
        const RoonObject *root = drive ? g.object(drive->ref("Root")) : nullptr;
        if (root && !loom::base::trimmed(root->str("Name")).empty())
            parts.push_back(loom::base::trimmed(root->str("Name")));
        if (entry) {
            for (std::string &p : pathParts(entry->str("DisplayPath")))
                parts.push_back(std::move(p));
        } else {
            parts.push_back(l->str("DisplayName"));
        }
        break;
    }
    for (std::string &p : pathParts(relativePath(folder)))
        parts.push_back(std::move(p));
    std::erase_if(parts, [](const std::string &p) { return p.empty(); });
    return loom::base::join(parts, " › ");
}

void LiveSource2::loadFolderToplevel()
{
    const auto life = m_life.guard();
    if (m_roon.list("folderRoots")->count() == 0)
        m_roon.setFoldersStatus("loading");
    m_session->call(m_session->serviceOid("Library"), "Library", "GetFolderBrowserToplevel",
                    folders::kToplevelTypes, Args().sooid(m_session->profileId()).data(), [this, life](const CallResult &r) {
        if (!life)
            return;
        if (!r.success) {
            m_roon.setFoldersStatus(std::format("Roon couldn't list your folders ({}).", r.status));
            return;
        }
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        const uint64_t top = v.isRef() ? v.refOid() : 0;
        if (!top)
            return;
        // Let the previous toplevel go: Discard unregisters it on the Core (LibraryApi.RemoveFolderBrowser),
        // the UI script's "discard". m_listRoots only holds this session's oids (cleared on teardown).
        const auto oldIt = m_listRoots.find("folderRoots");
        if (const uint64_t old = oldIt != m_listRoots.end() ? oldIt->second : 0; old && old != top)
            m_session->callNoReply(old, "FolderBrowserToplevel", "Discard", {}, Bytes());
        fillList("folderRoots", top, [this, top](const ObjectGraph &g, bool *complete) {
            auto rows = [&](const std::string &field) -> Json {
                Json out = Json::array();
                const RoonObject *t = g.object(top);
                const RoonObject *list = t ? g.object(t->ref(field)) : nullptr;
                if (!list) {
                    *complete = false;
                    return out;
                }
                for (const RoonObject *f : g.resolveItems(list)) {
                    if (f->str("PathName").empty()) {
                        *complete = false;
                        continue;
                    }
                    Json row = folderRow(g, *f);
                    row["subtitle"] = folderPathText(*f);
                    row["trailing"] = trackCountText(f->field("TrackCount").toInt());
                    out.push_back(row);
                }
                return out;
            };
            m_roon.listModel("folderFavorites")->setRows(rows("FavoriteFolders"));
            return rows("RootFolders");
        });
        m_roon.setFoldersStatus("ready");
    }, 15000);
}

// The storage's name for a location id: Location.DisplayName ("Music"), else the root's row.
std::string LiveSource2::folderRootName(const std::string &location) const
{
    const Bytes id = loom::base::fromHex(location);
    if (m_session)
        for (const RoonObject *l : m_session->graph().byType("Location"))
            if (l->field("LocationId").toByteArray() == id && !l->str("DisplayName").empty())
                return l->str("DisplayName");
    Model *roots = m_roon.list("folderRoots");
    for (int i = 0; i < roots->count(); ++i)
        if (const Json r = roots->get(i); jstr(r, "location") == location)
            return jstr(r, "title");
    return {};
}

// The page header for a folder from its name alone (location + relative path): the storage,
// then each folder, the last one this folder. Loading and error states show it too.
Json LiveSource2::folderHeader(const std::string &location, const std::string &path, std::string rootName) const
{
    if (rootName.empty())
        rootName = folderRootName(location);
    Json crumbs = Json::array();
    {
        Json first = Json::object();
        first["name"] = rootName;
        first["path"] = std::string();
        crumbs.push_back(first);
    }
    std::vector<std::string> so;
    const std::vector<std::string> parts = pathParts(path);
    for (const std::string &part : parts) {
        so.push_back(part);
        Json crumb = Json::object();
        crumb["name"] = part;
        crumb["path"] = loom::base::join(so, "/");
        crumbs.push_back(crumb);
    }
    Json header = Json::object();
    header["location"] = location;
    header["path"] = path;
    header["title"] = parts.empty() ? rootName : parts.back();
    header["crumbs"] = crumbs;
    header["filter"] = m_folderFilter;
    return header;
}

// FolderItemQueryCriteria from the page (filter), its table (sort column and direction) and
// Settings > Browsing (sort prefs, name languages); VirtualFolderItemQuery and
// PlayFolderItemQuery both get it, so Play now plays in the order the page shows.
folders::FolderQuery LiveSource2::folderQuery() const
{
    folders::FolderQuery q;
    q.textFilter = m_folderFilter;
    const Json view = m_roon.folderView();
    q.ordering = jhas(view, "sort") ? jint(view, "sort") : 1;
    q.direction = jhas(view, "direction") ? jint(view, "direction") : 1;
    const Json prefs = m_roon.prefs();
    q.artistsByLastName = jstr(prefs, "artistSort") == "last";
    q.composersByLastName = jstr(prefs, "composerSort") != "first";
    q.compilationsByTitle = jstr(prefs, "compilationSort") != "various";
    q.albumDate = jstr(prefs, "albumDates") == "release" ? 1 : 0;
    // MetadataLocalization.UpdateLanguagePreferences: a Core with localized names off gets just
    // "en"; otherwise the enabled name languages, then ">" + the UI language (DuxRoon's is English).
    const RoonObject *library = m_session ? m_session->graph().object(m_session->serviceOid("Library")) : nullptr;
    if (library && library->fields.contains("IsLocalizedNamesEnabled") && !library->field("IsLocalizedNamesEnabled").toBool()) {
        q.languages = {"en"};
    } else {
        q.languages = m_roon.enabledNameLanguages();
        q.languages.push_back(">en");
    }
    return q;
}

void LiveSource2::openFolder(const std::string &location, const std::string &path, const std::string &filter)
{
    const Json shown = m_roon.folderInfo();
    m_folderFilter = filter;
    // Same folder, new filter or sort: query it again without looking it up.
    if (m_folderOid && jstr(shown, "location") == location && jstr(shown, "path") == path && m_session->graph().object(m_folderOid)) {
        Json info = asObject(shown);
        info["filter"] = m_folderFilter;
        m_roon.setFolderInfo(info);
        m_folderItems->start(m_session.get(), folders::criteriaFields(m_session->remoting(), folderQuery()));
        watchFolderCounts();   // the counts line (LiveDiscography2.cpp)
        return;
    }
    const int seq = ++m_folderSeq;
    // The folder shown until now goes: nothing may read or play it under the new one's name.
    if (m_folderOid) {
        m_session->release(m_folderOid);
        m_folderOid = 0;
    }
    m_folderItems->clear();
    Json loading = folderHeader(location, path);
    loading["loading"] = true;
    m_roon.setFolderInfo(loading);
    const Bytes id = loom::base::fromHex(location);
    if (id.size() != 16) {
        Json info = folderHeader(location, path);
        info["error"] = "That isn't a folder Roon knows.";
        m_roon.setFolderInfo(info);
        return;
    }
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetFolder",
                    folders::kGetFolderTypes, folders::getFolderArgs(id, path), [this, life, seq, location, path](const CallResult &r) {
        if (!life || seq != m_folderSeq)
            return;
        if (!r.success) {
            // Roon's own words for a folder that went away (folderbrowser.broo).
            Json info = folderHeader(location, path);
            info["error"] = r.status == "NotFound" ? std::string("This folder is no longer available.")
                                                   : std::format("Roon couldn't open this folder ({}).", r.status);
            m_roon.setFolderInfo(info);
            return;
        }
        const Value v = m_session->graph().decodeReturnValue(r.payload);
        const uint64_t oid = v.isRef() ? v.refOid() : 0;
        if (!oid)
            return;
        m_session->retain(oid);
        m_folderOid = oid;
        publishFolder();
        m_folderItems->setSubject("Folder", oid);
        m_folderItems->start(m_session.get(), folders::criteriaFields(m_session->remoting(), folderQuery()));
        watchFolderCounts();
    }, 15000);
}

// folderInfo for the page header: breadcrumbs from the relative path (the storage's
// name, then each folder; the last one is this folder), counts, cover, heart.
void LiveSource2::publishFolder()
{
    if (!m_session || !m_folderOid)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *f = g.object(m_folderOid);
    if (!f)
        return;
    const std::string path = relativePath(*f);
    // A storage root's own PathName is the storage's name ("Music").
    Json info = folderHeader(locationHex(*f), path, path.empty() ? f->str("PathName") : std::string());
    if (!path.empty())
        info["title"] = f->str("PathName");
    std::vector<std::string> counts{trackCountText(f->field("TrackCount").toInt())};
    if (const std::string size = fileSizeText(f->field("FileSize").toLongLong()); !size.empty())
        counts.push_back(size);
    info["subtitle"] = loom::base::join(counts, " · ");
    info["image"] = imageKeyOf(g, *f);
    info["favorite"] = profileFlag(f->field("IsFavorite"), m_session->profileId());
    info["banned"] = profileFlag(f->field("IsBanned"), m_session->profileId());   // the heart's ban state (folderHeart)
    m_roon.setFolderInfo(info);
}

bool LiveSource2::folderCommand(const std::string &command, const Json &args)
{
    if (command == "loadList" && jstr(args, "name") == "folders") {
        loadFolderToplevel();
        return true;
    }
    if (command == "openFolder") {
        openFolder(jstr(args, "location"), jstr(args, "path"), jstr(args, "filter"));
        return true;
    }
    // A new sort column / direction, or Settings > Browsing changed what the criteria carry:
    // the open folder asks again (same folder: no new GetFolder).
    if (command == "folderView" || command == "prefsChanged" || command == "languagesChanged") {
        if (m_folderOid && m_session->graph().object(m_folderOid)) {
            m_folderItems->start(m_session.get(), folders::criteriaFields(m_session->remoting(), folderQuery()));
            watchFolderCounts();
        }
        return command == "folderView";   // the others have their own handlers too
    }
    if (command != "playFolder" && command != "favoriteFolder")
        return false;
    const std::string title = jstr(m_roon.folderInfo(), "title");
    if (!m_folderOid || !m_session->graph().object(m_folderOid)) {
        m_roon.notify("The folder is still loading.");
        return true;
    }
    if (command == "playFolder") {
        // Everything under the folder, subfolders included, in the order the page shows
        // (the Core expands it: GetFolderItemFocusTracksForPlayback).
        play("PlayFolderItemQuery", folders::kPlayExtraTypes,
             folders::playExtraArgs(m_folderOid, folders::criteria(m_session->remoting(), folderQuery())),
             jstr(args, "how"), title);
        return true;
    }
    const bool on = jbool(args, "on");
    const uint64_t folder = m_folderOid;
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "FavoriteOrBan",
                    folders::kFavoriteTypes, folders::favoriteArgs(m_session->profileId(), folder, on), [this, life, on, title, folder](const CallResult &r) {
        if (!life)
            return;
        if (!r.success) {
            m_roon.notify(std::format("Roon didn't change the heart ({}).", r.status));
            return;
        }
        // The page may show another folder by now: only that folder's own header changes.
        if (folder == m_folderOid) {
            Json info = asObject(m_roon.folderInfo());
            info["favorite"] = on;
            m_roon.setFolderInfo(info);
        }
        m_roon.notify(on ? std::format("Added {} to favourite folders.", title) : std::format("Removed {} from favourite folders.", title));
    }, 15000);
    return true;
}

// --- ⋯ menus ------------------------------------------------------------------------------
// Roon's add menu for one thing (track, album, artist, playlist, queue item, the queue): a header,
// the quick actions Add to library / Add to playlist / Add to Listen Later, then the entries
// that apply to it (docs/roon-ui-survey.md [N9a] [N9b] [N7], queue strings in ui.broox).

uint64_t LiveSource2::menuTarget(const std::string &kind, uint64_t oid) const
{
    if (oid)
        return oid;
    if (kind == "album")
        return m_albumOid;
    if (kind == "artist")
        return m_artistOid;
    if (kind == "playlist")
        return m_playlistOid;
    if (kind == "work")
        return m_workOid;
    return 0;
}

// The link struct FavoriteOrBan takes (deep-roon favorite: {Id, Broker, Source}).
Bytes LiveSource2::linkFor(const RoonObject &o, const std::string &kind) const
{
    const std::string idField = kind == "album" ? "AlbumId" : kind == "artist" ? "PerformerId" : kind == "work" ? "WorkId" : "TrackId";
    const std::string type = kind == "album"    ? "Sooloos.Broker.Api.AlbumLink"
                             : kind == "artist" ? "Sooloos.Broker.Api.PerformerLink"
                             : kind == "work"   ? "Sooloos.Broker.Api.WorkLink"
                                                : "Sooloos.Broker.Api.TrackLink";
    Fields link{{idField, o.field(idField)}, {"Broker", Value(m_session->serviceOid("Broker"))}};
    if (o.fields.contains("Source"))
        link.push_back({"Source", o.field("Source")});
    return buildStruct(m_session->remoting(), type, link);
}

void LiveSource2::sendCall(uint64_t target, const Call &c, const std::string &ok, const std::string &failed, std::function<void()> after, std::function<void()> otherwise)
{
    if (!c.reply) {
        m_session->callNoReply(target, c.service, c.method, c.types, c.args);
        if (!ok.empty())
            m_roon.notify(ok);
        if (after)
            after();
        return;
    }
    const auto life = m_life.guard();
    m_session->call(target, c.service, c.method, c.types, c.args, [this, life, ok, failed, after, otherwise, c](const CallResult &r) {
        if (!life)
            return;
        playlistSyncResult(c, r);   // TIDAL / Qobuz / KKBOX playlist sync toasts (LiveShell2.cpp)
        if (!r.success) {
            m_roon.notify(loom::base::replaceAll(failed, "%1", r.status));   // failed.arg(r.status)
            if (otherwise)
                otherwise();
            return;
        }
        if (!ok.empty())
            m_roon.notify(ok);
        if (after)
            after();
    }, 15000);
}

// The full Album for an album menu's oid: the open album, an Album object, or (for an AlbumLite
// from a grid/shelf) Library::GetAlbum, held for two minutes while the action runs.
void LiveSource2::resolveAlbum(uint64_t oid, std::function<void(uint64_t)> fn)
{
    const ObjectGraph &g = m_session->graph();
    const RoonObject *o = oid ? g.object(oid) : nullptr;
    const RoonObject *open = m_albumOid ? g.object(m_albumOid) : nullptr;
    if (!oid || oid == m_albumOid || (o && open && o->field("AlbumId") == open->field("AlbumId"))) {
        fn(m_albumOid);
        return;
    }
    if (o && o->typeName.ends_with(".Album")) {
        fn(oid);
        return;
    }
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbum",
                    {"AlbumBase", "ResultCallback<Album>"}, Args().ref(oid).data(),
                    [this, life, fn](const CallResult &r) {
        if (!life)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t album = v.isRef() ? v.refOid() : 0;
        if (!album) {
            m_roon.notify(std::format("Roon couldn't open that album ({}).", r.status));
            return;
        }
        m_session->retain(album);
        fn(album);
        loom::base::Timer::singleShot(120000, [this, life, album] {
            if (life && m_session && album != m_albumOid)
                m_session->release(album);
        }, life, m_loop);
    }, 15000);
}

// Track ids ("media ids") for Add to playlist / New playlist.
std::vector<uint64_t> LiveSource2::trackIdsOf(const std::string &kind, uint64_t oid, const Json &args) const
{
    const ObjectGraph &g = m_session->graph();
    std::vector<uint64_t> ids;
    auto add = [&](const RoonObject *t) {
        if (t && t->field("TrackId").isValid())
            ids.push_back(t->field("TrackId").toULongLong());
    };
    if (kind == "track") {
        add(g.object(oid));
    } else if (kind == "queue") {
        add(queueTrack(g, oid));
    } else if (kind == "album") {
        // The given album (a full Album, see resolveAlbum); the open page only when none is given.
        const RoonObject *al = oid ? g.object(oid) : nullptr;
        if (al && al->typeName.ends_with(".Album")) {
            for (const RoonObject *t : g.resolveItems(g.object(al->ref("Tracks"))))
                add(t);
        } else if (!oid || oid == m_albumOid) {
            for (uint64_t t : albumTrackOids())
                add(g.object(t));
        }
    } else if (kind == "performance") {
        // A work page recording row (its oid is the recording's first Track): every track of that recording, as the
        // page's row lists them (`oids`); the one track when the row isn't on the open work page any more.
        bool found = false;
        for (const Json &row : asArray(jget(m_roon.work(), "rows")))
            if (jstr(row, "oid") == std::to_string(oid) || jstr(row, "performanceOid") == std::to_string(oid)) {
                for (const Json &t : asArray(jget(row, "oids")))
                    add(g.object(loom::base::parseUInt64(t.is_string() ? t.get<std::string>() : std::string()).value_or(0)));
                found = true;
                break;
            }
        if (!found)
            if (const RoonObject *o = g.object(oid); o && o->typeName.find("Performance") == std::string::npos)
                add(o);
    } else if (kind == "queueAll") {
        // Roon's queue picker: previously queued items / upcoming items / everything.
        const RoonObject *q = g.object(m_queueOid);
        const int at = q ? q->field("CurrentItemIndex").toInt() : 0;
        const std::string scope = jstr(args, "scope");
        for (int i = 0; i < int(m_queueItems.size()); ++i)
            if (scope == "all" || (scope == "previous" ? i < at : i > at))
                add(queueTrack(g, m_queueItems.at(i)));
    }
    return ids;
}

// The Track objects of the queue's previous / upcoming / all items (what "Add to tag" and Export take; trackIdsOf has the ids).
std::vector<uint64_t> LiveSource2::queueTrackObjects(const std::string &scope) const
{
    std::vector<uint64_t> out;
    if (!m_session)
        return out;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *q = g.object(m_queueOid);
    const int at = q ? q->field("CurrentItemIndex").toInt() : 0;
    for (int i = 0; i < int(m_queueItems.size()); ++i)
        if (scope == "all" || (scope == "previous" ? i < at : i > at))
            if (const RoonObject *t = queueTrack(g, m_queueItems.at(i)); t && std::find(out.begin(), out.end(), t->oid) == out.end())
                out.push_back(t->oid);
    return out;
}

void LiveSource2::itemMenu(const std::string &kind, uint64_t oid, const Json &hint)
{
    const ObjectGraph &g = m_session->graph();
    const Bytes profile = m_session->profileId();
    Json m = asObject(hint);
    m["kind"] = kind;
    // A page's own menu (album, artist, playlist, work page) asks with no oid: the menu names the object it resolved, the
    // one its entries act on (Edit..., Export..., Share... read it back), never 0.
    const uint64_t target = menuTarget(kind, oid);
    m["oid"] = std::to_string(target);
    const RoonObject *o = g.object(kind == "queue" ? 0 : target);
    auto flags = [&](const RoonObject &x) {
        m["favorite"] = profileFlag(x.field("IsFavorite"), profile);
        m["banned"] = profileFlag(x.field("IsBanned"), profile);
        m["listenLater"] = profileFlag(x.field("IsListenLater"), profile);
        // Hide / Unhide (docs "Library edits"): IsHidden covers user-hidden and auto-flagged duplicates.
        m["hidden"] = x.field("IsHidden").toBool();
    };
    Json goArtists = Json::array();   // Roon's "Go to <name>": the track's performers (track_performers_summary)
    auto trackFacts = [&](const RoonObject &t) {
        bool complete = true;
        const Json credits = creditsOf(g, t, &complete);
        const RoonObject *album = g.object(t.ref("Album"));
        Json artists = Json::array();
        const Json performedBy = asArray(jget(credits, "performedBy"));
        goArtists = performedBy;
        for (const Json &v : performedBy)
            artists.push_back(v);
        const Json composedBy = asArray(jget(credits, "composedBy"));
        for (const Json &v : composedBy)
            if (std::find(artists.begin(), artists.end(), v) == artists.end())
                artists.push_back(v);
        const int source = t.field("Source").toInt();
        const bool inLibrary = (source & 1) || t.field("LibraryTrackId").toULongLong() != 0;
        m["trackOid"] = std::to_string(t.oid);
        m["title"] = t.str("Title");
        m["subtitle"] = plainCredits(album ? album->str("PerformedBy") : t.str("PerformedBy"));
        m["image"] = album ? imageKeyOf(g, *album) : imageKeyOf(g, t);
        m["artists"] = artists;
        m["albumKey"] = album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string();
        m["albumTitle"] = album ? albumTitle(*album) : std::string();
        m["inLibrary"] = inLibrary;
        m["local"] = bool(source & 1);
        m["service"] = serviceOf(source);
        m["hasLyrics"] = t.field("HasLyrics").toBool() || t.field("HasLRC").toBool();
        // Roon's "Go to composition": the recording's Performance -> Work (WorkLite.WorkId).
        const RoonObject *perf = g.object(t.ref("Performance"));
        const RoonObject *w = perf ? g.object(perf->ref("Work")) : nullptr;
        m["workKey"] = w && w->field("WorkId").isValid() ? std::to_string(w->field("WorkId").toLongLong()) : std::string();
        flags(t);
    };
    if (kind == "track" && o) {
        trackFacts(*o);
    } else if (kind == "queue") {
        if (const RoonObject *t = queueTrack(g, oid))
            trackFacts(*t);
        const auto atIt = std::find(m_queueItems.begin(), m_queueItems.end(), oid);
        const int at = atIt != m_queueItems.end() ? int(atIt - m_queueItems.begin()) : -1;
        const RoonObject *q = g.object(m_queueOid);
        const int current = q ? q->field("CurrentItemIndex").toInt() : 0;
        m["current"] = at == current;
        // Roon's row menu (menu_queue_row) "View parts...": the same flag as the queue row's.
        if (const RoonObject *item = g.object(oid)) {
            const QueueParts parts = queueParts(g, *item);
            m["partCount"] = parts.count;
            m["viewParts"] = parts.viewParts;
        }
    } else if (kind == "performance" && o) {
        // A work page recording row: its `oid` (the first Track, Roon's trackperformances) or its `performanceOid`.
        const RoonObject *perf = performanceOf(g, target);
        const RoonObject *t = o->typeName.find("Performance") == std::string::npos ? o : nullptr;
        if (!t && perf)   // a Performance: the recording's first track as the work page row has it
            for (const Json &row : asArray(jget(m_roon.work(), "rows")))
                if (jstr(row, "performanceOid") == std::to_string(perf->oid))
                    t = g.object(loom::base::parseUInt64(jstr(row, "oid")).value_or(0));
        const RoonObject *album = t ? g.object(t->ref("Album")) : nullptr;
        const RoonObject *work = perf ? g.object(perf->ref("Work")) : nullptr;
        m["title"] = work ? work->str("Title") : t ? t->str("Title") : std::string();
        m["subtitle"] = album ? albumTitle(*album) : std::string();
        m["image"] = album ? imageKeyOf(g, *album) : t ? imageKeyOf(g, *t) : std::string();
        m["albumKey"] = album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string();
        m["performanceOid"] = perf ? std::to_string(perf->oid) : std::string();
        if (t)
            m["trackOid"] = std::to_string(t->oid);
    } else if (kind == "album" && o) {
        const int source = o->field("Source").toInt();
        m["title"] = albumTitle(*o);
        m["subtitle"] = albumArtistText(*o);
        m["image"] = imageKeyOf(g, *o);
        m["inLibrary"] = (source & 1) || o->field("LibraryAlbumId").toULongLong() != 0;
        m["local"] = bool(source & 1);
        m["service"] = serviceOf(source);
        m["albumKey"] = std::to_string(o->field("AlbumId").toULongLong());
        flags(*o);
    } else if (kind == "artist" && o) {
        m["title"] = performerName(*o);
        m["artistOid"] = std::to_string(o->oid);
        m["artistName"] = performerName(*o);
        m["round"] = true;
        m["inLibrary"] = true;   // Roon: Add to library is greyed out on artists
        flags(*o);
    } else if (kind == "composer" && o) {   // loomd2: a Composers browser row (a performer, Roon's composer menu)
        m["title"] = performerName(*o);
        m["round"] = true;
        flags(*o);
    } else if (kind == "work" && o) {
        m["title"] = o->str("Title");
        m["subtitle"] = jstr(m_roon.work(), "year");
        m["inLibrary"] = true;
        flags(*o);
    } else if (kind == "playlist" && o) {
        const int type = o->field("Type").toInt();
        const int tracks = o->field("TrackCount").toInt() > 0 ? o->field("TrackCount").toInt() : o->field("ItemCount").toInt();
        m["title"] = loom::base::trimmed(o->str("Name"));
        m["subtitle"] = tracks == 1 ? std::string("1 track") : std::format("{} tracks", tracks);
        m["editable"] = !o->field("IsReadOnly").toBool() && type != 15;
        m["deletable"] = o->field("IsDeletable").toBool();
        m["smart"] = type == 15;
        m["service"] = type == 10 ? std::string("TIDAL") : type == 12 ? std::string("Qobuz") : type == 14 ? std::string("KKBOX") : std::string();
        m["inLibrary"] = true;   // Roon: Add to library greyed out on own playlists
    } else if (kind == "queueAll") {
        const RoonObject *q = g.object(m_queueOid);
        const int at = q ? q->field("CurrentItemIndex").toInt() : 0;
        m["title"] = "Queue";
        m["previous"] = std::max(0, at);
        m["upcoming"] = std::max(0, int(m_queueItems.size()) - at - 1);
        // Roon's queue ⋮ (queue_add_menu): every available track of every queue item (alltracks), the radio's Swim state.
        QueueMenuFacts qf;
        qf.smallscreen = jbool(hint, "smallscreen");
        for (uint64_t itemOid : m_queueItems) {
            const RoonObject *item = g.object(itemOid);
            for (const RoonObject *tt : g.resolveItems(item ? g.object(item->ref("Tracks")) : nullptr)) {
                const RoonObject *t = g.object(tt->ref("Track"));
                if (!t || (t->field("IsAvailable").isValid() && !t->field("IsAvailable").toBool()))
                    continue;
                const Value source = t->field("Source");
                if (source.isValid() && source.toInt() == 1)   // source == 'Local' (exactly MediaSource.Local)
                    qf.anyLibraryTrack = true;
                if (t->field("IsExportSupported").toBool())
                    qf.anyExportSupported = true;
            }
        }
        const Json radio = m_roon.radioInfo();
        qf.supportsExplicitFilter = jbool(radio, "supportsExplicitFilter");
        qf.explicitFilter = jbool(radio, "explicitFilter");
        qf.supportsLibraryOnly = jbool(radio, "supportsLibraryOnly");
        qf.libraryOnly = jbool(radio, "libraryOnly");
        qf.debugId = jstr(radio, "debugId");
        // broker.tidal / qobuz / kkbox is_logged_in: the streaming services the Core has signed in.
        qf.streamingSignedIn = !asArray(m_roon.services()).empty();
        m["menu"] = buildQueueMenu(qf);
    }
    // Rows in an editable playlist get "Remove from playlist" (the PlaylistItem comes with the hint).
    if (const RoonObject *pl = g.object(m_playlistOid); pl && jhas(hint, "playlistItem"))
        m["inEditablePlaylist"] = !pl->field("IsReadOnly").toBool() && pl->field("Type").toInt() != 15;
    if (kind != "queueAll")
        addRoonMenu(m, kind, oid ? oid : target, kind == "queue" ? queueTrack(g, oid) : o, hint, goArtists);
    m_roon.setTrackMenu(m);
    // Every itemMenu gets its answer: the frontend shows its own placeholder at once, and the same menu opened again is equal
    // to the prop's value, which PropStore would not send; the menu then said "Your Roon Server didn't send this menu." (#18)
    m_roon.props().resend("trackMenu");
}

// Roon's own inputs for the item menu and the menu itself (docs "Item menus (Roon's entries and order)"): loomd2 only.
// `x` is the object the menu is about (a queue row's track); `oid` the id the entries' calls take.
void LiveSource2::addRoonMenu(Json &m, const std::string &kind, uint64_t oid, const RoonObject *x, const Json &hint,
                              const Json &goArtists)
{
    const ObjectGraph &g = m_session->graph();
    MenuFacts f;
    f.kind = kind;
    f.oid = std::to_string(oid);
    f.trackOid = jstr(m, "trackOid");
    f.context = jstr(hint, "context");
    f.dismissList = recommendationListKey(jstr(hint, "dismissList"));
    f.smallscreen = jbool(hint, "smallscreen");
    f.plainRows = jbool(hint, "plainRows");
    f.tagOid = jstr(hint, "tagOid");
    f.showComposerLink = jbool(hint, "showComposerLink");
    f.showPerformerLink = jbool(hint, "showPerformerLink");
    f.favorite = jbool(m, "favorite");
    f.banned = jbool(m, "banned");
    f.listenLater = jbool(m, "listenLater");
    f.hasLyrics = jbool(m, "hasLyrics");
    f.albumKey = jstr(m, "albumKey");
    if (kind == "performance" && f.albumKey.empty())
        f.albumKey = jstr(hint, "albumKey");
    f.workKey = jstr(m, "workKey");
    f.playlistRowEditable = jbool(m, "inEditablePlaylist");
    f.hasCredits = f.context == "albumTrack" && !asArray(jget(m, "artists")).empty();
    if (x) {
        // MediaSource: Local 1, Tidal 128, Qobuz 256, KKBox 2048, Nugs 4096. Roon's source == 'Local' is exactly Local.
        const Value source = x->field("Source");
        f.libraryObject = source.isValid() && source.toInt() == 1;
        const int content = x->field("ContentSource").toInt();
        f.localFiles = content & 1;
        f.contentService = content & 128 ? "tidal" : content & 256 ? "qobuz" : content & 2048 ? "kkbox" : content & 4096 ? "nugs" : "";
        f.libraryCopy = !f.libraryObject && (x->field("LibraryTrackId").toULongLong() != 0 || x->field("LibraryAlbumId").toULongLong() != 0);
        f.isShow = x->field("IsShow").toBool();
        const RoonObject *library = g.object(m_session->serviceOid("Library"));
        f.playCountSupported = library && library->field("SupportsSetProfilePlayCount").toBool();
        f.plays = playCountFor(x->field("PlayInfo").toByteArray(), m_session->profileId());
        f.identified = x->field("IsIdentified").toBool();
        f.exportSupported = x->field(kind == "composer" ? "IsComposerExportSupported" : "IsExportSupported").toBool();
        // A recording: Roon reads trackperformances[i].performance.is_export_supported.
        if (kind == "performance") {
            const RoonObject *perf = performanceOf(g, x->oid);
            f.exportSupported = perf && perf->field("IsExportSupported").toBool();
        }
        if (kind == "artist" || kind == "composer") {
            const Value rid = x->field("RoonPerformerId");
            if (rid.isValid() && rid.toULongLong() != 0)
                f.roonPerformerId = std::to_string(rid.toULongLong());
            // Go to composer / Go to performer (ItemMenu2.cpp #9 / #10).
            f.composerInteresting = x->field("IsComposerInteresting").toBool();
            f.performerInteresting = x->field("IsPerformerInteresting").toBool() || x->field("IsProductionInteresting").toBool();
            if (x->field("PerformerId").isValid())
                f.performerKey = std::to_string(x->field("PerformerId").toULongLong());
        }
        if (kind == "playlist") {
            static const std::map<int, std::string> types = {{1, "ITunes"}, {5, "Sooloos"}, {6, "SooloosReadOnly"}, {8, "IPod"},
                                                             {10, "Tidal"}, {11, "File"}, {12, "Qobuz"}, {13, "RoonEditorial"},
                                                             {14, "KKBox"}, {15, "Smart"}};
            const auto it = types.find(x->field("Type").toInt());
            f.playlistType = it == types.end() ? std::string() : it->second;
            f.readOnly = x->field("IsReadOnly").toBool();
            f.deletable = x->field("IsDeletable").toBool();
        }
        if (kind == "station") {
            f.stationInLibrary = x->field("IsInLibrary").toBool();
            f.stationEditable = x->field("IsEditable").toBool();
        }
        // Go to <name>: the track's performers, the album's main performers, the work's composers.
        auto people = [&](const char *listField) {
            for (const RoonObject *p : g.resolveItems(g.object(x->ref(listField))))
                if (p && !p->field("IsNameOnly").toBool() && !performerName(*p).empty())
                    f.artists.push_back({std::to_string(p->oid), performerName(*p),
                                         p->field("PerformerId").isValid() ? std::to_string(p->field("PerformerId").toULongLong())
                                                                           : std::string()});
        };
        if (kind == "album")
            people("MainPerformers");
        else if (kind == "work")
            people("Composers");
    }
    if (kind == "track" || kind == "queue")
        for (const Json &a : asArray(goArtists))
            f.artists.push_back({jstr(a, "oid"), jstr(a, "name"), jstr(a, "key")});
    if (const Json credited = asArray(jget(hint, "credited")); !credited.empty()) {
        f.artists.clear();
        for (const Json &a : credited)
            f.artists.push_back({jstr(a, "oid"), jstr(a, "name"),
                                 !jstr(a, "key").empty() ? jstr(a, "key") : performerKeyOf(loom::base::parseUInt64(jstr(a, "oid")).value_or(0))});
        f.artistsFromOpener = true;
    }
    if (kind == "artist" && oid == m_artistOid && m_artistOid) {
        const Json extras = m_roon.artistExtras();
        const Json &ess = jget(extras, "essentials");
        f.essentialsAvailable = jbool(ess, "supported");
        f.essentialsPopulated = !asArray(jget(ess, "items")).empty();
        f.essentialsHidden = jbool(m_roon.artist(), "essentialsHidden") || jbool(extras, "essentialsHidden");
    }
    // The Core's switches (true on her Core when a service object hasn't sent them).
    auto svcFlag = [&](const char *service, const char *field) {
        const RoonObject *s = g.object(m_session->serviceOid(service));
        const Value v = s ? s->field(field) : Value();
        return !v.isValid() || v.toBool();
    };
    f.supportsGlobalBans = svcFlag("Library", "SupportsGlobalBans");
    f.folderBrowserSupported = svcFlag("Library", "IsFolderBrowserSupported");
    f.playlistParameters = svcFlag("Playlists", "SupportsPlaylistParameters");
    f.hasStreamingService = !asArray(m_roon.services()).empty();

    m["libraryObject"] = f.libraryObject;
    m["localFiles"] = f.localFiles;
    m["contentService"] = f.contentService;
    m["identified"] = f.identified;
    m["exportSupported"] = f.exportSupported;
    m["libraryCopy"] = f.libraryCopy;
    m["roonPerformerId"] = f.roonPerformerId;
    if (kind == "playlist") {
        m["readOnly"] = f.readOnly;
        m["playlistType"] = f.playlistType;
    }
    Json menu = buildItemMenu(f);
    // Kinds the older map has no title for (composer, tag, genre, station, mix, recording): the object's own name.
    menu["header"]["title"] = jhas(m, "title") || !x ? jstr(m, "title") : loom::base::trimmed(x->str(x->fields.contains("Name") ? "Name" : "Title"));
    menu["header"]["subtitle"] = jstr(m, "subtitle");
    menu["header"]["image"] = jstr(m, "image");
    menu["header"]["round"] = jbool(m, "round");
    menu["play"] = itemPlayButtons(kind, x, hint);
    m["menu"] = menu;
}

void LiveSource2::itemAction(const std::string &kind, uint64_t oid, const std::string &action, const Json &args)
{
    const ObjectGraph &g = m_session->graph();
    const Bytes profile = m_session->profileId();
    const uint64_t library = m_session->serviceOid("Library");
    const uint64_t playlists = m_session->serviceOid("Playlists");
    // A queue item acts on its track for everything that isn't about the queue itself.
    std::string k = kind;
    uint64_t target = menuTarget(kind, oid);
    if (kind == "queuePart") {
        // A part in Roon's "View parts..." dialog (a TransportTrack): its row menu's "Play this now" / "Play from here" are
        // Queue.Play(TransportTrack) / Queue.PlayFromHere(TransportTrack) (brooexposure_BROKERQueue.method_play_now / skip_to).
        if (!m_queueOid || !oid || (action != "playNow" && action != "playFromHere"))
            return;
        m_session->callNoReply(m_queueOid, "Queue", action == "playNow" ? "Play" : "PlayFromHere", {"TransportTrack"},
                               Args().ref(oid).data());
        return;
    }
    if (kind == "queue") {
        if (action == "playNow") {
            const Call c = calls::queuePlay(oid);
            m_session->callNoReply(m_queueOid, c.service, c.method, c.types, c.args);
            return;
        }
        if (action == "playFromHere") {
            handleCommand("queueFrom", Json::object({{"id", std::to_string(oid)}}));
            return;
        }
        if (action == "remove") {
            handleCommand("removeQueueItem", Json::object({{"id", std::to_string(oid)}}));
            return;
        }
        const RoonObject *t = queueTrack(g, oid);
        if (!t) {
            m_roon.notify("That queue item isn't loaded any more.");
            return;
        }
        k = "track";
        target = t->oid;
    }
    // An album menu opened on a grid/shelf album acts on that album, never the open page: get its
    // full Album first (tracks, link) and run the action on it.
    if (k == "album" && oid && target != m_albumOid) {
        const RoonObject *ao = g.object(target);
        if (!ao || !ao->typeName.ends_with(".Album")) {
            const RoonObject *open = m_albumOid ? g.object(m_albumOid) : nullptr;
            if (!(ao && open && ao->field("AlbumId") == open->field("AlbumId"))) {
                const auto life = m_life.guard();
                resolveAlbum(target, [this, life, action, args](uint64_t album) {
                    if (life && album)
                        itemAction("album", album, action, args);
                });
                return;
            }
            target = m_albumOid;
        }
    }
    const RoonObject *o = g.object(target);
    if (!o && k != "queueAll") {
        m_roon.notify("That isn't loaded any more; open it again.");
        return;
    }
    const std::string title = !o ? std::string("the queue")
                              : k == "album" ? albumTitle(*o)
                              : k == "artist" ? performerName(*o)
                              : k == "playlist" ? loom::base::trimmed(o->str("Name")) : o->str("Title");
    const std::string base = k == "album" ? "AlbumBase" : k == "artist" ? "PerformerBase" : k == "work" ? "WorkBase" : "TrackBase";

    if (k == "track" && (action == "menu" || action == "now" || action == "next" || action == "queue" || action == "radio"
                         || action == "lyrics" || action == "credits" || action == "favorite" || action == "unfavorite"
                         || action == "listenLater")) {
        trackAction(target, action);
        return;
    }
    if (k == "album" && (action == "favorite" || action == "unfavorite" || action == "listenLater")) {
        if (target == m_albumOid) {   // the open album page: keeps its own heart state in sync
            handleCommand("albumAction", Json::object({{"action", action}}));
            return;
        }
        if (action == "listenLater") {
            sendCall(library, calls::setListenLater(profile, base, target, 1), std::format("Added {} to Listen Later.", title),
                     "Roon didn't add it to Listen Later (%1).");
            return;
        }
        const bool on = action == "favorite";
        sendCall(library, calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Favorite : FavBan::None),
                 on ? std::format("Added {} to favourites.", title) : std::format("Removed {} from favourites.", title),
                 "Roon didn't change the heart (%1).");
        return;
    }
    if (action == "addLibrary" && (k == "track" || k == "album")) {
        sendCall(library, calls::addToLibrary(profileObjectOid(), base, target), std::format("Adding {} to your library.", title), std::string());
        return;
    }
    if (action == "listenLater" && k == "artist") {
        sendCall(library, calls::setListenLater(profile, base, target, 1), std::format("Added {} to Listen Later.", title),
                 "Roon didn't add it to Listen Later (%1).");
        return;
    }
    if ((action == "favorite" || action == "unfavorite") && (k == "artist" || k == "work")) {
        const bool on = action == "favorite";
        const Call c = calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Favorite : FavBan::None);
        const auto life = m_life.guard();
        m_session->call(library, c.service, c.method, c.types, c.args, [this, life, k, on, title](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon didn't change the heart ({}).", r.status));
                return;
            }
            if (k == "artist") {
                m_roon.props().merge("artist", Json{{"favorite", on}});
            } else if (k == "work") {
                m_roon.props().merge("work", Json{{"favorite", on}});
            }
            m_roon.notify(on ? std::format("Added {} to favourites.", title) : std::format("Removed {} from favourites.", title));
        }, 15000);
        return;
    }
    if ((action == "ban" || action == "unban") && (k == "track" || k == "album" || k == "artist" || k == "work")) {
        const bool on = action == "ban";
        sendCall(library, calls::favoriteOrBan(profile, base, {linkFor(*o, k)}, on ? FavBan::Ban : FavBan::None),
                 on ? std::format("Banned {}.", title) : std::format("Unbanned {}.", title), "Roon didn't change the ban (%1).");
        return;
    }
    if (action == "playlist") {
        // Add to an existing playlist (Roon's playlist picker).
        const uint64_t pl = loom::base::parseUInt64(jstr(args, "playlist")).value_or(0);
        const RoonObject *plo = g.object(pl);
        const std::string plName = plo ? loom::base::trimmed(plo->str("Name")) : std::string("the playlist");
        const std::string ok = std::format("Added {} to {}.", title, plName);
        const std::string failed = "Roon didn't add it to the playlist (%1).";
        // dialog_playlist_duplicate_warning's "Skip duplicates" / "Add only new tracks": the add with exclude_duplicates
        // (InsertMediaUnified, when the Core has SupportsPlaylistInsertionParameters).
        const RoonObject *svcObj = g.object(playlists);
        if (jbool(args, "excludeDuplicates") && svcObj && svcObj->field("SupportsPlaylistInsertionParameters").toBool()) {
            const RoonObject *t = g.object(target);
            std::string kindArg = "media";
            std::vector<uint64_t> items;
            if (k == "album" && t)
                items.push_back(t->field("AlbumId").toULongLong());
            else if (k == "artist")
                kindArg = "performers", items.push_back(target);
            else if (k == "composer")
                kindArg = "composers", items.push_back(target);
            else if (k == "performance")
                kindArg = "performances", items.push_back(target);
            else if (k == "playlist")
                kindArg = "playlists", items.push_back(target);
            else
                items = trackIdsOf(k, target, args);
            if (items.empty()) {
                m_roon.notify("Nothing to add.");
                return;
            }
            sendCall(playlists, calls::playlistInsertUnified(m_session->remoting(), pl, profileObjectOid(), true, kindArg, items), ok, failed);
            return;
        }
        if (k == "album") {
            sendCall(playlists, calls::playlistAddAlbums(pl, {target}), ok, failed);
        } else if (k == "artist") {
            sendCall(playlists, calls::playlistAddPerformers(pl, {target}), ok, failed);
        } else if (k == "playlist") {
            sendCall(playlists, calls::playlistAddPlaylists(profileObjectOid(), pl, {target}), ok, failed);
        } else {
            const std::vector<uint64_t> ids = trackIdsOf(k, target, args);
            if (ids.empty()) {
                m_roon.notify("Nothing to add.");
                return;
            }
            sendCall(playlists, calls::playlistAddMedia(pl, ids), ids.size() == 1 ? ok : std::format("Added {} tracks to {}.", ids.size(), plName),
                     failed);
        }
        return;
    }
    if (action == "newPlaylist") {
        const std::string name = loom::base::trimmed(jstr(args, "name"));
        std::vector<uint64_t> ids = trackIdsOf(k, target, args);
        // "Skip duplicates" on a new playlist (dialog_playlist_duplicate_warning, is_new_playlist): the duplicates are the
        // selection's own repeats, so each track goes in once, at its first place.
        if (jbool(args, "excludeDuplicates")) {
            std::set<uint64_t> seen;
            std::erase_if(ids, [&](uint64_t id) { return !seen.insert(id).second; });
        }
        if (name.empty() || ids.empty())
            return;
        // `folder` (a playlistFolders id): the picker's "New playlist" in the open folder: CreatePlaylistFromParameters
        // {Profile, Name, PlaylistFolderId}, then add_media (Roon's Playlists.CreatePlaylist + the add).
        if (const std::string folderHex = jstr(args, "folder"); !folderHex.empty()) {
            const PlaylistCall c = createPlaylistCall(m_session->remoting(), profileObjectOid(), name, loom::base::fromHex(folderHex));
            const auto life = m_life.guard();
            m_session->call(playlists, "Playlists", c.method, c.paramTypes, c.args, [this, life, name, ids, playlists](const CallResult &r) {
                if (!life)
                    return;
                const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
                if (!v.isRef() || !v.refOid()) {
                    m_roon.notify(r.status == "Duplicate" ? std::string("Playlist already exists")
                                                          : std::format("Roon didn't make the playlist ({}).", r.status));
                    return;
                }
                sendCall(playlists, calls::playlistAddMedia(v.refOid(), ids), std::format("Made the playlist {}.", name),
                         "Roon didn't add them to the playlist (%1).");
            }, 15000);
            return;
        }
        sendCall(playlists, calls::playlistCreate(profileObjectOid(), name, ids), std::format("Made the playlist {}.", name),
                 "Roon didn't make the playlist (%1).");
        return;
    }
    if (action == "removeFromPlaylist") {
        const uint64_t item = loom::base::parseUInt64(jstr(args, "item")).value_or(0);
        if (!m_playlistOid || !item)
            return;
        const uint64_t pl = m_playlistOid;
        const auto life = m_life.guard();
        sendCall(playlists, calls::playlistRemoveItems(pl, {item}), std::format("Removed {} from the playlist.", title), std::string(), [this, life, pl] {
            if (life)
                loom::base::Timer::singleShot(400, [this, life, pl] {
                    if (life)
                        handleCommand("openPlaylist", Json::object({{"oid", std::to_string(pl)}}));   // read back
                }, life, m_loop);
        });
        return;
    }
    if (k == "playlist") {
        const std::string name = loom::base::trimmed(jstr(args, "name"));
        if (action == "rename" && !name.empty()) {
            const auto life = m_life.guard();
            sendCall(playlists, calls::playlistRename(target, name), std::format("Renamed to {}.", name), "Roon didn't rename it (%1).",
                     [this, life, target, name] {
                if (life && m_playlistOid == target) {
                    Json info = asObject(m_roon.playlistInfo());
                    info["title"] = name;
                    m_roon.setPlaylistInfo(info);
                }
            });
        } else if (action == "copy" && !name.empty()) {
            sendCall(playlists, calls::playlistCopy(profileObjectOid(), name, target), std::format("Copied to {}.", name), "Roon didn't copy it (%1).");
        } else if (action == "delete") {
            sendCall(playlists, calls::playlistDelete(target), std::format("Deleted {}.", title), "Roon didn't delete it (%1).");
        }
        return;
    }
    if (action == "fileInfo" && k == "track") {
        showFileInfo(target);
        return;
    }
}

// "View file info…" / "View TIDAL info…": Library::GetExtendedTrackInfo (a read) into the side sheet.
void LiveSource2::showFileInfo(uint64_t track)
{
    const Call c = calls::extendedTrackInfo({track});
    const auto life = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, life, track](const CallResult &r) {
        if (!life)
            return;
        if (!r.success) {
            m_roon.notify(std::format("Roon has no file info for that track ({}).", r.status));
            return;
        }
        // IList<ExtendedTrackInfo> comes inline: int(bodyLen) + flexInt(n) + refs (as Queue::GetItems).
        BinaryReader rd(r.payload);
        rd.integer();
        const uint32_t n = rd.flexInt();
        const uint64_t info = n && rd.ok() ? rd.flexLong() : 0;
        if (!info) {
            m_roon.notify("Roon has no file info for that track.");
            return;
        }
        auto fill = [this, life, info, track] {
            if (!life)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *x = g.object(info);
            const RoonObject *t = g.object(track);
            if (!x || !t)
                return false;
            Json rows = Json::array();
            auto row = [&rows](const std::string &label, const std::string &value) {
                if (!value.empty()) {
                    Json r = Json::object();
                    r["label"] = label;
                    r["value"] = value;
                    rows.push_back(r);
                }
            };
            row("File path", x->field("PathInfo").get("UserVisiblePath").toString());
            row("Format", t->str("Format"));
            if (const int sr = x->field("SampleRate").toInt())
                row("Sample rate", std::format("{} kHz", loom::base::cLocaleDoubleG(sr / 1000.0, 4)));
            if (const int bits = x->field("BitsPerSample").toInt())
                row("Bits per sample", std::to_string(bits));
            if (const int ch = x->field("Channels").toInt())
                row("Channels", std::to_string(ch));
            if (const int kbps = x->field("Bitrate").toInt())
                row("Bitrate", std::format("{} kbps", kbps));
            if (const int64_t size = t->field("FileSize").toLongLong())
                row("Size", loom::base::localeFormattedDataSize(size, 1));
            const Value &vn = x->field("VolumeNormalizationData");
            if (vn.contains("TrackGainDb"))
                row("Track gain", fixed1(vn.get("TrackGainDb").toDouble()) + " dB");
            if (vn.contains("AlbumGainDb"))
                row("Album gain", fixed1(vn.get("AlbumGainDb").toDouble()) + " dB");
            if (x->field("LoudnessRange").isValid())
                row("Dynamic range (R128)", fixed1(x->field("LoudnessRange").toDouble()));
            if (const int64_t imported = x->field("ImportDate").toLongLong())
                row("Imported", loom::base::localeDateFormat(fromTicks(imported).date, "d MMMM yyyy"));
            const std::string service = serviceOf(t->field("Source").toInt());
            Json sheet = Json::object();
            sheet["kind"] = "info";
            sheet["heading"] = service.empty() ? std::string("File info") : service + " info";
            sheet["title"] = t->str("Title");
            sheet["rows"] = rows;
            sheet["url"] = x->str("ViewOnServiceUrl");
            sheet["service"] = service;
            sheet["file"] = extendedFileInfo(*x, t);   // dialog_extended_track_info's facts (LiveDetail2.cpp)
            m_roon.setTrackSheet(sheet);
            return true;
        };
        if (!fill()) {
            auto conn = std::make_shared<ScopedConnection>();
            *conn = m_session->graph().flushed.scoped([fill, conn] {
                if (fill())
                    conn->disconnect();
            });
        }
    }, 15000);
}

// Drag-to-reorder: Roon's QueueMovePlanner (DropBeforeIndex + ToDrop), then Queue::MoveItems.
void LiveSource2::moveQueueItem(uint64_t item, uint64_t onItem)
{
    const auto fromIt = std::find(m_queueItems.begin(), m_queueItems.end(), item);
    const auto toIt = std::find(m_queueItems.begin(), m_queueItems.end(), onItem);
    const int from = fromIt != m_queueItems.end() ? int(fromIt - m_queueItems.begin()) : -1;
    const int to = toIt != m_queueItems.end() ? int(toIt - m_queueItems.begin()) : -1;
    const RoonObject *q = m_session->graph().object(m_queueOid);
    if (!q || from < 0 || to < 0 || from == to)
        return;
    const int current = q->field("CurrentItemIndex").toInt();
    const int dropBefore = to > from ? to + 1 : to;
    const auto plan = planQueueDrop(int(m_queueItems.size()), current, from, dropBefore);
    if (!plan)
        return;
    const uint64_t anchor = plan->anchorIndex >= 0 ? m_queueItems.at(plan->anchorIndex) : 0;
    // Show the move at once; the Queue change that follows (or a failure) reloads the real order.
    std::vector<uint64_t> order = m_queueItems;
    {   // QList::move(from, to)
        const uint64_t moved = order[from];
        order.erase(order.begin() + from);
        order.insert(order.begin() + to, moved);
    }
    m_queueItems = order;
    fillQueue();
    // On success the Core pushes the Queue change, which reloads it; on failure put its order back.
    const Call c = calls::queueMove({item}, plan->where, anchor);
    const auto life = m_life.guard();
    m_session->call(m_queueOid, c.service, c.method, c.types, c.args, [this, life](const CallResult &r) {
        if (!life || r.success)
            return;
        m_roon.notify(std::format("Roon didn't move it ({}).", r.status));
        loadQueue();
    }, 15000);
}

} // namespace loom::daemon2
