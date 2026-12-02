// LiveSource2: export to a folder (ED-136), Roon.Client.Models.Export / ExportGroup / ExportTrack / ExportPlaylist /
// ExportDirectoryContents / ExportUtils as Roon's client runs them, so no frontend copies anything:
//  - the tracks of the current exportInfo (queueExport / itemExport) go through Library::GetTrackExportInfoForTracks again
//    for their raw facts (TrackId, Format, FilePath / HttpPath, FileTags, MQAOriginalSampleRate, the Track and Album);
//  - the folder's journal (.rooncontents + .roonjournal, version 1: "<sooid hex>|<format>|<base64 sha1 of the tags>|<path>")
//    and Library::GetAlbumIdsForTrackIds give the album folders an earlier export used;
//  - each track: output path "<album artist>/<album>[ (<version>)]/<[disc-]NN title>[.mqa]<ext>" (CleanPathComponent,
//    a new album folder made unique with " (2)", " (3)", ...), the file over HTTP from the Core (HttpPath; loomd never
//    runs on the Core, so FilePath is not ours to open), Roon's MusicTags from FileTags, the album's facts and credits put
//    in, ToCleanTags + roonid / TRACKNUMBER n/m / MEDIANUMBER n/m / year written into the copy with the album cover
//    (not for .dff / .ogg), unchanged tracks skipped by the journal, then the copy moved into place;
//  - a playlist export also writes Playlists/<name>.m3u ("../<output path>" lines, UTF-8 with BOM), an older one renamed
//    "<name> <yyyy-MM-dd HH:mm:ssZ>.m3u".
// Prop exportRun; calls exportRun {dest, cleanUp?}, exportCancel. See docs/ipc-protocol.md "Export to a folder".
#include "LiveSource2.h"
#include "ExportCover2.h"
#include "ExportNaming2.h"
#include "HttpFetch2.h"
#include "LiveRows2.h"
#include "MusicTags2.h"
#include "RoonMedia2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"
#include "base/Unicode.h"
#include "base/System.h"
#include "base/WebSocket.h"   // sha1

#include <atomic>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <netdb.h>
#include <sstream>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jstr;
namespace media = loom::daemon2::media;
namespace net = loom::daemon2::net;
namespace fs = std::filesystem;

namespace {

struct TrackJob {
    Bytes trackId;            // TrackExportInfo.TrackId: Sooid.ToArray()
    int format = 0;           // FileFormat
    std::string httpPath, filePath;
    std::optional<int> mqa;   // MQAOriginalSampleRate
    media::TagPairs fileTags;
    std::string title;
    std::string albumTitle, albumVersion, performedBy;
    bool hasAlbumTitle = false;
    uint64_t releaseDate = 0, originalReleaseDate = 0;   // NullDate binaries
    int64_t albumId = 0;
    std::string artists;      // credits MainPerformer / Ensemble / Conductor, ", "
    std::string coverUrl;     // Album.Image's Url ("broker://..." or a web URL), __ROON_IMAGE_SIZE__ still in it
    std::optional<int> coverWidth, coverHeight;   // Image.OriginalWidth / OriginalHeight
    std::string outputPath;   // set by the run
    std::string status = "Pending";
};

std::string base64(std::string_view b)
{
    static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < b.size(); i += 3) {
        const uint32_t v = (uint8_t(b[i]) << 16) | (uint8_t(b[i + 1]) << 8) | uint8_t(b[i + 2]);
        o += t[v >> 18];
        o += t[(v >> 12) & 63];
        o += t[(v >> 6) & 63];
        o += t[v & 63];
    }
    if (i + 1 == b.size()) {
        const uint32_t v = uint8_t(b[i]) << 16;
        o += t[v >> 18];
        o += t[(v >> 12) & 63];
        o += "==";
    } else if (i + 2 == b.size()) {
        const uint32_t v = (uint8_t(b[i]) << 16) | (uint8_t(b[i + 1]) << 8);
        o += t[v >> 18];
        o += t[(v >> 12) & 63];
        o += t[(v >> 6) & 63];
        o += '=';
    }
    return o;
}

std::string sha1Of(std::string_view s)
{
    const auto h = loom::base::sha1(s);
    return std::string(reinterpret_cast<const char *>(h.data()), h.size());
}

// A blocking HTTP/1.0 GET (worker thread) into a file or a buffer. Status "NotAvailable" on anything but 200.
bool httpGet(const std::string &url, const std::string &toFile, Bytes *toBuffer, std::string &status)
{
    // http://host:port/path
    if (!url.starts_with("http://")) {
        status = "NotAvailable";
        return false;
    }
    const size_t hostStart = 7, slash = url.find('/', hostStart);
    const std::string hostPort = url.substr(hostStart, slash - hostStart), path = slash == std::string::npos ? "/" : url.substr(slash);
    const size_t colon = hostPort.rfind(':');
    const std::string host = colon == std::string::npos ? hostPort : hostPort.substr(0, colon);
    const std::string port = colon == std::string::npos ? "80" : hostPort.substr(colon + 1);
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) {
        status = "NotAvailable";
        return false;
    }
    int fd = -1;
    for (addrinfo *a = res; a && fd < 0; a = a->ai_next) {
        fd = ::socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol);
        if (fd >= 0 && ::connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
            ::close(fd);
            fd = -1;
        }
    }
    ::freeaddrinfo(res);
    if (fd < 0) {
        status = "NotAvailable";
        return false;
    }
    const std::string req = std::format("GET {} HTTP/1.0\r\nHost: {}\r\nConnection: close\r\n\r\n", path, hostPort);
    if (::send(fd, req.data(), req.size(), MSG_NOSIGNAL) != ssize_t(req.size())) {
        ::close(fd);
        status = "NotAvailable";
        return false;
    }
    std::string head, buf(65536, '\0');
    std::ofstream out;
    bool inBody = false, ok = true;
    ssize_t r;
    while ((r = ::recv(fd, buf.data(), buf.size(), 0)) > 0) {
        std::string_view chunk(buf.data(), size_t(r));
        if (!inBody) {
            head.append(chunk);
            const size_t sep = head.find("\r\n\r\n");
            if (sep == std::string::npos)
                continue;
            const size_t sp = head.find(' ');
            if (sp == std::string::npos || head.substr(sp + 1, 3) != "200") {
                ok = false;
                break;
            }
            inBody = true;
            chunk = std::string_view(head).substr(sep + 4);
            if (!toBuffer) {
                out.open(toFile, std::ios::binary | std::ios::trunc);
                if (!out) {
                    status = "Unauthorized";
                    ::close(fd);
                    return false;
                }
            }
            if (toBuffer)
                toBuffer->append(chunk);
            else
                out.write(chunk.data(), std::streamsize(chunk.size()));
            continue;
        }
        if (toBuffer)
            toBuffer->append(chunk);
        else
            out.write(chunk.data(), std::streamsize(chunk.size()));
    }
    ::close(fd);
    if (!ok || !inBody || (out.is_open() && !out.good())) {
        status = "NotAvailable";
        return false;
    }
    return true;
}

struct Journal {
    std::map<std::pair<std::string, int>, std::pair<std::string, std::string>> tracks;   // (sooid hex, format) -> (hash, path)
    std::map<int64_t, std::string> albumDirs;
    std::vector<std::string> deleteable;
    std::string journal;   // the open .roonjournal's text
    std::map<std::string, std::string> addedDirsById;   // sooid hex -> directory

    void addedRow(const std::string &id, int format, const std::string &hash, const std::string &path)
    {
        const auto it = tracks.find({id, format});
        if (it != tracks.end() && it->second.second != path)
            deleteable.push_back(it->second.second);
        tracks[{id, format}] = {hash, path};
    }
    void read(const std::string &text)
    {
        std::istringstream in(text.starts_with("\xef\xbb\xbf") ? text.substr(3) : text);
        std::string line;
        if (!std::getline(in, line) || loom::base::trimmed(line) != "1")
            return;   // version mismatch / unparsable: ignored, as Roon does
        while (std::getline(in, line)) {
            const auto f = loom::base::split(line, '|');
            if (f.size() < 4)
                continue;
            std::string path = f[3];
            for (size_t i = 4; i < f.size(); ++i)
                path += "|" + f[i];
            // The hash: base64 of the SHA-1 bytes.
            addedRow(f[0], loom::base::parseInt32(f[1]).value_or(0), f[2], path);
            addedDirsById[f[0]] = fs::path(path).parent_path().string();
        }
    }
};

std::optional<std::string> readText(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool writeText(const std::string &path, const std::string &text)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return bool(out);
}

} // namespace

struct LiveSource2::ExportState {
    bool running = false;
    std::shared_ptr<std::atomic<bool>> cancel;
    Json status = Json::object();
    std::shared_ptr<char> alive = std::make_shared<char>(0);
    // Roon's Export (Export.cs): GroupsActive (Pending, InProgress, Paused), GroupsCompleted, GroupsFailed. Each
    // Export... adds a group to the active list; _Spin runs the first active group that isn't Paused, then the next.
    // A group keeps its request (`args`: dest, cleanUp) and the exportInfo it was made from, so "Resume all"
    // (RetryAll) runs it again; tracks the destination's .roonjournal already has with the same hash are skipped, as
    // ExportGroup.Spin skips Success items. `status` is the group's row (prop exports).
    struct Group {
        int id = 0;
        Json args, info, status;
    };
    std::vector<Group> active, completed, failed;
    int nextId = 1;
    int runningId = 0;
};

LiveSource2::ExportState &LiveSource2::exportState()
{
    if (!m_export)
        m_export = std::make_shared<ExportState>();
    return *m_export;
}

bool LiveSource2::handleExportCommand(const std::string &command, const Json &args)
{
    if (command != "exportRun" && command != "exportCancel" && command != "exportRunClear" && command != "exportPauseAll"
        && command != "exportResumeAll" && command != "exportCleanUp")
        return false;
    ExportState &E = exportState();
    // dialog_exports: "Pause all" (Export.PauseAll = ExportGroup.Pause on every active group; the running one stops
    // after its current track, the worker reports it Paused).
    if (command == "exportCancel" || command == "exportPauseAll") {
        if (E.cancel && E.running)
            *E.cancel = true;
        for (ExportState::Group &g : E.active)
            if (g.id != E.runningId)
                g.status["status"] = "Paused";
        exportPublish();
        return true;
    }
    if (command == "exportRunClear") {
        if (!E.running) {
            E.status = Json::object();
            m_roon.props().set("exportRun", E.status);
        }
        return true;
    }
    // "Clean up" (Export.RemoveAllCompleted): the completed groups leave the list; paused and failed ones stay.
    if (command == "exportCleanUp") {
        E.completed.clear();
        if (!E.running && jstr(jget(E.status, "status")) == "Success") {
            E.status = Json::object();
            m_roon.props().set("exportRun", E.status);
        }
        exportPublish();
        return true;
    }
    // "Resume all" (Export.RetryAll): the failed groups go back to the active list, every Paused one becomes Pending.
    if (command == "exportResumeAll") {
        for (ExportState::Group &g : E.failed)
            E.active.push_back(std::move(g));
        E.failed.clear();
        for (ExportState::Group &g : E.active)
            if (jstr(jget(g.status, "status")) == "Paused" || jstr(jget(g.status, "status")) != "InProgress")
                g.status["status"] = "Pending";
        exportPublish();
        exportSpin();
        return true;
    }
    // exportRun: a new group (Export.ExportTracks / ExportAlbum / ... -> _QueueGroup) from the current exportInfo.
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const std::string dest = jstr(jget(args, "dest"));
    if (dest.empty() || !fs::path(dest).is_absolute()) {
        m_roon.notify("Select destination folder for export");
        return true;
    }
    const Json info = m_roon.props().get("exportInfo");
    int trackCount = 0;
    for (const Json &t : jget(info, "tracks"))
        if (loom::base::parseUInt64(jstr(jget(t, "oid"))))
            ++trackCount;
    if (trackCount == 0) {
        m_roon.notify("Nothing to export.");
        return true;
    }
    const bool isPlaylist = jstr(jget(info, "scope")) == "playlist" || jstr(jget(info, "scope")) == "mix";
    ExportState::Group g;
    g.id = E.nextId++;
    g.args = args;
    g.info = info;
    g.status = Json{{"id", g.id}, {"status", "Pending"}, {"location", dest}, {"started", loom::base::currentMSecsSinceEpoch()},
                    {"trackCount", trackCount}, {"completedTrackCount", 0}, {"failedTrackCount", 0},
                    {"playlistCount", isPlaylist ? 1 : 0}, {"completedPlaylistCount", 0}, {"failedPlaylistCount", 0}};
    E.active.push_back(std::move(g));
    exportPublish();
    exportSpin();
    return true;
}

// Export._Spin: the first active group that isn't Paused runs; when it ends, the next one.
void LiveSource2::exportSpin()
{
    ExportState &E = exportState();
    if (E.running)
        return;
    for (const ExportState::Group &g : E.active)
        if (jstr(jget(g.status, "status")) != "Paused") {
            exportStart(g.id);
            return;
        }
    exportPublish();
}

// The running group ended (Success, Paused or a failure status): it moves to its list as _Spin moves it, then the next
// group runs.
void LiveSource2::exportFinished(const std::string &status)
{
    ExportState &E = exportState();
    const int id = std::exchange(E.runningId, 0);
    for (auto it = E.active.begin(); it != E.active.end(); ++it) {
        if (it->id != id)
            continue;
        for (const auto &[k, v] : E.status.items())
            if (k != "title" && k != "running" && k != "dest")
                it->status[k] = v;
        it->status["status"] = status;
        it->status["ended"] = loom::base::currentMSecsSinceEpoch();
        if (status == "Success") {
            E.completed.push_back(std::move(*it));
            E.active.erase(it);
        } else if (status != "Paused" && status != "Pending" && status != "InProgress") {
            E.failed.push_back(std::move(*it));
            E.active.erase(it);
        }
        break;
    }
    exportPublish();
    exportSpin();
}

// prop exports {active, completed, failed, isActive}: dialog_exports' rows (topbar.broo:1914-1962), failed first, then
// active, then completed, as its data source joins them. statusText: "Exporting" (InProgress), "Queued" (Pending),
// "Paused", "" (Success), "Failed, out of space" (QuotaExceeded), "Failed, destination not available" (NotFound /
// NotAvailable), "Failed, not authorized" (Unauthorized), "Failed"; progressText "X of 1 track" / "X of N tracks"
// (Pending: "N tracks"); failedText "1 track failed" / "N tracks failed".
void LiveSource2::exportPublish()
{
    using loom::base::jhas;
    using loom::base::jint;
    ExportState &E = exportState();
    auto row = [&](const ExportState::Group &g) {
        Json r = g.status;
        if (g.id == E.runningId)
            for (const char *k : {"completedTrackCount", "failedTrackCount", "completedPlaylistCount", "failedPlaylistCount", "current"})
                if (jhas(E.status, k))
                    r[k] = jget(E.status, k);
        const std::string st = g.id == E.runningId ? std::string("InProgress") : jstr(jget(r, "status"));
        r["status"] = st;
        r["statusText"] = st == "InProgress"      ? "Exporting"
                          : st == "Pending"       ? "Queued"
                          : st == "Paused"        ? "Paused"
                          : st == "Success"       ? ""
                          : st == "QuotaExceeded" ? "Failed, out of space"
                          : st == "NotFound" || st == "NotAvailable" ? "Failed, destination not available"
                          : st == "Unauthorized"  ? "Failed, not authorized"
                                                  : "Failed";
        const int x = jint(r, "completedTrackCount");
        const int y = jint(r, "trackCount");
        r["progressText"] = st == "Pending" ? (y == 1 ? std::string("1 track") : std::format("{} tracks", y))
                            : st == "Success" ? std::string()
                                              : std::format("{}{}", x, y == 1 ? std::string(" of 1 track") : std::format(" of {} tracks", y));
        const int failedCount = jint(r, "failedTrackCount");
        r["failedText"] = failedCount <= 0 ? std::string() : failedCount == 1 ? std::string("1 track failed") : std::format("{} tracks failed", failedCount);
        return r;
    };
    Json out = Json::object();
    for (const auto &[name, list] : {std::pair<const char *, const std::vector<ExportState::Group> *>{"active", &E.active},
                                     {"completed", &E.completed}, {"failed", &E.failed}}) {
        Json a = Json::array();
        for (const ExportState::Group &g : *list)
            a.push_back(row(g));
        out[name] = a;
    }
    out["isActive"] = E.running;
    m_roon.props().set("exports", out);
}

// One group runs (ExportGroup.Spin): exportInfo's tracks from when the group was made, into its dest.
void LiveSource2::exportStart(int groupId)
{
    ExportState &E = exportState();
    const ExportState::Group *grp = nullptr;
    for (const ExportState::Group &g : E.active)
        if (g.id == groupId)
            grp = &g;
    if (!grp || E.running || !m_session || m_session->state() != Session::State::Ready)
        return;
    const std::string dest = jstr(jget(grp->args, "dest"));
    const bool cleanUp = loom::base::jbool(jget(grp->args, "cleanUp"));
    const Json info = grp->info;
    std::vector<uint64_t> tracks;
    for (const Json &t : jget(info, "tracks"))
        if (const auto oid = loom::base::parseUInt64(jstr(jget(t, "oid"))))
            tracks.push_back(*oid);
    E.runningId = groupId;
    const bool playlist = jstr(jget(info, "scope")) == "playlist" || jstr(jget(info, "scope")) == "mix";
    const std::string playlistName = jstr(jget(info, "title"));
    E.running = true;
    E.cancel = std::make_shared<std::atomic<bool>>(false);
    E.status = Json{{"running", true}, {"status", "InProgress"}, {"dest", dest}, {"trackCount", int(tracks.size())}, {"completedTrackCount", 0},
                    {"failedTrackCount", 0}, {"playlistCount", playlist ? 1 : 0}, {"completedPlaylistCount", 0}, {"failedPlaylistCount", 0},
                    {"current", ""}, {"title", "Exporting"}};
    m_roon.props().set("exportRun", E.status);
    std::weak_ptr<char> alive = E.alive;
    const Call c = calls::getTrackExportInfoForTracks(tracks);
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                    [this, alive, dest, cleanUp, playlist, playlistName](const CallResult &r) {
        if (alive.expired())
            return;
        auto fail = [this](const std::string &status) {
            ExportState &E = exportState();
            E.running = false;
            E.status["running"] = false;
            E.status["status"] = status;
            E.status["title"] = "Export failed to complete";
            m_roon.props().set("exportRun", E.status);
            exportFinished(status);
        };
        if (!r.success) {
            fail(r.status.empty() ? std::string("NotAvailable") : r.status);
            return;
        }
        // The raw facts of every track, read on the loop.
        const ObjectGraph &g = m_session->graph();
        auto jobs = std::make_shared<std::vector<TrackJob>>();
        for (const Value &x : g.decodeListReturn(r.payload)) {
            TrackJob j;
            j.trackId = x.get("TrackId").toByteArray();
            j.format = x.get("Format").toInt();
            j.httpPath = x.get("HttpPath").toString();
            j.filePath = x.get("FilePath").toString();
            if (x.get("MQAOriginalSampleRate").isValid())
                j.mqa = x.get("MQAOriginalSampleRate").toInt();
            for (const auto &[k, v] : ObjectGraph::decodeStringPairs(x.get("FileTags").toByteArray()))
                j.fileTags.emplace_back(k, v);
            const RoonObject *t = g.object(x.get("Track").isRef() ? x.get("Track").refOid() : 0);
            if (!t)
                continue;
            j.title = t->str("Title");
            if (const RoonObject *a = g.object(t->ref("Album"))) {
                j.albumTitle = a->str("Title");
                j.hasAlbumTitle = a->field("Title").isValid();
                j.albumVersion = a->str("Version");
                j.performedBy = a->str("PerformedBy");
                j.releaseDate = a->field("ReleaseDate").toULongLong();
                j.originalReleaseDate = a->field("OriginalReleaseDate").toULongLong();
                j.albumId = int64_t(a->field("AlbumId").toULongLong());
                // ExportTrack.Init: ImageHelper.GetImageSpec(Album.Image, ORIGINAL_SIZE).
                if (const RoonObject *im = g.object(a->ref("Image"))) {
                    j.coverUrl = im->str("Url");
                    if (im->field("OriginalWidth").isValid() && im->field("OriginalHeight").isValid()) {
                        j.coverWidth = im->field("OriginalWidth").toInt();
                        j.coverHeight = im->field("OriginalHeight").toInt();
                    }
                }
            }
            std::vector<std::string> names;
            for (const RoonObject *cr : g.resolveItems(g.object(t->ref("Credits")))) {
                const int type = cr->field("Type").toInt();
                if (type == 3 || type == 5 || type == 2)   // MainPerformer, Ensemble, Conductor
                    if (const RoonObject *p = g.object(cr->ref("Performer")))
                        names.push_back(p->str("Name"));
            }
            for (const Value &cr : t->field("Credits").toList()) {   // credits as inline values
                const int type = cr.get("Type").toInt();
                if (type == 3 || type == 5 || type == 2)
                    if (const RoonObject *p = g.object(cr.get("Performer").isRef() ? cr.get("Performer").refOid() : 0))
                        names.push_back(p->str("Name"));
            }
            j.artists = loom::base::join(names, ", ");
            jobs->push_back(std::move(j));
        }
        // The journal, then the album folders of its tracks (ExportDirectoryContents.Init).
        auto journal = std::make_shared<Journal>();
        std::error_code ec;
        fs::create_directories(dest, ec);
        if (ec) {
            fail("NotAvailable");
            return;
        }
        if (const auto contents = readText(dest + "/.rooncontents"))
            journal->read(*contents);
        if (const auto j = readText(dest + "/.roonjournal")) {
            journal->journal = *j;
            journal->read(*j);
        } else {
            journal->journal = "1\n";
        }
        const std::string coreBase = std::format("http://{}:{}", m_core.host, m_core.httpPort);
        auto start = [this, alive, dest, cleanUp, playlist, playlistName, jobs, journal, coreBase]() {
            if (alive.expired())
                return;
            const std::shared_ptr<std::atomic<bool>> cancel = exportState().cancel;
            loom::base::Loop *loop = &m_loop;
            std::thread([this, alive, dest, cleanUp, playlist, playlistName, jobs, journal, cancel, loop, coreBase]() {
                auto post = [&](Json patch) {
                    loop->post([this, alive, patch] {
                        if (alive.expired())
                            return;
                        ExportState &E = exportState();
                        for (const auto &[k, v] : patch.items())
                            E.status[k] = v;
                        m_roon.props().set("exportRun", E.status);
                        exportPublish();
                    });
                };
                const std::string tempDir = (fs::temp_directory_path() / (".roonexportdata-" + loom::base::uuidV4())).string();
                std::error_code ec;
                fs::create_directories(tempDir, ec);
                std::map<std::string, Bytes> covers;
                int completed = 0, failed = 0;
                std::string groupStatus;
                for (TrackJob &j : *jobs) {
                    if (*cancel) {
                        groupStatus = "Paused";
                        break;
                    }
                    // _ComputeOutputPath from the file's own tags (ExportNaming2, the same name the exportInfo preview shows); the
                    // album folder made unique here unless the journal already gave this album one under the same name.
                    const std::string sourcePath = media::exportSourcePath(j.httpPath, j.filePath);
                    const media::ExportName en = media::exportName(j.fileTags, j.albumVersion, j.mqa.has_value(), sourcePath);
                    const std::string &newDir = en.dir;
                    std::string dir;
                    const auto cached = journal->albumDirs.find(j.albumId);
                    if (cached == journal->albumDirs.end() || !cached->second.starts_with(newDir)) {
                        // ExportUtils.MakePathUnique.
                        std::string cand = newDir;
                        for (int n = 2; fs::exists(fs::path(dest) / cand, ec); ++n)
                            cand = newDir + " (" + std::to_string(n) + ")";
                        dir = cand;
                        journal->albumDirs[j.albumId] = dir;
                    } else {
                        dir = cached->second;
                    }
                    j.outputPath = media::exportJoin(dir, en.file);
                    const std::string ext = fs::path(sourcePath).extension().string();
                    media::MusicTags tags;
                    try {
                        tags = media::MusicTags::fromRawTags(j.fileTags);
                    } catch (...) {
                        tags = media::MusicTags();
                    }
                    post(Json{{"current", j.outputPath}});
                    // The file: the Core's HTTP path (a remote broker for loomd, always).
                    const std::string tmp = tempDir + "/" + loom::base::uuidV4() + ext;
                    std::string status;
                    if (j.httpPath.empty() || !httpGet(coreBase + j.httpPath, tmp,
                                                       nullptr, status)) {
                        j.status = status.empty() ? "NotAvailable" : status;
                        ++failed;
                        post(Json{{"failedTrackCount", failed}});
                        continue;
                    }
                    // ExportTrack.Spin: the album's facts and credits into the tags.
                    if (j.releaseDate)
                        tags.releaseDate = media::NullDate::fromBinary(j.releaseDate);
                    if (j.originalReleaseDate)
                        tags.originalReleaseDate = media::NullDate::fromBinary(j.originalReleaseDate);
                    tags.artist = j.artists.empty() || loom::base::trimmed(j.artists).empty() ? j.performedBy : j.artists;
                    tags.albumArtist = j.performedBy;
                    if (j.hasAlbumTitle)
                        tags.album = j.albumTitle;
                    tags.title = j.title;
                    tags.isMusic = true;
                    if (!j.albumVersion.empty())
                        tags.version = j.albumVersion;
                    media::MultiDict fileTags;
                    try {
                        fileTags = tags.toCleanTagsDict();
                    } catch (...) {
                        fileTags = media::MultiDict();
                    }
                    fileTags.replace("roonid", loom::base::toHex(j.trackId));
                    auto intOf = [&](const char *k) -> std::optional<int> {
                        const std::string *v = fileTags.tryGetValue(k);
                        if (!v)
                            return std::nullopt;
                        return loom::base::parseInt32(*v);
                    };
                    if (const auto mn = intOf("MEDIANUMBER"))
                        fileTags.replace("MEDIANUMBER", intOf("MEDIACOUNT") ? std::format("{}/{}", *mn, *intOf("MEDIACOUNT")) : std::to_string(*mn));
                    if (const auto tn = intOf("TRACKNUMBER"))
                        fileTags.replace("TRACKNUMBER", intOf("TRACKCOUNT") ? std::format("{}/{}", *tn, *intOf("TRACKCOUNT"))
                                                                            : std::to_string(tags.trackNumber.value_or(*tn)));
                    fileTags.add("year", std::to_string(tags.releaseDate.yearValue()));
                    if (j.mqa) {
                        bool flag = true;
                        if (!fileTags.containsKey("encoder")) {
                            fileTags.replace("encoder", "MQAEncode");
                            flag = false;
                        }
                        if (!fileTags.containsKey("mqaencoder")) {
                            fileTags.replace("mqaencoder", "MQAEncode");
                            flag = false;
                        }
                        if (!flag)
                            fileTags.replace("originalsamplerate", std::to_string(*j.mqa));
                    }
                    // ExportUtils.HashTags: keys in the dictionary's order, each key then its values.
                    std::string hashText;
                    for (const auto &grp : fileTags.groups()) {
                        hashText += grp.key;
                        for (const std::string &v : grp.values)
                            hashText += v;
                    }
                    const std::string hash = base64(sha1Of(hashText));
                    const std::string idHex = loom::base::toHex(j.trackId);
                    const auto known = journal->tracks.find({idHex, j.format});
                    if (known != journal->tracks.end() && known->second.first == hash && known->second.second == j.outputPath
                        && fs::is_regular_file(fs::path(dest) / j.outputPath, ec)) {
                        fs::remove(tmp, ec);
                        j.status = "Success";
                        ++completed;
                        post(Json{{"completedTrackCount", completed}});
                        continue;
                    }
                    // The cover: the album's image at its original size (ExportCover2: the bytes as they come, or stretched
                    // back to the stated aspect and saved as JPEG, or none when that fails), then the tags.
                    Bytes cover;
                    if (!j.coverUrl.empty()) {
                        if (const auto it = covers.find(j.coverUrl); it != covers.end()) {
                            cover = it->second;
                        } else {
                            // BrokerImageHelper.GetImageSpec(image, -2): broker:// on the Core's base URL, the size "original".
                            std::string url = j.coverUrl;
                            if (url.starts_with("broker://"))
                                url = coreBase + url.substr(9);
                            url = loom::base::replaceAll(url, "__ROON_IMAGE_SIZE__", "original");
                            if (const auto r = net::httpFetch("GET", url); r && r->status == 200) {
                                // UriImageSpec: the Original-Size header, when the answer has one, over the Image's own.
                                std::optional<int> w = j.coverWidth, h = j.coverHeight;
                                int hw = 0, hh = 0;
                                if (const auto os = r->headers.find("original-size"); os != r->headers.end() && media::parseOriginalSize(os->second, hw, hh)) {
                                    w = hw;
                                    h = hh;
                                }
                                if (const auto c = media::exportCover(Bytes(r->body), w, h))
                                    cover = *c;
                            }
                            covers[j.coverUrl] = cover;
                        }
                    }
                    const std::string lowerOut = loom::base::toLowerAscii(j.outputPath);
                    if (!lowerOut.ends_with(".dff") && !lowerOut.ends_with(".ogg")) {
                        media::TagPairs pairs;
                        for (const auto &[k, v] : fileTags.toTagList())
                            pairs.emplace_back(k, v);
                        if (!media::writeTags(tmp, pairs, cover.empty() ? nullptr : &cover)) {
                            fs::remove(tmp, ec);
                            j.status = "NotAvailable";
                            ++failed;
                            post(Json{{"failedTrackCount", failed}});
                            continue;
                        }
                    }
                    // AddToJournal, then the folder and the file.
                    journal->journal += idHex + "|" + std::to_string(j.format) + "|" + hash + "|" + j.outputPath + "\n";
                    if (!writeText(dest + "/.roonjournal", journal->journal)) {
                        fs::remove(tmp, ec);
                        j.status = "Unauthorized";
                        ++failed;
                        post(Json{{"failedTrackCount", failed}});
                        continue;
                    }
                    journal->addedRow(idHex, j.format, hash, j.outputPath);
                    if (journal->journal.size() > 102400) {   // _FlushJournal
                        std::string all = "1\n";
                        for (const auto &[key, val] : journal->tracks)
                            all += key.first + "|" + std::to_string(key.second) + "|" + val.first + "|" + val.second + "\n";
                        if (writeText(dest + "/.rooncontents", "\xef\xbb\xbf" + all)) {
                            journal->journal = std::string();
                            fs::remove(dest + "/.roonjournal", ec);
                        }
                    }
                    const fs::path outPath = fs::path(dest) / j.outputPath;
                    fs::create_directories(outPath.parent_path(), ec);
                    fs::copy_file(tmp, outPath, fs::copy_options::overwrite_existing, ec);
                    fs::remove(tmp, ec);
                    if (ec) {
                        j.status = "Unauthorized";
                        ++failed;
                        post(Json{{"failedTrackCount", failed}});
                        continue;
                    }
                    // ExportDirectoryContents.CleanUp: older copies of the same tracks and the folders they leave empty. Roon runs
                    // it after every journal line (_AddToJournal2) and again when the group asks (cleanUp), so always.
                    (void)cleanUp;
                    for (const std::string &old : journal->deleteable) {
                            const fs::path p = fs::path(dest) / old;
                            fs::remove(p, ec);
                            if (fs::is_empty(p.parent_path(), ec))
                                fs::remove(p.parent_path(), ec);
                        }
                    j.status = "Success";
                    ++completed;
                    post(Json{{"completedTrackCount", completed}});
                }
                // ExportPlaylist.Spin.
                int playlistsDone = 0, playlistsFailed = 0;
                if (playlist && groupStatus.empty()) {
                    const fs::path pl = fs::path(dest) / "Playlists";
                    fs::create_directories(pl, ec);
                    const std::string name = calls::exportCleanPath(playlistName) + ".m3u";
                    if (fs::exists(pl / name, ec)) {
                        const std::time_t now = std::time(nullptr);
                        std::tm lt{};
                        ::localtime_r(&now, &lt);
                        // DateTime.Now.ToString("u"): "yyyy-MM-dd HH:mm:ssZ" (local time, a literal Z).
                        const std::string stamp = std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}Z", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                                                              lt.tm_hour, lt.tm_min, lt.tm_sec);
                        fs::rename(pl / name, pl / (calls::exportCleanPath(playlistName) + " " + stamp + ".m3u"), ec);
                    }
                    std::string m3u = "\xef\xbb\xbf";   // StreamWriter(ms, Encoding.UTF8) writes the BOM
                    for (const TrackJob &j : *jobs)
                        m3u += "../" + j.outputPath + "\n";
                    if (writeText((pl / name).string(), m3u))
                        ++playlistsDone;
                    else
                        ++playlistsFailed;
                }
                fs::remove_all(tempDir, ec);
                if (groupStatus.empty())
                    groupStatus = failed + playlistsFailed == 0 ? "Success" : "Failed";
                loop->post([this, alive, groupStatus, playlistsDone, playlistsFailed, jobs] {
                    if (alive.expired())
                        return;
                    ExportState &E = exportState();
                    E.running = false;
                    E.status["running"] = false;
                    E.status["status"] = groupStatus;
                    E.status["completedPlaylistCount"] = playlistsDone;
                    E.status["failedPlaylistCount"] = playlistsFailed;
                    E.status["current"] = "";
                    E.status["title"] = groupStatus == "Success" ? "Export completed" : groupStatus == "Paused" ? "Exporting" : "Export failed to complete";
                    Json items = Json::array();
                    for (const TrackJob &j : *jobs)
                        items.push_back(Json{{"outputPath", j.outputPath}, {"status", j.status}});
                    E.status["items"] = items;
                    m_roon.props().set("exportRun", E.status);
                    exportFinished(groupStatus);
                });
            }).detach();
        };
        // Library::GetAlbumIdsForTrackIds(IEnumerable<Sooid>, ResultCallback<IList<Tuple<Sooid, long>>>).
        if (journal->addedDirsById.empty()) {
            start();
            return;
        }
        std::vector<Bytes> ids;
        for (const auto &[hex, dir] : journal->addedDirsById)
            ids.push_back(BinaryWriter().sooid(loom::base::fromHex(hex)).data());
        m_session->call(m_session->serviceOid("Library"), "Library", "GetAlbumIdsForTrackIds",
                        {"IEnumerable<Sooid>", "ResultCallback<IList<Tuple<Sooid, long>>>"}, Args().collection(ids).data(),
                        [journal, start](const CallResult &a) {
                            if (a.success) {
                                // The generated proxy: integer (skipped), count, then per tuple an integer (skipped), the Sooid, the long.
                                BinaryReader rd(a.payload);
                                rd.integer();
                                const int n = rd.integer();
                                for (int i = 0; i < n && rd.ok(); ++i) {
                                    rd.integer();
                                    const Bytes id = rd.sooid();
                                    const int64_t album = int64_t(rd.flexLong());
                                    if (const auto it = journal->addedDirsById.find(loom::base::toHex(id)); it != journal->addedDirsById.end())
                                        journal->albumDirs[album] = it->second;
                                }
                            }
                            start();
                        });
    });
}

} // namespace loom::daemon2
