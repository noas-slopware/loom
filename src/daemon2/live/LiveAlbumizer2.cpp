// The track grouping editor (win_albumizer, correction.broo; Roon.Client.Models.AlbumizerSession / AlbumizerDisc /
// AlbumizerTrack): "Group tracks", "Missing or extra tracks", "Merge albums". The session lives in loomd (the client keeps
// it in Roon); prop `albumizer`; docs/ipc-protocol.md "Editors".
#include "LiveEditors2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Session.h"

#include "base/Json.h"
#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using namespace loom::daemon2::editors;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::juint64;
namespace C = loom::intern2::calls;

struct AlbumizerTrack {
    FileTrack f;
    std::optional<int> media, track;   // the user's numbers (AlbumizerTrack._medianumber / _tracknumber)
    int mediaNumber() const { return media.value_or(f.libMedia); }
    int trackNumber() const { return track.value_or(f.libTrack); }
    std::string groupingKey() const { return !f.tidalAlbumId.empty() ? f.tidalAlbumId : !f.qobuzAlbumId.empty() ? f.qobuzAlbumId : f.directory; }
};

struct AlbumizerDisc {
    int mediaNumber = 0;
    std::vector<size_t> tracks;   // indices into AlbumizerModel::tracks, in the disc's order
    bool reordered = false;
};

struct AlbumizerModel {
    std::vector<AlbumizerTrack> tracks;
    std::vector<AlbumizerDisc> discs;   // creation order until sorted (AlbumizerSession._FindDisc appends)
    bool reorderedDiscs = false;
    int currentDisc = 0;
    bool supportsFileSearch = false;
};

namespace {

// AlbumizerSession.Compute: every track on the disc its number says, empty discs gone.
void compute(AlbumizerModel &m)
{
    for (size_t i = 0; i < m.tracks.size(); ++i) {
        const int want = m.tracks[i].mediaNumber();
        auto at = std::find_if(m.discs.begin(), m.discs.end(), [&](const AlbumizerDisc &d) {
            return std::find(d.tracks.begin(), d.tracks.end(), i) != d.tracks.end();
        });
        if (at != m.discs.end() && at->mediaNumber == want)
            continue;
        if (at != m.discs.end())
            at->tracks.erase(std::find(at->tracks.begin(), at->tracks.end(), i));
        auto to = std::find_if(m.discs.begin(), m.discs.end(), [&](const AlbumizerDisc &d) { return d.mediaNumber == want; });
        if (to == m.discs.end()) {
            m.discs.push_back({want, {}, false});
            to = m.discs.end() - 1;
        }
        to->tracks.push_back(i);
    }
    std::erase_if(m.discs, [](const AlbumizerDisc &d) { return d.tracks.empty(); });
    if (std::none_of(m.discs.begin(), m.discs.end(), [&](const AlbumizerDisc &d) { return d.mediaNumber == m.currentDisc; }))
        m.currentDisc = m.discs.empty() ? 0 : m.discs.front().mediaNumber;
}

AlbumizerDisc *discOf(AlbumizerModel &m, int n)
{
    for (AlbumizerDisc &d : m.discs)
        if (d.mediaNumber == n)
            return &d;
    return nullptr;
}

bool canRenumberTracks(const AlbumizerModel &m, const AlbumizerDisc &d)
{
    for (size_t i = 0; i < d.tracks.size(); ++i)
        if (m.tracks[d.tracks[i]].trackNumber() != int(i) + 1)
            return true;
    return false;
}

bool canRenumberDiscs(const AlbumizerModel &m)
{
    for (size_t i = 0; i < m.discs.size(); ++i)
        if (m.discs[i].mediaNumber != int(i) + 1)
            return true;
    return false;
}

// Two tracks of one disc with the same number.
bool hasDuplicates(const AlbumizerModel &m)
{
    for (const AlbumizerDisc &d : m.discs) {
        std::set<int> numbers;
        for (size_t t : d.tracks)
            if (!numbers.insert(m.tracks[t].trackNumber()).second)
                return true;
    }
    return false;
}

std::string commonPrefix(const AlbumizerModel &m)
{
    std::optional<std::string> p;
    for (const AlbumizerTrack &t : m.tracks) {
        if (t.f.path.empty())
            continue;
        if (!p) {
            p = t.f.path;
            continue;
        }
        size_t n = 0;
        while (n < p->size() && n < t.f.path.size() && (*p)[n] == t.f.path[n])
            ++n;
        p->resize(n);
    }
    if (!p)
        return {};
    const size_t slash = p->find_last_of("/\\");
    return slash == std::string::npos ? std::string() : p->substr(0, slash + 1);
}

std::string plural(int n, const char *one, const char *many) { return n == 1 ? std::string("1 ") + one : std::format("{} {}", n, many); }

Json publish(const AlbumizerModel &m)
{
    Json discs = Json::array();
    std::map<std::pair<int, int>, int> seen;
    for (const AlbumizerTrack &t : m.tracks)
        ++seen[{t.mediaNumber(), t.trackNumber()}];
    bool duplicates = false, edited = false, reorderedTracks = false, canSortDiscs = false;
    int tidal = 0, qobuz = 0, total = 0;
    for (size_t di = 0; di < m.discs.size(); ++di) {
        const AlbumizerDisc &d = m.discs[di];
        if (di > 0 && d.mediaNumber < m.discs[di - 1].mediaNumber)
            canSortDiscs = true;
        Json tracks = Json::array();
        std::map<int, int> perDisc;
        bool canSort = false, mixedAlbum = false, mixedArtist = false, mixedDir = false;
        int length = 0;
        for (size_t i = 0; i < d.tracks.size(); ++i) {
            const AlbumizerTrack &t = m.tracks[d.tracks[i]];
            ++perDisc[t.trackNumber()];
            if (i > 0 && t.trackNumber() < m.tracks[d.tracks[i - 1]].trackNumber())
                canSort = true;
            const AlbumizerTrack &f0 = m.tracks[d.tracks[0]];
            mixedAlbum = mixedAlbum || t.f.album != f0.f.album;
            mixedArtist = mixedArtist || t.f.albumArtist != f0.f.albumArtist;
            mixedDir = mixedDir || t.f.directory != f0.f.directory;
            length += int(t.f.bestLengthMs / 1000);
            edited = edited || t.media || t.track;
            tidal += t.f.contentSource & 128 ? 1 : 0;
            qobuz += t.f.contentSource & 256 ? 1 : 0;
            ++total;
            tracks.push_back(Json{{"oid", std::to_string(t.f.trackOid)}, {"trackId", std::to_string(t.f.trackId)},
                                  {"mediaNumber", t.mediaNumber()}, {"trackNumber", t.trackNumber()},
                                  {"title", t.f.title.empty() ? (t.f.trackTitle.empty() ? std::string("Unknown Track") : t.f.trackTitle) : t.f.title},
                                  {"album", t.f.album.empty() ? std::string("Unknown Album") : t.f.album},
                                  {"artist", t.f.albumArtist.empty() ? std::string("Unknown Artist") : t.f.albumArtist},
                                  {"path", t.f.path}, {"duration", clock(int(t.f.bestLengthMs / 1000))},
                                  {"fileTags", fileTagsJson(t.f)},   // the row's info icon: dialog_file_tags
                                  {"fileMediaNumber", t.f.mediaNumber ? Json(*t.f.mediaNumber) : t.f.mediaFromName ? Json(*t.f.mediaFromName) : Json(nullptr)},
                                  {"fileTrackNumber", t.f.trackNumber ? Json(*t.f.trackNumber) : t.f.trackFromName ? Json(*t.f.trackFromName) : Json(nullptr)},
                                  {"edited", bool(t.media || t.track)},
                                  {"duplicate", seen[{t.mediaNumber(), t.trackNumber()}] > 1}});
        }
        bool discDup = false;
        for (const auto &[n, c] : perDisc)
            discDup = discDup || c > 1;
        duplicates = duplicates || discDup;
        const bool renumber = canRenumberTracks(m, d);
        reorderedTracks = reorderedTracks || (d.reordered && renumber);
        Json dj{{"mediaNumber", d.mediaNumber}, {"title", "Disc " + std::to_string(d.mediaNumber)}, {"trackCount", int(d.tracks.size())},
                {"lengthSeconds", length}, {"canRenumberTracks", renumber}, {"canSortTracks", canSort},
                {"didReorderTracks", d.reordered && renumber}, {"current", d.mediaNumber == m.currentDisc}};
        // The row's markers: "Currently editing", "Has duplicates", "Multiple album values", "Multiple artist values",
        // "Multiple subdirectory values".
        Json marks = Json::array();
        if (d.mediaNumber == m.currentDisc)
            marks.push_back("Currently editing");
        if (discDup)
            marks.push_back("Has duplicates");
        if (mixedAlbum)
            marks.push_back("Multiple album values");
        if (mixedArtist)
            marks.push_back("Multiple artist values");
        if (mixedDir)
            marks.push_back("Multiple subdirectory values");
        dj["markers"] = marks;
        dj["tracks"] = std::move(tracks);
        discs.push_back(std::move(dj));
    }
    const std::string prefix = commonPrefix(m);
    std::string summary;
    if (total == 0)
        summary = "";
    else if (tidal == total)
        summary = "All tracks are from TIDAL.";
    else if (qobuz == total)
        summary = "All tracks are from Qobuz.";
    else if (tidal > 0 && !prefix.empty())
        summary = "Some tracks are from TIDAL, remaining tracks are located in " + prefix;
    else if (qobuz > 0 && !prefix.empty())
        summary = "Some tracks are from qobuz, remaining tracks are located in " + prefix;
    else if (tidal > 0)
        summary = "Some tracks are from TIDAL, remaining tracks are local.";
    else if (qobuz > 0)
        summary = "Some tracks are from Qobuz, remaining tracks are local.";
    else if (!prefix.empty())
        summary = "All tracks are located in " + prefix;
    else
        summary = "All tracks are local.";
    const bool reorderedDiscs = m.reorderedDiscs && canRenumberDiscs(m);
    Json out{{"title", "Edit track grouping"}, {"loading", false}, {"summary", summary},
             {"hasDuplicates", duplicates}, {"isEdited", edited}, {"canRenumberDiscs", canRenumberDiscs(m)}, {"canSortDiscs", canSortDiscs},
             {"didReorderDiscs", reorderedDiscs}, {"didReorderTracks", reorderedTracks}, {"didReorderAny", reorderedDiscs || reorderedTracks},
             {"currentDisc", m.currentDisc}, {"supportsFileSearch", m.supportsFileSearch},
             {"saveLabel", std::format("Create album ({}, {})", plural(int(m.discs.size()), "disc", "discs"), plural(total, "track", "tracks"))}};
    out["discs"] = std::move(discs);
    if (duplicates)
        out["warning"] = "Warning: This album has more than one track with the same disc and track numbers.";
    if (reorderedDiscs || reorderedTracks) {
        // dialog_albumizer_renumber_warning
        const std::string what = reorderedDiscs && reorderedTracks ? " discs and tracks" : reorderedDiscs ? "discs" : "tracks";
        out["renumberWarning"] = Json{{"title", "Save without re-numbering?"},
                                      {"text", "You've changed the order of these " + what +
                                                   " without re-numbering them. If you save now, the current order will be lost. \n\n"
                                                   "To save the current order, click \"Re-number and save\""},
                                      {"renumberAndSave", "Re-number and save"}};
    }
    return out;
}

std::vector<size_t> trackIndices(const AlbumizerModel &m, const Json &oids)
{
    std::vector<size_t> out;
    for (const Json &o : asArray(oids))
        for (size_t i = 0; i < m.tracks.size(); ++i)
            if (std::to_string(m.tracks[i].f.trackOid) == jstr(o) || std::to_string(m.tracks[i].f.trackOid) == std::to_string(juint64(o)))
                out.push_back(i);
    return out;
}

} // namespace

void EditorsImpl::clearAlbumizer(LiveSource2 &s)
{
    EditorsState &st = state(s);
    ++st.albumizerSeq;
    for (uint64_t o : st.albumizerHeld)
        if (s.m_session)
            s.m_session->release(o);
    st.albumizerHeld.clear();
    st.albumizerModel.reset();
    st.findMissing = Json::object();
    s.m_roon.setAlbumizer(Json::object());
}

// Adds files to the session (AlbumizerSession._AddTracks): tracks already in it are skipped; sorted by the library's
// disc and track numbers; mediaNumber moves them all to that disc.
void EditorsImpl::addFiles(LiveSource2 &s, std::vector<FileTrack> files, std::optional<int> mediaNumber)
{
    EditorsState &st = EditorsImpl::state(s);
    if (!st.albumizerModel)
        return;
    AlbumizerModel &m = *st.albumizerModel;
    std::stable_sort(files.begin(), files.end(), [](const FileTrack &a, const FileTrack &b) {
        return std::pair(a.libMedia, a.libTrack) < std::pair(b.libMedia, b.libTrack);
    });
    for (FileTrack &f : files) {
        if (std::any_of(m.tracks.begin(), m.tracks.end(), [&](const AlbumizerTrack &t) { return t.f.trackId == f.trackId; }))
            continue;
        AlbumizerTrack t{std::move(f), std::nullopt, std::nullopt};
        if (mediaNumber)
            t.media = *mediaNumber;
        m.tracks.push_back(std::move(t));
    }
    compute(m);
}

// The ExtendedTrackInfo (Raw) of these tracks, read into FileTracks, then `then`.
void EditorsImpl::readTracks(LiveSource2 &s, const std::vector<uint64_t> &trackOids, int seq,
                       std::function<void(LiveSource2 &, std::vector<FileTrack>, const std::string &)> then)
{
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    const Call e = C::getExtendedTrackInfoRefs(trackOids, 1);
    s.m_session->call(s.m_session->serviceOid("Library"), e.service, e.method, e.types, e.args, [self, life, seq, then](const CallResult &r) {
        if (!life || !self->m_session || seq != EditorsImpl::state(*self).albumizerSeq)
            return;
        std::vector<uint64_t> etis;
        for (const Value &v : self->m_session->graph().decodeListReturn(r.payload))
            if (v.isRef()) {
                etis.push_back(v.refOid());
                self->m_session->retain(v.refOid());
                EditorsImpl::state(*self).albumizerHeld.push_back(v.refOid());
            }
        if (!r.success) {
            then(*self, {}, r.status);
            return;
        }
        self->untilComplete([self, life, seq, then, etis] {
            if (!life || !self->m_session || seq != EditorsImpl::state(*self).albumizerSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            std::vector<FileTrack> files;
            for (uint64_t o : etis) {
                const RoonObject *x = g.object(o);
                if (!x || !x->loaded || !g.object(x->ref("Track")))
                    return false;
                files.push_back(fileTrackOf(g, *x));
            }
            then(*self, std::move(files), "Success");
            return true;
        }, 20);
    }, 60000);
}

// albumizerStart {albums: [oid...]} | {tracks: [oid...]}; then the session commands (docs "Editors", Track grouping).
bool EditorsImpl::handleAlbumizer(LiveSource2 &s, const std::string &command, const Json &args)
{
    if (!command.starts_with("albumizer"))
        return false;
    if (command == "albumizerClear") {
        clearAlbumizer(s);
        return true;
    }
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return true;
    EditorsState &st = state(s);
    const ObjectGraph &g = s.m_session->graph();
    if (command == "albumizerStart") {
        std::vector<uint64_t> albums, tracks;
        for (const Json &o : asArray(jget(args, "albums")))
            if (const RoonObject *a = g.object(juint64(o)); a && a->field("AlbumId").toULongLong())
                albums.push_back(a->oid);
        for (const Json &o : asArray(jget(args, "tracks")))
            if (const RoonObject *t = g.object(juint64(o)); t && t->field("TrackId").toULongLong())
                tracks.push_back(t->oid);
        if (albums.size() > 150) {
            // dialog_edit_albums "Merge albums": label__text_toomanyalbums(150).
            s.m_roon.notify("Warning: Please try this action with 150 or fewer albums at a time.");
            return true;
        }
        if (albums.empty() && tracks.empty())
            return true;
        clearAlbumizer(s);
        const int seq = st.albumizerSeq;
        st.albumizerModel = std::make_shared<AlbumizerModel>();
        const RoonObject *lib = g.object(s.m_session->serviceOid("Library"));
        st.albumizerModel->supportsFileSearch = lib && lib->field("SupportsFileSearch").toBool();
        s.m_roon.setAlbumizer(Json{{"title", "Edit track grouping"}, {"loading", true}});
        // go(): albums -> add_albums then sort_all; tracks -> add_tracks. on_added: duplicates ask first.
        auto done = [seq, sortAll = !albums.empty()](LiveSource2 &s, std::vector<FileTrack> files, const std::string &status) {
            EditorsState &st = state(s);
            if (seq != st.albumizerSeq || !st.albumizerModel)
                return;
            if (status != "Success") {
                s.m_roon.notify("Error: Track Information could not be loaded: " + status);
                s.m_roon.setAlbumizer(Json{{"title", "Edit track grouping"}, {"loading", false}, {"failed", true}});
                return;
            }
            addFiles(s, std::move(files), std::nullopt);
            const bool ask = hasDuplicates(*st.albumizerModel);
            if (!ask && sortAll) {   // publishes it
                handleAlbumizer(s, "albumizerSortAll", Json::object());
                return;
            }
            Json out = publish(*st.albumizerModel);
            if (ask)
                out["confirmFixDuplicates"] = Json{
                    {"text", "These tracks contain duplicate disc and track numbers, which Roon can try to fix automatically."},
                    {"text2", "Don't worry, you can re-arrange or revert later."}, {"organize", "Organize discs"}, {"skip", "Skip"}};
            s.m_roon.setAlbumizer(out);
        };
        if (!tracks.empty()) {
            readTracks(s, tracks, seq, done);
            return true;
        }
        // AddAlbums: each album's GetAlbumTrackLitesIncludingHidden, then one read of all their tracks.
        auto pending = std::make_shared<int>(int(albums.size()));
        auto all = std::make_shared<std::vector<uint64_t>>();
        auto failed = std::make_shared<std::string>();
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        for (uint64_t a : albums) {
            const Call c = C::getAlbumTrackLitesIncludingHidden(a);
            s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                              [self, life, seq, pending, all, failed, done](const CallResult &r) {
                if (!life || !self->m_session || seq != state(*self).albumizerSeq)
                    return;
                if (!r.success && failed->empty())
                    *failed = r.status;
                for (const Value &v : self->m_session->graph().decodeListReturn(r.payload))
                    if (v.isRef()) {
                        all->push_back(v.refOid());
                        self->m_session->retain(v.refOid());
                        state(*self).albumizerHeld.push_back(v.refOid());
                    }
                if (--*pending > 0)
                    return;
                if (!failed->empty() || all->empty()) {
                    done(*self, {}, failed->empty() ? std::string("NotFound") : *failed);
                    return;
                }
                readTracks(*self, *all, seq, done);
            }, 20000);
        }
        return true;
    }
    if (!st.albumizerModel)
        return true;
    AlbumizerModel &m = *st.albumizerModel;
    const int seq = st.albumizerSeq;
    auto republish = [&] {
        compute(m);
        s.m_roon.setAlbumizer(publish(m));
    };
    const int disc = jhas(args, "disc") ? jint(args, "disc") : m.currentDisc;
    if (command == "albumizerSelectDisc") {
        m.currentDisc = disc;
    } else if (command == "albumizerOrganize") {
        // AutoRemoveDuplicates ("Organize discs"): per disc, tracks grouped by album id / folder; a group whose disc number
        // is taken moves to the next free one. SmartComparer (the groups' order) isn't in the sources: the key's order.
        std::vector<std::pair<std::string, std::vector<size_t>>> groups;
        for (const AlbumizerDisc &d : m.discs) {
            std::map<std::string, std::vector<size_t>> byKey;
            std::vector<std::string> order;
            for (size_t i : d.tracks) {
                const std::string k = m.tracks[i].groupingKey();
                if (!byKey.contains(k))
                    order.push_back(k);
                byKey[k].push_back(i);
            }
            for (const std::string &k : order)
                groups.push_back({k, byKey[k]});
        }
        std::stable_sort(groups.begin(), groups.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        std::set<int> used;
        for (auto &[k, list] : groups) {
            if (used.insert(m.tracks[list.front()].mediaNumber()).second)
                continue;
            const int n = *used.rbegin() + 1;
            for (size_t i : list)
                m.tracks[i].media = n;
            used.insert(n);
        }
        compute(m);
        handleAlbumizer(s, "albumizerSortAll", Json::object());
        return true;
    } else if (command == "albumizerSortAll" || command == "albumizerSortDiscs") {
        std::stable_sort(m.discs.begin(), m.discs.end(), [](const AlbumizerDisc &a, const AlbumizerDisc &b) { return a.mediaNumber < b.mediaNumber; });
        m.reorderedDiscs = false;
        if (command == "albumizerSortAll") {
            for (AlbumizerDisc &d : m.discs) {
                std::stable_sort(d.tracks.begin(), d.tracks.end(), [&](size_t a, size_t b) { return m.tracks[a].trackNumber() < m.tracks[b].trackNumber(); });
                d.reordered = false;
            }
            if (!m.discs.empty())
                m.currentDisc = m.discs.front().mediaNumber;
        }
    } else if (command == "albumizerSortTracks") {
        if (AlbumizerDisc *d = discOf(m, disc)) {
            std::stable_sort(d->tracks.begin(), d->tracks.end(), [&](size_t a, size_t b) { return m.tracks[a].trackNumber() < m.tracks[b].trackNumber(); });
            d->reordered = false;
        }
    } else if (command == "albumizerRenumberDiscs") {
        // RenumberDiscs: in the order on screen, 1..N (the tracks keep their numbers).
        for (size_t i = 0; i < m.discs.size(); ++i) {
            for (size_t t : m.discs[i].tracks)
                m.tracks[t].media = int(i) + 1;
            m.discs[i].mediaNumber = int(i) + 1;
        }
        m.reorderedDiscs = false;
    } else if (command == "albumizerRenumberTracks") {
        if (AlbumizerDisc *d = discOf(m, disc)) {
            for (size_t i = 0; i < d->tracks.size(); ++i)
                m.tracks[d->tracks[i]].track = int(i) + 1;
            d->reordered = false;
        }
    } else if (command == "albumizerMoveDisc") {
        const int from = jint(args, "from"), to = jint(args, "to");
        if (from < 0 || to < 0 || size_t(from) >= m.discs.size() || size_t(to) >= m.discs.size())
            return true;
        AlbumizerDisc d = m.discs[size_t(from)];
        m.discs.erase(m.discs.begin() + from);
        m.discs.insert(m.discs.begin() + to, d);
        m.reorderedDiscs = true;
    } else if (command == "albumizerMoveTrack") {
        AlbumizerDisc *d = discOf(m, disc);
        const int from = jint(args, "from"), to = jint(args, "to");
        if (!d || from < 0 || to < 0 || size_t(from) >= d->tracks.size() || size_t(to) >= d->tracks.size())
            return true;
        const size_t t = d->tracks[size_t(from)];
        d->tracks.erase(d->tracks.begin() + from);
        d->tracks.insert(d->tracks.begin() + to, t);
        d->reordered = true;
    } else if (command == "albumizerSetDisc") {
        // AlbumizerDisc.MediaNumber: the disc and its tracks get the number (an existing one merges them).
        const int n = jint(args, "mediaNumber");
        if (AlbumizerDisc *d = discOf(m, disc); d && n > 0) {
            for (size_t t : d->tracks)
                m.tracks[t].media = n;
            d->mediaNumber = n;
        }
    } else if (command == "albumizerSetTrack") {
        for (size_t i : trackIndices(m, Json::array({jget(args, "track")}))) {
            if (jhas(args, "trackNumber") && jint(args, "trackNumber") > 0 && jint(args, "trackNumber") != m.tracks[i].trackNumber())
                m.tracks[i].track = jint(args, "trackNumber");
            if (jhas(args, "mediaNumber") && jint(args, "mediaNumber") > 0 && jint(args, "mediaNumber") != m.tracks[i].mediaNumber())
                m.tracks[i].media = jint(args, "mediaNumber");
        }
    } else if (command == "albumizerMergeDiscs") {
        // dialog_albumizer_merge_discs: MoveDiscsToDisc.
        const int to = jint(args, "to");
        std::vector<int> from;
        for (const Json &d : asArray(jget(args, "discs")))
            from.push_back(jint(d));
        if (to <= 0)
            return true;
        for (AlbumizerTrack &t : m.tracks)
            if (std::find(from.begin(), from.end(), t.mediaNumber()) != from.end())
                t.media = to;
    } else if (command == "albumizerMoveTracks") {
        // dialog_albumizer_move_tracks: MoveTracksToDisc.
        const int to = jint(args, "to");
        if (to <= 0)
            return true;
        for (size_t i : trackIndices(m, jget(args, "tracks")))
            m.tracks[i].media = to;
    } else if (command == "albumizerRemoveDiscs" || command == "albumizerRemoveTracks") {
        std::set<size_t> drop;
        if (command == "albumizerRemoveDiscs") {
            for (const Json &d : asArray(jget(args, "discs")))
                if (AlbumizerDisc *x = discOf(m, jint(d)))
                    drop.insert(x->tracks.begin(), x->tracks.end());
        } else {
            for (size_t i : trackIndices(m, jget(args, "tracks")))
                drop.insert(i);
        }
        // Rebuild without them (indices shift).
        std::vector<AlbumizerTrack> keep;
        std::map<size_t, size_t> remap;
        for (size_t i = 0; i < m.tracks.size(); ++i)
            if (!drop.contains(i)) {
                remap[i] = keep.size();
                keep.push_back(m.tracks[i]);
            }
        for (AlbumizerDisc &d : m.discs) {
            std::vector<size_t> t;
            for (size_t i : d.tracks)
                if (remap.contains(i))
                    t.push_back(remap[i]);
            d.tracks = t;
        }
        m.tracks = std::move(keep);
    } else if (command == "albumizerRevert") {
        // Revert(): every track back to its own numbers ("Revert changes?" / "This will revert all changes made on this screen.").
        for (AlbumizerTrack &t : m.tracks)
            t.media.reset(), t.track.reset();
    } else if (command == "albumizerFindMissing") {
        // dialog_albumizer_find_missing_tracks: FileSearch(text, 5000).
        const std::string text = loom::base::trimmed(jstr(args, "text"));
        if (text.empty())
            return true;
        const int fseq = ++st.findSeq;
        st.findMissing = Json{{"text", text}, {"loading", true}};
        Json out = publish(m);
        out["findMissing"] = st.findMissing;
        s.m_roon.setAlbumizer(out);
        const Call c = C::fileSearch(s.m_session->remoting(), text, 5000);
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [self, life, seq, fseq, text](const CallResult &r) {
            if (!life || !self->m_session)
                return;
            EditorsState &st = state(*self);
            if (seq != st.albumizerSeq || fseq != st.findSeq || !st.albumizerModel)
                return;
            const ObjectGraph &g = self->m_session->graph();
            if (!r.success) {
                self->m_roon.notify("Error: Search could not be completed: " + r.status);
                st.findMissing = Json{{"text", text}, {"loading", false}, {"failed", true}};
            } else {
                Json rows = Json::array();
                for (const Value &v : g.decodeListReturn(r.payload)) {
                    const uint64_t to = v.get("Track").refOid();
                    if (to) {
                        self->m_session->retain(to);
                        st.findHeld.push_back(to);
                    }
                    const RoonObject *t = g.object(to);
                    const ValueMap fm = v.get("FileMetadata").toMap();
                    auto fmv = [&fm](const char *k) { const auto it = fm.find(k); return it == fm.end() ? Value() : it->second; };
                    rows.push_back(Json{{"track", std::to_string(to)},
                                        {"number", std::format("{}-{}", t ? t->field("MediaNumber").toInt() : 0, t ? t->field("TrackNumber").toInt() : 0)},
                                        {"title", fmv("Title").isValid() ? fmv("Title").toString() : (t ? t->str("Title") : std::string())},
                                        {"album", fmv("AlbumTitle").toString()}, {"artist", fmv("AlbumMainPerformer").toString()},
                                        {"path", v.get("UserVisiblePath").toString()}});
                }
                const int n = int(rows.size());
                st.findMissing = Json{{"text", text}, {"loading", false}, {"results", rows},
                                      {"countText", n >= 5000 ? std::string("Found 5000+ tracks. Try searching for something more specific.")
                                                              : n == 1 ? std::string("Displaying 1 track") : std::format("Displaying {} tracks", n)}};
            }
            Json out = publish(*st.albumizerModel);
            out["findMissing"] = st.findMissing;
            self->m_roon.setAlbumizer(out);
        }, 60000);
        return true;
    } else if (command == "albumizerAddTracks") {
        // dialog_albumizer_add_tracks: "Keep original disc numbers" (no mediaNumber), "Add tracks to disc N", a new disc.
        std::vector<uint64_t> tracks;
        for (const Json &o : asArray(jget(args, "tracks")))
            if (const RoonObject *t = g.object(juint64(o)); t && t->field("TrackId").toULongLong())
                tracks.push_back(t->oid);
        if (tracks.empty())
            return true;
        const std::optional<int> media = jint(args, "mediaNumber") > 0 ? std::optional<int>(jint(args, "mediaNumber")) : std::nullopt;
        readTracks(s, tracks, seq, [seq, media](LiveSource2 &s, std::vector<FileTrack> files, const std::string &status) {
            EditorsState &st = state(s);
            if (seq != st.albumizerSeq || !st.albumizerModel)
                return;
            if (status != "Success") {
                s.m_roon.notify("Error: Track Information could not be loaded: " + status);
                return;
            }
            addFiles(s, std::move(files), media);
            st.findMissing = Json::object();
            s.m_roon.setAlbumizer(publish(*st.albumizerModel));
        });
        return true;
    } else if (command == "albumizerSave") {
        // save: renumber first when asked ("Re-number and save"); duplicates need confirm:true ("Are you sure?" / "This album
        // has more than one track with the same disc and track numbers. Are you sure you want to save it like this?").
        compute(m);
        if (jbool(args, "renumber")) {
            const Json pub = publish(m);
            if (jbool(pub, "didReorderDiscs"))
                handleAlbumizer(s, "albumizerRenumberDiscs", Json::object());
            for (const Json &d : asArray(jget(pub, "discs")))
                if (jbool(d, "didReorderTracks"))
                    handleAlbumizer(s, "albumizerRenumberTracks", Json{{"disc", jint(d, "mediaNumber")}});
            compute(m);
        }
        if (jbool(publish(m), "hasDuplicates") && !jbool(args, "confirmDuplicates")) {
            Json out = publish(m);
            out["confirmSave"] = Json{{"title", "Are you sure?"},
                                      {"text", "This album has more than one track with the same disc and track numbers. Are you sure you want "
                                               "to save it like this?"}};
            s.m_roon.setAlbumizer(out);
            return true;
        }
        // Commit: a new album (temporary AlbumEdit id, never sent itself), every track on it with its disc and track number,
        // in disc order then track order, one Library::Edit.
        Remoting &rem = s.m_session->remoting();
        const uint64_t album = C::newEditId("AlbumEdit");
        C::LibraryEditParts parts;
        for (const AlbumizerDisc &d : m.discs)
            for (size_t i : d.tracks) {
                const AlbumizerTrack &t = m.tracks[i];
                parts.tracks.push_back(C::editStruct(rem, "TrackEdit", t.f.trackId,
                    {{"AlbumId", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<long>", {{"EditValue", Value(album)}})},
                     {"TrackNumber", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<int>", {{"EditValue", t.trackNumber()}})},
                     {"MediaNumber", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<int>", {{"EditValue", t.mediaNumber()}})}}));
            }
        if (parts.tracks.empty())
            return true;
        const uint64_t firstTrack = m.discs.front().tracks.empty() ? 0 : m.tracks[m.discs.front().tracks.front()].f.trackOid;
        Json saving = publish(m);
        saving["saving"] = true;
        s.m_roon.setAlbumizer(saving);
        const Call c = C::libraryEditParts(rem, parts);
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [self, life, seq, firstTrack](const CallResult &r) {
            if (!life || !self->m_session || seq != state(*self).albumizerSeq)
                return;
            if (!r.success) {
                self->m_roon.notify("Error: Changes could not be saved: " + r.status);
                Json out = state(*self).albumizerModel ? publish(*state(*self).albumizerModel) : Json::object();
                self->m_roon.setAlbumizer(out);
                return;
            }
            // The first track's album now is the new one (GMS_go_album_details(newalbum)).
            const RoonObject *t = self->m_session->graph().object(firstTrack);
            Json out{{"saved", true}};
            if (t && t->ref("Album")) {
                out["album"] = std::to_string(t->ref("Album"));
                // The album page opens by AlbumId (openAlbum key): the new album's, when its object has it already.
                if (const RoonObject *al = self->m_session->graph().object(t->ref("Album")); al && al->field("AlbumId").isValid())
                    out["albumKey"] = std::to_string(al->field("AlbumId").toULongLong());
            }
            self->m_roon.setAlbumizer(out);
        }, 30000);
        return true;
    } else {
        return true;
    }
    republish();
    return true;
}

} // namespace loom::daemon2
