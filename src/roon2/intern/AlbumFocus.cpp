#include "AlbumFocus.h"

#include "ObjectGraph.h"
#include "Wire.h"

#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <climits>
#include <format>
#include <map>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace loom::intern2 {

using namespace loom::base;

namespace {

// IList<T> as an AlbumQueryCriteria member (propType 23): integer(bodyLen) + flexInt(n) + items.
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
    // An empty id is the histogram's null value ("[no label]").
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
// Sooloos.NullDate as a struct member: integer(len) + flexInt(year << 16 | month << 8 | day)
// (deep-roon dateValue; AlbumFocus.ToQueryCriteria uses NullDate(min, 0, 0) and (max, 12, 31)).
Bytes nullDate(int y, int m, int d)
{
    BinaryWriter inner;
    inner.flexInt((int64_t(y) << 16) | (m << 8) | d);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

// Inspector rows: id -> the bool member after Require/Exclude (AlbumFocus.ToQueryCriteria).
const std::vector<std::pair<const char *, const char *>> kInspectorFlags = {
    {"exportable", "IsExportSupported"}, {"banned", "IsBanned"}, {"identified", "IsIdentified"},
    {"corrupt", "HasCorruptTracks"}, {"multiformat", "MultipleFileFormats"}, {"contiguous", "ContiguousTracks"},
    {"hasgenres", "HasGenres"}, {"hascover", "HasMainImage"}, {"hasdate", "HasDate"},
    {"backcover", "HasBackCover"}, {"linernotes", "HasLinerNotes"}, {"pdf", "HasPdf"}, {"images", "HasAdditionalImages"},
    // menu_focus_inspector's "Available" (shown when the Core has smart playlists): albums with available tracks.
    {"available", "IsAvailableTrack"},
};
const std::unordered_map<std::string, int> kImageSizes = {{"small", 0}, {"medium", 1}, {"large", 2}};
const std::unordered_map<std::string, const char *> kOtherFlags = {
    {"mqa", "IsMQA"}, {"live", "IsLive"}, {"compilation", "IsCompilation"}, {"bootleg", "IsBootleg"},
};
// Columns with Roon's MODE popup, and their *Mode member, in a fixed order.
const std::vector<std::pair<std::string, const char *>> kModes = {
    {"genres", "GenresMode"}, {"performers", "PerformersMode"}, {"composers", "ComposersMode"},
    {"production", "ProductionMode"}, {"labels", "LabelsMode"},
};

std::string pm(bool exclude, const char *member)
{
    return std::string(exclude ? "Exclude" : "Require") + member;
}

int toInt(const std::string &s) { return parseInt32(s).value_or(0); }
uint64_t toULongLong(const std::string &s) { return parseUInt64(s).value_or(0); }

} // namespace

namespace {
// Albums and tracks share most member names (TrackQueryCriteria.RequireGenres, RequireComposers, MinDate...); the
// album-only columns (type, cover sizes, track / disc counts, compilation, bootleg, the album inspector) are left out for tracks:
// TrackQueryCriteria has no such members, and buildStruct would drop them silently.
Fields focusCriteriaImpl(bool track, const Json &filters, const Json &modes)
{
    // Lists are collected per member, then written once each.
    std::map<std::string, std::vector<std::string>> strings;
    std::map<std::string, std::vector<int>> ints;
    std::map<std::string, std::vector<uint64_t>> refs;
    Fields out;
    if (filters.is_array()) {
        for (const Json &f : filters) {
            const std::string col = jstr(f, "column");
            const std::string id = jstr(f, "id");
            const bool ex = jbool(f, "exclude");
            if (col == "genres")
                strings[pm(ex, "Genres")].push_back(id);
            else if (col == "labels")
                strings[pm(ex, "Labels")].push_back(id);
            else if (col == "channels")
                strings[pm(ex, "ChannelLayout")].push_back(id);
            else if (col == "performers")
                refs[pm(ex, "Performers")].push_back(toULongLong(id));
            else if (col == "composers")
                refs[pm(ex, "Composers")].push_back(toULongLong(id));
            else if (col == "production")
                refs[pm(ex, "Production")].push_back(toULongLong(id));
            else if (col == "storage")
                refs[pm(ex, "Locations")].push_back(toULongLong(id));
            else if (col == "tags")   // the Tags picker (menu_focus_tags): RequireTags / ExcludeTags
                refs[pm(ex, "Tags")].push_back(toULongLong(id));
            else if (col == "bitrate") {
                // "Restrict lossy files to bitrate" (menu_focus_sample_rate): Min / MaxLossyBitRate, kbps.
                if (const int lo = jint(f, "min"); lo > 0)
                    out.push_back({"MinLossyBitRate", lo});
                if (const int hi = jint(f, "max"); hi > 0)
                    out.push_back({"MaxLossyBitRate", hi});
            }
            else if (col == "types") {
                if (!track)
                    ints[pm(ex, "Types")].push_back(toInt(id));
            }
            else if (col == "format")
                ints[pm(ex, "FileFormats")].push_back(toInt(id));
            else if (col == "samplerate")
                ints[pm(ex, "SampleRates")].push_back(toInt(id));
            else if (col == "bitdepth")
                ints[pm(ex, "BitsPerSample")].push_back(toInt(id));
            else if (col == "decade") {
                // A decade row sets the decade's first and last year; the Year dialog (menu_focus_year) sends any
                // `min` .. `max` range (focus.year.min / .max).
                const int y = toInt(id);
                const int lo = jint(f, "min") > 0 ? jint(f, "min") : y;
                const int hi = jint(f, "max") > 0 ? jint(f, "max") : (jint(f, "min") > 0 ? lo : y + 9);
                out.push_back({"MinDate", nullDate(lo, 0, 0)});
                out.push_back({"MaxDate", nullDate(hi, 12, 31)});
                if (ex)
                    out.push_back({"InvertDateRange", true});
            } else if (col == "mostplayed")
                out.push_back({pm(ex, "InTheMostPlayedN"), toInt(id)});
            else if (col == "played")
                out.push_back({pm(ex, "PlayedInLastNDays"), toInt(id)});
            else if (col == "added") {
                const size_t sep = id.find("..");
                if (sep != std::string::npos) {
                    const Date lo = Date::fromIsoString(id.substr(0, sep));
                    const Date hi = Date::fromIsoString(id.substr(sep + 2));
                    if (lo.isValid())
                        out.push_back({"MinImportDate", nullDate(lo.year, lo.month, lo.day)});
                    if (hi.isValid())
                        out.push_back({"MaxImportDate", nullDate(hi.year, hi.month, hi.day)});
                    if (ex && (lo.isValid() || hi.isValid()))
                        out.push_back({"InvertImportDateRange", true});
                } else {
                    out.push_back({pm(ex, "ImportedInLastNDays"), toInt(id)});
                }
            } else if (track && (col == "trackcount" || col == "disccount")) {
                continue;   // album-only
            } else if (col == "trackcount") {
                const int lo = jint(f, "min");
                const int hi = jint(f, "max");
                if (lo > 0)
                    out.push_back({"MinTrackCount", lo});
                if (hi > 0)
                    out.push_back({"MaxTrackCount", hi});
            } else if (col == "disccount") {
                const int lo = jint(f, "min");
                const int hi = jint(f, "max");
                if (lo > 0)
                    out.push_back({"MinMediaCount", lo});
                if (hi > 0)
                    out.push_back({"MaxMediaCount", hi});
            } else if (col == "rating") {
                if (id == "picks") {
                    out.push_back({pm(ex, "IsPick"), true});
                } else {
                    // RatingFocusUnit.Populate: the value and everything above it, up to 10 (half stars).
                    auto &r = ints[pm(ex, "Ratings")];
                    for (int x = toInt(id); x <= 10; ++x)
                        r.push_back(x);
                }
            } else if (col == "other" && track && (id == "picks" || id == "lyrics")) {
                // Roon's Tracks "Other": MQA, Live, Picks, Lyrics.
                out.push_back({pm(ex, id == "picks" ? "IsPick" : "HasLyrics"), true});
            } else if (col == "other") {
                if (const auto it = kOtherFlags.find(id); it != kOtherFlags.end())
                    if (!track || id == "mqa" || id == "live")
                        out.push_back({pm(ex, it->second), true});
            } else if (track && (col == "inspector" || col == "inspector2")) {
                // TrackFocus.ToQueryCriteria: Exportable, Banned, Identified, Corrupt, Has lyrics.
                if (id == "hidden") {
                    out.push_back({"IncludeHidden", true});
                    out.push_back({"RequireHidden", true});
                } else if (id == "exportable")
                    out.push_back({pm(ex, "IsExportSupported"), true});
                else if (id == "banned")
                    out.push_back({pm(ex, "IsBanned"), true});
                else if (id == "identified")
                    out.push_back({pm(ex, "IsIdentified"), true});
                else if (id == "corrupt")
                    out.push_back({pm(ex, "IsCorrupt"), true});
                else if (id == "lyrics")
                    out.push_back({pm(ex, "HasLyrics"), true});
                else if (id == "available")   // "Available" when the Core has smart playlists ($playlists.supports_smart_playlists)
                    out.push_back({pm(ex, "IsAvailable"), true});
            } else if (col == "inspector" || col == "inspector2") {
                if (id == "duplicates")
                    out.push_back({"RequireDuplicates", true});
                else if (id == "hidden") {
                    out.push_back({"IncludeHidden", true});
                    out.push_back({"RequireHidden", true});
                } else if (const auto it = kImageSizes.find(id); it != kImageSizes.end())
                    ints[pm(ex, "MainImageSizes")].push_back(it->second);
                else
                    for (const auto &[key, member] : kInspectorFlags)
                        if (id == key)
                            out.push_back({pm(ex, member), true});
            }
        }
    }
    for (const auto &[k, v] : strings)
        out.push_back({k, strList(v)});
    for (const auto &[k, v] : ints)
        out.push_back({k, intList(v)});
    for (const auto &[k, v] : refs)
        out.push_back({k, refList(v)});
    for (const auto &[column, member] : kModes) {
        const std::string fallback = column == "labels" ? "any" : "all";
        out.push_back({member, jstrOr(modes, column, fallback) == "any" ? 1 : 0});
    }
    return out;
}
} // namespace

Fields focusCriteria(const Json &filters, const Json &modes)
{
    return focusCriteriaImpl(false, filters, modes);
}

Fields trackFocusCriteria(const Json &filters, const Json &modes)
{
    return focusCriteriaImpl(true, filters, modes);
}

std::vector<std::string> smartPlaylistParamTypes()
{
    return {"PlaylistParameters", "ResultCallback<Playlist>"};
}

Bytes smartPlaylistArgs(Remoting &rem, uint64_t profileOid, const std::string &name, const Fields &albumCriteria)
{
    const Bytes criteria = buildStruct(rem, "Sooloos.Broker.Api.AlbumQueryCriteria", albumCriteria);
    return buildStruct(rem, "Sooloos.Broker.Api.PlaylistParameters",
                       {{"Profile", profileOid}, {"Name", name}, {"AlbumCriteria", criteria}});
}

Bytes trackSmartPlaylistArgs(Remoting &rem, uint64_t profileOid, const std::string &name, const Fields &trackCriteria)
{
    const Bytes criteria = buildStruct(rem, "Sooloos.Broker.Api.TrackQueryCriteria", trackCriteria);
    return buildStruct(rem, "Sooloos.Broker.Api.PlaylistParameters",
                       {{"Profile", profileOid}, {"Name", name}, {"TrackCriteria", criteria}});
}

std::vector<uint64_t> focusFilterOids(const Json &filters)
{
    static const std::unordered_set<std::string> refColumns = {"performers", "composers", "production", "storage", "tags"};
    std::vector<uint64_t> out;
    if (!filters.is_array())
        return out;
    for (const Json &f : filters)
        if (refColumns.contains(jstr(f, "column")))
            out.push_back(juint64(f, "id"));
    return out;
}

namespace {

struct Hist {
    Value value;
    int count;
    bool priority;
};

// A DataList<HistogramItem<T>> field of the AlbumQueryInfo.
std::vector<Hist> hist(const ObjectGraph &g, const RoonObject &info, const char *field, bool *complete)
{
    std::vector<Hist> out;
    const RoonObject *l = g.object(info.ref(field));
    if (!l) {
        *complete = false;
        return out;
    }
    for (const Value &v : l->items)
        out.push_back({v.get("Value"), v.get("Count").toInt(), v.get("IsPriority").toBool()});
    return out;
}

std::string fileFormatName(int f)
{
    static const std::unordered_map<int, std::string> names = {
        {0, "Unknown"}, {1, "FLAC"}, {2, "AAC"}, {3, "ALAC"}, {4, "MP3"}, {5, "WAV"}, {6, "OGG"}, {7, "AIFF"},
        {8, "WMA"}, {12, "TIDAL"}, {13, "DSF"}, {14, "DFF"}, {15, "Qobuz"}, {17, "KKBox"}};
    const auto it = names.find(f);
    return it == names.end() ? "Unknown" : it->second;
}
// Roon's FORMAT column order: lossless, then lossy, then the services.
int fileFormatRank(int f)
{
    static const int order[] = {3, 1, 5, 7, 13, 14, 2, 4, 6, 8, 12, 15, 17, 0};
    const auto it = std::ranges::find(order, f);
    return it == std::end(order) ? 99 : int(it - std::begin(order));
}
// AlbumType as the client's Roon.Broker.Api has it (the catalog's older numbering is off by one
// past Single): Main 0, Single 1, Compilation 2, Other 3, Unknown 4, ExtendedPlay 5, Soundtrack 6, Show 7.
std::string albumTypeName(int t)
{
    switch (t) {
    case 0: return "Main release";
    case 1: return "Single";
    case 2: return "Compilation";
    case 3: return "Other";
    case 5: return "EP";
    case 6: return "Soundtrack";
    case 7: return "Show";
    default: return "Unknown";
    }
}
std::string sampleRateName(int hz)
{
    return formatDoubleG(hz / 1000.0, 6) + "kHz";
}

Json value(const std::string &id, const std::string &text, int count)
{
    Json v = Json::object();
    v["id"] = id;
    v["text"] = text;
    v["count"] = count;
    return v;
}

// A label row. "[no label]" is shown with its count but can't be picked: the Core matches
// RequireLabels against the albums' label objects (LibraryAlbumMatcher), and those albums have
// none, so it would always come back empty (probed: [""] -> 0 albums, [null] -> ignored).
Json labelValue(const std::string &s, int count)
{
    if (!s.empty())
        return value(s, s, count);
    Json v = value(s, "[no label]", count);
    v["disabled"] = true;
    return v;
}

// Name of a histogram's object value (GenreLite, PerformerLite, Location), empty while it's missing.
std::string objectName(const ObjectGraph &g, const Value &v, const NameFn &name, const std::string &column, bool *complete)
{
    const RoonObject *o = v.isRef() ? g.object(v.refOid()) : nullptr;
    if (!o || (o->str("Name").empty() && o->str("DisplayName").empty())) {
        *complete = false;
        return {};
    }
    if (column == "storage") {
        const std::string shown = trimmed(o->str("DisplayName"));
        return shown.empty() ? o->str("Name") : shown;
    }
    if (column == "genres" || column == "tags")
        return o->str("Name");
    return name(*o);
}

using Row = std::pair<Json, bool>;

Json byCount(std::vector<Row> &rows)
{
    std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
        const int ca = jint(a.first, "count"), cb = jint(b.first, "count");
        if (ca != cb)
            return ca > cb;
        if (a.second != b.second)
            return a.second;
        return localeAwareCompare(jstr(a.first, "text"), jstr(b.first, "text")) < 0;
    });
    Json out = Json::array();
    for (auto &r : rows)
        out.push_back(std::move(r.first));
    rows.clear();
    return out;
}

Json slice(const Json &arr, size_t from, size_t to)
{
    Json out = Json::array();
    for (size_t i = from; i < arr.size() && i < to; ++i)
        out.push_back(arr[i]);
    return out;
}

} // namespace

namespace {
// The list dialogs' headings (focus_list: menu_focus_genres, menu_focus_countries, ...) by column.
const char *dialogTitleOf(const std::string &id)
{
    static const std::pair<const char *, const char *> t[] = {
        {"genres", "Genres"}, {"composers", "Composers"}, {"performers", "Performers"}, {"production", "Production"},
        {"labels", "Labels"}, {"storage", "Storage locations"}, {"countries", "Countries"}, {"birthplaces", "Birth/formed places"},
        {"deathplaces", "Death/disbanded places"}, {"periods", "Periods"}, {"forms", "Forms"}, {"instrumentations", "Instrumentations"},
        {"tags", "Focus on tags"}, {"format", "Format"}, {"samplerate", "Sample rate"}, {"bitdepth", "Bit depth"},
        {"channels", "Channels"}, {"decade", "Year"}, {"added", "Import date"}};
    for (const auto &[k, v] : t)
        if (id == k)
            return v;
    return nullptr;
}

Json focusColumnsImpl(bool track, const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name, bool *complete)
{
    std::unordered_map<std::string, Json> applied;   // "column/id" -> filter
    if (filters.is_array())
        for (const Json &f : filters)
            applied[jstr(f, "column") + '/' + jstr(f, "id")] = f;
    Json cols = Json::array();
    // limit: rows shown before View more; more: "remote" (the Core lists them all) or "local".
    auto add = [&](const std::string &id, const std::string &title, Json values, size_t limit, bool multi, bool remote) {
        for (Json &m : values) {
            const std::string key = id + '/' + jstr(m, "id");
            const auto a = applied.find(key);
            m["selected"] = a != applied.end();
            m["exclude"] = a != applied.end() && jbool(a->second, "exclude");
        }
        Json shown = slice(values, 0, limit);
        // An applied value stays in sight even when it's past the first rows.
        for (size_t i = limit; i < values.size(); ++i)
            if (jbool(values[i], "selected"))
                shown.push_back(values[i]);
        const std::string more = remote ? "remote" : values.size() > limit ? "local" : "";
        cols.push_back(Json{{"id", id}, {"title", title}, {"multi", multi}, {"values", shown}, {"all", values}, {"more", more}});
    };
    // Object- or string-valued histograms by count (genres, people, labels, storage).
    auto named = [&](const std::string &column, const char *field) {
        std::vector<Row> rows;
        for (const Hist &h : hist(g, info, field, complete)) {
            if (h.count < 1)
                continue;
            if (h.value.isRef()) {
                const std::string text = objectName(g, h.value, name, column, complete);
                if (text.empty())
                    continue;
                // Genres filter by name (RequireGenres); people and locations by the object.
                const std::string id = column == "genres" ? text : std::to_string(h.value.refOid());
                rows.push_back({value(id, text, h.count), h.priority});
            } else {
                rows.push_back({labelValue(h.value.toString(), h.count), h.priority});
            }
        }
        return byCount(rows);
    };

    add("genres", "Genres", named("genres", "ToplevelGenres"), 6, true, true);

    // RELEASE DATE: decades of Years, oldest first, without counts (like Roon).
    {
        // AlbumFocusStats: the years between the oldest and newest (1901 .. next year), at least 30 of them.
        int lo = INT_MAX, hi = INT_MIN;
        const int next = Date::currentDate().year + 1;
        for (const Hist &h : hist(g, info, "Years", complete))
            if (h.count > 0) {
                lo = std::max(1901, std::min(lo, h.value.toInt()));
                hi = std::min(next, std::max(hi, h.value.toInt()));
            }
        Json rows = Json::array();
        if (lo != INT_MAX && hi - lo > 1) {
            if (hi - lo < 30)
                lo = hi - 30;
            for (int d = lo / 10 * 10; d <= hi; d += 10)
                rows.push_back(value(std::to_string(d), std::format("{}s", d), -1));
        }
        add("decade", "Release date", rows, 6, false, false);
        // menu_focus_year's histogram: the count per year (stats.years), oldest first.
        Json years = Json::array();
        std::vector<Hist> ys = hist(g, info, "Years", complete);
        std::stable_sort(ys.begin(), ys.end(), [](const Hist &x, const Hist &y) { return x.value.toInt() < y.value.toInt(); });
        for (const Hist &h : ys)
            if (h.count > 0 && h.value.toInt() > 0)
                years.push_back(Json{{"year", h.value.toInt()}, {"count", h.count}});
        cols.back()["years"] = years;
    }
    add("performers", "Performers", named("performers", "Performers"), 6, true, true);
    add("composers", "Composers", named("composers", "Composers"), 6, true, true);
    add("production", "Production", named("production", "Production"), 6, true, true);
    if (!track) {   // Albums only: Roon's Tracks have no Most played column
        Json rows = Json::array();
        for (int n : {25, 50, 100, 250, 500, 1000})
            rows.push_back(value(std::to_string(n), std::format("Top {} played", n), -1));
        add("mostplayed", "Most played", rows, 6, false, false);
    }
    // Days from Roon's focus_added_last_* options.
    const std::vector<std::pair<int, const char *>> spans = {{1, "Day"}, {7, "Week"}, {31, "Month"}, {93, "3 Months"},
                                                             {182, "6 Months"}, {365, "Year"}};
    {
        Json rows = Json::array();
        for (const auto &[d, t] : spans)
            rows.push_back(value(std::to_string(d), t, -1));
        Json played = rows;
        played.push_back(value("7300", "All time", -1));
        add("played", "Played in the last", played, 7, false, false);
        add("added", "Added in the last", rows, 6, false, false);
        // Custom import date range bounds (from ImportDate histogram) for "Added in the last" View more.
        Date minImp, maxImp;
        Json days = Json::array();   // menu_focus_added's heat map: one block per import day (stats.added)
        for (const Hist &h : hist(g, info, "ImportDate", complete)) {
            if (h.count <= 0)
                continue;
            const Bytes raw = h.value.toByteArray();
            if (raw.empty())
                continue;
            BinaryReader r(raw);
            const uint32_t v = r.flexInt();
            if (!r.ok() || v == 0)
                continue;
            const Date d{int(v >> 16), std::max(1, int((v >> 8) & 0xff)), std::max(1, int(v & 0xff))};
            if (!d.isValid())
                continue;
            days.push_back(Json{{"date", d.toIsoString()}, {"count", h.count}});
            if (!minImp.isValid() || d < minImp) minImp = d;
            if (!maxImp.isValid() || d > maxImp) maxImp = d;
        }
        Json &addedCol = cols.back();
        addedCol["more"] = "daterange";
        addedCol["minDate"] = (minImp.isValid() ? minImp : Date::currentDate().addYears(-1)).toIsoString();
        addedCol["maxDate"] = (maxImp.isValid() ? maxImp : Date::currentDate()).toIsoString();
        addedCol["days"] = days;
    }
    // RATING: AlbumFocusStats buckets (rating r counts for every bucket up to (r < 4 ? 1 : r / 2) - 1). Albums only: Roon's
    // Tracks have Picks under Other.
    if (!track) {
        int buckets[5] = {0, 0, 0, 0, 0};
        for (const Hist &h : hist(g, info, "Ratings", complete)) {
            const int r = h.value.toInt();
            if (r == 0)
                continue;
            for (int b = std::min(4, (r < 4 ? 1 : r / 2) - 1); b >= 0; --b)
                buckets[b] += h.count;
        }
        const std::vector<std::pair<int, const char *>> stars = {{1, "1+ stars"}, {4, "2+ stars"}, {6, "3+ stars"},
                                                                 {8, "4+ stars"}, {10, "5 stars"}};
        Json rows = Json::array();
        for (size_t i = 0; i < stars.size(); ++i)
            rows.push_back(value(std::to_string(stars[i].first), stars[i].second, buckets[i]));
        rows.push_back(value("picks", "Picks", info.field("IsPickCount").toInt()));
        add("rating", "Rating", rows, 6, false, false);
    }
    // ALBUM TYPE: a missing Value is the enum's default, Main.
    if (!track) {
        // AlbumFocusStats: by count, with Unknown always last.
        std::vector<Row> rows;
        Json unknown;
        for (const Hist &h : hist(g, info, "Types", complete)) {
            if (h.count <= 0)
                continue;
            Json v = value(std::to_string(h.value.toInt()), albumTypeName(h.value.toInt()), h.count);
            if (h.value.toInt() == 4)
                unknown = std::move(v);
            else
                rows.push_back({std::move(v), h.priority});
        }
        Json types = byCount(rows);
        if (!unknown.is_null())
            types.push_back(unknown);
        add("types", "Album type", types, 6, false, false);
    }
    {
        Json rows = Json::array();
        for (const auto &[id, text, field] : std::vector<std::tuple<const char *, const char *, const char *>>{
                 {"mqa", "MQA", "IsMQACount"}, {"live", "Live", "IsLiveCount"},
                 {"compilation", "Compilation", "IsCompilationCount"}, {"bootleg", "Bootleg", "IsBootlegCount"},
                 {"picks", "Picks", "IsPickCount"}, {"lyrics", "Lyrics", "HasLyricsCount"}}) {
            const std::string_view i = id;
            if (track && (i == "compilation" || i == "bootleg"))
                continue;   // TrackQueryInfo has no such counts
            if (!track && (i == "picks" || i == "lyrics"))
                continue;   // Albums: Picks is under Rating
            const int n = info.field(field).toInt();
            if (n > 0 || applied.contains(std::string("other/") + id))
                rows.push_back(value(id, text, n));
        }
        add("other", "Other", rows, 6, false, false);
    }
    if (!track)   // Roon's Tracks have no Labels column
        add("labels", "Labels", named("labels", "Labels"), 6, true, true);
    add("storage", "Storage locations", named("storage", "Locations"), 6, false, false);
    if (track) {
        // TrackFocusStats' inspector: the flags TrackFocus.ToQueryCriteria turns into Require/Exclude members.
        Json a = Json::array();
        for (const auto &[id, text, field] : std::vector<std::tuple<const char *, const char *, const char *>>{
                 {"exportable", "Exportable", nullptr}, {"banned", "Banned (in library)", nullptr}, {"identified", "Identified", nullptr},
                 {"corrupt", "Corrupt", nullptr}, {"available", "Available", nullptr}})
            a.push_back(value(id, text, field ? info.field(field).toInt() : -1));
        add("inspector", "Inspector", a, 6, false, false);
    } else {
        Json a = Json::array(), b = Json::array();
        for (const auto &[id, text] : std::vector<std::pair<const char *, const char *>>{
                 {"exportable", "Exportable"}, {"banned", "Banned (in library)"}, {"identified", "Identified"},
                 {"corrupt", "Corrupt"}, {"duplicates", "Duplicates"}, {"available", "Available"}, {"hidden", "Hidden"},
                 {"multiformat", "Multiple audio formats"}, {"contiguous", "Contiguous tracks"},
                 {"hasgenres", "Has genres"}, {"hascover", "Has cover"}, {"hasdate", "Has date"}})
            a.push_back(value(id, text, -1));
        for (const auto &[id, text, field] : std::vector<std::tuple<const char *, const char *, const char *>>{
                 {"large", "Large Cover", nullptr}, {"medium", "Medium Cover", nullptr}, {"small", "Small Cover", nullptr},
                 {"backcover", "Has back cover", "HasBackCoverCount"}, {"linernotes", "Has liner notes", "HasLinerNotesCount"},
                 {"pdf", "Has PDF", "HasPdfCount"}, {"images", "Has additional images", "HasAdditionalImagesCount"}})
            b.push_back(value(id, text, field ? info.field(field).toInt() : -1));
        // Cover sizes: MainImageSizes (Small 0, Medium 1, Large 2).
        for (const Hist &h : hist(g, info, "MainImageSizes", complete)) {
            const int i = 2 - h.value.toInt();
            if (i >= 0 && i < 3)
                b[size_t(i)]["count"] = h.count;
        }
        for (size_t i = 0; i < 3; ++i)
            if (jint(b[i], "count") < 0)
                b[i]["count"] = 0;
        auto rangeOf = [&](const char *field, int defMin, int defMax) {
            int lo = INT_MAX, hi = INT_MIN;
            for (const Hist &h : hist(g, info, field, complete)) {
                if (h.count <= 0)
                    continue;
                const int n = h.value.toInt();
                if (n <= 0)
                    continue;
                lo = std::min(lo, n);
                hi = std::max(hi, n);
            }
            return std::pair{lo == INT_MAX ? defMin : lo, hi == INT_MIN ? defMax : std::max(hi, lo + 1)};
        };
        const auto [tcMin, tcMax] = rangeOf("TrackCount", 1, 50);
        const auto [dcMin, dcMax] = rangeOf("MediaCount", 1, 10);
        auto rangeRow = [](const std::string &id, const std::string &text, int lo, int hi) {
            Json m = value(id, text, -1);
            m["kind"] = "range";
            m["rangeMin"] = lo;
            m["rangeMax"] = hi;
            return m;
        };
        b.push_back(rangeRow("trackcount", "Track count…", tcMin, tcMax));
        b.push_back(rangeRow("disccount", "Disc count…", dcMin, dcMax));
        add("inspector", "Inspector", a, 6, false, false);
        add("inspector2", "Inspector", b, 6, false, false);
    }
    {
        std::vector<Hist> f = hist(g, info, "FileFormat", complete);
        std::stable_sort(f.begin(), f.end(),
                         [](const Hist &x, const Hist &y) { return fileFormatRank(x.value.toInt()) < fileFormatRank(y.value.toInt()); });
        Json rows = Json::array();
        for (const Hist &h : f)
            if (h.count > 0)
                rows.push_back(value(std::to_string(h.value.toInt()), fileFormatName(h.value.toInt()), h.count));
        add("format", "Format", rows, 6, false, false);
    }
    auto ascending = [&](const char *field, const std::function<Json(const Hist &)> &row) {
        std::vector<Hist> l = hist(g, info, field, complete);
        std::stable_sort(l.begin(), l.end(), [](const Hist &x, const Hist &y) { return x.value.toInt() < y.value.toInt(); });
        Json rows = Json::array();
        for (const Hist &h : l)
            if (h.count > 0)
                rows.push_back(row(h));
        return rows;
    };
    add("samplerate", "Sample rate",
        ascending("SampleRate", [](const Hist &h) { return value(std::to_string(h.value.toInt()), sampleRateName(h.value.toInt()), h.count); }),
        6, false, false);
    add("bitdepth", "Bit depth",
        ascending("BitsPerSample", [](const Hist &h) {
            return value(std::to_string(h.value.toInt()), std::format("{}bit", h.value.toInt()), h.count);
        }),
        6, false, false);
    {
        std::vector<Hist> l = hist(g, info, "ChannelLayout", complete);
        // Roon lists "Other" first, then the layouts in order (survey [N4]).
        std::stable_sort(l.begin(), l.end(), [](const Hist &x, const Hist &y) {
            const std::string a = x.value.toString(), b = y.value.toString();
            const bool ao = a.empty() || a == "Other", bo = b.empty() || b == "Other";
            if (ao != bo)
                return ao;
            return compareUtf16(a, b) < 0;
        });
        Json rows = Json::array();
        for (const Hist &h : l)
            if (h.count > 0)
                rows.push_back(value(h.value.toString(), h.value.toString().empty() ? "Other" : h.value.toString(), h.count));
        add("channels", "Channel layout", rows, 6, false, false);
    }
    // Tags (menu_focus_tags, "Focus on tags"): the info's Tags histogram; the picker lists them all through GetTags.
    {
        std::vector<Row> rows;
        for (const Hist &h : hist(g, info, "Tags", complete)) {
            if (h.count < 1 || !h.value.isRef())
                continue;
            const std::string text = objectName(g, h.value, name, "tags", complete);
            if (!text.empty())
                rows.push_back({value(std::to_string(h.value.refOid()), text, h.count), h.priority});
        }
        add("tags", "Tags", byCount(rows), 6, false, true);
    }
    // The sample rate dialog's "Restrict lossy files to bitrate": the lossy bitrates the view has (kbps) and the applied limits.
    for (Json &c : cols)
        if (jstr(c, "id") == "samplerate") {
            int lo = INT_MAX, hi = INT_MIN;
            for (const Hist &h : hist(g, info, "LossyBitRate", complete))
                if (h.count > 0 && h.value.toInt() > 0) {
                    lo = std::min(lo, h.value.toInt());
                    hi = std::max(hi, h.value.toInt());
                }
            Json limit = Json::object({{"min", lo == INT_MAX ? 0 : lo}, {"max", hi == INT_MIN ? 0 : hi}});
            for (const auto &[k, f] : applied)
                if (jstr(f, "column") == "bitrate")
                    limit["applied"] = Json::object({{"min", jint(f, "min")}, {"max", jint(f, "max")}});
            c["bitrate"] = limit;
        }
    // Roon's empty lines: "No <column>" for the lists, "Nothing to show" under Other, "None available" for the quality columns.
    for (Json &c : cols) {
        const std::string id = jstr(c, "id");
        c["empty"] = id == "other" ? std::string("Nothing to show")
                   : (id == "format" || id == "samplerate" || id == "bitdepth" || id == "channels") ? std::string("None available")
                   : "No " + jstr(c, "title");
        if (const char *t = dialogTitleOf(id))
            c["dialogTitle"] = t;
    }
    return cols;
}
} // namespace

Json focusColumns(const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name, bool *complete)
{
    return focusColumnsImpl(false, g, info, filters, name, complete);
}

Json trackFocusColumns(const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name, bool *complete)
{
    return focusColumnsImpl(true, g, info, filters, name, complete);
}

FocusMore focusMoreMethod(const std::string &column)
{
    if (column == "genres") return {"GetGenres", "GenreLite"};
    if (column == "performers") return {"GetPerformers", "PerformerLite"};
    if (column == "composers") return {"GetComposers", "PerformerLite"};
    if (column == "production") return {"GetProduction", "PerformerLite"};
    if (column == "labels") return {"GetLabels", "string"};
    if (column == "tags") return {"GetTags", "TagLite"};
    return {};
}

Json focusMoreRows(const ObjectGraph &g, const std::string &column, const ValueList &items, const NameFn &name, bool *complete)
{
    std::vector<Row> rows;
    for (const Value &hi : items) {
        const Value &val = hi.get("Value");
        const int n = hi.get("Count").toInt();
        if (n < 1)
            continue;
        if (val.isRef()) {
            const std::string text = objectName(g, val, name, column, complete);
            if (text.empty())
                continue;
            const std::string id = column == "genres" ? text : std::to_string(val.refOid());
            rows.push_back({value(id, text, n), hi.get("IsPriority").toBool()});
        } else {
            rows.push_back({labelValue(val.toString(), n), hi.get("IsPriority").toBool()});
        }
    }
    return byCount(rows);
}

namespace {

// An IList<T> member as the Core sends it back (propType 24): the items, read by `item`, with or without the integer(length)
// prefix our writer puts in front (listMember); false when neither reading uses the bytes up exactly.
template <class T>
bool readListMember(const Bytes &raw, const std::function<T(BinaryReader &)> &item, std::vector<T> *out)
{
    for (int prefixed = 1; prefixed >= 0; --prefixed) {
        BinaryReader r(raw);
        if (prefixed)
            r.integer();
        const int32_t n = r.integer();
        std::vector<T> got;
        for (int32_t i = 0; i < n && r.ok(); ++i)
            got.push_back(item(r));
        if (r.ok() && r.atEnd() && n >= 0) {
            *out = std::move(got);
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<std::string> criteriaStrings(const Value &v)
{
    std::vector<std::string> out;
    readListMember<std::string>(v.toByteArray(), [](BinaryReader &r) { return r.string().value_or(std::string()); }, &out);
    return out;
}
std::vector<int> criteriaInts(const Value &v)
{
    std::vector<int> out;
    readListMember<int>(v.toByteArray(), [](BinaryReader &r) { return int(r.integer()); }, &out);
    return out;
}
std::vector<uint64_t> criteriaRefs(const Value &v)
{
    std::vector<uint64_t> out;
    readListMember<uint64_t>(v.toByteArray(), [](BinaryReader &r) { return uint64_t(r.flexLong()); }, &out);
    return out;
}
// Sooloos.NullDate (nullDate's layout, with or without the length prefix): {year, month, day}; year 0 = none.
std::tuple<int, int, int> criteriaDate(const Value &v)
{
    const Bytes raw = v.toByteArray();
    for (int prefixed = 1; prefixed >= 0; --prefixed) {
        BinaryReader r(raw);
        if (prefixed)
            r.integer();
        const uint32_t packed = r.flexInt();
        if (r.ok() && r.atEnd())
            return {int(packed >> 16), int((packed >> 8) & 0xff), int(packed & 0xff)};
    }
    return {0, 0, 0};
}

Json focusFromCriteria(bool track, const Value &c, const ObjectGraph &g, const NameFn &name, bool *complete)
{
    Json focus = Json::array();
    auto add = [&focus](const std::string &column, const std::string &id, const std::string &text, bool exclude) -> Json & {
        focus.push_back(Json{{"column", column}, {"id", id}, {"text", text}, {"exclude", exclude}});
        return focus.back();
    };
    auto has = [&c](const std::string &member) { return c.get(member).isValid(); };
    auto flag = [&c](const std::string &member) { return c.get(member).toBool(); };
    auto optInt = [&c](const std::string &member) -> std::optional<int> {
        const Value &v = c.get(member);
        if (!v.isValid())
            return std::nullopt;
        return v.toInt();
    };
    for (const bool ex : {false, true}) {
        for (const std::string &x : criteriaStrings(c.get(pm(ex, "Genres"))))
            add("genres", x, x, ex);
        for (const std::string &x : criteriaStrings(c.get(pm(ex, "Labels"))))
            add("labels", x, x, ex);
        for (const std::string &x : criteriaStrings(c.get(pm(ex, "ChannelLayout"))))
            add("channels", x, x.empty() ? std::string("Other") : x, ex);
        for (const auto &[member, column] : std::vector<std::pair<const char *, const char *>>{
                 {"Performers", "performers"}, {"Composers", "composers"}, {"Production", "production"}, {"Locations", "storage"},
                 {"Tags", "tags"}}) {
            for (const uint64_t oid : criteriaRefs(c.get(pm(ex, member)))) {
                const std::string text = objectName(g, Value(ObjRef{oid}), name, column, complete);
                add(column, std::to_string(oid), text, ex);
            }
        }
        if (!track)
            for (const int t : criteriaInts(c.get(pm(ex, "Types"))))
                add("types", std::to_string(t), albumTypeName(t), ex);
        for (const int f : criteriaInts(c.get(pm(ex, "FileFormats"))))
            add("format", std::to_string(f), fileFormatName(f), ex);
        for (const int hz : criteriaInts(c.get(pm(ex, "SampleRates"))))
            add("samplerate", std::to_string(hz), sampleRateName(hz), ex);
        for (const int b : criteriaInts(c.get(pm(ex, "BitsPerSample"))))
            add("bitdepth", std::to_string(b), std::format("{}bit", b), ex);
        if (const auto n = optInt(pm(ex, "InTheMostPlayedN")); n && *n > 0)
            add("mostplayed", std::to_string(*n), std::format("{} Most played", *n), ex);
        static const std::map<int, std::string> spans = {{1, "day"}, {7, "week"}, {31, "month"}, {93, "3 months"},
                                                         {182, "6 months"}, {365, "year"}};
        auto span = [](int d) { const auto it = spans.find(d); return it == spans.end() ? std::format("{} days", d) : it->second; };
        if (const auto d = optInt(pm(ex, "PlayedInLastNDays")); d && *d > 0)
            add("played", std::to_string(*d), *d == 7300 ? std::string("Played") : "Played in the last " + span(*d), ex);
        if (const auto d = optInt(pm(ex, "ImportedInLastNDays")); d && *d > 0)
            add("added", std::to_string(*d), "Added in the last " + span(*d), ex);
        // RatingFocusUnit: a rating and everything above it.
        if (const std::vector<int> r = criteriaInts(c.get(pm(ex, "Ratings"))); !r.empty()) {
            const int lo = *std::ranges::min_element(r);
            static const std::map<int, const char *> stars = {{1, "1+ stars"}, {4, "2+ stars"}, {6, "3+ stars"}, {8, "4+ stars"}, {10, "5 stars"}};
            const auto it = stars.find(lo);
            add("rating", std::to_string(lo), it == stars.end() ? std::format("{}+ stars", (lo + 1) / 2) : std::string(it->second), ex);
        }
        if (flag(pm(ex, "IsPick")))
            add(track ? "other" : "rating", "picks", "Picks", ex);
        for (const auto &[id, member] : kOtherFlags)
            if ((!track || id == "mqa" || id == "live") && flag(pm(ex, member))) {
                static const std::map<std::string, std::string> texts = {{"mqa", "MQA"}, {"live", "Live"}, {"compilation", "Compilation"},
                                                                         {"bootleg", "Bootleg"}};
                add("other", id, texts.at(id), ex);
            }
        if (track) {
            if (flag(pm(ex, "HasLyrics")))
                add("other", "lyrics", "Lyrics", ex);
            for (const auto &[id, member, text] : std::vector<std::tuple<const char *, const char *, const char *>>{
                     {"exportable", "IsExportSupported", "Exportable"}, {"banned", "IsBanned", "Banned (in library)"},
                     {"identified", "IsIdentified", "Identified"}, {"corrupt", "IsCorrupt", "Corrupt"},
                     {"available", "IsAvailable", "Available"}})
                if (flag(pm(ex, member)))
                    add("inspector", id, text, ex);
        } else {
            static const std::map<std::string, std::pair<std::string, std::string>> inspector = {
                {"exportable", {"inspector", "Exportable"}}, {"banned", {"inspector", "Banned (in library)"}},
                {"identified", {"inspector", "Identified"}}, {"corrupt", {"inspector", "Corrupt"}},
                {"available", {"inspector", "Available"}}, {"multiformat", {"inspector", "Multiple audio formats"}},
                {"contiguous", {"inspector", "Contiguous tracks"}}, {"hasgenres", {"inspector", "Has genres"}},
                {"hascover", {"inspector", "Has cover"}}, {"hasdate", {"inspector", "Has date"}},
                {"backcover", {"inspector2", "Has back cover"}}, {"linernotes", {"inspector2", "Has liner notes"}},
                {"pdf", {"inspector2", "Has PDF"}}, {"images", {"inspector2", "Has additional images"}}};
            for (const auto &[id, member] : kInspectorFlags)
                if (flag(pm(ex, member))) {
                    const auto &[column, text] = inspector.at(id);
                    add(column, id, text, ex);
                }
            static const std::pair<int, std::pair<const char *, const char *>> sizes[] = {
                {0, {"small", "Small Cover"}}, {1, {"medium", "Medium Cover"}}, {2, {"large", "Large Cover"}}};
            for (const int sz : criteriaInts(c.get(pm(ex, "MainImageSizes"))))
                for (const auto &[n, idText] : sizes)
                    if (n == sz)
                        add("inspector2", idText.first, idText.second, ex);
        }
    }
    if (!track && flag("RequireDuplicates"))
        add("inspector", "duplicates", "Duplicates", false);
    if (flag("RequireHidden"))
        add("inspector", "hidden", "Hidden", false);
    // Lossy bit rate range (menu_focus_sample_rate).
    {
        const int lo = optInt("MinLossyBitRate").value_or(0), hi = optInt("MaxLossyBitRate").value_or(0);
        if (lo > 0 || hi > 0) {
            Json &f = add("bitrate", std::format("{}-{}", lo, hi),
                          "Lossy " + (lo > 0 && hi > 0 ? std::format("{}–{}", lo, hi) : hi > 0 ? std::format("up to {}", hi) : std::format("{}+", lo)) + " kbps",
                          false);
            f["min"] = lo;
            f["max"] = hi;
        }
    }
    // Release date: a decade row (its first and last year) or the Year dialog's range.
    {
        const auto [y0, m0, d0] = criteriaDate(c.get("MinDate"));
        const auto [y1, m1, d1] = criteriaDate(c.get("MaxDate"));
        if (y0 > 0 && y1 > 0) {
            const bool ex = flag("InvertDateRange");
            if (y0 % 10 == 0 && y1 == y0 + 9) {
                add("decade", std::to_string(y0), std::format("{}s", y0), ex);
            } else {
                Json &f = add("decade", std::to_string(y0), y0 == y1 ? std::format("Year: {}", y0) : std::format("Year: {}–{}", y0, y1), ex);
                f["min"] = y0;
                f["max"] = y1;
            }
        }
    }
    // Import date range ("Added <from> to <to>").
    {
        const auto [y0, m0, d0] = criteriaDate(c.get("MinImportDate"));
        const auto [y1, m1, d1] = criteriaDate(c.get("MaxImportDate"));
        if (y0 > 0 || y1 > 0) {
            const std::string from = y0 > 0 ? std::format("{:04}-{:02}-{:02}", y0, m0, d0) : std::string();
            const std::string to = y1 > 0 ? std::format("{:04}-{:02}-{:02}", y1, m1, d1) : std::string();
            add("added", from + ".." + to, "Added " + from + " to " + to, flag("InvertImportDateRange"));
        }
    }
    if (!track) {
        for (const auto &[column, member, unit] : std::vector<std::tuple<const char *, const char *, const char *>>{
                 {"trackcount", "TrackCount", "Tracks"}, {"disccount", "MediaCount", "Discs"}}) {
            const int lo = optInt(std::string("Min") + member).value_or(0), hi = optInt(std::string("Max") + member).value_or(0);
            if (lo > 0 || hi > 0) {
                Json &f = add(column, std::format("{}-{}", lo, hi), std::format("{}: {}–{}", unit, lo, hi), false);
                f["min"] = lo;
                f["max"] = hi;
            }
        }
    }
    Json modes = Json::object();
    for (const auto &[column, member] : kModes)
        if (has(member))
            modes[column] = c.get(member).toInt() == 1 ? "any" : "all";
    Json out{{"focus", focus}, {"modes", modes}, {"filter", c.get("TextFilter").toString()},
             {"favorites", flag("RequireIsFavorite")}};
    return out;
}

} // namespace loom::intern2
