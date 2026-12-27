// LiveSource2: import by copy (SH-84, SH-85, ST-64), Roon.Client.Models.Import as Roon's client runs it:
//  - every dropped file (folders walked, one group per folder) gets a Roon.Storage.MediaFile: tags as Roon's tag
//    extractor lists them (RoonMedia2), FileSignature, creation / write times, Size, the type, and the target path
//    "<machine>/imported at <yyyy-MM-ddTHH-mm UTC+zz:zz>/<path below the drop's common folder>";
//  - Library::FindImportDuplicates on (LocalFilePath, FileSignature): duplicates leave the group and are offered in
//    the duplicates dialog (win_import_dups) once the queue drains;
//  - RemoteImport::Begin(location) -> transaction; per file an HTTP PUT of its bytes to the Core's
//    /import/upload?transaction_id=&extension=&is_backpatch=false&length= (answer: the stored file's Sooid, hex),
//    an embedded cover goes up as its own image file and is named in the track's `imagefilekeys`;
//    RemoteImport::AddFile(transaction, MediaFile.ToByteArray()); RemoteImport::Commit; on failure Cancel and retry
//    the group after 1, 2, 4 s (ImportRetryPolicy), then give up on it.
// File reading, hashing, tag reading and the uploads run on a worker thread; Core calls stay on the loop.
// Roon's "not logged in" guard is left out (no Roon account in Loom). See docs/ipc-protocol.md "Import".
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "RoonMedia2.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Job.h"
#include "base/JobSocket.h"
#include "base/Log.h"
#include "base/Strings.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jget;
using loom::base::jstr;
namespace media = loom::daemon2::media;
namespace fs = std::filesystem;

namespace {

const RoonObject *brokerMember(const ObjectGraph &g, uint64_t brokerOid, const char *member)
{
    const RoonObject *broker = g.object(brokerOid);
    if (const RoonObject *o = broker ? g.object(broker->ref(member)) : nullptr)
        return o;
    return g.first(member);
}

// .NET Guid.ToString() of 16 bytes in .NET order.
std::string guidText(const Bytes &b)
{
    if (b.size() != 16)
        return {};
    auto u = [&](int i) { return uint8_t(b[size_t(i)]); };
    return std::format("{:02x}{:02x}{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}", u(3), u(2), u(1),
                       u(0), u(5), u(4), u(7), u(6), u(8), u(9), u(10), u(11), u(12), u(13), u(14), u(15));
}

// DateTime.Now.ToString("yyyy'-'MM'-'dd'T'HH'-'mm UTCzzz").
std::string importStamp(std::time_t t)
{
    std::tm lt{};
    ::localtime_r(&t, &lt);
    const long off = lt.tm_gmtoff / 60;
    return std::format("{:04}-{:02}-{:02}T{:02}-{:02} UTC{}{:02}:{:02}", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min,
                       off < 0 ? '-' : '+', std::abs(off) / 60, std::abs(off) % 60);
}

std::string machineName()
{
    char host[256] = {};
    ::gethostname(host, sizeof host - 1);
    return host;
}

// Import._DoPut: a raw HTTP/1.0 PUT, the body streamed, the answer's body trimmed. For a job.
std::optional<std::string> httpPut(const std::string &host, uint16_t port, const std::string &pathAndQuery, const std::string &file,
                                   const Bytes *data, std::string &error)
{
    loom::base::JobSocket socket;
    if (!socket.connect(host, std::to_string(port))) {
        error = "NotAvailable";
        return std::nullopt;
    }
    const std::unique_ptr<std::FILE, int (*)(std::FILE *)> in(data ? nullptr : std::fopen(file.c_str(), "rb"), std::fclose);
    std::error_code ec;
    const int64_t length = data ? int64_t(data->size()) : in ? int64_t(fs::file_size(file, ec)) : -1;
    if (length < 0 || ec) {
        error = "NotFound";
        return std::nullopt;
    }
    bool ok = socket.send(std::format("PUT {} HTTP/1.0\r\nConnection: close\r\nContent-Length: {}\r\n\r\n", pathAndQuery, length));
    std::string buf(65536, '\0');
    if (ok && data) {
        ok = socket.send(*data);
    } else {
        size_t n;
        while (ok && (n = std::fread(buf.data(), 1, buf.size(), in.get())) > 0)
            ok = socket.send({buf.data(), n});
    }
    socket.finishSending();
    std::string resp;
    long r;
    while (ok && (r = socket.receive(buf.data(), buf.size())) > 0)
        resp.append(buf.data(), size_t(r));
    const size_t sep = resp.find("\r\n\r\n");
    const size_t sp = resp.find(' ');
    if (!ok || sep == std::string::npos || sp == std::string::npos || resp.substr(sp + 1, 3) != "200") {
        error = "NotAvailable";   // "Media file PUT failed with: ..." -> ImportErrorStatus: NotAvailable
        return std::nullopt;
    }
    return loom::base::trimmed(resp.substr(sep + 4));
}

struct ImportFile {
    std::string path;
    std::optional<media::MediaFile> mediaFile;
    bool ignoreDuplicate = false;
    Json duplicateOf;   // trackRow of the existing track
};

} // namespace

struct LiveSource2::ImportState {
    struct Group {
        std::vector<ImportFile> files;
        uint64_t locationOid = 0;
        Bytes locationId;
        int prefixLen = 0;
        std::string machine;
        int retries = 0;
    };
    std::vector<Group> queue;
    bool running = false;
    int total = 0, completed = 0;
    std::string fileName, error;
    std::map<std::string, std::time_t> recentImports;   // Import._recentimports: prefix -> stamp, 300 s
    std::vector<ImportFile> duplicates;
    int duplicatePrefixLen = 0;
    uint64_t lastLocationOid = 0;
    std::function<void()> runNext;                              // the queue runner (set on first use)
    std::vector<std::unique_ptr<loom::base::Timer>> timers;     // retry delays
    std::shared_ptr<char> alive = std::make_shared<char>(0);   // worker callbacks check this on the loop
};

LiveSource2::ImportState &LiveSource2::importState()
{
    if (!m_import)
        m_import = std::make_shared<ImportState>();
    return *m_import;
}

namespace {

// The importStatus prop: FileImportProgress (in progress, error, total, completed, file name) and the duplicates
// the dialog offers (win_import_dups).
template <typename State>
Json importProp(const State &S)
{
    Json dups = Json::array();
    for (const ImportFile &f : S.duplicates) {
        const fs::path p(f.path);
        dups.push_back(Json{{"path", f.path}, {"fileName", p.filename().string()}, {"directory", p.parent_path().string()},
                            {"existingTrack", f.duplicateOf}});
    }
    Json out{{"inProgress", S.running || !S.queue.empty()},
             {"total", S.total},
             {"completed", S.completed},
             {"fileName", S.fileName},
             {"error", S.error},
             {"duplicates", dups}};
    if (!dups.empty()) {
        out["duplicatesTitle"] = "Import duplicates";
        out["duplicatesText"] = "Duplicate files were found while importing.";
        out["duplicatesHint"] = "Select which files you would like to import.";
        out["duplicatesColumns"] = Json::array({"New file name", "Existing track", "Source"});
    }
    return out;
}

} // namespace

bool LiveSource2::handleImportCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"importFiles", "importDuplicates", "importDuplicatesDismiss", "importStatusClear"};
    if (!mine.contains(command))
        return false;
    ImportState &S = importState();
    auto publish = [this] { m_roon.props().set("importStatus", importProp(importState())); };

    if (command == "importDuplicatesDismiss") {
        S.duplicates.clear();
        publish();
        return true;
    }
    if (command == "importStatusClear") {
        if (!S.running && S.queue.empty()) {
            S.total = S.completed = 0;
            S.error.clear();
            S.fileName.clear();
        }
        publish();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *locs = brokerMember(g, m_session->serviceOid("Broker"), "Locations");

    // The location: the one asked for, else the Core's current import location (perform_import_check).
    uint64_t locOid = 0;
    if (const std::string want = jstr(jget(args, "location")); !want.empty()) {
        for (const RoonObject *l : locs ? g.resolveItems(g.object(locs->ref("ImportLocations"))) : std::vector<const RoonObject *>{})
            if (std::to_string(l->oid) == want || locationHex(*l) == want)
                locOid = l->oid;
        // The picker's rows carry the Location's oid (importLocations items).
        if (!locOid)
            if (const auto oid = loom::base::parseUInt64(want); oid && g.object(*oid) && g.object(*oid)->typeName.ends_with(".Location"))
                locOid = *oid;
    } else if (command == "importDuplicates") {
        locOid = S.lastLocationOid;
    } else if (locs) {
        locOid = locs->ref("ImportLocation");
        const auto all = g.resolveItems(g.object(locs->ref("ImportLocations")));
        if (!locOid && all.size() == 1)
            locOid = all.front()->oid;
    }
    const RoonObject *loc = g.object(locOid);
    if (!loc) {
        m_roon.notify("No import locations are available. Please add or enable one before importing.");   // storage.import_no_locations
        return true;
    }
    if (!loc->field("IsOnline").toBool()) {
        m_roon.notify("The current import location is not available. Please select another.");
        return true;
    }
    S.lastLocationOid = locOid;
    const Bytes locationId = loc->field("ContentLocation").get("LocationId").toByteArray().empty()
                                 ? loc->field("LocationId").toByteArray()
                                 : loc->field("ContentLocation").get("LocationId").toByteArray();

    auto enqueue = [this, &S, locOid, locationId](std::vector<ImportFile> files, int prefixLen) {
        if (files.empty())
            return;
        ImportState::Group grp;
        grp.files = std::move(files);
        grp.locationOid = locOid;
        grp.locationId = locationId;
        grp.prefixLen = prefixLen;
        grp.machine = machineName();
        S.total += int(grp.files.size());
        S.queue.push_back(std::move(grp));
    };

    if (command == "importDuplicates") {
        // Import.ImportDuplicates: the chosen files again, duplicates ignored this time.
        std::set<std::string> chosen;
        for (const Json &p : jget(args, "paths"))
            chosen.insert(jstr(p));
        std::vector<ImportFile> files;
        for (ImportFile &f : S.duplicates)
            if (chosen.contains(f.path)) {
                f.ignoreDuplicate = true;
                f.mediaFile.reset();
                files.push_back(f);
            }
        S.duplicates.clear();
        enqueue(std::move(files), S.duplicatePrefixLen);
        S.duplicatePrefixLen = 0;
    } else {
        // importFiles {paths}: files and folders as a drop gives them. The common prefix is the folder they share
        // (the drop's prefixlen), so a dropped folder keeps its own name under the target.
        std::vector<std::string> paths;
        for (const Json &p : jget(args, "paths"))
            if (!jstr(p).empty())
                paths.push_back(fs::path(jstr(p)).lexically_normal().string());
        if (paths.empty())
            return true;
        std::string common = fs::path(paths.front()).parent_path().string();
        for (const std::string &p : paths)
            while (!common.empty() && !(p.starts_with(common + "/")))
                common = fs::path(common).parent_path().string() == common ? std::string() : fs::path(common).parent_path().string();
        const int prefixLen = int(common.size() + 1);
        std::vector<ImportFile> loose;
        for (const std::string &p : paths) {
            std::error_code ec;
            if (fs::is_directory(p, ec)) {
                // Import._WalkDirectory: each folder's files are one group, then its subfolders.
                std::vector<std::string> dirs{p};
                for (auto it = fs::recursive_directory_iterator(p, fs::directory_options::skip_permission_denied, ec);
                     !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
                    if (it->is_directory(ec))
                        dirs.push_back(it->path().string());
                for (const std::string &d : dirs) {
                    std::vector<ImportFile> files;
                    for (const auto &e : fs::directory_iterator(d, ec))
                        if (e.is_regular_file(ec))
                            files.push_back(ImportFile{.path = e.path().string(), .mediaFile = {}, .duplicateOf = {}});
                    std::ranges::sort(files, {}, &ImportFile::path);
                    enqueue(std::move(files), prefixLen);
                }
            } else if (fs::is_regular_file(p, ec)) {
                loose.push_back(ImportFile{.path = p, .mediaFile = {}, .duplicateOf = {}});
            }
        }
        enqueue(std::move(loose), prefixLen);
    }
    publish();

    // ---- the queue runner ----
    if (!S.runNext) S.runNext = [this, publish]() {
        auto runNext = std::make_shared<std::function<void()>>([this] { importState().runNext(); });
        ImportState &S = importState();
        if (S.running)
            return;
        if (S.queue.empty()) {
            S.fileName.clear();   // _OnQueueDrained: the duplicates dialog shows now
            if (S.completed >= S.total)
                S.total = S.completed = 0;
            publish();
            return;
        }
        if (!m_session || m_session->state() != Session::State::Ready)
            return;
        S.running = true;
        S.fileName = "";
        ImportState::Group grp = std::move(S.queue.front());
        S.queue.erase(S.queue.begin());
        publish();
        // Import._TryGetMediaFiles: one stamp per dropped folder, reused for 300 s (_recentimports).
        const std::time_t now = std::time(nullptr);
        const std::string prefixKey = grp.files.front().path.substr(0, size_t(std::max(0, grp.prefixLen)));
        std::time_t stampTime = now;
        if (const auto it = S.recentImports.find(prefixKey); it != S.recentImports.end() && now - it->second <= 300)
            stampTime = it->second;
        else
            S.recentImports[prefixKey] = now;
        const std::string stamp = importStamp(stampTime);
        std::weak_ptr<char> alive = S.alive;
        loom::base::Loop *loop = &m_loop;

        // 1. MediaFiles (worker): Import._TryGetMediaFiles / _GetMediaFile.
        const int groupSize = int(grp.files.size());
        loom::base::startJob([this, grp = std::move(grp), alive, loop, publish, runNext, stamp]() mutable {
            for (ImportFile &f : grp.files) {
                if (f.mediaFile)
                    continue;
                media::MediaFile m;
                media::TagPairs tags;
                bool ok = true;
                if (media::isAudioPath(f.path)) {
                    ok = media::readTags(f.path, tags);
                    if (ok)
                        media::replaceTag(tags, "originalpath", f.path);
                } else if (media::isValidImage(f.path)) {
                    tags.emplace_back("originalpath", f.path);
                    if (media::isFrontCoverImage(f.path))
                        tags.emplace_back("imagetype", "frontcover");
                }
                if (!ok)
                    continue;   // "failed to extract tags": dropped from the group below
                m.tags = std::move(tags);
                media::statTicks(f.path, m.creationTime, m.modificationTime);
                m.signature = media::fileSignature(f.path);
                std::error_code ec;
                m.size = int64_t(fs::file_size(f.path, ec));
                m.type = media::mediaTypeForImport(media::fileTypeForPath(f.path));
                const std::string rel = f.path.size() > size_t(grp.prefixLen) ? f.path.substr(size_t(grp.prefixLen)) : fs::path(f.path).filename().string();
                m.targetPath = m.userVisiblePath = m.clumpingPath = grp.machine + "/imported at " + stamp + "/" + rel;
                f.mediaFile = std::move(m);
            }
            loop->post([this, grp = std::move(grp), alive, publish, runNext]() mutable {
                if (alive.expired())
                    return;
                ImportState &S = importState();
                // Files whose tags could not be read: failed, counted done.
                std::erase_if(grp.files, [&](const ImportFile &f) {
                    if (f.mediaFile)
                        return false;
                    ++S.completed;
                    return true;
                });
                if (grp.files.empty() || !m_session || m_session->state() != Session::State::Ready) {
                    S.running = false;
                    publish();
                    (*runNext)();
                    return;
                }
                // 2. Library::FindImportDuplicates.
                std::vector<Bytes> cands;
                for (const ImportFile &f : grp.files)
                    cands.push_back(buildStruct(m_session->remoting(), "Sooloos.Broker.Api.ImportCandidate",
                                                {{"LocalFilePath", f.path},
                                                 {"FileSignature", f.mediaFile->signature ? Value(*f.mediaFile->signature) : Value()}}));
                const auto shared = std::make_shared<ImportState::Group>(std::move(grp));
                m_session->call(m_session->serviceOid("Library"), "Library", "FindImportDuplicates",
                                {"IEnumerable<ImportCandidate>", "ResultCallback<IList<ImportCandidateStatus>>"}, Args().collection(cands).data(),
                                [this, shared, alive, publish, runNext](const CallResult &r) {
                                    if (alive.expired())
                                        return;
                                    ImportState &S = importState();
                                    ImportState::Group &grp = *shared;
                                    auto retry = [this, shared, alive, publish, runNext](const std::string &status) {
                                        ImportState &S = importState();
                                        S.error = status;
                                        S.running = false;
                                        // ImportRetryPolicy: retry 1, 2, 4 s later; after that the group's files fail.
                                        if (++shared->retries <= 3) {
                                            for (ImportFile &f : shared->files)
                                                f.mediaFile.reset();
                                            auto t = std::make_unique<loom::base::Timer>(m_loop);
                                            t->setSingleShot(true);
                                            t->setCallback([this, shared, alive, runNext]() mutable {
                                                if (alive.expired())
                                                    return;
                                                importState().queue.insert(importState().queue.begin(), std::move(*shared));
                                                (*runNext)();
                                            });
                                            t->start(1000 << (shared->retries - 1));
                                            std::erase_if(S.timers, [](const auto &x) { return !x->isActive(); });
                                            S.timers.push_back(std::move(t));
                                        } else {
                                            S.completed += int(shared->files.size());
                                            S.error = "LocationUnavailable";
                                            (*runNext)();
                                        }
                                        publish();
                                    };
                                    if (!r.success) {
                                        retry(r.status.empty() ? std::string("UnexpectedError") : r.status);
                                        return;
                                    }
                                    const ObjectGraph &g = m_session->graph();
                                    std::map<std::string, uint64_t> dupOf;
                                    for (const Value &v : g.decodeListReturn(r.payload)) {
                                        const Value d = v.get("DuplicateOf");
                                        dupOf[v.get("LocalFilePath").toString()] = d.isRef() ? d.refOid() : 0;
                                    }
                                    std::vector<ImportFile> keep;
                                    for (ImportFile &f : grp.files) {
                                        const uint64_t dup = dupOf.contains(f.path) ? dupOf[f.path] : 0;
                                        if (dup && !f.ignoreDuplicate) {
                                            const RoonObject *t = g.object(dup);
                                            f.duplicateOf = t ? trackRow(g, *t) : Json{{"oid", std::to_string(dup)}};
                                            if (t)
                                                f.duplicateOf["contentSource"] = t->field("ContentSource").toJson();
                                            S.duplicates.push_back(f);
                                            ++S.completed;
                                            continue;
                                        }
                                        keep.push_back(std::move(f));
                                    }
                                    grp.files = std::move(keep);
                                    if (!S.duplicates.empty())
                                        S.duplicatePrefixLen = grp.prefixLen;
                                    publish();
                                    if (grp.files.empty()) {
                                        S.running = false;
                                        (*runNext)();
                                        return;
                                    }
                                    // 3. RemoteImport::Begin(location_id) -> transaction.
                                    const RoonObject *ri = brokerMember(g, m_session->serviceOid("Broker"), "RemoteImport");
                                    if (!ri) {
                                        retry("NotAvailable");
                                        return;
                                    }
                                    const uint64_t riOid = ri->oid;
                                    m_session->call(riOid, "RemoteImport", "Begin", {"Guid", "ResultCallback<Guid>"}, Args().guid(grp.locationId).data(),
                                                    [this, shared, alive, publish, runNext, retry, riOid](const CallResult &b) {
                                        if (alive.expired())
                                            return;
                                        if (!b.success) {
                                            retry(b.status.empty() ? std::string("UnexpectedError") : b.status);
                                            return;
                                        }
                                        Bytes tx = b.payload.size() == 16 ? b.payload : m_session->graph().decodeReturnValue(b.payload).toByteArray();
                                        if (tx.size() != 16) {
                                            retry("UnexpectedError");
                                            return;
                                        }
                                        // 4. Uploads (worker): _AddFileToTransaction per file.
                                        const std::string host = m_core.host;
                                        const uint16_t port = m_core.httpPort;
                                        loom::base::Loop *loop = &m_loop;
                                        loom::base::startJob([this, shared, alive, publish, runNext, retry, riOid, tx, host, port, loop]() {
                                            std::vector<Bytes> added;
                                            std::string error;
                                            const std::string txText = guidText(tx);
                                            auto put = [&](const std::string &file, const Bytes *data, const std::string &ext) -> Bytes {
                                                const auto body = httpPut(host, port,
                                                                          std::format("/import/upload?transaction_id={}&extension={}&is_backpatch=false&length={}", txText, ext,
                                                                                      data ? int64_t(data->size()) : int64_t(fs::file_size(file))),
                                                                          file, data, error);
                                                return body ? loom::base::fromHex(*body) : Bytes();
                                            };
                                            size_t done = 0;
                                            for (const ImportFile &f : shared->files) {
                                                loop->post([this, alive, publish, name = fs::path(f.path).filename().string()] {
                                                    if (alive.expired())
                                                        return;
                                                    importState().fileName = name;
                                                    publish();
                                                });
                                                std::string ext = fs::path(f.path).extension().string();
                                                ext = loom::base::toLowerAscii(ext);
                                                const Bytes key = put(f.path, nullptr, ext);
                                                if (key.empty()) {
                                                    if (error.empty())
                                                        error = "UnexpectedError";
                                                    break;
                                                }
                                                media::MediaFile mf = *f.mediaFile;
                                                mf.key = key;
                                                std::optional<media::MediaFile> image;
                                                if (media::isAudioType(mf.type)) {
                                                    // AudioWithEmbeddedCover: the cover goes up as an image file of its own.
                                                    const auto coverTag = media::firstTag(mf.tags, "cover");
                                                    const bool coverKnown = coverTag == "[image/png]" || coverTag == "[image/jpeg]";
                                                    media::TagPairs again;
                                                    media::Cover cover;
                                                    if (coverKnown && media::readTags(f.path, again, &cover) && !cover.data.empty()) {
                                                        const auto imgType = coverTag == "[image/png]" ? media::MediaFileType::Image_Png : media::MediaFileType::Image_Jpeg;
                                                        media::MediaFile im;
                                                        im.tags.emplace_back("originalpath", f.path);
                                                        if (media::isFrontCoverImage(f.path))
                                                            im.tags.emplace_back("imagetype", "frontcover");
                                                        im.creationTime = mf.creationTime;
                                                        im.modificationTime = mf.modificationTime;
                                                        const std::string target = fs::path(mf.targetPath).replace_extension(media::extensionForImageType(imgType)).string();
                                                        im.targetPath = im.userVisiblePath = im.clumpingPath = target;
                                                        if (const auto sig = media::firstTag(mf.tags, "cover_signature"))
                                                            im.signature = loom::base::fromHex(*sig);
                                                        im.size = loom::base::parseInt64(media::firstTag(mf.tags, "cover_size").value_or("0")).value_or(0);
                                                        im.type = imgType;
                                                        const Bytes ikey = put(std::string(), &cover.data, media::extensionForImageType(imgType));
                                                        if (!ikey.empty()) {
                                                            im.key = ikey;
                                                            const auto prev = media::firstTag(mf.tags, "imagefilekeys");
                                                            media::replaceTag(mf.tags, "imagefilekeys",
                                                                              prev ? *prev + "|" + loom::base::toHex(ikey) : loom::base::toHex(ikey));
                                                            image = std::move(im);
                                                        }
                                                        error.clear();   // a failed cover upload is only a warning
                                                    }
                                                    added.push_back(media::serializeMediaFile(mf));
                                                } else if (media::isImageType(mf.type)) {
                                                    image = std::move(mf);   // ImageWithDimensions
                                                } else {
                                                    added.push_back(media::serializeMediaFile(mf));
                                                }
                                                if (image) {
                                                    // The facts come from importfile.Path, also for an embedded cover (Roon's own quirk).
                                                    const media::ImageFacts facts = media::probeImage(f.path);
                                                    media::replaceTag(image->tags, "image_format", facts.format);
                                                    media::replaceTag(image->tags, "width", std::to_string(facts.width));
                                                    media::replaceTag(image->tags, "height", std::to_string(facts.height));
                                                    media::replaceTag(image->tags, "bpp", std::to_string(facts.bpp));
                                                    added.push_back(media::serializeMediaFile(*image));
                                                }
                                                ++done;
                                            }
                                            const bool failed = done < shared->files.size();
                                            loop->post([this, shared, alive, publish, runNext, retry, riOid, tx, added, failed, error, done]() {
                                                if (alive.expired())
                                                    return;
                                                ImportState &S = importState();
                                                if (!m_session || m_session->state() != Session::State::Ready) {
                                                    S.running = false;
                                                    publish();
                                                    return;
                                                }
                                                for (const Bytes &mf : added)
                                                    m_session->callNoReply(riOid, "RemoteImport", "AddFile", {"Guid", "byte[]"}, Args().guid(tx).bytes(mf).data());
                                                if (failed) {
                                                    m_session->callNoReply(riOid, "RemoteImport", "Cancel", {"Guid"}, Args().guid(tx).data());
                                                    retry(error);
                                                    return;
                                                }
                                                m_session->call(riOid, "RemoteImport", "Commit", {"Guid", "ResultCallback"}, Args().guid(tx).data(),
                                                                [this, alive, publish, runNext, retry, riOid, tx, done](const CallResult &c) {
                                                                    if (alive.expired())
                                                                        return;
                                                                    ImportState &S = importState();
                                                                    if (!c.success) {
                                                                        m_session->callNoReply(riOid, "RemoteImport", "Cancel", {"Guid"}, Args().guid(tx).data());
                                                                        retry(c.status.empty() ? std::string("UnexpectedError") : c.status);
                                                                        return;
                                                                    }
                                                                    S.completed += int(done);
                                                                    S.error.clear();
                                                                    S.running = false;
                                                                    publish();
                                                                    (*runNext)();
                                                                });
                                            });
                                        }, [this, alive, loop, retry, riOid, tx](const std::string &why) {
                                            loom::base::logWarning("import: {}", why);
                                            loop->post([this, alive, retry, riOid, tx] {
                                                if (alive.expired())
                                                    return;
                                                if (m_session && m_session->state() == Session::State::Ready)
                                                    m_session->callNoReply(riOid, "RemoteImport", "Cancel", {"Guid"}, Args().guid(tx).data());
                                                retry("UnexpectedError");
                                            });
                                        });
                                    });
                                });
            });
        }, [this, alive, loop, publish, runNext, groupSize](const std::string &why) {   // out of memory, say
            loom::base::logWarning("import: {}", why);
            loop->post([this, alive, publish, runNext, groupSize] {
                if (alive.expired())
                    return;
                importState().completed += groupSize;
                importState().error = "UnexpectedError";
                importState().running = false;
                publish();
                (*runNext)();
            });
        });
    };
    S.runNext();
    return true;
}

} // namespace loom::daemon2
