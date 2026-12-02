// LiveSource2: Roon's library browsers beyond the first version (docs/roon-parity.md backend batch 4, docs/ipc-protocol.md
// "Library browsers"): type-to-jump and the scroll bubble (Virtual*Query AlphaNavNextChars / AlphaNavIndexOf / AlphaIndexOf /
// NumericIndexOf and the query's Sections), the genre tree of the Focus genres dialog, the genre page one-boxes of classical
// music, smart playlist editing (Playlists::UpdatePlaylist), playlist folder moves (Playlists::MoveFolder), copying playlists
// into a folder and the folder page's heart and ban. Reads, except what the user's click runs.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "PageProps2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/BrowserFocus.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/Session.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/Unicode.h"

#include <format>
#include <map>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jint;
using loom::base::jstr;

namespace {

// A smart playlist's AlbumCriteria / TrackCriteria as the browser view that produces it (albumsView / browserViews.tracks:
// {filter, favorites, focus: [{column, id, text, exclude, min?, max?}], modes}): the inverse of focusCriteria
// (AlbumFocus.cpp), as Roon's AlbumFocus / TrackFocus(criteria) constructors rebuild the focus for "Edit Focus".
Json criteriaView(const ObjectGraph &g, const ValueMap &m, bool track)
{
    auto get = [&m](const std::string &k) { const auto it = m.find(k); return it == m.end() ? Value() : it->second; };
    // An IList member of the value struct: an inline list blob (decodeInlineList, as the editors read theirs), else a list Value.
    auto items = [&](const std::string &k, PropType t) {
        const Value v = get(k);
        if (v.isRef())
            if (const RoonObject *o = g.object(v.refOid()))
                return o->items;
        if (ValueList l = v.toList(); !l.empty())
            return l;
        const loom::base::Bytes b = v.toByteArray();
        return b.empty() ? ValueList() : g.decodeInlineList(b, t);
    };
    Json focus = Json::array();
    auto add = [&focus](const std::string &col, const std::string &id, const std::string &text, bool ex) {
        focus.push_back(Json{{"column", col}, {"id", id}, {"text", text}, {"exclude", ex}});
    };
    for (const bool ex : {false, true}) {
        const std::string p = ex ? "Exclude" : "Require";
        for (const auto &[member, col] : {std::pair<const char *, const char *>{"Genres", "genres"}, {"Labels", "labels"},
                                          {"ChannelLayout", "channels"}})
            for (const Value &v : items(p + member, PropType::String))
                add(col, v.toString(), v.toString(), ex);
        for (const auto &[member, col] : {std::pair<const char *, const char *>{"Performers", "performers"}, {"Composers", "composers"},
                                          {"Production", "production"}, {"Locations", "storage"}, {"Tags", "tags"}})
            for (const Value &v : items(p + member, PropType::Object)) {
                const uint64_t oid = v.isRef() ? v.refOid() : v.toULongLong();
                const RoonObject *o = g.object(oid);
                add(col, std::to_string(oid), o ? (o->str("Name").empty() ? o->str("Title") : performerName(*o)) : std::string(), ex);
            }
        for (const auto &[member, col] : {std::pair<const char *, const char *>{"Types", "types"}, {"FileFormats", "format"},
                                          {"SampleRates", "samplerate"}, {"BitsPerSample", "bitdepth"}})
            if (!track || std::string(col) != "types")
                for (const Value &v : items(p + member, PropType::Int))
                    add(col, std::to_string(v.toInt()), std::to_string(v.toInt()), ex);
        if (get(p + "IsPick").toBool())
            add("rating", "picks", "Picks", ex);
        int minRating = 11;
        for (const Value &v : items(p + "Ratings", PropType::Int))
            minRating = std::min(minRating, v.toInt());
        if (minRating <= 10)
            add("rating", std::to_string(minRating), std::to_string(minRating), ex);
        if (const Value v = get(p + "InTheMostPlayedN"); v.isValid() && !v.isNull())
            add("mostplayed", std::to_string(v.toInt()), std::to_string(v.toInt()), ex);
        if (const Value v = get(p + "PlayedInLastNDays"); v.isValid() && !v.isNull())
            add("played", std::to_string(v.toInt()), std::to_string(v.toInt()), ex);
        if (const Value v = get(p + "ImportedInLastNDays"); v.isValid() && !v.isNull())
            add("added", std::to_string(v.toInt()), std::to_string(v.toInt()), ex);
        static const std::vector<std::pair<const char *, const char *>> other = {
            {"IsMQA", "mqa"}, {"IsLive", "live"}, {"IsCompilation", "compilation"}, {"IsBootleg", "bootleg"}, {"HasLyrics", "lyrics"}};
        for (const auto &[member, id] : other)
            if (get(p + member).toBool())
                add("other", id, id, ex);
        static const std::vector<std::pair<const char *, const char *>> inspector = {
            {"IsExportSupported", "exportable"}, {"IsBanned", "banned"}, {"IsIdentified", "identified"}, {"HasCorruptTracks", "corrupt"},
            {"IsCorrupt", "corrupt"}, {"MultipleFileFormats", "multiformat"}, {"ContiguousTracks", "contiguous"}, {"HasGenres", "hasgenres"},
            {"HasMainImage", "hascover"}, {"HasDate", "hasdate"}, {"HasBackCover", "backcover"}, {"HasLinerNotes", "linernotes"},
            {"HasPdf", "pdf"}, {"HasAdditionalImages", "images"}, {"IsAvailableTrack", "available"}, {"IsAvailable", "available"}};
        for (const auto &[member, id] : inspector)
            if (get(p + member).toBool())
                add("inspector", id, id, ex);
        static const char *sizes[] = {"small", "medium", "large"};
        for (const Value &v : items(p + "MainImageSizes", PropType::Int))
            if (v.toInt() >= 0 && v.toInt() < 3)
                add("inspector", sizes[v.toInt()], sizes[v.toInt()], ex);
    }
    if (get("RequireDuplicates").toBool())
        add("inspector", "duplicates", "duplicates", false);
    if (get("RequireHidden").toBool())
        add("inspector", "hidden", "hidden", false);
    // NullDate members: flexInt(year << 16 | month << 8 | day).
    auto year = [&get](const char *k) {
        const loom::base::Bytes b = get(k).toByteArray();
        if (b.empty())
            return 0;
        BinaryReader r(b);
        return int(r.flexInt() >> 16);
    };
    if (const int lo = year("MinDate"), hi = year("MaxDate"); lo || hi) {
        Json f{{"column", "decade"}, {"id", std::to_string(lo ? lo / 10 * 10 : hi / 10 * 10)}, {"exclude", get("InvertDateRange").toBool()}};
        f["min"] = lo;
        f["max"] = hi;
        f["text"] = lo == hi ? std::to_string(lo) : std::format("{}–{}", lo, hi);
        focus.push_back(f);
    }
    for (const auto &[lo, hi, col] : {std::tuple<const char *, const char *, const char *>{"MinTrackCount", "MaxTrackCount", "trackcount"},
                                      {"MinMediaCount", "MaxMediaCount", "disccount"}, {"MinLossyBitRate", "MaxLossyBitRate", "bitrate"}})
        if (get(lo).isValid() || get(hi).isValid())
            focus.push_back(Json{{"column", col}, {"id", col}, {"text", col}, {"exclude", false},
                                 {"min", get(lo).toInt()}, {"max", get(hi).toInt()}});
    Json modes = Json::object();
    for (const auto &[member, col] : {std::pair<const char *, const char *>{"GenresMode", "genres"}, {"PerformersMode", "performers"},
                                      {"ComposersMode", "composers"}, {"ProductionMode", "production"}, {"LabelsMode", "labels"}})
        if (get(member).isValid())
            modes[col] = get(member).toInt() == 1 ? "any" : "all";
    return Json{{"filter", get("TextFilter").toString()}, {"favorites", get("RequireIsFavorite").toBool()},
                {"focus", focus}, {"modes", modes}};
}

// Roon's IJumpTo.JumpType per browser and sort (AlbumFocus / PerformerFocus / TrackFocus / WorkFocus / HistoryFocus): string,
// date, numeric, timelength, number (WorkFocus' PerformanceCount: not "numeric", so it takes the string path) or none.
std::string jumpType(const std::string &page, const std::string &sort)
{
    static const std::map<std::string, std::map<std::string, std::string>> t = {
        {"albums", {{"artist", "string"}, {"added", "date"}, {"date", "date"}, {"most_played", "numeric"}, {"title", "string"},
                    {"random", "none"}}},
        {"artists", {{"name", "string"}, {"albums", "numeric"}, {"most_played", "numeric"}}},
        {"composers", {{"name", "string"}, {"works", "numeric"}, {"most_played", "numeric"}}},
        {"tracks", {{"title", "string"}, {"date", "date"}, {"plays", "numeric"}, {"last_played", "numeric"},
                    {"album_artist", "string"}, {"album", "string"}, {"length", "timelength"}, {"added", "date"},
                    {"path", "string"}, {"dynamic_range", "numeric"}, {"format", "string"}, {"artist", "string"},
                    {"composer", "string"}, {"track_number", "numeric"}, {"random", "none"}}},
        // WorkFocus.JumpType has no Form: Roon throws there ("unknown order"), so the jump does nothing.
        {"works", {{"date", "date"}, {"composer", "string"}, {"title", "string"}, {"instrumentation", "string"},
                   {"period", "string"}, {"recordings", "number"}, {"form", "none"}}},
        {"history", {{"", "date"}}},
    };
    const auto p = t.find(page);
    if (p == t.end())
        return "none";
    if (page == "history")
        return "date";
    const auto s = p->second.find(sort);
    return s == p->second.end() ? std::string("none") : s->second;
}

bool allDigits(const std::string &s)
{
    for (char c : s)
        if (c < '0' || c > '9')
            return false;
    return true;
}

} // namespace

struct LiveSource2::BrowseState {
    int jumpSeq = 0;
    int navSeq = 0;
    int sectionsSeq = 0;
    int genreTreeSeq = 0;
    std::vector<uint64_t> genreTreeHeld;
};

LiveSource2::BrowseState &LiveSource2::browse2()
{
    if (!m_browse2)
        m_browse2 = std::make_shared<BrowseState>();
    return *m_browse2;
}

// browserSections {page, jumpType, sections: [{label, shortLabel, count, start}]}: the query's Sections (VirtualQuery.Sections,
// DataList<VirtualQuerySection>), what Roon's scroll bubble and ruler show (dynamiclist.broo), with each section's first row.
void LiveSource2::publishBrowserSections(const std::string &page)
{
    PagedQuery2 *q = page == "folder" ? m_folderItems.get() : browserQuery(page);
    const int seq = ++browse2().sectionsSeq;
    const auto life = m_life.guard();
    untilComplete([this, life, seq, page, q] {
        if (!life || seq != browse2().sectionsSeq)
            return true;
        const ObjectGraph &g = m_session->graph();
        const RoonObject *query = q ? g.object(q->queryOid()) : nullptr;
        if (!query)
            return false;
        const uint64_t list = query->ref("Sections");
        const RoonObject *l = g.object(list);
        if (list && !l)
            return false;
        Json sections = Json::array();
        int start = 0;
        static const ValueList none;
        for (const Value &s : l ? l->items : none) {
            const int n = s.get("ItemCount").toInt();
            sections.push_back(Json::object({{"label", s.get("Label").toString()}, {"shortLabel", s.get("ShortLabel").toString()},
                                             {"count", n}, {"start", start}}));
            start += n;
        }
        const std::string sort = page == "history" ? std::string() : jstr(m_roon.sortFor(page), "key");
        const std::string jt = jumpType(page, sort);
        // $dynamiclist_usedatestylefontforbubble: the Date and ImportDate sorts draw the bubble as a date.
        pset(m_roon, "browserSections", Json::object({{"page", page}, {"jumpType", jt}, {"dateBubble", jt == "date"},
                                                      {"sections", sections}}));
        return true;
    }, 20);
}

bool LiveSource2::handleBrowseCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine = {
        "browserSections", "browserAlphaNav", "browserAlphaNavJump", "browserJump", "genreTree", "playlistFolderMove",
        "copyPlaylistToFolder", "updateSmartPlaylist", "smartPlaylistFocus", "smartPlaylistEdit", "folderHeart", "openGenre",
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return command != "openGenre";
    BrowseState &b = browse2();
    const auto life = m_life.guard();
    const std::string page = jstr(args, "page");
    PagedQuery2 *q = page == "folder" ? m_folderItems.get() : browserQuery(page);

    if (command == "browserSections") {
        publishBrowserSections(page);
        return true;
    }
    // The alpha_nav strip: the letters that can follow `prefix` with their counts ("No suggestions available" when none).
    if (command == "browserAlphaNav") {
        const std::string prefix = jstr(args, "prefix");
        const int seq = ++b.navSeq;
        if (!q || !q->queryOid()) {
            pset(m_roon, "browserAlphaNav", Json::object({{"page", page}, {"prefix", prefix}, {"chars", Json::array()}}));
            return true;
        }
        const Call c = calls::alphaNavNextChars(q->queryType(), prefix);
        m_session->call(q->queryOid(), c.service, c.method, c.types, c.args, [this, life, seq, page, prefix](const CallResult &r) {
            if (!life || seq != browse2().navSeq)
                return;
            Json chars = Json::array();
            if (r.success)
                for (const Value &h : m_session->graph().decodeListReturn(r.payload)) {
                    const Value v = h.isRef() ? Value() : h;
                    const RoonObject *o = h.isRef() ? m_session->graph().object(h.refOid()) : nullptr;
                    const int ch = o ? o->field("Value").toInt() : v.get("Value").toInt();
                    const int count = o ? o->field("Count").toInt() : v.get("Count").toInt();
                    if (ch <= 0)
                        continue;
                    std::string s;
                    loom::base::appendUtf8(s, char32_t(ch));
                    chars.push_back(Json::object({{"char", loom::base::toUpperUnicode(s)}, {"count", count}}));
                }
            pset(m_roon, "browserAlphaNav", Json::object({{"page", page}, {"prefix", prefix}, {"chars", chars},
                                                          {"empty", chars.empty() ? "No suggestions available" : ""},
                                                          {"status", r.success ? "ok" : r.status}}));
        }, 15000);
        return true;
    }
    // Jumps: browserAlphaNavJump {page, prefix} (a letter path of the strip: AlphaNavIndexOf) and browserJump {page, text}
    // (typed text, Roon's VirtualBrowser.JumpTo by the sort's jump type). Result: browserJump {page, text, index}; index -1 =
    // nothing to jump to; jumpType none answers with Roon's "Can't jump" alert texts.
    if (command == "browserAlphaNavJump" || command == "browserJump") {
        const std::string text = command == "browserJump" ? jstr(args, "text") : jstr(args, "prefix");
        const int seq = ++b.jumpSeq;
        const std::string sort = page == "history" ? std::string() : jstr(m_roon.sortFor(page), "key");
        const std::string jt = jumpType(page, sort);
        auto answer = [this, page, text](int index, const std::string &status) {
            pset(m_roon, "browserJump", Json::object({{"page", page}, {"text", text}, {"index", index}, {"status", status}}));
        };
        if (command == "browserJump" && jt == "none") {
            pset(m_roon, "browserJump", Json::object({{"page", page}, {"text", text}, {"index", -1}, {"status", "cannotJump"},
                                                      {"title", "Can't jump"},
                                                      {"message", "You can't quick jump using this sort method."}}));
            return true;
        }
        if (!q || !q->queryOid()) {
            answer(-1, "noQuery");
            return true;
        }
        Call c;
        if (command == "browserAlphaNavJump") {
            c = calls::alphaNavIndexOf(q->queryType(), text);
        } else if (jt == "date") {
            // "1990" -> "1990/01", "199" -> "1990/01", "1990/5" -> "1990/05"; anything else is no jump.
            std::string s = text;
            size_t sep = std::string::npos;
            for (size_t i = 0; i < s.size(); ++i)
                if (s[i] < '0' || s[i] > '9') {
                    if ((s[i] != '/' && s[i] != '\\' && s[i] != '-') || sep != std::string::npos) {
                        answer(-1, "invalid");
                        return true;
                    }
                    sep = i;
                }
            if (sep == std::string::npos) {
                if (s.size() > 4) {
                    answer(-1, "invalid");
                    return true;
                }
                while (s.size() < 4)
                    s += "0";
                s += "/01";
            } else {
                std::string y = s.substr(0, sep), m = s.substr(sep + 1);
                if (y.size() > 4 || m.size() > 2 || y.empty()) {
                    answer(-1, "invalid");
                    return true;
                }
                if (m.empty())
                    m = "01";
                while (y.size() < 4)
                    y += "0";
                while (m.size() < 2)
                    m = "0" + m;
                s = y + "/" + m;
            }
            c = calls::alphaIndexOf(q->queryType(), s, 0);   // FirstGreaterThanOrEqual
        } else if (jt == "timelength") {
            int value = 0;
            const size_t colon = text.find(':');
            if (text.size() > 6 || (colon != std::string::npos && text.find(':', colon + 1) != std::string::npos)) {
                answer(-1, "invalid");
                return true;
            }
            if (colon != std::string::npos) {
                const std::string mm = text.substr(0, colon), ss = text.substr(colon + 1);
                if (!allDigits(mm) || !allDigits(ss) || mm.empty() || ss.empty()) {
                    answer(-1, "invalid");
                    return true;
                }
                value = std::stoi(mm) * 60 + std::stoi(ss);
            } else {
                if (!allDigits(text) || text.empty()) {
                    answer(-1, "invalid");
                    return true;
                }
                value = std::stoi(text);
            }
            c = calls::numericIndexOf(q->queryType(), value);
        } else if (jt == "numeric") {
            if (!allDigits(text) || text.empty() || text.size() > 6) {
                answer(-1, "invalid");
                return true;
            }
            c = calls::numericIndexOf(q->queryType(), std::stoi(text));
        } else {
            c = calls::alphaIndexOf(q->queryType(), text, 1);   // FirstPrefixMatch
        }
        m_session->call(q->queryOid(), c.service, c.method, c.types, c.args, [this, life, seq, answer](const CallResult &r) {
            if (!life || seq != browse2().jumpSeq)
                return;
            int index = -1;
            if (r.success) {
                loom::intern2::BinaryReader rd(r.payload);
                index = int(rd.integer());
            }
            answer(index, r.success ? "ok" : r.status);
        }, 15000);
        return true;
    }
    // The Focus genres dialog's tree (menu_focus_genres, focus_genres.expand_arrow): Library::GetGenre(GetGenreParameters, name)
    // -> Genre.Subgenres (BrowserGenre {Name, AlbumCount, SubgenreCount}). genreTree {name} -> prop genreTree {name, subgenres}.
    if (command == "genreTree") {
        const std::string name = jstr(args, "name");
        const int seq = ++b.genreTreeSeq;
        for (uint64_t o : std::exchange(b.genreTreeHeld, {}))
            m_session->release(o);
        const Bytes params = buildStruct(m_session->remoting(), "Sooloos.Broker.Api.GetGenreParameters", {{"IncludeHidden", Value(showHidden())}});
        m_session->call(m_session->serviceOid("Library"), "Library", "GetGenre", {"GetGenreParameters", "string", "ResultCallback<Genre>"},
                        params + Args().str(name).data(), [this, life, seq, name](const CallResult &r) {
            if (!life || seq != browse2().genreTreeSeq)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef()) {
                pset(m_roon, "genreTree", Json::object({{"name", name}, {"status", r.success ? "NotFound" : r.status}, {"subgenres", Json::array()}}));
                return;
            }
            browse2().genreTreeHeld.push_back(v.refOid());
            m_session->retain(v.refOid());
            untilComplete([this, life, seq, name, oid = v.refOid()] {
                if (!life || seq != browse2().genreTreeSeq)
                    return true;
                const ObjectGraph &g = m_session->graph();
                const RoonObject *o = g.object(oid);
                if (!o || o->str("Name").empty())
                    return false;
                bool complete = true;
                Json subs = Json::array();
                for (const RoonObject *sg : g.resolveItems(g.object(o->ref("Subgenres")))) {
                    if (sg->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    subs.push_back(Json::object({{"name", sg->str("Name")}, {"albums", sg->field("AlbumCount").toInt()},
                                                 {"artists", sg->field("MainPerformerCount").toInt()},
                                                 {"subgenreCount", sg->field("SubgenreCount").toInt()},
                                                 {"expandable", sg->field("SubgenreCount").toInt() > 0}}));
                }
                pset(m_roon, "genreTree", Json::object({{"name", name}, {"status", "ok"}, {"subgenres", subs}}));
                return complete;
            }, 20);
        }, 20000);
        return true;
    }
    // folder_menu's Move (dialog_move_folders, "Move here"): Playlists::MoveFolder(folder, destination). Roon only offers it for
    // its own folders and never into the folder itself or below it (`$can_move`); loomd checks the same on the folder list.
    if (command == "playlistFolderMove") {
        const std::string folder = jstr(args, "folder");
        const RoonObject *svc = m_session->graph().first("Playlists");
        // No destination = the root (Playlists.RootFolder), as movePlaylist / createPlaylistFolder take it.
        const RoonObject *root = svc ? m_session->graph().object(svc->ref("RootFolder")) : nullptr;
        const std::string dest = !jstr(args, "destination").empty() ? jstr(args, "destination")
                               : root ? loom::base::toHex(root->field("PlaylistFolderId").toByteArray()) : std::string();
        if (!svc || folder.empty() || dest.empty() || folder == dest)
            return true;
        // Walk up from the destination: it may not be the folder or inside it.
        const ObjectGraph &g = m_session->graph();
        for (const RoonObject *f : g.byType("PlaylistFolder"))
            if (loom::base::toHex(f->field("PlaylistFolderId").toByteArray()) == dest)
                for (const RoonObject *p = f; p; p = g.object(p->ref("Parent")))
                    if (loom::base::toHex(p->field("PlaylistFolderId").toByteArray()) == folder) {
                        m_roon.notify("You can't move a folder into itself.");
                        return true;
                    }
        const Call c = calls::moveFolder(loom::base::fromHex(folder), loom::base::fromHex(dest));
        sendCall(svc->oid, c, {}, "Roon didn't move the folder (%1).", [this] { publishPlaylists(); });
        return true;
    }
    // dialog_playlist_folder_browser in "Copy playlist" mode: CreatePlaylistFromPlaylist(profile, name, null, false, pl), then
    // MovePlaylist into the chosen folder. {oid, name, folder}
    if (command == "copyPlaylistToFolder") {
        const uint64_t pl = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        const RoonObject *p = m_session->graph().object(pl);
        const RoonObject *svc = m_session->graph().first("Playlists");
        if (!p || !svc)
            return true;
        std::string name = loom::base::trimmed(jstr(args, "name"));
        if (name.empty())
            name = p->str("Name");
        const std::string folder = jstr(args, "folder");
        const Call c = calls::playlistCopy(profileObjectOid(), name, pl);
        const uint64_t svcOid = svc->oid;
        m_session->call(svcOid, c.service, c.method, c.types, c.args, [this, life, folder, name, svcOid](const CallResult &r) {
            if (!life)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon didn't copy the playlist ({}).", r.status));
                return;
            }
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            if (v.isRef() && !folder.empty())
                sendCall(svcOid, calls::playlistMove(v.refOid(), loom::base::fromHex(folder)), {}, "Roon didn't move the playlist (%1).",
                         [this] { publishPlaylists(); });
            else
                publishPlaylists();
            m_roon.notify(std::format("Copied to \"{}\".", name));
        }, 30000);
        return true;
    }
    // The playlist page's smart summary (dialog_playlist_edit_playlist_tag, focus.broo:2374-2414): the playlist's own criteria.
    // smartPlaylistFocus {oid} -> prop smartPlaylistFocus {oid, kind album | track, criteria (the AlbumQueryCriteria /
    // TrackQueryCriteria members the Core holds)}.
    if (command == "smartPlaylistFocus" || command == "smartPlaylistEdit") {
        const uint64_t pl = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        const RoonObject *p = m_session->graph().object(pl);
        if (!p)
            return true;
        const bool tracks = p->fields.contains("TrackCriteria") && p->field("TrackCriteria").isValid();
        const Value crit = p->field(tracks ? "TrackCriteria" : "AlbumCriteria");
        Json members = Json::object();
        const ValueMap m = crit.isRef() ? ValueMap() : crit.toMap();
        for (const auto &[k, v] : m)
            members[k] = v.toJson();
        // `view` / `page`: the criteria as the browser view that makes them (Roon's "Edit Focus" re-opens the browser with
        // the playlist's focus, $Gsmartplaylist_edit); smartPlaylistEdit {oid} applies it to that page.
        const Json view = criteriaView(m_session->graph(), m, tracks);
        pset(m_roon, "smartPlaylistFocus", Json::object({{"oid", std::to_string(pl)}, {"kind", tracks ? "track" : "album"},
                                                         {"name", p->str("Name")}, {"criteria", members},
                                                         {"page", tracks ? "tracks" : "albums"}, {"view", view}}));
        if (command == "smartPlaylistEdit") {
            if (tracks)
                handleCommand("browserView", Json::object({{"page", "tracks"}, {"view", view}}));
            else
                m_state.setAlbumsView(view);
        }
        return true;
    }
    // Save an edited smart playlist (Roon's Edit Focus, then save): Playlists::UpdatePlaylist(pl, PlaylistParameters{AlbumCriteria |
    // TrackCriteria}) with the open browser's criteria (its focus, filter, heart and sort), as brooexposure_Playlists.
    // method_update_smart_playlist. {oid, page: albums | tracks}
    if (command == "updateSmartPlaylist") {
        const uint64_t pl = loom::base::parseUInt64(jstr(args, "oid")).value_or(0);
        const RoonObject *svc = m_session->graph().first("Playlists");
        if (!pl || !svc)
            return true;
        if (!svc->field("SupportsSmartPlaylistsV2").toBool()) {
            m_roon.notify("Roon didn't update the smart playlist (NotSupported).");
            return true;
        }
        const bool tracks = page == "tracks";
        Fields c = tracks ? browserCriteria("tracks") : albumsCriteria();
        c.insert(c.begin(), std::pair<std::string, Value>("UiLanguage", Value(std::string("en"))));
        const Bytes criteria = buildStruct(m_session->remoting(), tracks ? "Sooloos.Broker.Api.TrackQueryCriteria"
                                                                         : "Sooloos.Broker.Api.AlbumQueryCriteria", c);
        const Call call = calls::updatePlaylist(m_session->remoting(), pl, {{tracks ? "TrackCriteria" : "AlbumCriteria", Value(criteria)}});
        sendCall(svc->oid, call, "Updated the smart playlist.", "There was an Unexpected error: %1", [this, pl] {
            handleCommand("openPlaylist", Json::object({{"oid", std::to_string(pl)}}));
        });
        return true;
    }
    // The folder page's heart: a click toggles favourite, a double tap bans (folderbrowser.broo favorite_button,
    // set_banned:common-folder-browser): Library::FavoriteOrBan(Sooid, Folder, state). {state: favorite | ban | none}
    if (command == "folderHeart") {
        const std::string state = jstr(args, "state");
        const FavBan s = state == "favorite" ? FavBan::Favorite : state == "ban" ? FavBan::Ban : FavBan::None;
        if (!m_folderOid)
            return true;
        const Call c = calls::favoriteOrBanFolder(m_session->profileId(), m_folderOid, s);
        sendCall(m_session->serviceOid("Library"), c, {}, "Roon didn't change the heart (%1).", [this] { publishFolder(); });
        return true;
    }
    // The genre page's classical one-boxes (genre_composers, genre_compositions): top composers and the notable compositions
    // per form, next to the first version's openGenre (which keeps running: this returns false).
    if (command == "openGenre") {
        const std::string name = jstr(args, "name");
        if (name.empty() || (name == m_genreName && !jbool(m_roon.genre(), "missing")))
            return false;
        auto merge = [this, life, name](const Json &add) {
            if (!life || m_genreName != name)
                return;
            Json gj = m_roon.genre();
            if (!gj.is_object())
                gj = Json::object();
            for (auto it = add.begin(); it != add.end(); ++it)
                gj[it.key()] = it.value();
            m_roon.setGenre(gj);
        };
        const Bytes boxArgs = Args().str(name).sooid(m_session->profileId()).data();
        oneBoxCall("GetOneBoxGenreTopComposers", {"string", "Sooid", "ResultCallback<DataList<PerformerWithExtras>>"}, boxArgs,
                   [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            Json rows = Json::array();
            if (const RoonObject *list = g.object(v.refOid()))
                for (const Value &w : list->items) {
                    const RoonObject *p = g.object(w["Performer"].refOid());
                    if (!p || p->str("Name").empty()) {
                        *complete = false;
                        continue;
                    }
                    rows.push_back(personRow(g, *p));
                }
            return Json::object({{"topComposers", rows}});
        }, merge);
        oneBoxCall("GetOneBoxGenreWorksByForm", {"string", "Sooid", "ResultCallback<DataList<OneBox_WorksByForm>>"}, boxArgs,
                   [](const ObjectGraph &g, const Value &v, bool *complete) -> Json {
            // "Notable compositions" per musical form ($pluralize_form + form), each with its works.
            Json forms = Json::array();
            if (const RoonObject *list = g.object(v.refOid()))
                for (const Value &f : list->items) {
                    Json works = Json::array();
                    for (const RoonObject *w : g.resolveItems(g.object(f["Works"].refOid()))) {
                        if (w->str("Title").empty()) {
                            *complete = false;
                            continue;
                        }
                        works.push_back(workCard(g, *w));
                    }
                    const std::string form = f["Form"].toString();
                    forms.push_back(Json::object({{"form", form}, {"title", form.empty() ? std::string("Notable compositions") : form},
                                                  {"works", works}}));
                }
            return Json::object({{"worksByForm", forms}});
        }, merge);
        return false;   // the first version's openGenre runs as before
    }
    return false;
}

} // namespace loom::daemon2
