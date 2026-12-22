#include "Folders.h"

#include "Rows.h"

#include "arc/Cloud.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <array>
#include <format>
#include <vector>

namespace arc::loomapi {

using namespace loom::base;

namespace {
const std::vector<std::string> kRoles = {"key", "oid", "kind", "title", "subtitle", "detail", "image", "trailing", "albumKey", "trackKey", "location", "path",
                                         "number", "name", "length", "albumArtist", "artist", "composer", "album", "format", "date", "added", "modified",
                                         "size", "plays", "lastPlayed", "listenLater", "service"};

// Decimal units with one decimal: "110.6 MB".
std::string sizeText(int64_t bytes)
{
    if (bytes <= 0)
        return {};
    if (bytes < 1000)
        return std::format("{} bytes", bytes);
    static const std::array units = {"KB", "MB", "GB", "TB"};
    double v = double(bytes) / 1000;
    size_t u = 0;
    for (; v >= 1000 && u + 1 < units.size(); ++u)
        v /= 1000;
    return std::format("{:.1f} {}", v, units[u]);
}

std::string counted(int n, const char *one, const char *many) { return std::format("{} {}", n, n == 1 ? one : many); }

std::string dateText(const Json &iso)
{
    const int64_t at = jstr(iso).empty() ? 0 : parseIsoTime(jstr(iso));
    return at > 0 ? localeDateShort(DateTime::fromMSecsSinceEpoch(at * 1000).date) : std::string();
}

std::vector<std::string> partsOf(const std::string &path)
{
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    return split(p, '/', true);
}

Json itemRow(const Json &f)
{
    const Json &at = jget(f, "contentLocation"), &item = jget(f, "item");
    const std::string location = jstr(at, "locationId"), path = jstr(at, "relativePath"), key = location + "/" + path, type = jstr(f, "type"), size = sizeText(jint64(f, "fileSizeBytes"));
    Json row = {{"key", key}, {"oid", key}, {"kind", type == "folder" ? "folder" : type == "skippedFile" ? "skipped" : "file"}, {"title", jstr(f, "pathName")}, {"name", jstr(f, "pathName")},
                {"size", size}, {"trailing", size}, {"added", dateText(jget(f, "addedTime"))}, {"modified", dateText(jget(f, "modificationTime"))}, {"location", location}, {"path", path}};
    if (type == "folder") {
        row["subtitle"] = counted(jint(f, "trackCount"), "track", "tracks");
        row["image"] = imageKey(jget(item, "imageUri"));
        row["favorite"] = jbool(item, "isFavorite");
        row["banned"] = jbool(item, "isBanned");
    } else if (type == "skippedFile") {
        static const std::map<std::string, std::string> reasons = {
            {"io_failure", "I/O failure"}, {"corrupt_file", "File is corrupt"}, {"file_not_found", "File not found"}, {"external_decoder_failed", "External decoder failed"},
            {"unexpected_error", "Unexpected error"}, {"audio_stream_format_not_supported", "Audio stream format not supported"}, {"failed_to_extract_tags", "Tag extraction failed"},
            {"unable_to_load_playlist", "Unreadable playlist file"}, {"unable_to_load_image", "Unreadable image file"}, {"file_type_not_supported", "File type not supported"}};
        const std::string reason = jstr(item, "reason");
        const auto known = reasons.find(reason);
        row["subtitle"] = reason.empty() ? "Not imported" : "Not imported: " + reason;
        row["reason"] = reason;
        row["reasonText"] = known == reasons.end() ? reason : known->second;
    } else {
        row["subtitle"] = "";
        row["auxType"] = jstr(item, "type");
    }
    return row;
}
} // namespace

Folders::Folders(LoomApi &api, Lists &lists, Markers &markers)
    : m_api(api), m_markers(markers),
      m_items(kRoles, [this](const std::vector<std::string> &, std::function<void(bool, const Json &)> done) { done(true, m_rows); }, [](const std::string &, const Json &row) { return row; })
{
    api.state().models.setModel("library:folderItems", &m_items);
    lists.add("folders", [this](const Json &) {
        if (m_api.controller().listModel("folderRoots")->count() == 0)
            m_api.controller().setFoldersStatus("loading");
        m_api.native("openPage", {{"page", "folderbrowser"}}, [](bool, const Json &) {});
    });
    api.on("openFolder", [this](const Json &a, Reply reply) { open(jstr(a, "location"), jstr(a, "path"), jstr(a, "filter"), std::move(reply)); });
    api.on("folderView", [this](const Json &, Reply reply) {
        render();
        reply(true, Json::object());
    });
    api.on("favoriteFolder", [this](const Json &a, Reply reply) { heart(jbool(a, "on"), false, std::move(reply)); });
    api.on("folderHeart", [this](const Json &a, Reply reply) { heart(jstr(a, "state") == "favorite", jstr(a, "state") == "ban", std::move(reply)); });
    api.on("goToFolder", [this](const Json &a, Reply reply) { goTo(a, std::move(reply)); });
    api.follow({"page:folderbrowser"}, [this] { renderTop(); });
    api.follow({"page:folderdetails"}, [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
}

// ---- the roots and the favourites ----------------------------------------------------------------------------------

void Folders::renderTop()
{
    const Json &page = m_api.arc("page:folderbrowser");
    if (!page.is_object() || jbool(page, "cancelled"))
        return;
    const Json &frags = jget(page, "fragments"), &tops = jget(jget(frags, "page.folderbrowser.root_folders"), "folders");
    // "<Core> › <path of the storage...> › <folder...>" under each.
    std::map<std::string, std::vector<std::string>> paths;
    const std::string core = m_api.controller().coreName();
    const auto pathText = [&paths, &core](const std::string &location, const std::string &path) {
        std::vector<std::string> parts = {core};
        for (const std::string &p : paths[location])
            if (const std::string name = trimmed(p); !name.empty())
                parts.push_back(name);
        for (const std::string &p : partsOf(path))
            parts.push_back(p);
        std::erase(parts, std::string());
        return join(parts, " › ");
    };
    Json roots = Json::array(), favorites = Json::array();
    for (const Json &f : tops) {
        const std::string location = jstr(f, "locationId"), path = jstr(f, "relativePath"), key = location + "/" + path;
        paths[location] = jstringList(jget(f, "pathComponents"));
        roots.push_back({{"key", key}, {"oid", key}, {"kind", "folder"}, {"title", jstr(f, "name")}, {"name", jstr(f, "name")}, {"subtitle", pathText(location, path)}, {"trailing", ""},
                         {"image", ""}, {"location", location}, {"path", path}});
    }
    for (const Json &f : jget(jget(frags, "page.folderbrowser.favorites"), "folders")) {
        Json row = itemRow(f);
        row["trailing"] = row["subtitle"];
        row["subtitle"] = pathText(jstr(row, "location"), jstr(row, "path"));
        favorites.push_back(std::move(row));
    }
    const bool failed = !jbool(page, "loading") && !jbool(page, "complete");
    if (tops.is_array()) {
        m_api.controller().listModel("folderRoots")->setRows(roots);
        m_api.controller().listModel("folderFavorites")->setRows(favorites);
        render();   // the first crumb is the storage's name
    }
    if (failed)
        m_api.controller().setFoldersStatus(std::format("Roon couldn't list your folders ({}).", textOr(page, "error", "NetworkError")));
    else if (tops.is_array())
        m_api.controller().setFoldersStatus("ready");
}

// ---- one folder ------------------------------------------------------------------------------------------------------

void Folders::open(const std::string &location, const std::string &path, const std::string &filter, Reply reply)
{
    const bool same = location == m_location && path == m_path;
    m_location = location;
    m_path = path;
    m_filter = filter;
    if (!same) {
        m_rows = Json::object();
        m_items.forgetRows();
        m_items.setIds({});
        m_items.setLoading(true);
        Json loading = header();
        loading["loading"] = true;
        m_api.controller().setFolderInfo(loading);
    }
    Json args = {{"page", "folderdetails"}, {"contentLocation", {{"locationId", location}, {"relativePath", path}}}};
    if (!trimmed(filter).empty())
        args["textFilter"] = trimmed(filter);
    m_api.native("openPage", args, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
}

Json Folders::header() const
{
    std::string root;
    for (const Json &r : m_api.controller().listModel("folderRoots")->rows())
        if (jstr(r, "location") == m_location)
            root = jstr(r, "title");
    Json crumbs = Json::array({{{"name", root}, {"path", ""}}});
    std::string path, title = root;
    for (const std::string &part : partsOf(m_path)) {
        path += (path.empty() ? "" : "/") + part;
        title = part;
        crumbs.push_back({{"name", part}, {"path", path}});
    }
    return {{"location", m_location}, {"path", m_path}, {"title", title}, {"crumbs", crumbs}, {"filter", m_filter}};
}

std::pair<std::string, bool> Folders::order() const
{
    // By FolderItemOrdering, the numbers of loomd's `folderView`: "" for the track number, artist and composer columns.
    static const std::array<const char *, 14> keys = {"", "name", "length", "album_artist", "", "", "album", "format", "release_date", "date_added", "date_modified", "size", "most_played", "last_played"};
    const Json view = m_api.controller().folderView();
    const int column = std::clamp(jint(view, "sort"), 0, 13), way = jint(view, "direction");
    // The column's own way is newest or most first for the dates and the plays, up for the rest.
    return {keys[size_t(column)], way == 2 || (way == 0 && (column == 9 || column == 10 || column >= 12))};
}

Json Folders::query() const
{
    if (m_location.empty())
        return Json::object();
    const auto [key, down] = order();
    return {{"contentLocation", {{"locationId", m_location}, {"relativePath", m_path}}}, {"sortBy", key.empty() ? "name" : key}, {"order", down ? "desc" : "asc"}};
}

void Folders::render()
{
    const Json &page = m_api.arc("page:folderdetails"), &request = jget(page, "request"), &at = jget(request, "contentLocation");
    if (m_location.empty() || jstr(at, "locationId") != m_location || jstr(at, "relativePath") != m_path || jstr(request, "textFilter") != trimmed(m_filter) || jbool(page, "cancelled"))
        return;
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &folder = jget(jget(frags, "page.folderdetails.info"), "currentFolder");
    const bool loading = jbool(page, "loading");
    Json info = header();
    if (!folder.is_object()) {
        if (loading)
            info["loading"] = true;
        else
            info["error"] = jbool(page, "notFound") ? "This folder is no longer available." : std::format("Roon couldn't open this folder ({}).", textOr(page, "error", "NetworkError"));
        return m_api.controller().setFolderInfo(info);
    }
    if (m_path.empty() && jstr(info, "title").empty()) {   // opened without the roots: a root's own name is the storage's
        info["title"] = jget(folder, "pathName");
        info["crumbs"][0]["name"] = jget(folder, "pathName");
    }
    const Json &own = jget(folder, "item");
    const std::string size = sizeText(jint64(folder, "fileSizeBytes"));
    info["subtitle"] = counted(jint(folder, "trackCount"), "track", "tracks") + (size.empty() ? "" : " · " + size);
    info["image"] = imageKey(jget(own, "imageUri"));
    info["favorite"] = jbool(own, "isFavorite");
    info["banned"] = jbool(own, "isBanned");

    if (loading) {   // the tracks and their order come last
        info["loading"] = true;
        return m_api.controller().setFolderInfo(info);
    }
    const auto [key, down] = order();
    const Json view = m_api.controller().folderView();
    const int column = jint(view, "sort");
    std::vector<std::string> ids;
    Json rows = Json::object();
    const auto keep = [&ids, &rows](Json row) {
        const std::string id = jstr(row, "key");
        if (!rows.contains(id))
            ids.push_back(id);
        rows[id] = std::move(row);
    };

    // Folders first, then tracks, then the other files. The Core sends the folders by name; size and dates are theirs too.
    std::vector<Json> folders;
    for (const Json &f : jget(jget(frags, "page.folderdetails.folders"), "folders"))
        folders.push_back(f);
    const char *field = column == 9 ? "addedTime" : column == 10 ? "modificationTime" : column == 11 ? "fileSizeBytes" : nullptr;
    if (field)
        std::stable_sort(folders.begin(), folders.end(), [field](const Json &a, const Json &b) {
            const Json &x = jget(a, field), &y = jget(b, field);
            return x.is_string() ? jstr(x) < jstr(y) : jint64(x) < jint64(y);
        });
    if (down && (field || column == 1))
        std::reverse(folders.begin(), folders.end());
    for (const Json &f : folders)
        keep(itemRow(f));

    const Json &sorted = jget(frags, "page.folderdetails.tracks.sorted." + (key.empty() ? "name" : key));
    const Json &extra = jget(frags, "page.folderdetails.tracksExtraInfo");
    std::vector<Json> tracks;
    for (const char *part : {"primarySort", "fallbackSort"})
        for (const Json &t : jget(sorted, part)) {
            const std::string id = jstr(t);
            const Json &o = jget(objects, id), &x = jget(extra, id);
            if (!o.is_object())
                continue;
            Json row = trackRow(o);
            m_markers.mark(row, "track", id);
            const std::string file = jstr(x, "fileName");
            row["name"] = file;
            row["size"] = sizeText(jint64(x, "fileSize"));
            row["added"] = row["modified"] = row["plays"] = row["lastPlayed"] = "";   // the Core sorts by them but doesn't send them
            row["location"] = m_location;
            row["path"] = m_path.empty() || file.empty() ? file : m_path + "/" + file;
            row["length"] = row["trailing"];
            row["albumArtist"] = row["subtitle"];
            row["album"] = row["detail"];
            row["format"] = formatText(toUpperAscii(jstr(x, "format")), jint(x, "sampleRate"), jint(x, "bitDepth"), jint(x, "channels"));
            tracks.push_back(std::move(row));
        }
    if (key.empty())
        std::stable_sort(tracks.begin(), tracks.end(), [column](const Json &a, const Json &b) {
            if (column == 0)
                return std::atoi(jstr(a, "number").c_str()) < std::atoi(jstr(b, "number").c_str());
            const char *by = column == 4 ? "artist" : "composer";
            return localeAwareCompare(jstr(a, by), jstr(b, by)) < 0;
        });
    if (down)
        std::reverse(tracks.begin(), tracks.end());
    for (Json &t : tracks)
        keep(std::move(t));
    const Json &others = jget(jget(frags, "page.folderdetails.other"), "folders");
    for (const Json &f : others)
        keep(itemRow(f));

    const int files = int(tracks.size() + others.size());
    std::vector<std::string> counts;
    if (!folders.empty())
        counts.push_back(counted(int(folders.size()), "folder", "folders"));
    if (files > 0)
        counts.push_back(counted(files, "file", "files"));
    info["folderCount"] = folders.size();
    info["fileCount"] = files;
    info["countText"] = join(counts, " · ");
    m_api.controller().setFolderInfo(info);
    if (ids == m_items.ids() && !m_items.loading()) {   // a heart, say: the rows in place
        if (rows != m_rows) {
            m_rows = std::move(rows);
            m_items.updateRows([this](Json &row) { row = jget(m_rows, jstr(row, "key")); });
        }
        return;
    }
    m_rows = std::move(rows);
    m_items.forgetRows();
    m_items.setIds(std::move(ids));
}

void Folders::heart(bool favorite, bool banned, Reply reply)
{
    Json info = m_api.controller().folderInfo();
    if (m_location.empty() || !info.contains("favorite"))
        return reply(false, "The folder is still loading.");
    const Json at = {{"locationId", m_location}, {"relativePath", m_path}};
    const Json &me = m_api.arc("profileId");
    const bool was = jbool(info, "favorite");
    if (banned || jbool(info, "banned"))
        m_api.native("addMutation", {{"mutationType", "banFolder"}, {"profileId", me}, {"contentLocation", at}, {"isBanned", banned}});
    if (!banned && favorite != was)
        m_api.native("addMutation", {{"mutationType", "favoriteFolder"}, {"profileId", me}, {"contentLocation", at}, {"isFavorite", favorite}});
    info["favorite"] = favorite;
    info["banned"] = banned;
    m_api.controller().setFolderInfo(info);
    if (favorite != was)
        m_api.controller().notify(favorite ? std::format("Added {} to favourite folders.", jstr(info, "title")) : std::format("Removed {} from favourite folders.", jstr(info, "title")));
    reply(true, Json::object());
}

void Folders::goTo(const Json &a, Reply reply)
{
    const std::string kind = jstr(a, "kind");
    const std::string id = textOr(a, "oid", kind == "album" ? jstr(m_api.controller().album(), "key") : std::string());
    m_api.native("contentLocation", {{"objectType", kind == "album" ? "album" : "track"}, {"objectId", id}}, [this, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (!g)
            return;
        if (!ok)
            m_api.controller().notify(std::format("Couldn't open folder ({}).", jstr(r)));
        else if (jstr(r, "locationId").empty())
            m_api.controller().notify("This item has no local folder.");
        else
            m_api.controller().emitFolderResolved(jstr(r, "locationId"), jstr(r, "relativePath"));
        reply(true, Json::object());
    });
}

} // namespace arc::loomapi
