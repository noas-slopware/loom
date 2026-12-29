#include "DetailBrowse.h"
#include "HistogramRows.h"

#include "ObjectGraph.h"
#include "Wire.h"

#include "base/Strings.h"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

namespace loom::intern2 {

using namespace loom::base;

namespace {

// IList<T> as a filter member (propType 23): integer(bodyLen) + flexInt(n) + items (the adapters' BeginLengthPrefix).
Bytes listMember(const std::function<void(BinaryWriter &)> &items, int n)
{
    BinaryWriter inner;
    inner.flexInt(n);
    items(inner);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}
Bytes strList(const std::vector<std::string> &xs)
{
    return listMember([&](BinaryWriter &w) { for (const std::string &x : xs) { if (x.empty()) w.nullString(); else w.string(x); } },
                      int(xs.size()));
}
Bytes intList(const std::vector<int> &xs)
{
    return listMember([&](BinaryWriter &w) { for (int x : xs) w.integer(x); }, int(xs.size()));
}
Bytes refList(const std::vector<uint64_t> &xs)
{
    return listMember([&](BinaryWriter &w) { for (uint64_t x : xs) w.flexLong(x); }, int(xs.size()));
}

enum class Kind { Strings, Sources, Objects, Browser };

// A column id -> its filter member stem (Require<stem> / Exclude<stem> / <stem>Mode), the FilterInfo member it reads and
// what the values are. Ids are lower case like the Albums panel's.
struct ColumnInfo {
    const char *id;
    const char *title;
    const char *stem;
    const char *member;
    Kind kind;
};
const std::vector<ColumnInfo> &columnInfos()
{
    static const std::vector<ColumnInfo> t = {
        {"format", "Format", "Qualities", "Qualities", Kind::Strings},
        {"type", "Type", "Groups", "Groups", Kind::Strings},
        {"source", "Source", "Sources", "Sources", Kind::Sources},
        {"performers", "Performers", "Performers", "Performers", Kind::Browser},
        {"composers", "Composers", "Composers", "Composers", Kind::Browser},
        {"conductors", "Conductors", "Conductors", "Conductors", Kind::Browser},
        {"ensembles", "Ensembles", "Ensembles", "Ensembles", Kind::Browser},
        {"producers", "Producers", "Producers", "Producers", Kind::Browser},
        {"genre", "Genre", "Genres", "GenreObjects", Kind::Objects},
        {"role", "Role", "Roles", "Roles", Kind::Strings},
        {"label", "Label", "Labels", "Labels", Kind::Strings},
        {"instrumentation", "Instrumentation", "Instrumentations", "Instrumentations", Kind::Strings},
        {"form", "Form", "Forms", "Forms", Kind::Strings},
        {"period", "Period", "Periods", "Periods", Kind::Strings},
        // The builder's 'Works' column, titled "Compositions" (artistdetails.broo:3100-3194: 'Works' 'Compositions').
        {"works", "Compositions", "Works", "Works", Kind::Browser},
    };
    return t;
}
const ColumnInfo *columnInfo(const std::string &id)
{
    for (const ColumnInfo &c : columnInfos())
        if (id == c.id)
            return &c;
    return nullptr;
}

// Roon's type names in the defaults tables -> our ids. 'Group' has a defaults entry on the Discography panel but no case in
// its builder (artistdetails.broo:2965-2995 reads .groups only for 'Type'), so no column comes of it.
const char *idOfType(std::string_view t)
{
    static const std::pair<const char *, const char *> m[] = {
        {"Format", "format"}, {"Type", "type"}, {"Source", "source"}, {"Performers", "performers"}, {"Composers", "composers"},
        {"Conductors", "conductors"}, {"Ensembles", "ensembles"}, {"Producers", "producers"}, {"Genre", "genre"}, {"Role", "role"},
        {"Label", "label"}, {"Instrumentation", "instrumentation"}, {"Form", "form"}, {"Period", "period"}, {"Works", "works"}};
    for (const auto &[k, v] : m)
        if (t == k)
            return v;
    return nullptr;
}

// {type, andor ("" = none)} in default_index order, as the broo tables list them.
using Defaults = std::vector<std::pair<const char *, const char *>>;
const Defaults &defaultsOf(DetailFocus f, bool classical)
{
    // artistdetails.broo:2892-2932 (discography: classical composer / classical performer / performer; the last two
    // are the same list), 3069-3099 (recordings: classical performer / performer), 3229-3236 (compositions: classical
    // composer / composer); workdetails.broo:754-772, 903-921 (performances and albums: classical work / work).
    static const Defaults discoClassicalComposer = {{"Type", ""}, {"Format", ""}, {"Source", ""}, {"Performers", "And"},
                                                    {"Conductors", "And"}, {"Ensembles", "And"}, {"Label", "Or"},
                                                    {"Genre", "And"}, {"Producers", "And"}};
    static const Defaults discoPerformer = {{"Type", ""}, {"Format", ""}, {"Source", ""}, {"Composers", "And"},
                                            {"Conductors", "And"}, {"Ensembles", "And"}, {"Label", "Or"}, {"Role", "And"},
                                            {"Genre", "And"}, {"Performers", "And"}, {"Producers", "And"}};
    static const Defaults recClassical = {{"Format", ""}, {"Source", ""}, {"Composers", "And"}, {"Instrumentation", "And"},
                                          {"Form", "Or"}, {"Period", "Or"}, {"Conductors", "And"}, {"Ensembles", "And"},
                                          {"Performers", "And"}, {"Producers", "And"}, {"Genre", "And"}, {"Role", "And"},
                                          {"Label", "Or"}, {"Works", "And"}};
    static const Defaults recPerformer = {{"Format", ""}, {"Source", ""}, {"Performers", "And"}, {"Composers", "And"},
                                          {"Producers", "And"}, {"Genre", "And"}, {"Role", "And"}, {"Conductors", "And"},
                                          {"Ensembles", "And"}, {"Label", "Or"}, {"Period", "Or"}, {"Form", "And"},
                                          {"Instrumentation", "Or"}, {"Works", "And"}};
    static const Defaults compClassical = {{"Instrumentation", "Or"}, {"Form", "Or"}, {"Period", "Or"}};
    static const Defaults compComposer = {{"Period", "Or"}, {"Instrumentation", "Or"}};
    static const Defaults workClassical = {{"Format", ""}, {"Source", ""}, {"Performers", "And"}, {"Conductors", "And"},
                                           {"Ensembles", "And"}, {"Producers", "And"}, {"Genre", "And"}, {"Label", "Or"},
                                           {"Composers", "And"}};
    static const Defaults work = {{"Format", ""}, {"Source", ""}, {"Performers", "And"}, {"Composers", "And"},
                                  {"Producers", "And"}, {"Genre", "And"}, {"Label", "Or"}};
    switch (f) {
    case DetailFocus::Discography: return classical ? discoClassicalComposer : discoPerformer;
    case DetailFocus::Recordings: return classical ? recClassical : recPerformer;
    case DetailFocus::Compositions: return classical ? compClassical : compComposer;
    case DetailFocus::WorkRecordings:
    case DetailFocus::WorkAlbums: return classical ? workClassical : work;
    }
    return work;
}

// Which filter members a browser's filter has: the Album, Track and Work browser filters differ.
bool filterHas(DetailFocus f, const std::string &column)
{
    if (f == DetailFocus::Compositions)
        return column == "period" || column == "form" || column == "instrumentation";
    const bool albums = f == DetailFocus::Discography || f == DetailFocus::WorkAlbums;
    if (column == "type")
        return albums;   // AlbumBrowserFilter.RequireGroups
    if (column == "works" || column == "period" || column == "form" || column == "instrumentation")
        return !albums;  // TrackBrowserFilter only
    return columnInfo(column) != nullptr;
}

std::string modeOf(const Json &modes, const std::string &column, const std::string &fallback)
{
    const std::string m = jstr(modes, column);
    return m == "any" || m == "all" ? m : fallback;
}

Json valueRow(std::string id, std::string text, int count)
{
    Json r = Json::object();
    r["id"] = std::move(id);
    r["text"] = std::move(text);
    r["count"] = count;
    return r;
}

std::string iconOf(int source)
{
    const std::string n = mediaSourceName(source);
    return toLowerAscii(n);
}

} // namespace

std::optional<DetailFocus> detailFocusOf(std::string_view name)
{
    if (name == "discography")
        return DetailFocus::Discography;
    if (name == "recordings")
        return DetailFocus::Recordings;
    if (name == "compositions")
        return DetailFocus::Compositions;
    if (name == "workRecordings")
        return DetailFocus::WorkRecordings;
    if (name == "workAlbums")
        return DetailFocus::WorkAlbums;
    return std::nullopt;
}

std::vector<DetailColumn> detailFocusDefaults(DetailFocus f, bool classical)
{
    std::vector<DetailColumn> out;
    for (const auto &[type, andor] : defaultsOf(f, classical)) {
        const char *id = idOfType(type);
        const ColumnInfo *c = id ? columnInfo(id) : nullptr;
        if (!c)
            continue;
        const std::string a = andor;
        // The work page's albums panel reads the string Genres histogram (workdetails.broo:770-1000 .genres), while its
        // filter takes GenreObjects (FilterableWorkAlbumsBrowser.BuildSpec): loomd reads GenreObjects so a pick filters.
        out.push_back({c->id, c->title, a == "And" ? "all" : a == "Or" ? "any" : "", c->member});
    }
    return out;
}

Fields detailFilterFields(DetailFocus f, bool classical, const Json &filters, const Json &modes)
{
    std::map<std::string, std::vector<std::string>> strings;
    std::map<std::string, std::vector<int>> ints;
    std::map<std::string, std::vector<uint64_t>> refs;
    if (filters.is_array())
        for (const Json &row : filters) {
            const std::string col = jstr(row, "column");
            const ColumnInfo *c = columnInfo(col);
            if (!c || !filterHas(f, col))
                continue;
            const std::string member = std::string(jbool(row, "exclude") ? "Exclude" : "Require") + c->stem;
            const std::string id = jstr(row, "id");
            switch (c->kind) {
            case Kind::Strings: strings[member].push_back(id); break;
            case Kind::Sources: ints[member].push_back(parseInt32(id).value_or(0)); break;
            case Kind::Objects:
            case Kind::Browser:
                if (const uint64_t oid = parseUInt64(id).value_or(0))
                    refs[member].push_back(oid);
                break;
            }
        }
    Fields out;
    for (const auto &[k, v] : strings)
        out.push_back({k, Value(strList(v))});
    for (const auto &[k, v] : ints)
        out.push_back({k, Value(intList(v))});
    for (const auto &[k, v] : refs)
        out.push_back({k, Value(refList(v))});
    // CriteriaMode Or (1) for the panel's columns set to Match any; the adapters (Roon_Broker_Api_*BrowserFilter_Adapter)
    // leave And, the default, out. A mode only matters with values applied, so a column without any sends none.
    std::set<std::string> used;
    if (filters.is_array())
        for (const Json &row : filters)
            used.insert(jstr(row, "column"));
    for (const DetailColumn &d : detailFocusDefaults(f, classical)) {
        if (d.mode.empty() || !filterHas(f, d.id) || !used.contains(d.id))
            continue;
        if (modeOf(modes, d.id, d.mode) == "any")
            out.push_back({std::string(columnInfo(d.id)->stem) + "Mode", Value(1)});
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> detailHistogramBrowsers(DetailFocus f, bool classical)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const DetailColumn &d : detailFocusDefaults(f, classical)) {
        const ColumnInfo *c = columnInfo(d.id);
        if (c && c->kind == Kind::Browser)
            out.emplace_back(c->member, d.id == "works" ? "WorkHistogramBrowser" : "PerformerHistogramBrowser");
    }
    return out;
}

Json detailFocusCounts(const RoonObject &info)
{
    auto n = [&info](const char *m) { return info.field(m).toInt(); };
    return Json{{"inLibrary", n("IsInLibraryCount")}, {"notInLibrary", n("IsNotInLibraryCount")},
                {"favorite", n("IsFavoriteCount")}, {"notFavorite", n("IsNotFavoriteCount")},
                {"played", n("IsPlayedCount")}, {"notPlayed", n("IsNotPlayedCount")},
                {"live", n("IsLiveCount")}, {"notLive", n("IsNotLiveCount")},
                {"complete", n("IsCompletePerformanceCount")}, {"notComplete", n("IsNotCompletePerformanceCount")}};
}

std::vector<DetailNeed> detailFocusNeeds(DetailFocus f, bool classical, const ObjectGraph &g, const RoonObject &info)
{
    using What = DetailNeed::What;
    std::vector<DetailNeed> out;
    for (const DetailColumn &d : detailFocusDefaults(f, classical)) {
        const ColumnInfo *c = columnInfo(d.id);
        uint64_t oid = info.ref(c->member);
        if (c->kind == Kind::Browser) {
            // PerformerHistogramBrowser / WorkHistogramBrowser {Items: DataList<HistogramBrowserItem<T>> {Value, Count}}.
            const RoonObject *browser = g.object(oid);
            if (browser)
                oid = browser->ref("Items");
            const RoonObject *items = browser ? g.object(oid) : nullptr;
            if (!items && info.ref(c->member))
                out.push_back({What::List, oid});
            for (const RoonObject *it : g.resolveItems(items))
                out.push_back({d.id == "works" ? What::Work : What::Person, it->oid});
            continue;
        }
        const RoonObject *list = g.object(oid);
        if (oid && !list)
            out.push_back({What::List, oid});
        if (list && c->kind == Kind::Objects)
            for (const Value &h : list->items)
                if (const Value v = h.get("Value"); v.isRef())
                    out.push_back({What::Named, v.refOid()});
    }
    return out;
}

std::optional<Json> detailFocusNeed(const ObjectGraph &g, const DetailNeed &need, const NameFn &name)
{
    using What = DetailNeed::What;
    const RoonObject *it = g.object(need.oid);
    if (!it)
        return std::nullopt;
    if (need.what == What::List)
        return Json();
    if (need.what == What::Named)
        return it->str("Name").empty() ? std::nullopt : std::optional<Json>(Json());
    const RoonObject *o = g.object(it->ref("Value"));
    if (!o || (o->str("Name").empty() && o->str("Title").empty()))
        return std::nullopt;
    return valueRow(std::to_string(o->oid), need.what == What::Work ? o->str("Title") : name(*o), it->field("Count").toInt());
}

Json detailFocusColumns(DetailFocus f, bool classical, const ObjectGraph &g, const RoonObject &info, const Json &filters,
                        const Json &modes, std::unordered_map<uint64_t, Json> made)
{
    std::map<std::string, std::unordered_map<std::string, bool>> applied;   // column -> id -> exclude
    if (filters.is_array())
        for (const Json &r : filters)
            applied[jstr(r, "column")][jstr(r, "id")] = jbool(r, "exclude");
    Json cols = Json::array();
    for (const DetailColumn &d : detailFocusDefaults(f, classical)) {
        const ColumnInfo *c = columnInfo(d.id);
        std::vector<Row> rows;
        if (c->kind == Kind::Browser) {
            const RoonObject *browser = g.object(info.ref(c->member));
            for (const RoonObject *it : g.resolveItems(browser ? g.object(browser->ref("Items")) : nullptr))
                if (const auto m = made.find(it->oid); m != made.end() && m->second.is_object())
                    rows.push_back({std::move(m->second), false});
        } else if (const RoonObject *list = g.object(info.ref(c->member))) {
            for (const Value &h : list->items) {
                const Value v = h.get("Value");
                const int count = h.get("Count").toInt();
                const bool prio = h.get("IsPriority").toBool();
                if (c->kind == Kind::Objects) {
                    const RoonObject *o = v.isRef() ? g.object(v.refOid()) : nullptr;
                    if (o && !o->str("Name").empty())
                        rows.push_back({valueRow(std::to_string(o->oid), o->str("Name"), count), prio});
                } else if (c->kind == Kind::Sources) {
                    const int s = v.toInt();
                    Json row = valueRow(std::to_string(s), mediaSourceText(s), count);
                    row["icon"] = iconOf(s);
                    rows.push_back({std::move(row), prio});
                } else {
                    const std::string s = v.toString();
                    rows.push_back({valueRow(s, d.id == "format" ? qualityText(s) : d.id == "type" ? discographyGroupText(s) : s, count),
                                    prio});
                }
            }
        }
        Json all = byCount(rows);
        const auto on = applied.find(d.id);
        Json shown = Json::array();
        for (size_t i = 0; i < all.size(); ++i) {
            Json &m = all[i];
            bool selected = false, exclude = false;
            if (on != applied.end())
                if (const auto a = on->second.find(jstr(m, "id")); a != on->second.end()) {
                    selected = true;
                    exclude = a->second;
                }
            m["selected"] = selected;
            m["exclude"] = exclude;
            if (i < 6 || selected)
                shown.push_back(m);
        }
        Json col = Json::object();
        col["id"] = d.id;
        col["title"] = d.title;
        col["multi"] = true;
        col["more"] = all.size() > 6 ? "local" : "";
        col["values"] = std::move(shown);
        col["all"] = std::move(all);
        if (!d.mode.empty())
            col["mode"] = modeOf(modes, d.id, d.mode);
        cols.push_back(std::move(col));
    }
    return cols;
}

std::string qualityText(const std::string &q)
{
    static const std::map<std::string, std::string> t = {{"cd", "CD Quality"}, {"lossy", "Lossy"}, {"mqa", "MQA"},
                                                         {"dsd", "DSD"}, {"high", "Hi-Res"}};
    const auto it = t.find(q);
    return it == t.end() ? q : it->second;
}

std::string mediaSourceName(int s)
{
    // Sooloos.Broker.Api.MediaSource (flags): Local 1, MetadataService 8, None 0x10, IHeartRadio 0x20, Tidal 0x80,
    // Qobuz 0x100, Streaming 0x200, Hiro 0x400, KKBox 0x800, Nugs 0x1000.
    static const std::pair<int, const char *> t[] = {{0x80, "Tidal"}, {0x100, "Qobuz"}, {0x800, "KKBox"}, {0x1000, "Nugs"},
                                                     {1, "Local"}, {8, "MetadataService"}, {0x20, "IHeartRadio"},
                                                     {0x200, "Streaming"}, {0x400, "Hiro"}, {0x10, "None"}};
    for (const auto &[bit, n] : t)
        if (s & bit)
            return n;
    return std::to_string(s);
}

std::string mediaSourceText(int s)
{
    const std::string n = mediaSourceName(s);
    if (n == "Tidal")
        return "TIDAL";
    if (n == "KKBox")
        return "KKBOX";
    if (n == "Local")
        return "";
    return n;   // Qobuz, and the names label__source_text passes through
}

std::string discographyGroupText(const std::string &type)
{
    static const std::map<std::string, std::string> t = {
        {"MainAlbums", "Main albums"}, {"OtherAlbums", "Singles and EPs"}, {"ComposerAlbums", "Composed by"},
        {"ProductionAlbums", "Production"}, {"AppearanceAlbums", "Appearances"}, {"Compilations", "Compilations"},
        {"DeemphasizedMainAlbums", "More from"}, {"Bootlegs", "Bootlegs"}};
    const auto it = t.find(type);
    return it == t.end() ? type : it->second;
}

std::string discographyGroupTitle(const std::string &type, const std::string &with, const std::string &artist)
{
    if (type == "WithCollaboratorAlbums" && !with.empty())
        return "With " + with;
    if (type == "DeemphasizedMainAlbums" && !artist.empty())
        return "More from " + artist;
    return discographyGroupText(type);
}

std::string discographyViewAllText(const std::string &type, const std::string &withArtists)
{
    if (type == "MainAlbums")
        return "All Main albums";
    if (type == "OtherAlbums")
        return "All singles and EPs";
    if (type == "Production" || type == "ProductionAlbums")
        return "All production";
    if (!withArtists.empty())
        return "All with " + withArtists;
    return "All appearances";
}

std::string discographyOrdering(const std::string &sort)
{
    if (sort.empty() || sort == "Popularity")
        return "Popularity";
    if (sort == "Title")
        return "Title";
    return "OriginalReleaseDate";
}

std::string recordingsOrdering(const std::string &sort)
{
    if (sort.empty() || sort == "Popularity")
        return "Popularity";
    if (sort == "Title" || sort == "Date")
        return sort;
    return "OriginalReleaseDate";
}

std::string folderCountText(int folders, int files)
{
    std::vector<std::string> parts;
    if (folders > 0)
        parts.push_back(folders == 1 ? std::string("1 folder") : std::to_string(folders) + " folders");
    if (files > 0)
        parts.push_back(files == 1 ? std::string("1 file") : std::to_string(files) + " files");
    return join(parts, " · ");
}

namespace calls {

namespace {
Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args)
{
    return {service, method, std::move(types), args, true};
}
} // namespace

Call browsePerformerTracks(uint64_t profileObject, uint64_t performer, const Bytes &spec)
{
    return mk("Library", "BrowsePerformerTracks", {"Profile", "PerformerLite", "TrackBrowserSpec", "ResultCallback<PerformerTracksBrowser>"},
              Args().ref(profileObject).ref(performer).raw(spec).data());
}

Call browsePerformerAlbums(uint64_t profileObject, uint64_t performer, const Bytes &spec)
{
    return mk("Library", "BrowsePerformerAlbums", {"Profile", "PerformerLite", "AlbumBrowserSpec", "ResultCallback<PerformerAlbumsBrowser>"},
              Args().ref(profileObject).ref(performer).raw(spec).data());
}

Call browserLoad(const std::string &type, int offset, int count)
{
    return mk(type, "Load", {"int", "int", "ResultCallback"}, Args().integer(offset).integer(count).data());
}

Call nugsArtistAlbums(const std::string &method, uint64_t performer, int offset, int count)
{
    return mk("Nugs", method, {"PerformerLite", "int", "int", "ResultCallback<PartialList<AlbumLite>>"},
              Args().ref(performer).integer(offset).integer(count).data());
}

Call nugsSimilarReleases(uint64_t album, int offset, int count)
{
    return mk("Nugs", "GetSimilarReleases", {"AlbumLite", "int", "int", "ResultCallback<PartialList<AlbumLite>>"},
              Args().ref(album).integer(offset).integer(count).data());
}

Call oneBoxMoreFromGenre(uint64_t album, const Bytes &profileId)
{
    return mk("Library", "GetOneBoxMoreFromGenre", {"AlbumLite", "Sooid", "ResultCallback<DataList<OneBox_MoreFromGenre>>"},
              Args().ref(album).sooid(profileId).data());
}

Call getAlbumById(uint64_t albumId)
{
    return mk("Library", "GetAlbum", {"long", "ResultCallback<Album>"}, Args().int64(albumId).data());
}

Call openableAlbums(const std::vector<uint64_t> &metadataAlbums, const std::vector<std::string> &titles)
{
    std::vector<Bytes> names;
    names.reserve(titles.size());
    for (const std::string &t : titles)
        names.push_back(Args().str(t).data());
    return mk("Library", "GetOpenableAlbumsForMetadataAlbums", {"IList<long>", "IList<string>", "ResultCallback<IList<OpenableAlbum>>"},
              Args().refCollection(metadataAlbums).collection(names).data());   // a long is written as an oid is
}

} // namespace calls

} // namespace loom::intern2
