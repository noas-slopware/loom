#include "BrowserFocus.h"

#include "ObjectGraph.h"
#include "Wire.h"

#include "base/Strings.h"

#include <algorithm>
#include <climits>
#include <format>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace loom::intern2 {

using namespace loom::base;

namespace {

// IList<T> as a criteria member (propType 23): integer(bodyLen) + flexInt(n) + items.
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
    return listMember([&](BinaryWriter &w) { for (const std::string &x : xs) w.string(x); }, int(xs.size()));
}
Bytes intList(const std::vector<int> &xs)
{
    return listMember([&](BinaryWriter &w) { for (int x : xs) w.integer(x); }, int(xs.size()));
}
Bytes refList(const std::vector<uint64_t> &xs)
{
    return listMember([&](BinaryWriter &w) { for (uint64_t x : xs) w.flexLong(x); }, int(xs.size()));
}
// Sooloos.NullDate member: integer(len) + flexInt(year << 16 | month << 8 | day) (AlbumFocus.cpp's nullDate).
Bytes nullDate(int y, int m, int d)
{
    BinaryWriter inner;
    inner.flexInt((int64_t(y) << 16) | (m << 8) | d);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}
std::string pm(bool exclude, const char *member)
{
    return std::string(exclude ? "Exclude" : "Require") + member;
}
int toInt(const std::string &s) { return parseInt32(s).value_or(0); }
uint64_t toULongLong(const std::string &s) { return parseUInt64(s).value_or(0); }

// One column of the panel: how a value of it is read from the QueryInfo and what it becomes in the criteria.
enum class Vt { Genre, String, Object, Int };
struct ColSpec {
    const char *id;
    const char *title;
    const char *infoField;     // DataList<HistogramItem<T>> on the QueryInfo
    Vt valueType;
    const char *member;        // <Require|Exclude><member> on the criteria
    const char *modeMember;    // <...>Mode, or nullptr
    const char *modeId;        // key of the modes map
    const char *moreMethod;    // QueryInfo::<method>(string) -> IList<HistogramItem<T>>, or nullptr
    const char *moreType;
};

struct Hist {
    Value value;
    int count;
    bool priority;
};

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

Json value(const std::string &id, const std::string &text, int count)
{
    return Json{{"id", id}, {"text", text}, {"count", count}};
}

std::string objectText(const ObjectGraph &g, const Value &v, const NameFn &name, const std::string &column, bool *complete)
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

std::string typeName(int t)
{
    return t == 1 ? "Individual" : t == 2 ? "Group" : "Unknown";
}

// ---- Artists / Composers ---------------------------------------------------------------------------------------
// Roon's columns (artistbrowser / composerbrowser focus rows, headers from the generic list at focus.broo:785): Artists have
// Countries, Genres, Performer type, Storage locations, Inspector and Tags; Composers Periods, Countries, Birth places, Death
// places, Genres, Storage locations, Inspector and Tags.
std::vector<ColSpec> performerSpecs(bool composer)
{
    const ColSpec genres{"genres", "Genres", "ToplevelGenres", Vt::Genre, "Genres", "GenresMode", "genres", "GetGenres", "GenreLite"};
    const ColSpec countries{"countries", "Countries", "Countries", Vt::String, "Countries", "CountriesMode", "countries", "GetCountries", "string"};
    const ColSpec tags{"tags", "Tags", composer ? "ComposerTags" : "PerformerTags", Vt::Object, composer ? "ComposerTags" : "PerformerTags",
                       nullptr, nullptr, composer ? "GetComposerTags" : "GetPerformerTags", "TagLite"};
    const ColSpec storage{"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr};
    if (!composer)
        return {countries, genres, {"types", "Performer type", "Types", Vt::Int, "Types", nullptr, nullptr, nullptr, nullptr}, storage, tags};
    return {
        {"periods", "Periods", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        countries,
        {"birthplaces", "Birth places", "BirthPlaces", Vt::String, "BirthPlaces", "BirthPlacesMode", "birthplaces", "GetBirthPlaces", "string"},
        {"deathplaces", "Death places", "DeathPlaces", Vt::String, "DeathPlaces", "DeathPlacesMode", "deathplaces", "GetDeathPlaces", "string"},
        genres, storage, tags,
    };
}
// What the criteria are built from: every column PerformerFocus.ToQueryCriteria knows, in its order (one PerformerFocus
// serves both pages, so the *Mode members of the columns a page doesn't show still go out, as the client sends them).
std::vector<ColSpec> performerCriteriaSpecs(bool composer)
{
    return {
        {"genres", "Genres", "ToplevelGenres", Vt::Genre, "Genres", "GenresMode", "genres", "GetGenres", "GenreLite"},
        {"types", "Performer type", "Types", Vt::Int, "Types", nullptr, nullptr, nullptr, nullptr},
        {"countries", "Countries", "Countries", Vt::String, "Countries", "CountriesMode", "countries", "GetCountries", "string"},
        {"periods", "Periods", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        {"birthplaces", "Birth places", "BirthPlaces", Vt::String, "BirthPlaces", "BirthPlacesMode", "birthplaces", "GetBirthPlaces", "string"},
        {"deathplaces", "Death places", "DeathPlaces", Vt::String, "DeathPlaces", "DeathPlacesMode", "deathplaces", "GetDeathPlaces", "string"},
        {"tags", "Tags", composer ? "ComposerTags" : "PerformerTags", Vt::Object, composer ? "ComposerTags" : "PerformerTags", nullptr, nullptr,
         composer ? "GetComposerTags" : "GetPerformerTags", "TagLite"},
        {"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr},
    };
}
// WorkFocus.ToQueryCriteria's columns, in its order.
std::vector<ColSpec> workCriteriaSpecs()
{
    return {
        {"composers", "Composers", "Composers", Vt::Object, "Composers", "ComposersMode", "composers", "GetComposers", "PerformerLite"},
        {"periods", "Periods", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        {"forms", "Forms", "Forms", Vt::String, "Forms", "FormsMode", "forms", "GetForms", "string"},
        {"instrumentations", "Instrumentations", "Instrumentations", Vt::String, "Instrumentations", "InstrumentationsMode",
         "instrumentations", "GetInstrumentations", "string"},
        {"tags", "Tags", "Tags", Vt::Object, "Tags", nullptr, nullptr, "GetTags", "TagLite"},
        {"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr},
    };
}
// Compositions: Periods, Instrumentations, Forms, Composers, Storage locations, Inspector, Tags (no Genres).
std::vector<ColSpec> workSpecs()
{
    return {
        {"periods", "Periods", "Periods", Vt::String, "Periods", "PeriodsMode", "periods", nullptr, nullptr},
        {"instrumentations", "Instrumentations", "Instrumentations", Vt::String, "Instrumentations", "InstrumentationsMode",
         "instrumentations", "GetInstrumentations", "string"},
        {"forms", "Forms", "Forms", Vt::String, "Forms", "FormsMode", "forms", "GetForms", "string"},
        {"composers", "Composers", "Composers", Vt::Object, "Composers", "ComposersMode", "composers", "GetComposers", "PerformerLite"},
        {"storage", "Storage locations", "Locations", Vt::Object, "Locations", nullptr, nullptr, nullptr, nullptr},
        {"tags", "Tags", "Tags", Vt::Object, "Tags", nullptr, nullptr, "GetTags", "TagLite"},
    };
}

Fields specCriteria(const std::vector<ColSpec> &specs, const Json &filters, const Json &modes, Fields out)
{
    std::map<std::string, std::vector<std::string>> strings;
    std::map<std::string, std::vector<int>> ints;
    std::map<std::string, std::vector<uint64_t>> refs;
    std::unordered_map<std::string, const ColSpec *> byId;
    for (const ColSpec &s : specs)
        byId[s.id] = &s;
    if (filters.is_array()) {
        for (const Json &f : filters) {
            const auto it = byId.find(jstr(f, "column"));
            if (it == byId.end())
                continue;
            const ColSpec *s = it->second;
            const std::string id = jstr(f, "id");
            const bool ex = jbool(f, "exclude");
            switch (s->valueType) {
            case Vt::Genre:
            case Vt::String:
                strings[pm(ex, s->member)].push_back(id);
                break;
            case Vt::Int:
                ints[pm(ex, s->member)].push_back(toInt(id));
                break;
            case Vt::Object:
                refs[pm(ex, s->member)].push_back(toULongLong(id));
                break;
            }
        }
    }
    for (const auto &[k, v] : strings)
        out.push_back({k, strList(v)});
    for (const auto &[k, v] : ints)
        out.push_back({k, intList(v)});
    for (const auto &[k, v] : refs)
        out.push_back({k, refList(v)});
    // CriteriaMode: And 0, Or 1. Every column with a Match all / Match any popup sends its mode, as the client does.
    for (const ColSpec &s : specs)
        if (s.modeMember)
            out.push_back({s.modeMember, jstrOr(modes, s.modeId, "all") == "any" ? 1 : 0});
    return out;
}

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

// A range row ("Album count…", "Performance count…"): kind "range" with the limits the histogram shows.
Json rangeRow(const std::string &id, const std::string &text, int lo, int hi)
{
    Json m = value(id, text, -1);
    m["kind"] = "range";
    m["rangeMin"] = lo;
    m["rangeMax"] = hi;
    return m;
}
std::pair<int, int> rangeOf(const ObjectGraph &g, const RoonObject &info, const char *field, int defMin, int defMax, bool *complete)
{
    int lo = INT_MAX, hi = INT_MIN;
    for (const Hist &h : hist(g, info, field, complete)) {
        if (h.count <= 0 || h.value.toInt() <= 0)
            continue;
        lo = std::min(lo, h.value.toInt());
        hi = std::max(hi, h.value.toInt());
    }
    return {lo == INT_MAX ? defMin : lo, hi == INT_MIN ? defMax : std::max(hi, lo + 1)};
}

Json slice(const Json &arr, size_t from, size_t to)
{
    Json out = Json::array();
    for (size_t i = from; i < arr.size() && i < to; ++i)
        out.push_back(arr[i]);
    return out;
}

// A column whose rows are the fixed ones given, marked with the applied filters of that column.
Json markedValues(const Json &values, const Json &filters, const std::string &column)
{
    Json marked = Json::array();
    for (const Json &v : values) {
        Json m = v;
        bool on = false, ex = false;
        if (filters.is_array())
            for (const Json &fm : filters)
                if (jstr(fm, "column") == column && jstr(fm, "id") == jstr(m, "id")) {
                    on = true;
                    ex = jbool(fm, "exclude");
                }
        m["selected"] = on;
        m["exclude"] = ex;
        marked.push_back(m);
    }
    return marked;
}

Json specColumns(const std::vector<ColSpec> &specs, const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name,
                 bool *complete, const Json &extra)
{
    std::unordered_map<std::string, Json> applied;
    if (filters.is_array())
        for (const Json &f : filters)
            applied[jstr(f, "column") + '/' + jstr(f, "id")] = f;
    Json cols = Json::array();
    auto add = [&](const std::string &id, const std::string &title, Json values, size_t limit, bool multi, bool remote) {
        for (Json &m : values) {
            const std::string key = id + '/' + jstr(m, "id");
            const auto a = applied.find(key);
            m["selected"] = a != applied.end();
            m["exclude"] = a != applied.end() && jbool(a->second, "exclude");
        }
        Json shown = slice(values, 0, limit);
        for (size_t i = limit; i < values.size(); ++i)
            if (jbool(values[i], "selected"))
                shown.push_back(values[i]);
        // Roon's empty line per column ("No Storage locations", "No Countries", ...: focus_list_data_option).
        cols.push_back(Json{{"id", id}, {"title", title}, {"multi", multi}, {"values", shown}, {"all", values},
                            {"more", remote ? "remote" : values.size() > limit ? "local" : ""}, {"empty", "No " + title}});
    };
    for (const ColSpec &s : specs) {
        using Row = std::pair<Json, bool>;
        std::vector<Row> rows;
        for (const Hist &h : hist(g, info, s.infoField, complete)) {
            if (h.count < 1)
                continue;
            const std::string column = s.id;
            if (s.valueType == Vt::Int) {
                rows.push_back({value(std::to_string(h.value.toInt()), typeName(h.value.toInt()), h.count), h.priority});
            } else if (h.value.isRef()) {
                const std::string text = objectText(g, h.value, name, column, complete);
                if (text.empty())
                    continue;
                // Genres filter by name (RequireGenres); people, tags and locations by the object.
                rows.push_back({value(s.valueType == Vt::Genre ? text : std::to_string(h.value.refOid()), text, h.count), h.priority});
            } else if (!h.value.toString().empty()) {
                rows.push_back({value(h.value.toString(), h.value.toString(), h.count), h.priority});
            }
        }
        std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
            const int ca = jint(a.first, "count"), cb = jint(b.first, "count");
            if (ca != cb)
                return ca > cb;
            if (a.second != b.second)
                return a.second;
            return localeAwareCompare(jstr(a.first, "text"), jstr(b.first, "text")) < 0;
        });
        Json values = Json::array();
        for (const auto &r : rows)
            values.push_back(r.first);
        add(s.id, s.title, values, 6, s.modeMember != nullptr, s.moreMethod != nullptr);
    }
    // The extra columns (Inspector and its range link) go before Tags, as Roon draws them.
    Json ordered = Json::array();
    for (const Json &c : cols)
        if (jstr(c, "id") != "tags")
            ordered.push_back(c);
    for (const Json &c : extra)
        ordered.push_back(c);
    for (const Json &c : cols)
        if (jstr(c, "id") == "tags")
            ordered.push_back(c);
    for (Json &c : ordered)
        if (const char *t = dialogTitleOf(jstr(c, "id")))
            c["dialogTitle"] = t;
    return ordered;
}

} // namespace

// ---- Artists / Composers criteria ---------------------------------------------------------------------------------

Fields performerFocusCriteria(bool composer, const Json &filters, const Json &modes)
{
    Fields out;
    Json plain = Json::array();
    if (filters.is_array()) {
        for (const Json &f : filters) {
            const std::string col = jstr(f, "column");
            const bool ex = jbool(f, "exclude");
            if (col == "albumcount") {
                const int lo = jint(f, "min"), hi = jint(f, "max");
                if (lo > 0)
                    out.push_back({"MinAlbumCount", lo});
                if (hi > 0)
                    out.push_back({"MaxAlbumCount", hi});
            } else if (col == "flags") {
                // PerformerFocus: Export supported, Banned (in library), Has genres (HasGenresFocusUnit).
                const std::string id = jstr(f, "id");
                if (id == "exportable")
                    out.push_back({pm(ex, composer ? "IsComposerExportSupported" : "IsExportSupported"), true});
                else if (id == "banned")
                    out.push_back({pm(ex, "IsBanned"), true});
                else if (id == "hasgenres")
                    out.push_back({pm(ex, "HasGenres"), true});
            } else {
                plain.push_back(f);
            }
        }
    }
    return specCriteria(performerCriteriaSpecs(composer), plain, modes, std::move(out));
}

Json performerFocusColumns(bool composer, const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name,
                           bool *complete)
{
    // Inspector: Artists have the "Album count" link (number popup) and Has genres, Export supported, Banned (in library);
    // Composers Export supported and Banned (in library) (menu_focus_artist_inspector / composerbrowser focus row).
    Json extra = Json::array();
    if (!composer) {
        const auto [lo, hi] = rangeOf(g, info, "AlbumCount", 1, 50, complete);
        const Json values = Json::array({rangeRow("albumcount", "Album count", lo, hi)});
        extra.push_back(Json{{"id", "albumcount"}, {"title", "Album count"}, {"group", "Inspector"}, {"multi", false}, {"more", ""},
                             {"values", values}, {"all", values}});
    }
    {
        Json values = composer ? Json::array({value("exportable", "Export supported", -1), value("banned", "Banned (in library)", -1)})
                               : Json::array({value("hasgenres", "Has genres", -1), value("exportable", "Export supported", -1),
                                              value("banned", "Banned (in library)", -1)});
        const Json marked = markedValues(values, filters, "flags");
        extra.push_back(Json{{"id", "flags"}, {"title", "Inspector"}, {"group", "Inspector"}, {"multi", false}, {"values", marked},
                             {"all", marked}, {"more", ""}});
    }
    return specColumns(performerSpecs(composer), g, info, filters, name, complete, extra);
}

FocusMore performerFocusMoreMethod(bool composer, const std::string &column)
{
    for (const ColSpec &s : performerCriteriaSpecs(composer))
        if (column == s.id && s.moreMethod)
            return {s.moreMethod, s.moreType};
    return {};
}

// ---- Compositions criteria ------------------------------------------------------------------------------------------

Fields workFocusCriteria(const Json &filters, const Json &modes)
{
    Fields out;
    Json plain = Json::array();
    if (filters.is_array()) {
        for (const Json &f : filters) {
            const std::string col = jstr(f, "column");
            const bool ex = jbool(f, "exclude");
            const std::string id = jstr(f, "id");
            if (col == "compositiondate") {
                // Decades of the composition date (WorkFocus.ToQueryCriteria: MinCompositionDate / MaxCompositionDate, inverted for exclude).
                const int y = toInt(id);
                out.push_back({"MinCompositionDate", nullDate(y, 0, 0)});
                out.push_back({"MaxCompositionDate", nullDate(y + 9, 12, 31)});
                if (ex)
                    out.push_back({"InvertCompositionDateRange", true});
            } else if (col == "performancecount") {
                const int lo = jint(f, "min"), hi = jint(f, "max");
                if (lo > 0)
                    out.push_back({"MinPerformanceCount", lo});
                if (hi > 0)
                    out.push_back({"MaxPerformanceCount", hi});
            } else if (col == "flags") {
                // WorkFocus' inspector: Banned (in library).
                if (id == "banned")
                    out.push_back({pm(ex, "IsBanned"), true});
            } else {
                plain.push_back(f);
            }
        }
    }
    return specCriteria(workCriteriaSpecs(), plain, modes, std::move(out));
}

Json workFocusColumns(const ObjectGraph &g, const RoonObject &info, const Json &filters, const NameFn &name, bool *complete)
{
    // Inspector (menu_focus_work_inspector): the "Recording count" link with its number popup and Banned (in library). Roon's
    // Compositions have no composition date column (a filter on it from before still applies: workFocusCriteria).
    Json extra = Json::array();
    {
        const auto [lo, hi] = rangeOf(g, info, "PerformanceCount", 1, 50, complete);
        const Json values = Json::array({rangeRow("performancecount", "Recording count", lo, hi)});
        extra.push_back(Json{{"id", "performancecount"}, {"title", "Recording count"}, {"group", "Inspector"}, {"multi", false},
                             {"values", values}, {"all", values}, {"more", ""}});
    }
    {
        const Json marked = markedValues(Json::array({value("banned", "Banned (in library)", -1)}), filters, "flags");
        extra.push_back(Json{{"id", "flags"}, {"title", "Inspector"}, {"group", "Inspector"}, {"multi", false}, {"values", marked},
                             {"all", marked}, {"more", ""}});
    }
    return specColumns(workSpecs(), g, info, filters, name, complete, extra);
}

FocusMore workFocusMoreMethod(const std::string &column)
{
    for (const ColSpec &s : workCriteriaSpecs())
        if (column == s.id && s.moreMethod)
            return {s.moreMethod, s.moreType};
    return {};
}

std::vector<uint64_t> browserFocusFilterOids(const Json &filters)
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

Json browserFocusFromCriteria(const std::string &page, const Value &c, const ObjectGraph &g, const NameFn &name, bool *complete)
{
    const bool works = page == "works";
    const bool composer = page == "composers";
    Json focus = Json::array();
    auto add = [&focus](const std::string &column, const std::string &id, const std::string &text, bool exclude) -> Json & {
        focus.push_back(Json{{"column", column}, {"id", id}, {"text", text}, {"exclude", exclude}});
        return focus.back();
    };
    auto optInt = [&c](const std::string &member) { return c.get(member).isValid() ? c.get(member).toInt() : 0; };
    const std::vector<ColSpec> specs = works ? workCriteriaSpecs() : performerCriteriaSpecs(composer);
    for (const bool ex : {false, true}) {
        for (const ColSpec &sp : specs) {
            const Value &m = c.get(pm(ex, sp.member));
            switch (sp.valueType) {
            case Vt::Genre:
            case Vt::String:
                for (const std::string &x : criteriaStrings(m))
                    add(sp.id, x, x, ex);
                break;
            case Vt::Int:
                for (const int x : criteriaInts(m))
                    add(sp.id, std::to_string(x), typeName(x), ex);
                break;
            case Vt::Object:
                for (const uint64_t oid : criteriaRefs(m))
                    add(sp.id, std::to_string(oid), objectText(g, Value(ObjRef{oid}), name, sp.id, complete), ex);
                break;
            }
        }
        if (works) {
            if (c.get(pm(ex, "IsBanned")).toBool())
                add("flags", "banned", "Banned (in library)", ex);
        } else {
            if (c.get(pm(ex, composer ? "IsComposerExportSupported" : "IsExportSupported")).toBool())
                add("flags", "exportable", "Export supported", ex);
            if (c.get(pm(ex, "IsBanned")).toBool())
                add("flags", "banned", "Banned (in library)", ex);
            if (c.get(pm(ex, "HasGenres")).toBool())
                add("flags", "hasgenres", "Has genres", ex);
        }
    }
    auto range = [&](const char *column, const char *member, const char *unit) {
        const int lo = optInt(std::string("Min") + member), hi = optInt(std::string("Max") + member);
        if (lo > 0 || hi > 0) {
            Json &f = add(column, std::format("{}-{}", lo, hi), std::format("{}: {}–{}", unit, lo, hi), false);
            f["min"] = lo;
            f["max"] = hi;
        }
    };
    if (works) {
        range("performancecount", "PerformanceCount", "Recordings");
        const auto [y0, m0, d0] = criteriaDate(c.get("MinCompositionDate"));
        if (y0 > 0)
            add("compositiondate", std::to_string(y0), std::format("{}s", y0), c.get("InvertCompositionDateRange").toBool());
    } else {
        range("albumcount", "AlbumCount", "Albums");
    }
    Json modes = Json::object();
    for (const ColSpec &sp : specs)
        if (sp.modeMember && c.get(sp.modeMember).isValid())
            modes[sp.modeId] = c.get(sp.modeMember).toInt() == 1 ? "any" : "all";
    return Json{{"focus", focus}, {"modes", modes}, {"filter", c.get("TextFilter").toString()},
                {"favorites", c.get("RequireIsFavorite").toBool()}};
}

} // namespace loom::intern2
