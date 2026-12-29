// The metadata wizard (win_metadata_wizard, correction.broo; Roon.Client.Models.Correction / ConfirmationAlbum) and the
// disc identify dialog (dialog_identify_disc, DiscIdentifySession), with the file reading they share (MusicTags over
// ExtendedTrackInfo.FileTagsMulti, Correction._GetTocs). Prop `identify`; docs/ipc-protocol.md "Editors".
#include "LiveEditors2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::juint64;
namespace C = loom::intern2::calls;

// ---- MusicTags (RoonApp/Roon/MusicTags.cs), the part the Core reads back ------------------------------------------------

namespace editors {

namespace {

using Tags = std::vector<std::pair<std::string, std::string>>;   // upper-cased keys, file order

std::string first(const Tags &t, std::initializer_list<const char *> keys)
{
    for (const char *k : keys)
        for (const auto &[key, v] : t)
            if (key == k) {
                const std::string s = loom::base::trimmed(v);
                if (!s.empty())
                    return s;
            }
    return {};
}

std::optional<int> parseInt(const std::string &s)
{
    const std::string t = loom::base::trimmed(s);
    if (t.empty())
        return std::nullopt;
    return loom::base::parseInt32(t);
}

// _TryParseNumCount: "3/12" -> 3 (and 12); a part that isn't a number drops both.
std::optional<int> numberOf(const std::string &s, std::optional<int> *count = nullptr)
{
    std::vector<std::string> parts;
    for (const std::string &p : loom::base::split(s, '/'))
        if (!p.empty())
            parts.push_back(p);
    if (parts.empty())
        return std::nullopt;
    const auto n = parseInt(parts[0]);
    if (!n)
        return std::nullopt;
    if (parts.size() == 2) {
        const auto c = parseInt(parts[1]);
        if (!c)
            return std::nullopt;
        if (count)
            *count = c;
    }
    return n;
}

// _TryGetValue_ConcatMulti with the artist delimiters (";", "\n"): split, trim, distinct, " / ".
std::string concatMulti(const Tags &t, const char *key)
{
    std::vector<std::string> out;
    for (const auto &[k, v] : t) {
        if (k != key)
            continue;
        std::string cur;
        auto flush = [&] {
            const std::string x = loom::base::trimmed(cur);
            if (!x.empty() && std::find(out.begin(), out.end(), x) == out.end())
                out.push_back(x);
            cur.clear();
        };
        for (char c : v) {
            if (c == ';' || c == '\n')
                flush();
            else
                cur += c;
        }
        flush();
    }
    return loom::base::join(out, " / ");
}

// MusicTagsUtils.TryGetMediaNumberFromTitle: "Album (Disc 2)" -> "Album", 2.
std::optional<int> mediaFromTitle(std::string &album)
{
    static const std::regex re(R"((?:[(<\[{]|\b)(?:[Dd][Ii][Ss][CcKk]|[Cc][Dd])[\s-]*([\w\-]+)(?:[)>\]}]|\b))");
    std::smatch m;
    if (!std::regex_search(album, m, re))
        return std::nullopt;
    const auto n = parseInt(m[1].str());
    if (!n)
        return std::nullopt;   // the word numbers and roman numerals of the original are left out
    if (m.position(0) == 0)
        album = loom::base::trimmed(album.substr(size_t(m.length(0))));
    else
        album = loom::base::trimmed(album.substr(0, size_t(m.position(0))));
    return n;
}

// MusicTagsUtils.TryGetMediaTrackNumbersFromPath: the file name's track (and disc) number.
void numbersFromPath(const std::string &path, std::optional<int> &media, std::optional<int> &track)
{
    if (path.empty())
        return;
    const size_t slash = path.find_last_of("/\\");
    std::string stem = slash == std::string::npos ? path : path.substr(slash + 1);
    if (const size_t dot = stem.rfind('.'); dot != std::string::npos)
        stem = stem.substr(0, dot);
    static const std::regex digits(R"(^\d{1,2}$)"), lead(R"(^\s*(?:(\d{1,2})[\s_\-\.]+)?(\d{1,2})(?:\D.*)?$)");
    std::smatch m;
    if (std::regex_match(stem, digits)) {
        track = parseInt(stem);
    } else if (std::regex_match(stem, m, lead)) {
        if (m[1].length() && !media)
            media = parseInt(m[1].str());
        track = parseInt(m[2].str());
    }
    if (track && *track <= 0)
        track.reset();
    if (media && *media <= 0)
        media.reset();
}

} // namespace

Json fileTagsJson(const FileTrack &f)
{
    Json out = Json::array();
    for (const auto &[k, v] : f.fileTags)
        out.push_back(Json{{"key", k}, {"value", v}});
    return out;
}

FileTrack fileTrackOf(const ObjectGraph &g, const RoonObject &eti)
{
    FileTrack f;
    f.trackOid = eti.ref("Track");
    if (const RoonObject *t = g.object(f.trackOid)) {
        f.trackId = t->field("TrackId").toULongLong();
        f.libMedia = t->field("MediaNumber").toInt();
        f.libTrack = t->field("TrackNumber").toInt();
        f.trackTitle = t->str("Title");
    }
    f.contentSource = eti.field("ContentSource").toInt();
    f.path = eti.str("UserVisiblePath");
    if (f.path.empty())
        f.path = eti.field("PathInfo").get("UserVisiblePath").toString();
    if (const size_t slash = f.path.find_last_of("/\\"); slash != std::string::npos)
        f.directory = f.path.substr(0, slash);
    // FileTagsMulti: IList<Tuple<string, string>>, keys upper-cased (MusicTags._MakeDictionary).
    Tags tags;
    // brooexposure_BROKERExtendedTrackInfo.file_tags: FileTagsMulti.CleanFileTagsForDisplay() (RoonApp Extensions.cs: the
    // BannedFileTags, as given or upper-cased, left out), for dialog_file_tags.
    static const std::set<std::string> banned{"TIDALTRACKCOPYRIGHT", "TIDALIMPORTDATE", "QOBUZIMPORTDATE", "KKBOXIMPORTDATE", "SAMPLERATE",
                                              "BITSPERSAMPLE", "CHANNELS", "FORMAT", "FILE_SIGNATURE", "AUDIO_SIGNATURE", "COVER_SIGNATURE",
                                              "FRAMECOUNT", "COVER_SIZE", "IMAGEFILEKEYS", "LENGTHMS", "BITRATE", "LENGTH", "COVER",
                                              "ORIGINALPATH", "FORMATDETECTVERSION", "CHANNELLAYOUT"};
    for (auto [k, v] : ObjectGraph::decodeStringPairs(eti.field("FileTagsMulti").toByteArray())) {
        if (k.empty())
            continue;
        {
            std::string upper = k;
            for (char &c : upper)
                c = char(std::toupper(uint8_t(c)));
            if (!banned.contains(k) && !banned.contains(upper))
                f.fileTags.push_back({k, v});
        }
        for (char &c : k)
            c = char(std::toupper(uint8_t(c)));
        tags.push_back({std::move(k), std::move(v)});
    }
    f.title = first(tags, {"TITLE", "TIT2"});
    f.album = first(tags, {"ALBUM", "TALB"});
    f.artist = first(tags, {"ARTIST"});
    f.albumArtist = first(tags, {"ALBUMARTIST"});
    if (f.albumArtist.empty())
        for (const char *k : {"TPE2", "ALBUMARTIST", "ALBUM_ARTIST", "ALBUM ARTIST", "ARTIST", "TPE1", "PERFORMER"})
            if (f.albumArtist = concatMulti(tags, k); !f.albumArtist.empty())
                break;
    f.trackNumber = numberOf(first(tags, {"TRCK", "TRACK", "TRACKNUMBER"}));
    if (const auto clean = parseInt(first(tags, {"TRACKNUMBER"})))
        f.trackNumber = clean;
    f.mediaNumber = numberOf(first(tags, {"TPOS", "DISCNUMBER", "DISC", "MEDIA", "DISC #"}));
    if (const auto clean = parseInt(first(tags, {"MEDIANUMBER"})))
        f.mediaNumber = clean;
    if (const auto fromTitle = mediaFromTitle(f.album); fromTitle && !f.mediaNumber)
        f.mediaNumber = fromTitle;
    if (f.trackNumber && *f.trackNumber <= 0)
        f.trackNumber.reset();
    numbersFromPath(first(tags, {"ORIGINALPATH"}), f.mediaFromName, f.trackFromName);
    int64_t lengthMs = 0;
    if (const auto l = parseInt(first(tags, {"LENGTH"})); l && *l > 0)
        lengthMs = int64_t(*l) * 1000;
    for (const char *k : {"LENGTHMS", "TLEN"})
        if (const auto l = parseInt(first(tags, {k})); l && *l > 0)
            lengthMs = *l;
    const auto frames = parseInt(first(tags, {"FRAMECOUNT"})), rate = parseInt(first(tags, {"SAMPLERATE"}));
    f.bestLengthMs = frames && rate && *frames > 0 && *rate > 0 ? int64_t(1000.0 * *frames / *rate) : lengthMs;
    if (const auto c = parseInt(first(tags, {"CDSECTORLENGTH"})); c && *c > 0)
        f.cdSectorLength = c;
    std::vector<int> toc;
    for (const std::string &p : loom::base::split(first(tags, {"TOC"}), ','))
        if (const auto n = parseInt(p))
            toc.push_back(*n);
    if (toc.size() >= 2)
        f.toc = toc;
    f.tidalAlbumId = first(tags, {"TIDALALBUMID"});
    f.qobuzAlbumId = first(tags, {"QOBUZALBUMID"});
    // ToCleanTags: what is set, single values.
    auto put = [&f](const char *k, const std::string &v) {
        if (!v.empty())
            f.clean.push_back({k, v});
    };
    auto putInt = [&put](const char *k, const std::optional<int> &v) {
        if (v)
            put(k, std::to_string(*v));
    };
    putInt("CDSECTORLENGTH", f.cdSectorLength);
    putInt("TRACKNUMBER", f.trackNumber);
    putInt("TRACKNUMBERFROMFILENAME", f.trackFromName);
    putInt("MEDIANUMBERFROMFILENAME", f.mediaFromName);
    if (lengthMs > 0)
        put("LENGTHMS", std::to_string(lengthMs));
    putInt("MEDIANUMBER", f.mediaNumber);
    put("TITLE", f.title);
    put("ALBUM", f.album);
    put("ALBUMARTIST", f.albumArtist);
    put("ARTIST", f.artist);
    put("ORIGINALPATH", first(tags, {"ORIGINALPATH"}));
    put("TIDALALBUMID", f.tidalAlbumId);
    put("TIDALTRACKID", first(tags, {"TIDALTRACKID"}));
    put("QOBUZALBUMID", f.qobuzAlbumId);
    put("QOBUZTRACKID", first(tags, {"QOBUZTRACKID"}));
    put("SAMPLERATE", first(tags, {"SAMPLERATE"}));
    put("FRAMECOUNT", first(tags, {"FRAMECOUNT"}));
    if (!f.toc.empty()) {
        std::vector<std::string> parts;
        for (int n : f.toc)
            parts.push_back(std::to_string(n));
        put("TOC", loom::base::join(parts, ","));
    }
    return f;
}

std::vector<std::vector<int>> tocsOf(const std::vector<FileTrack> &files)
{
    std::vector<std::vector<int>> out;
    std::map<int, std::vector<const FileTrack *>> byDisc;
    for (const FileTrack &f : files) {
        if (!f.toc.empty())
            out.push_back(f.toc);
        byDisc[f.mediaNumber.value_or(f.mediaFromName.value_or(INT32_MIN))].push_back(&f);
    }
    for (auto &[disc, list] : byDisc) {
        // _BuildToc: the track numbers 1..n without gaps (ContiguousTrackHelper), then 150 + the sector lengths.
        std::vector<int> nums;
        for (const FileTrack *f : list)
            nums.push_back(f->trackNumber.value_or(f->trackFromName.value_or(0)));
        std::sort(nums.begin(), nums.end());
        bool contiguous = true;
        for (size_t i = 0; i < nums.size(); ++i)
            contiguous = contiguous && nums[i] == int(i) + 1;
        if (!contiguous)
            continue;
        std::stable_sort(list.begin(), list.end(), [](const FileTrack *a, const FileTrack *b) {
            return a->trackNumber.value_or(a->trackFromName.value_or(0)) < b->trackNumber.value_or(b->trackFromName.value_or(0));
        });
        std::vector<int> toc{150};
        int at = 150;
        bool ok = true;
        for (const FileTrack *f : list) {
            const int len = f->cdSectorLength ? *f->cdSectorLength : int(double(f->bestLengthMs) * 75.0 / 1000.0);
            if (len <= 0) {
                ok = false;
                break;
            }
            at += len;
            toc.push_back(at);
        }
        if (ok)
            out.push_back(toc);
    }
    return out;
}

} // namespace editors

using namespace editors;

// ---- the wizard -------------------------------------------------------------------------------------------------------

namespace {

std::map<int, std::vector<FileTrack>> &filesCache()
{
    // The identify session's files, per seq (one session at a time; the map keeps the last one).
    static std::map<int, std::vector<FileTrack>> m;
    return m;
}

Json albumRowOf(const ObjectGraph &g, const RoonObject &a)
{
    const int year = yearOfBlob(a.field("ReleaseDate")) ? yearOfBlob(a.field("ReleaseDate")) : yearOfBlob(a.field("OriginalReleaseDate"));
    Json j{{"oid", std::to_string(a.oid)}, {"albumId", a.field("AlbumId").toString()}, {"title", a.str("Title")},
           {"performedBy", plainCredits(a.str("PerformedBy"))}, {"image", imageKeyOf(g, a, "Image")}};
    if (year)
        j["year"] = year;
    // DiscEditUnit.LinkIdOf: RoonAlbumId ?? AlbumId.
    j["linkId"] = a.field("RoonAlbumId").isValid() && a.field("RoonAlbumId").toULongLong() ? a.field("RoonAlbumId").toString()
                                                                                             : a.field("AlbumId").toString();
    return j;
}

std::string mediaFormatText(const Value &v)
{
    static const char *const labels[] = {"CD release", "Digital download release", "DVD release", "SACD release",
                                         "Blu-ray release", "Cassette release", "Vinyl release", "Other release"};
    if (!v.isValid())
        return {};
    const int n = v.toInt();
    return n >= 0 && n < 8 ? labels[n] : std::string();
}

// A crude stand-in for Base's FuzzyStringCompare.CompareUnicode (not in the decompiled sources): 0..100, the share of
// matching characters by edit distance on case-folded text.
int fuzzy(const std::string &a0, const std::string &b0)
{
    const std::string a = loom::base::caseFolded(a0), b = loom::base::caseFolded(b0);
    if (a.empty() || b.empty())
        return 0;
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j)
        prev[j] = int(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = int(i);
        for (size_t j = 1; j <= b.size(); ++j)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
        std::swap(prev, cur);
    }
    const size_t len = std::max(a.size(), b.size());
    return int(100 * (len - size_t(prev[b.size()])) / len);
}

} // namespace

// The rows of the "Reorder" phase for the selected edition: ConfirmationAlbum._UpdateTrackToFileCorrespondence.
static void buildRows(Json &st, const std::vector<FileTrack> &files)
{
    const Json editions = jget(st, "editions");
    const int sel = jint(st, "selected");
    if (!editions.is_array() || sel < 0 || size_t(sel) >= editions.size())
        return;
    const Json tracks = jget(editions[size_t(sel)], "tracks");
    std::vector<int> fileOf(tracks.size(), -1);
    std::vector<int> extras;
    // Contiguous by the library numbers and as many files as tracks: positional after sorting both.
    std::map<int, std::vector<int>> byDisc;
    for (const FileTrack &f : files)
        byDisc[f.libMedia].push_back(f.libTrack);
    bool contiguous = !files.empty();
    int discNo = 1;
    for (auto &[d, ns] : byDisc) {
        std::sort(ns.begin(), ns.end());
        contiguous = contiguous && d == discNo++;
        for (size_t i = 0; i < ns.size(); ++i)
            contiguous = contiguous && ns[i] == int(i) + 1;
    }
    if (contiguous && files.size() == tracks.size()) {
        std::vector<int> fi(files.size()), ti(tracks.size());
        for (size_t i = 0; i < fi.size(); ++i)
            fi[i] = int(i), ti[i] = int(i);
        std::stable_sort(fi.begin(), fi.end(), [&](int a, int b) {
            return std::pair(files[size_t(a)].libMedia, files[size_t(a)].libTrack) < std::pair(files[size_t(b)].libMedia, files[size_t(b)].libTrack);
        });
        std::stable_sort(ti.begin(), ti.end(), [&](int a, int b) {
            return std::pair(jint(tracks[size_t(a)], "mediaNumber"), jint(tracks[size_t(a)], "trackNumber"))
                   < std::pair(jint(tracks[size_t(b)], "mediaNumber"), jint(tracks[size_t(b)], "trackNumber"));
        });
        for (size_t i = 0; i < fi.size(); ++i)
            fileOf[size_t(ti[i])] = fi[i];
    } else {
        for (size_t i = 0; i < files.size(); ++i) {
            const FileTrack &f = files[i];
            int match = -1, best = -1, bestScore = 0, sub = -1;
            for (size_t t = 0; t < tracks.size() && match < 0; ++t)
                if (fileOf[t] < 0 && jint(tracks[t], "mediaNumber") == f.libMedia && jint(tracks[t], "trackNumber") == f.libTrack)
                    match = int(t);
            if (match < 0)
                for (size_t t = 0; t < tracks.size(); ++t) {
                    if (fileOf[t] >= 0)
                        continue;
                    const std::string title = jstr(tracks[t], "title");
                    const int score = fuzzy(title, f.title);
                    if (score > bestScore) {
                        bestScore = score;
                        best = int(t);
                    }
                    const std::string hay = f.title.empty() ? f.path : f.title;
                    if (sub < 0 && !title.empty() && loom::base::containsCaseInsensitive(hay, title))
                        sub = int(t);
                }
            if (match < 0)
                match = bestScore > 50 ? best : sub;
            if (match >= 0)
                fileOf[size_t(match)] = int(i);
            else
                extras.push_back(int(i));
        }
    }
    Json rows = Json::array();
    auto fileJson = [&](int i) -> Json {
        const FileTrack &f = files[size_t(i)];
        const size_t slash = f.path.find_last_of("/\\");
        return Json{{"index", i}, {"path", f.path},
                    {"filename", slash == std::string::npos || slash + 1 == f.path.size() ? f.path : f.path.substr(slash + 1)},
                    {"title", f.title}, {"mediaNumber", f.mediaNumber ? Json(*f.mediaNumber) : f.mediaFromName ? Json(*f.mediaFromName) : Json(nullptr)},
                    {"trackNumber", f.trackNumber ? Json(*f.trackNumber) : f.trackFromName ? Json(*f.trackFromName) : Json(nullptr)},
                    {"length", int(f.bestLengthMs / 1000)}, {"fileTags", fileTagsJson(f)}};
    };
    int bad = 0;
    for (size_t t = 0; t < tracks.size(); ++t) {
        Json row{{"track", tracks[t]}, {"file", fileOf[t] >= 0 ? fileJson(fileOf[t]) : Json(nullptr)}};
        if (fileOf[t] >= 0) {
            const int diff = std::abs(int(files[size_t(fileOf[t])].bestLengthMs / 1000) - jint(tracks[t], "length"));
            row["badLength"] = diff >= 5;
        } else {
            ++bad;
        }
        rows.push_back(row);
    }
    for (int i : extras) {
        rows.push_back(Json{{"track", nullptr}, {"file", fileJson(i)}, {"editable", Json{{"mediaNumber", nullptr}, {"trackNumber", nullptr},
                                                                                           {"title", nullptr}}}});
        ++bad;
    }
    st["rows"] = rows;
    st["mismatchText"] = bad == 0 ? std::string()
                         : bad == 1 ? std::string("1 track doesn't match. If you're sure everything is in order, click Save.")
                                    : std::format("{} tracks don't match. If you're sure everything is in order, click Save.", bad);
}

// Reads the album's files (GetAlbumTrackLites, GetExtendedTrackInfo Raw) and hands them on.
void EditorsImpl::readFiles(LiveSource2 &s, uint64_t album, std::optional<int> disc, int seq,
                      std::function<void(LiveSource2 &, std::vector<FileTrack>, const std::string &status)> then)
{
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    const Call c = C::getAlbumTrackLites(album);
    s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                      [self, life, disc, seq, then](const CallResult &r) {
        if (!life || !self->m_session || seq != EditorsImpl::state(*self).identifySeq)
            return;
        const ObjectGraph &g = self->m_session->graph();
        std::vector<uint64_t> ids;
        for (const Value &v : g.decodeListReturn(r.payload))
            if (const RoonObject *t = g.object(v.refOid()); t && (!disc || t->field("MediaNumber").toInt() == *disc)) {
                ids.push_back(t->field("TrackId").toULongLong());
                self->m_session->retain(t->oid);
                EditorsImpl::state(*self).identifyHeld.push_back(t->oid);
            }
        if (!r.success || ids.empty()) {
            then(*self, {}, r.success ? std::string("Success") : r.status);
            return;
        }
        const Call e = C::getExtendedTrackInfoIds(ids, 1);
        self->m_session->call(self->m_session->serviceOid("Library"), e.service, e.method, e.types, e.args,
                              [self, life, seq, then](const CallResult &r2) {
            if (!life || !self->m_session || seq != EditorsImpl::state(*self).identifySeq)
                return;
            std::vector<uint64_t> etis;
            for (const Value &v : self->m_session->graph().decodeListReturn(r2.payload))
                if (v.isRef()) {
                    etis.push_back(v.refOid());
                    self->m_session->retain(v.refOid());
                    EditorsImpl::state(*self).identifyHeld.push_back(v.refOid());
                }
            if (!r2.success) {
                then(*self, {}, r2.status);
                return;
            }
            self->untilComplete([self, life, seq, then, etis] {
                if (!life || !self->m_session || seq != EditorsImpl::state(*self).identifySeq)
                    return true;
                const ObjectGraph &g = self->m_session->graph();
                std::vector<FileTrack> files;
                for (uint64_t o : etis) {
                    const RoonObject *x = g.object(o);
                    if (!x || !x->loaded)
                        return false;
                    files.push_back(fileTrackOf(g, *x));
                }
                then(*self, std::move(files), "Success");
                return true;
            }, 20);
        }, 30000);
    }, 20000);
}

// The search results (MetadataSearchResult.Albums) into st.list once their objects are in.
void EditorsImpl::searchInto(LiveSource2 &s, const Call &c, int seq, const std::string &mode)
{
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.m_session->call(s.m_session->serviceOid("Metadata"), c.service, c.method, c.types, c.args, [self, life, seq, mode](const CallResult &r) {
        if (!life || !self->m_session)
            return;
        EditorsState &st = EditorsImpl::state(*self);
        if (seq != st.identifySeq || jstr(st.identify, "mode") != mode)
            return;
        if (!r.success) {
            st.identify["status"] = r.status.empty() ? std::string("Failed") : r.status;
            if (mode == "autofind")
                st.identify["error"] = "Error while trying to detect your album: " + r.status;
            else
                st.identify["error"] = r.status == "NetworkError" ? "Please check your network connection and try again." : "The search failed.";
            self->m_roon.setIdentify(st.identify);
            return;
        }
        const ValueMap res = self->m_session->graph().decodeReturnValue(r.payload).toMap();
        std::vector<uint64_t> albums;
        const auto it = res.find("Albums");
        if (it != res.end())
            for (const Value &v : self->m_session->graph().decodeInlineList(it->second.toByteArray()))
                if (v.isRef()) {
                    albums.push_back(v.refOid());
                    self->m_session->retain(v.refOid());
                    st.identifyHeld.push_back(v.refOid());
                }
        self->untilComplete([self, life, seq, mode, albums] {
            if (!life || !self->m_session)
                return true;
            EditorsState &st = EditorsImpl::state(*self);
            if (seq != st.identifySeq || jstr(st.identify, "mode") != mode)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            Json list = Json::array();
            bool complete = true;
            for (uint64_t o : albums) {
                const RoonObject *a = g.object(o);
                if (!a || a->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                list.push_back(albumRowOf(g, *a));
            }
            st.identify["status"] = "Success";
            st.identify["list"] = list;
            if (list.empty() && mode != "autofind")
                st.identify["error"] = "No results found.";
            // go_phase_1: nothing found, or only the album it is already matched with: straight to the manual search.
            if (mode == "autofind" && complete) {
                const Json src = jget(st.identify, "sourceAlbumIds");
                const bool onlyItself = list.size() == 1 && src.is_array()
                                        && std::find(src.begin(), src.end(), jget(list[0], "albumId")) != src.end();
                if (list.empty() || onlyItself) {
                    EditorsImpl::handleIdentify(*self, "identifySearch", Json{{"album", jstr(st.identify, "albumHint")},
                                                                               {"artist", jstr(st.identify, "artistHint")}});
                    return true;
                }
                st.identify["hasAutoFind"] = true;
            }
            self->m_roon.setIdentify(st.identify);
            return complete;
        }, 20);
    }, 60000);
}

void EditorsImpl::clearIdentify(LiveSource2 &s)
{
    EditorsState &st = state(s);
    ++st.identifySeq;
    for (uint64_t o : st.identifyHeld)
        if (s.m_session)
            s.m_session->release(o);
    st.identifyHeld.clear();
    st.identify = Json::object();
    filesCache().clear();
    s.m_roon.setIdentify(Json::object());
}

// identifyStart {oid} (win_metadata_wizard), identifySearch {album, artist}, identifyUseFileTags {on},
// identifyChoose {oid}, identifyEdition {index}, identifyMoveFile {from, to}, identifyAddRow, identifyEditRow {row,
// mediaNumber, trackNumber, title}, identifySave, identifyRevertToTags, identifyBack, identifyClear;
// discIdentifyStart {mediaNumber}, discIdentifySearch {album, artist}, discIdentifyUseFileTags {on}, discIdentifyBack.
bool EditorsImpl::handleIdentify(LiveSource2 &s, const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"identifyStart", "identifySearch", "identifyUseFileTags", "identifyChoose", "identifyEdition",
                                            "identifyMoveFile", "identifyAddRow", "identifyEditRow", "identifySave", "identifyRevertToTags",
                                            "identifyBack", "identifyClear", "discIdentifyStart", "discIdentifySearch",
                                            "discIdentifyUseFileTags", "discIdentifyBack"};
    if (!mine.contains(command))
        return false;
    if (command == "identifyClear") {
        clearIdentify(s);
        return true;
    }
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return true;
    EditorsState &st = state(s);
    const ObjectGraph &g = s.m_session->graph();
    Remoting &rem = s.m_session->remoting();

    if (command == "identifyStart" || command == "discIdentifyStart") {
        const bool disc = command == "discIdentifyStart";
        const uint64_t oid = disc ? s.m_editOid : juint64(args, "oid");
        const RoonObject *a = g.object(oid);
        if (!a || !a->field("AlbumId").toULongLong() || (disc && s.m_editKind != "album"))
            return true;
        clearIdentify(s);
        const int seq = st.identifySeq;
        st.identifyAlbumOid = oid;
        st.identifyAlbumId = a->field("AlbumId").toULongLong();
        Json sources = Json::array();
        if (const RoonObject *sl = g.object(a->ref("SourceAlbumIds")))   // Album.SourceAlbumIds (DataList<long>)
            for (const Value &v : sl->items)
                sources.push_back(v.toString());
        const int media = jint(args, "mediaNumber");
        st.identify = Json{{"mode", disc ? "disc" : "autofind"}, {"status", "InProgress"}, {"album", albumRowOf(g, *a)},
                           {"albumHint", a->str("Title")}, {"artistHint", plainCredits(a->str("PerformedBy"))}, {"useFileTags", disc},
                           {"sourceAlbumIds", sources}};
        if (disc) {
            // DiscIdentifySession: title "Identify disc N of M", prefilled from the file tags (use_tags on by default).
            const Json info = s.m_roon.editInfo();
            const int total = int(asArray(jget(info, "discs")).size());
            st.identify["mediaNumber"] = media;
            st.identify["title"] = std::format("Identify disc {} of {}", media, total);
            st.identify["text"] = "“" + a->str("Title") + "” stays as it is and no tracks move.";
            Json linked = Json::array();
            for (const Json &d : asArray(jget(info, "discs")))
                if (jint(d, "mediaNumber") != media && jhas(d, "memberAlbumId"))
                    linked.push_back(jget(d, "memberAlbumId"));
            st.identify["linkedElsewhere"] = linked;
            st.identify["phase"] = "Loading";
            // DiscIdentifySession._Prefill (use_tags on by default): the album's performed-by and this disc's title in the files.
            st.identify["artistHint"] = plainCredits(a->str("PerformedBy"));
            st.identify["albumHint"] = std::string();
            for (const Json &d : asArray(jget(info, "discs")))
                if (jint(d, "mediaNumber") == media)
                    st.identify["albumHint"] = jstr(jget(d, "title"), "file");
        }
        s.m_roon.setIdentify(st.identify);
        readFiles(s, oid, disc ? std::optional<int>(media) : std::nullopt, seq,
                  [seq, disc, media](LiveSource2 &s, std::vector<FileTrack> files, const std::string &status) {
            EditorsState &st = state(s);
            if (seq != st.identifySeq)
                return;
            filesCache()[seq] = files;
            std::vector<C::TagDict> dicts;
            for (const FileTrack &f : files)
                dicts.push_back(f.clean);
            if (disc) {
                if (files.empty() || status != "Success") {
                    st.identify["phase"] = status == "Success" ? "Done" : "Failed";
                    st.identify["suggestions"] = Json::array({Json{{"isSet", true}}});
                    s.m_roon.setIdentify(st.identify);
                    return;
                }
                const Call c = C::metadataAutomaticSearch(tocsOf(files), dicts);
                const auto life = s.m_life.guard();
                LiveSource2 *self = &s;
                s.m_session->call(s.m_session->serviceOid("Metadata"), c.service, c.method, c.types, c.args, [self, life, seq](const CallResult &r) {
                    if (!life || !self->m_session || seq != state(*self).identifySeq)
                        return;
                    std::vector<uint64_t> albums;
                    const ValueMap res = r.success ? self->m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
                    if (const auto it = res.find("Albums"); it != res.end())
                        for (const Value &v : self->m_session->graph().decodeInlineList(it->second.toByteArray()))
                            if (v.isRef()) {
                                albums.push_back(v.refOid());
                                self->m_session->retain(v.refOid());
                                state(*self).identifyHeld.push_back(v.refOid());
                            }
                    const bool ok = r.success;
                    self->untilComplete([self, life, seq, albums, ok] {
                        if (!life || !self->m_session || seq != state(*self).identifySeq)
                            return true;
                        EditorsState &st = state(*self);
                        const ObjectGraph &g = self->m_session->graph();
                        Json sug = Json::array();
                        bool complete = true;
                        for (uint64_t o : albums) {
                            const RoonObject *a = g.object(o);
                            if (!a || a->str("Title").empty()) {
                                complete = false;
                                continue;
                            }
                            Json row = albumRowOf(g, *a);
                            const Json linked = jget(st.identify, "linkedElsewhere");
                            row["linkedElsewhere"] = linked.is_array() && std::find(linked.begin(), linked.end(), jget(row, "linkId")) != linked.end();
                            sug.push_back(row);
                        }
                        sug.push_back(Json{{"isSet", true}});   // "This is the set you are editing. ..."
                        st.identify["suggestions"] = sug;
                        st.identify["phase"] = ok ? "Done" : "Failed";
                        st.identify["noSuggestions"] = ok && sug.size() == 1;
                        self->m_roon.setIdentify(st.identify);
                        return complete;
                    }, 20);
                }, 60000);
                return;
            }
            if (status != "Success") {
                st.identify["status"] = status;
                st.identify["error"] = "Error while trying to detect your album: " + status;
                s.m_roon.setIdentify(st.identify);
                return;
            }
            searchInto(s, C::metadataAutomaticSearch(tocsOf(files), dicts), seq, "autofind");
        });
        return true;
    }
    const int seq = st.identifySeq;
    const bool disc = jstr(st.identify, "mode") == "disc";
    if (command == "identifySearch" || command == "discIdentifySearch") {
        const std::string album = loom::base::trimmed(jstr(args, "album")), artist = loom::base::trimmed(jstr(args, "artist"));
        st.identify["albumHint"] = album;
        st.identify["artistHint"] = artist;
        if (disc) {
            if (album.empty()) {   // back_to_suggestions
                st.identify.erase("results");
                st.identify["showingResults"] = false;
                s.m_roon.setIdentify(st.identify);
                return true;
            }
            st.identify["showingResults"] = true;
            st.identify["searchPhase"] = "Loading";
            s.m_roon.setIdentify(st.identify);
            const Call c = C::metadataUserSearch(album, artist.empty() ? std::nullopt : std::optional<std::string>(artist));
            const auto life = s.m_life.guard();
            LiveSource2 *self = &s;
            s.m_session->call(s.m_session->serviceOid("Metadata"), c.service, c.method, c.types, c.args, [self, life, seq](const CallResult &r) {
                if (!life || !self->m_session || seq != state(*self).identifySeq)
                    return;
                std::vector<uint64_t> albums;
                const ValueMap res = r.success ? self->m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
                if (const auto it = res.find("Albums"); it != res.end())
                    for (const Value &v : self->m_session->graph().decodeInlineList(it->second.toByteArray()))
                        if (v.isRef()) {
                            albums.push_back(v.refOid());
                            self->m_session->retain(v.refOid());
                            state(*self).identifyHeld.push_back(v.refOid());
                        }
                const bool ok = r.success;
                self->untilComplete([self, life, seq, albums, ok] {
                    if (!life || !self->m_session || seq != state(*self).identifySeq)
                        return true;
                    EditorsState &st = state(*self);
                    const ObjectGraph &g = self->m_session->graph();
                    Json list = Json::array();
                    bool complete = true;
                    for (uint64_t o : albums) {
                        const RoonObject *a = g.object(o);
                        if (!a || a->str("Title").empty()) {
                            complete = false;
                            continue;
                        }
                        Json row = albumRowOf(g, *a);
                        const Json linked = jget(st.identify, "linkedElsewhere");
                        row["linkedElsewhere"] = linked.is_array() && std::find(linked.begin(), linked.end(), jget(row, "linkId")) != linked.end();
                        list.push_back(row);
                    }
                    st.identify["results"] = list;
                    st.identify["searchPhase"] = ok ? "Done" : "Failed";
                    if (!ok)
                        st.identify["error"] = "The search failed.";
                    else if (list.empty())
                        st.identify["error"] = "No albums found. Try fewer words.";
                    else
                        st.identify.erase("error");
                    self->m_roon.setIdentify(st.identify);
                    return complete;
                }, 20);
            }, 60000);
            return true;
        }
        // dosearch: something to search for, else "Search for an album or artist.".
        st.identify["mode"] = "search";
        st.identify.erase("error");
        st.identify["list"] = nullptr;
        if (album.empty() && artist.empty()) {
            st.identify["searchStatus"] = "NoTerms";
            st.identify["error"] = "Search for an album or artist.";
            s.m_roon.setIdentify(st.identify);
            return true;
        }
        st.identify["searchStatus"] = "Good";
        st.identify["status"] = "InProgress";
        s.m_roon.setIdentify(st.identify);
        // find_alternatives_with_hint: no album -> NotImplemented (Roon's "search by artist only" is not there either).
        if (album.empty()) {
            st.identify["status"] = "NotImplemented";
            st.identify["error"] = "No results found.";
            s.m_roon.setIdentify(st.identify);
            return true;
        }
        searchInto(s, C::metadataUserSearch(album, artist.empty() ? std::nullopt : std::optional<std::string>(artist)), seq, "search");
        return true;
    }
    if (command == "discIdentifyUseFileTags") {
        // toggle_tags: on = the album's performed-by and the disc's title in the files, off = both empty; then the search
        // again when one is showing.
        const bool on = jbool(args, "on");
        st.identify["useFileTags"] = on;
        std::string artist, album;
        if (on) {
            if (const RoonObject *a = g.object(st.identifyAlbumOid))
                artist = plainCredits(a->str("PerformedBy"));
            for (const Json &d : asArray(jget(s.m_roon.editInfo(), "discs")))
                if (jint(d, "mediaNumber") == jint(st.identify, "mediaNumber"))
                    album = jstr(jget(d, "title"), "file");
        }
        st.identify["albumHint"] = album;
        st.identify["artistHint"] = artist;
        s.m_roon.setIdentify(st.identify);
        if (jbool(st.identify, "showingResults"))
            handleIdentify(s, "discIdentifySearch", Json{{"album", album}, {"artist", artist}});
        return true;
    }
    if (command == "identifyUseFileTags") {
        // get_tag_hints: the album artist and album most of the files agree on (MajorityVote).
        const bool on = jbool(args, "on");
        st.identify["useFileTags"] = on;
        const auto fc = filesCache().find(seq);
        std::string artist, album;
        if (on && fc != filesCache().end()) {
            std::map<std::string, int> va, vb;
            for (const FileTrack &f : fc->second) {
                if (!f.albumArtist.empty())
                    ++va[f.albumArtist];
                if (!f.album.empty())
                    ++vb[f.album];
            }
            auto top = [](const std::map<std::string, int> &m) {
                std::string best;
                int n = 0;
                for (const auto &[k, c] : m)
                    if (c > n)
                        best = k, n = c;
                return best;
            };
            artist = top(va);
            album = top(vb);
        } else if (!on) {
            const RoonObject *a = g.object(st.identifyAlbumOid);
            album = disc ? std::string() : (a ? a->str("Title") : std::string());
            artist = disc ? std::string() : (a ? plainCredits(a->str("PerformedBy")) : std::string());
        }
        st.identify["albumHint"] = album;
        st.identify["artistHint"] = artist;
        s.m_roon.setIdentify(st.identify);
        if ((jstr(st.identify, "mode") == "search") || (disc && jbool(st.identify, "showingResults")))
            handleIdentify(s, disc ? "discIdentifySearch" : "identifySearch", Json{{"album", album}, {"artist", artist}});
        return true;
    }
    if (command == "identifyBack" || command == "discIdentifyBack") {
        if (disc) {
            st.identify.erase("results");
            st.identify["showingResults"] = false;
        } else if (jstr(st.identify, "mode") == "reorder") {
            st.identify["mode"] = jbool(st.identify, "fromSearch") ? "search" : "autofind";
        } else if (jstr(st.identify, "mode") == "search" && jbool(st.identify, "hasAutoFind")) {
            st.identify["mode"] = "autofind";
        }
        s.m_roon.setIdentify(st.identify);
        return true;
    }
    if (command == "identifyChoose") {
        // go_phase_3: confirm_alternative -> GetMatchingEditions(the chosen album's AlbumId, the files' clean tags).
        const RoonObject *m = g.object(juint64(args, "oid"));
        const auto fc = filesCache().find(seq);
        if (!m || fc == filesCache().end())
            return true;
        st.identify["fromSearch"] = jstr(st.identify, "mode") == "search";
        st.identify["mode"] = "reorder";
        st.identify["status"] = "InProgress";
        st.identify["chosen"] = albumRowOf(g, *m);
        s.m_roon.setIdentify(st.identify);
        std::vector<C::TagDict> dicts;
        for (const FileTrack &f : fc->second)
            dicts.push_back(f.clean);
        const Call c = C::metadataGetMatchingEditions(m->field("AlbumId").toULongLong(), dicts);
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        s.m_session->call(s.m_session->serviceOid("Metadata"), c.service, c.method, c.types, c.args, [self, life, seq](const CallResult &r) {
            if (!life || !self->m_session || seq != state(*self).identifySeq)
                return;
            EditorsState &st = state(*self);
            if (!r.success) {
                st.identify["status"] = r.status;
                self->m_roon.setIdentify(st.identify);
                return;
            }
            const ValueList eds = self->m_session->graph().decodeListReturn(r.payload);
            std::vector<uint64_t> refs;
            for (const Value &e : eds)
                for (const char *k : {"Album"})
                    if (e.get(k).isRef())
                        refs.push_back(e.get(k).refOid());
            for (const Value &e : eds)
                for (const Value &t : self->m_session->graph().decodeInlineList(e.get("Tracks").toByteArray()))
                    if (t.isRef())
                        refs.push_back(t.refOid());
            for (uint64_t o : refs) {
                self->m_session->retain(o);
                st.identifyHeld.push_back(o);
            }
            self->untilComplete([self, life, seq, eds] {
                if (!life || !self->m_session || seq != state(*self).identifySeq)
                    return true;
                EditorsState &st = state(*self);
                const ObjectGraph &g = self->m_session->graph();
                std::vector<std::pair<int, Json>> list;
                for (const Value &e : eds) {
                    Json tracks = Json::array();
                    for (const Value &t : g.decodeInlineList(e.get("Tracks").toByteArray())) {
                        const RoonObject *to = g.object(t.refOid());
                        if (!to)
                            return false;
                        tracks.push_back(Json{{"oid", std::to_string(to->oid)}, {"trackId", to->field("TrackId").toString()},
                                              {"mediaNumber", to->field("MediaNumber").toInt()}, {"trackNumber", to->field("TrackNumber").toInt()},
                                              {"title", to->str("Title")}, {"length", to->field("Length").toInt()}});
                    }
                    std::vector<std::string> labels;
                    for (const Value &l : g.decodeInlineList(e.get("ReleaseLabels").toByteArray(), PropType::String))
                        labels.push_back(l.toString());
                    const RoonObject *al = g.object(e.get("Album").refOid());
                    Json ed{{"confidence", e.get("Confidence").toInt()}, {"releaseDate", nullDateText(e.get("ReleaseDate"))},
                            {"releaseTitle", e.get("ReleaseTitle").toString()}, {"labels", loom::base::join(labels, ", ")},
                            {"format", mediaFormatText(e.get("ReleaseMediaFormat"))}, {"tracks", tracks},
                            {"performedBy", al ? plainCredits(al->str("PerformedBy")) : std::string()},
                            {"metadataAlbumId", e.get("AlbumEditionId").isValid() ? e.get("AlbumEditionId").toString()
                                                                                   : (al ? al->field("AlbumId").toString() : std::string())}};
                    list.push_back({e.get("Confidence").toInt(), ed});
                }
                std::stable_sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
                Json editions = Json::array();
                for (auto &[c, e] : list)
                    editions.push_back(e);
                st.identify["editions"] = editions;
                st.identify["selected"] = 0;
                st.identify["status"] = editions.empty() ? "NotFound" : "Success";
                const int n = int(editions.size());
                st.identify["header"] = n == 1 ? std::string("We found 1 different edition of This album")
                                               : std::format("We found {} different editions of This album", n);
                const auto fc = filesCache().find(seq);
                if (fc != filesCache().end())
                    buildRows(st.identify, fc->second);
                self->m_roon.setIdentify(st.identify);
                return true;
            }, 20);
        }, 60000);
        return true;
    }
    const auto fc = filesCache().find(seq);
    if (command == "identifyEdition") {
        // "x of y": another edition rebuilds the rows (moves and typed rows are lost, as in Roon).
        const int n = int(asArray(jget(st.identify, "editions")).size());
        if (n == 0 || fc == filesCache().end())
            return true;
        st.identify["selected"] = ((jint(args, "index") % n) + n) % n;
        buildRows(st.identify, fc->second);
        s.m_roon.setIdentify(st.identify);
        return true;
    }
    if (command == "identifyMoveFile" || command == "identifyAddRow" || command == "identifyEditRow") {
        Json rows = asArray(jget(st.identify, "rows"));
        if (command == "identifyMoveFile") {
            // ConfirmationAlbum.move_file: the files move, the tracks stay.
            const int from = jint(args, "from"), to = jint(args, "to");
            if (from < 0 || to < 0 || size_t(from) >= rows.size() || size_t(to) >= rows.size())
                return true;
            std::vector<Json> files;
            for (const Json &r : rows)
                files.push_back(jget(r, "file"));
            Json f = files[size_t(from)];
            files.erase(files.begin() + from);
            files.insert(files.begin() + to, f);
            for (size_t i = 0; i < rows.size(); ++i)
                rows[i]["file"] = files[i];
        } else if (command == "identifyAddRow") {
            rows.push_back(Json{{"track", nullptr}, {"file", nullptr}, {"editable", Json{{"mediaNumber", nullptr}, {"trackNumber", nullptr},
                                                                                          {"title", nullptr}}}});
        } else {
            const int row = jint(args, "row");
            if (row < 0 || size_t(row) >= rows.size() || !jget(rows[size_t(row)], "track").is_null())
                return true;   // a row with a metadata track can't be typed into
            for (const char *k : {"mediaNumber", "trackNumber", "title"})
                if (jhas(args, k))
                    rows[size_t(row)]["editable"][k] = jget(args, k);
        }
        st.identify["rows"] = rows;
        s.m_roon.setIdentify(st.identify);
        return true;
    }
    if (command == "identifySave") {
        // ConfirmationAlbum.method_commit: the album points at the edition, each file's track at its metadata track (or the
        // typed title / numbers); rows without a file are dropped.
        const Json eds = asArray(jget(st.identify, "editions"));
        const int sel = jint(st.identify, "selected");
        if (eds.empty() || fc == filesCache().end() || sel < 0 || size_t(sel) >= eds.size())
            return true;
        C::LibraryEditParts parts;
        const uint64_t metaAlbum = loom::base::parseUInt64(jstr(eds[size_t(sel)], "metadataAlbumId")).value_or(0);
        parts.albums.push_back(C::editStruct(rem, "AlbumEdit", st.identifyAlbumId,
                                             {{"MetadataAlbumId", buildStruct(rem, "Sooloos.Broker.Api.EditOptionalVal<long>",
                                                                              {{"ClearBaseValue", false}, {"EditValue", Value(metaAlbum)}})}},
                                             true));
        for (const Json &r : asArray(jget(st.identify, "rows"))) {
            const Json file = jget(r, "file");
            if (file.is_null())
                continue;
            const int idx = jint(file, "index");
            if (idx < 0 || size_t(idx) >= fc->second.size())
                continue;
            std::vector<C::Member> ms;
            if (!jget(r, "track").is_null()) {
                ms.push_back({"MetadataTrackId", buildStruct(rem, "Sooloos.Broker.Api.EditOptionalVal<long>",
                                                             {{"EditValue", Value(juint64(jget(r, "track"), "trackId"))}})});
            } else {
                const Json e = jget(r, "editable");
                if (!jstr(e, "title").empty())
                    ms.push_back({"Title", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredRef<string>", {{"EditValue", jstr(e, "title")}})});
                if (!jget(e, "mediaNumber").is_null())
                    ms.push_back({"MediaNumber", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<int>", {{"EditValue", jint(e, "mediaNumber")}})});
                if (!jget(e, "trackNumber").is_null())
                    ms.push_back({"TrackNumber", buildStruct(rem, "Sooloos.Broker.Api.EditRequiredVal<int>", {{"EditValue", jint(e, "trackNumber")}})});
            }
            parts.tracks.push_back(C::editStruct(rem, "TrackEdit", fc->second[size_t(idx)].trackId, ms, true));
        }
        st.identify["saving"] = true;
        s.m_roon.setIdentify(st.identify);
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        const Call c = C::libraryEditParts(rem, parts);
        s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [self, life, seq](const CallResult &r) {
            if (!life || !self->m_session || seq != state(*self).identifySeq)
                return;
            EditorsState &st = state(*self);
            st.identify.erase("saving");
            if (r.success) {
                st.identify["saved"] = true;
            } else {
                st.identify["error"] = "Error Saving changes. Please try again later.";
                self->m_roon.notify("Error Saving changes. Please try again later.");
            }
            self->m_roon.setIdentify(st.identify);
        }, 30000);
        return true;
    }
    if (command == "identifyRevertToTags") {
        // maybe_revert_to_tags, "Use basic File information": Correction.method_disable_enhanced_metadata.
        if (!st.identifyAlbumId || fc == filesCache().end())
            return true;
        C::LibraryEditParts parts;
        parts.albums.push_back(C::editStruct(rem, "AlbumEdit", st.identifyAlbumId,
                                             {{"MetadataAlbumId", buildStruct(rem, "Sooloos.Broker.Api.EditOptionalVal<long>",
                                                                              {{"ClearBaseValue", true}, {"ClearEdits", true}})}},
                                             true));
        for (const FileTrack &f : fc->second)
            parts.tracks.push_back(C::editStruct(rem, "TrackEdit", f.trackId,
                                                 {{"MetadataTrackId", buildStruct(rem, "Sooloos.Broker.Api.EditOptionalVal<long>",
                                                                                  {{"ClearBaseValue", true}, {"ClearEdits", true}})}},
                                                 true));
        const auto life = s.m_life.guard();
        LiveSource2 *self = &s;
        const Call c = C::libraryEditParts(rem, parts);
        s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [self, life, seq](const CallResult &r) {
            if (!life || !self->m_session || seq != state(*self).identifySeq)
                return;
            EditorsState &st = state(*self);
            if (r.success)
                st.identify["saved"] = true;
            else
                st.identify["error"] = "Error Saving changes. Please try again later.";
            self->m_roon.setIdentify(st.identify);
        }, 30000);
        return true;
    }
    return true;
}

} // namespace loom::daemon2
