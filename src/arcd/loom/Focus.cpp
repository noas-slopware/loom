#include "Focus.h"

#include "Rows.h"

#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <climits>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <span>

namespace arc::loomapi {

using namespace loom::base;

namespace {

enum class Kind { Genre, Person, Place, Text, Number, AlbumType, PersonType, Format };

// One list of the panel: where the QueryInfo has it, and what its values become in the criteria.
struct Column {
    const char *id, *title, *dialog;
    const char *info;       // the QueryInfo's histogram
    Kind kind;
    const char *member;     // require<member>, exclude<member>
    const char *mode;       // <mode>Mode: match all (0) or any (1); null: no such choice
    const char *list;       // /focus/<browser>/<list>, every value there is; null: the QueryInfo has them all
};

const std::vector<Column> &columnsOf(const std::string &page)
{
    static const std::map<std::string, std::vector<Column>> t = {
        {"albums",
         {{"genres", "Genres", "Genres", "genres", Kind::Genre, "Genres", "genres", nullptr},
          {"performers", "Performers", "Performers", "performers", Kind::Person, "Performers", "performers", "artists"},
          {"composers", "Composers", "Composers", "composers", Kind::Person, "Composers", "composers", "artists"},
          {"production", "Production", "Production", "production", Kind::Person, "Production", "production", "artists"},
          {"types", "Album type", nullptr, "albumType", Kind::AlbumType, "Types", nullptr, nullptr},
          {"labels", "Labels", "Labels", "labels", Kind::Text, "Labels", "labels", "labels"},
          {"storage", "Storage locations", "Storage locations", "storageLocations", Kind::Place, "Locations", nullptr, nullptr},
          {"format", "Format", "Format", "format", Kind::Format, "Formats", nullptr, nullptr},
          {"samplerate", "Sample rate", "Sample rate", "sampleRate", Kind::Number, "SampleRates", nullptr, nullptr},
          {"bitdepth", "Bit depth", "Bit depth", "bitDepth", Kind::Number, "BitsPerSample", nullptr, nullptr},
          {"channels", "Channel layout", "Channels", "channelLayout", Kind::Text, "ChannelLayout", nullptr, nullptr}}},
        {"tracks",
         {{"genres", "Genres", "Genres", "allGenres", Kind::Genre, "Genres", "genres", nullptr},
          {"performers", "Performers", "Performers", "performers", Kind::Person, "Performers", "performers", "artists"},
          {"composers", "Composers", "Composers", "composers", Kind::Person, "Composers", "composers", "artists"},
          {"production", "Production", "Production", "production", Kind::Person, "Production", "production", "artists"},
          {"storage", "Storage locations", "Storage locations", "locations", Kind::Place, "Locations", nullptr, nullptr},
          {"format", "Format", "Format", "fileFormat", Kind::Format, "Formats", nullptr, nullptr},
          {"samplerate", "Sample rate", "Sample rate", "sampleRate", Kind::Number, "SampleRates", nullptr, nullptr},
          {"bitdepth", "Bit depth", "Bit depth", "bitsPerSample", Kind::Number, "BitsPerSample", nullptr, nullptr},
          {"channels", "Channel layout", "Channels", "channelLayout", Kind::Text, "ChannelLayout", nullptr, nullptr}}},
        {"artists",
         {{"countries", "Countries", "Countries", "countries", Kind::Text, "Countries", "countries", "countries"},
          {"genres", "Genres", "Genres", "allGenres", Kind::Genre, "Genres", "genres", nullptr},
          {"types", "Performer type", nullptr, "types", Kind::PersonType, "Types", nullptr, nullptr},
          {"storage", "Storage locations", "Storage locations", "locations", Kind::Place, "Locations", nullptr, nullptr}}},
        {"composers",
         {{"periods", "Periods", "Periods", "periods", Kind::Text, "Periods", "periods", nullptr},
          {"countries", "Countries", "Countries", "countries", Kind::Text, "Countries", "countries", "countries"},
          {"birthplaces", "Birth places", "Birth/formed places", "birthPlaces", Kind::Text, "BirthPlaces", "birthPlaces", "birthplaces"},
          {"deathplaces", "Death places", "Death/disbanded places", "deathPlaces", Kind::Text, "DeathPlaces", "deathPlaces", "deathplaces"},
          {"genres", "Genres", "Genres", "allGenres", Kind::Genre, "Genres", "genres", nullptr},
          {"storage", "Storage locations", "Storage locations", "locations", Kind::Place, "Locations", nullptr, nullptr}}},
        {"works",
         {{"periods", "Periods", "Periods", "periods", Kind::Text, "Periods", "periods", nullptr},
          {"instrumentations", "Instrumentations", "Instrumentations", "instrumentations", Kind::Text, "Instrumentations", "instrumentations", "instrumentations"},
          {"forms", "Forms", "Forms", "forms", Kind::Text, "Forms", "forms", "forms"},
          {"composers", "Composers", "Composers", "composers", Kind::Person, "Composers", "composers", "composers"},
          {"storage", "Storage locations", "Storage locations", "locations", Kind::Place, "Locations", nullptr, nullptr}}}};
    static const std::vector<Column> none;
    const auto it = t.find(page);
    return it == t.end() ? none : it->second;
}

const Column *columnOf(const std::string &page, const std::string &id)
{
    for (const Column &c : columnsOf(page))
        if (id == c.id)
            return &c;
    return nullptr;
}

const std::map<std::string, std::string> kBrowser = {{"albums", "albumbrowser"}, {"tracks", "trackbrowser"}, {"artists", "artistbrowser"},
                                                     {"composers", "composerbrowser"}, {"works", "compositionbrowser"}};

// The yes and no values: what they are called in the criteria, and where the QueryInfo counts them.
struct Flag {
    const char *column, *id, *text, *member, *count;
};
const std::vector<Flag> &flagsOf(const std::string &page)
{
    static const std::map<std::string, std::vector<Flag>> t = {
        {"albums",
         {{"rating", "picks", "Picks", "IsPick", "isPickCount"},
          {"other", "mqa", "MQA", "IsMqa", "isMqaCount"},
          {"other", "live", "Live", "IsLive", "isLiveCount"},
          {"other", "compilation", "Compilation", "IsCompilation", "isCompilationCount"},
          {"other", "bootleg", "Bootleg", "IsBootleg", "isBootlegCount"},
          {"inspector", "exportable", "Exportable", "IsExportSupported", nullptr},
          {"inspector", "banned", "Banned (in library)", "IsBanned", nullptr},
          {"inspector", "identified", "Identified", "IsIdentified", nullptr},
          {"inspector", "corrupt", "Corrupt", "HasCorruptTracks", nullptr},
          {"inspector", "duplicates", "Duplicates", "Duplicates", nullptr},
          {"inspector", "hidden", "Hidden", "Hidden", nullptr},
          {"inspector", "multiformat", "Multiple audio formats", "MultipleFileFormats", nullptr},
          {"inspector", "contiguous", "Contiguous tracks", "ContiguousTracks", nullptr},
          {"inspector", "hasgenres", "Has genres", "HasGenres", nullptr},
          {"inspector", "hascover", "Has cover", "HasMainImage", nullptr},
          {"inspector", "hasdate", "Has date", "HasDate", nullptr},
          {"inspector2", "backcover", "Has back cover", "HasBackCover", "hasBackCoverCount"},
          {"inspector2", "linernotes", "Has liner notes", "HasLinerNotes", "hasLinerNotesCount"},
          {"inspector2", "pdf", "Has PDF", "HasPdf", "hasPdfCount"},
          {"inspector2", "images", "Has additional images", "HasAdditionalImages", "hasAdditionalImagesCount"}}},
        {"tracks",
         {{"other", "mqa", "MQA", "IsMqa", "isMqaCount"},
          {"other", "live", "Live", "IsLive", "isLiveCount"},
          {"other", "picks", "Picks", "IsPick", "isPickCount"},
          {"other", "lyrics", "Lyrics", "HasLyrics", "hasLyricsCount"},
          {"inspector", "exportable", "Exportable", "IsExportSupported", nullptr},
          {"inspector", "banned", "Banned (in library)", "IsBanned", nullptr},
          {"inspector", "identified", "Identified", "IsIdentified", nullptr},
          {"inspector", "corrupt", "Corrupt", "IsCorrupt", nullptr},
          {"inspector", "available", "Available", "IsAvailable", nullptr}}},
        {"artists",
         {{"flags", "hasgenres", "Has genres", "HasGenres", nullptr},
          {"flags", "exportable", "Export supported", "IsExportSupported", nullptr},
          {"flags", "banned", "Banned (in library)", "IsBanned", nullptr}}},
        {"composers",
         {{"flags", "exportable", "Export supported", "IsExportSupported", nullptr}, {"flags", "banned", "Banned (in library)", "IsBanned", nullptr}}},
        {"works", {{"flags", "banned", "Banned (in library)", "IsBanned", nullptr}}}};
    static const std::vector<Flag> none;
    const auto it = t.find(page);
    return it == t.end() ? none : it->second;
}

// The {min, max} values.
struct Range {
    const char *page, *column, *text, *member, *info;
    int top;   // the highest number offered when the QueryInfo has none
};
constexpr Range kRanges[] = {
    {"albums", "trackcount", "Track count…", "TrackCount", "trackCount", 50},
    {"albums", "disccount", "Disc count…", "MediaCount", "mediaCount", 10},
    {"albums", "bitrate", nullptr, "LossyBitRate", "lossyBitRate", 0},
    {"tracks", "bitrate", nullptr, "LossyBitRate", "lossyBitRate", 0},
    {"artists", "albumcount", "Album count", "AlbumCount", "albumCount", 50},
    {"works", "performancecount", "Recording count", "PerformanceCount", "performanceCount", 50},
};

// loomd's numbers (the client's enums) with the Core's names and the panel's texts, in the panel's order.
struct Named {
    int number;
    const char *name, *text;
};
constexpr Named kFormats[] = {{3, "Alac", "ALAC"}, {1, "Flac", "FLAC"}, {5, "Wav", "WAV"}, {7, "Aiff", "AIFF"}, {13, "Dsf", "DSF"}, {14, "Dff", "DFF"},
                              {2, "Aac", "AAC"}, {4, "Mp3", "MP3"}, {6, "Ogg", "OGG"}, {8, "Wma", "WMA"}, {12, "Tidal", "TIDAL"}, {15, "Qobuz", "Qobuz"},
                              {17, "KKBox", "KKBox"}, {0, "Unknown", "Unknown"}};
constexpr Named kAlbumTypes[] = {{0, "Main", "Main release"}, {1, "Single", "Single"}, {2, "Compilation", "Compilation"}, {3, "Other", "Other"},
                                 {5, "ExtendedPlay", "EP"}, {6, "Soundtrack", "Soundtrack"}, {7, "Show", "Show"}, {4, "Unknown", "Unknown"}};
constexpr Named kPersonTypes[] = {{1, "Individual", "Individual"}, {2, "Group", "Group"}, {0, "Unknown", "Unknown"}};

std::span<const Named> namesOf(Kind kind)
{
    if (kind == Kind::Format)
        return kFormats;
    if (kind == Kind::AlbumType)
        return kAlbumTypes;
    if (kind == Kind::PersonType)
        return kPersonTypes;
    return {};
}

int number(const std::string &s) { return parseInt32(s).value_or(0); }

// The Core reads the lists of a criteria as items of its own histograms and drops everything else without an error.
Json item(Json value) { return {{"value", std::move(value)}, {"count", 0}}; }

// NullDate.ToBinary
int packedDate(int year, int month, int day) { return year << 16 | month << 8 | day; }

Json valueOf(Kind kind, const std::string &id, const std::string &text)
{
    switch (kind) {
    case Kind::Genre: return {{"name", id}};
    case Kind::Person:
    case Kind::Place: return {{"id", id}, {"name", text}};
    case Kind::Text: return id;
    case Kind::Number: return number(id);
    default: break;
    }
    for (const Named &n : namesOf(kind))
        if (n.number == number(id))
            return n.name;
    return nullptr;
}

Json value(const std::string &id, const std::string &text, int count = -1) { return {{"id", id}, {"text", text}, {"count", count}}; }

// A histogram's item as a row of the panel; null when there is nothing to show.
Json rowOf(Kind kind, const Json &h)
{
    const Json &v = jget(h, "value");
    const int count = jint(h, "count");
    if (count < 1)
        return nullptr;
    switch (kind) {
    case Kind::Genre: return jstr(v, "name").empty() ? Json() : value(jstr(v, "name"), textOr(v, "localizedName", jstr(v, "name")), count);
    case Kind::Person:
    case Kind::Place: return jstr(v, "id").empty() || jstr(v, "name").empty() ? Json() : value(jstr(v, "id"), trimmed(jstr(v, "name")), count);
    case Kind::Text: return value(jstr(v), jstr(v), count);
    case Kind::Number: return value(std::to_string(jint(v)), std::to_string(jint(v)), count);
    default: break;
    }
    for (const Named &n : namesOf(kind))
        if (toLowerAscii(jstr(v)) == toLowerAscii(n.name))
            return value(std::to_string(n.number), n.text, count);
    return nullptr;
}

void sortByCount(std::vector<Json> &rows)
{
    std::stable_sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) {
        const int x = jint(a, "count"), y = jint(b, "count");
        return x != y ? x > y : localeAwareCompare(jstr(a, "text"), jstr(b, "text")) < 0;
    });
}

// A histogram's rows in the panel's order.
std::vector<Json> rowsOf(const Column &c, const Json &histogram)
{
    std::vector<Json> rows;
    for (const Json &h : histogram)
        if (Json r = rowOf(c.kind, h); !r.is_null()) {
            const std::string id = jstr(r, "id"), column = c.id;
            if (column == "samplerate")
                r["text"] = formatDoubleG(number(id) / 1000.0, 6) + "kHz";
            else if (column == "bitdepth")
                r["text"] = id + "bit";
            else if (column == "channels" && id.empty())
                r["text"] = "Other";
            else if (column == "labels" && id.empty()) {
                r["text"] = "[no label]";
                r["disabled"] = true;   // no criteria finds them
            } else if (id.empty())
                continue;
            rows.push_back(std::move(r));
        }
    if (c.kind == Kind::Number) {
        std::stable_sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) { return number(jstr(a, "id")) < number(jstr(b, "id")); });
    } else if (c.kind == Kind::Format) {
        const auto rank = [](const Json &r) {
            return std::find_if(std::begin(kFormats), std::end(kFormats), [n = number(jstr(r, "id"))](const Named &f) { return f.number == n; }) - std::begin(kFormats);
        };
        std::stable_sort(rows.begin(), rows.end(), [&rank](const Json &a, const Json &b) { return rank(a) < rank(b); });
    } else if (std::string(c.id) == "channels") {
        std::stable_sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) {
            const std::string x = jstr(a, "text"), y = jstr(b, "text");
            return (x == "Other") != (y == "Other") ? x == "Other" : x < y;
        });
    } else {
        sortByCount(rows);
        if (c.kind == Kind::AlbumType)
            std::stable_partition(rows.begin(), rows.end(), [](const Json &r) { return jstr(r, "text") != "Unknown"; });
    }
    return rows;
}

// The lowest and highest number a histogram counts.
std::pair<int, int> span(const Json &histogram)
{
    int lo = INT_MAX, hi = INT_MIN;
    for (const Json &h : histogram)
        if (const int n = jint(h, "value"); n > 0 && jint(h, "count") > 0) {
            lo = std::min(lo, n);
            hi = std::max(hi, n);
        }
    return {lo, hi};
}

Json rangeRow(const Range &r, const Json &info)
{
    const auto [lo, hi] = span(jget(info, r.info));
    Json row = value(r.column, r.text);
    row["kind"] = "range";
    row["rangeMin"] = lo == INT_MAX ? 1 : lo;
    row["rangeMax"] = hi == INT_MIN ? r.top : std::max(hi, lo + 1);
    return row;
}

bool contains(const std::string &text, const std::string &filter) { return caseFolded(text).find(caseFolded(trimmed(filter))) != std::string::npos; }

std::string parentOf(const Json &h) { return jstr(jget(jget(h, "value"), "parentGenre"), "name"); }

} // namespace

Json Focus::criteria(const std::string &page, const Json &view)
{
    Json out = Json::object();
    const Json &modes = jget(view, "modes");
    for (const Json &f : jget(view, "focus")) {
        const std::string column = jstr(f, "column"), id = jstr(f, "id"), way = jbool(f, "exclude") ? "exclude" : "require";
        const int lo = jint(f, "min"), hi = jint(f, "max");
        if (column == "tags") {
            if (way == "require")   // the Core can't leave a tag's items out: Browsers does
                out["requireTagIds"].push_back(id);
        } else if (const Column *c = columnOf(page, column)) {
            out[way + c->member].push_back(item(valueOf(c->kind, id, jstr(f, "text"))));
            if (c->mode)
                out[std::string(c->mode) + "Mode"] = jstrOr(modes, column, column == "labels" ? "any" : "all") == "any" ? 1 : 0;
        } else if (column == "decade" && (page == "albums" || page == "tracks")) {
            const int from = lo > 0 ? lo : number(id), to = hi > 0 ? hi : lo > 0 ? lo : from + 9;
            out["minDate"] = packedDate(from, 0, 0);
            out["maxDate"] = packedDate(to, 12, 31);
            if (way == "exclude")
                out["invertDateRange"] = true;
        } else if (column == "mostplayed" && page == "albums") {
            out[way + "InTheMostPlayedN"] = number(id);
        } else if (column == "played" || column == "added") {
            out[way + (column == "played" ? "PlayedInLastNDays" : "ImportedInLastNDays")] = number(id);
        } else if (column == "rating" && id != "picks") {
            for (int half = number(id); half <= 10; ++half)   // that many stars and more
                out[way + "Ratings"].push_back(item(half));
        } else if (column == "inspector2" && (id == "small" || id == "medium" || id == "large")) {
            out[way + "MainImageSizes"].push_back(item(id));
        } else {
            for (const Range &r : kRanges)
                if (page == r.page && column == r.column) {
                    if (lo > 0)
                        out[std::string("min") + r.member] = lo;
                    if (hi > 0)
                        out[std::string("max") + r.member] = hi;
                }
            for (const Flag &g : flagsOf(page))
                if (id == g.id && (column == g.column || (column.starts_with("inspector") && std::string_view(g.column).starts_with("inspector"))))
                    out[(id == "duplicates" || id == "hidden" ? "require" : way) + g.member] = true;   // those two have no opposite
        }
    }
    return out;
}

Focus::Focus(LoomApi &api, Browsers &browsers) : m_api(api), m_browsers(browsers)
{
    browsers.criteria = &Focus::criteria;
    browsers.viewChanged.connect(m_life, [this](const std::string &page) {
        if (m_on && page == m_page)
            query();
    });
    api.on("watchFocus", [this](const Json &a, Reply reply) { watch(textOr(a, "page", "albums"), jbool(a, "on"), std::move(reply)); });
    api.on("focusMore", [this](const Json &a, Reply reply) { more(a, std::move(reply)); });
    api.on("genreTree", [this](const Json &a, Reply reply) { genreTree(jstr(a, "name"), std::move(reply)); });
    api.follow({"connection", "offline", "coreId", "profileId", "browseSettings"}, [this] {
        if (m_on)
            query();
    });
    api.followModel("tags", [this] {
        if (m_on)
            show();
    });
}

Json Focus::view() const
{
    return m_page == "albums" ? m_api.state().props.get("albumsView") : jget(m_api.state().props.get("browserViews"), m_page);
}

void Focus::watch(const std::string &page, bool on, Reply reply)
{
    m_on = on && kBrowser.contains(page);
    if (on && !m_on)
        return reply(false, "Roon has no Focus panel on that page.");
    if (!on)
        return reply(true, Json::object());
    if (page != m_page || m_info.is_null()) {   // the old page's columns must not show under the new one's title
        m_page = page;
        m_info = Json();
        m_asked = Json();
        ++m_moreSeq;
        m_api.controller().setFocusColumns(Json::array());
    }
    m_api.controller().setFocusPage(page);
    if (jbool(m_api.arc("offline"), "active"))
        return reply(false, "Focus needs your Roon Core.");
    query();
    reply(true, Json::object());
}

// The counts of what the page shows now. Asked again only when something in the question changed.
void Focus::query()
{
    const Json v = view();
    Json criteria = Focus::criteria(m_page, v);
    if (jbool(v, "favorites"))
        criteria["requireFavorite"] = true;
    if (m_page == "composers" && m_api.controller().composersClassicalOnly())
        criteria["requireIsClassicalComposer"] = true;
    if (m_page == "works" && jbool(v, "classical"))
        criteria["requireHasClassicalComposer"] = true;
    const Json asked = {{"page", m_page}, {"criteria", criteria}, {"core", m_api.arc("coreId")}, {"profile", m_api.arc("profileId")}, {"settings", m_api.arc("browseSettings")}};
    if (!m_info.is_null())
        show();   // the ticks at once, the counts when they are here
    if (asked == m_asked || jbool(m_api.arc("offline"), "active") || jstr(m_api.arc("connection"), "state") != "connected")
        return;
    m_asked = asked;
    m_api.native("focus", {{"browser", kBrowser.at(m_page)}, {"focusCriteria", criteria}}, [this, seq = ++m_seq, g = m_life.guard()](bool ok, const Json &r) {
        if (!g || seq != m_seq)
            return;
        if (!ok || !r.is_object()) {
            m_asked = Json();
            return m_api.controller().notify(std::format("Roon didn't send the Focus panel ({}).", r.is_string() ? jstr(r) : "no answer"));
        }
        m_info = r;
        show();
    });
}

void Focus::show()
{
    if (!m_info.is_null())
        m_api.controller().setFocusColumns(columns());
}

Json Focus::columns() const
{
    const Json v = view();
    std::map<std::string, Json> applied;   // "column/id"
    for (const Json &f : jget(v, "focus"))
        applied[jstr(f, "column") + '/' + jstr(f, "id")] = f;

    constexpr size_t kShown = 6;
    std::vector<Json> cols;
    const auto add = [&](const std::string &id, const std::string &title, std::vector<Json> rows, bool multi, bool remote) -> Json & {
        Json shown = Json::array();
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto a = applied.find(id + '/' + jstr(rows[i], "id"));
            rows[i]["selected"] = a != applied.end();
            rows[i]["exclude"] = a != applied.end() && jbool(a->second, "exclude");
            if (i < kShown || a != applied.end())   // an applied value stays in sight
                shown.push_back(rows[i]);
        }
        const std::string empty = id == "other" ? "Nothing to show" : id == "format" || id == "samplerate" || id == "bitdepth" || id == "channels" ? "None available" : "No " + title;
        cols.push_back({{"id", id}, {"title", title}, {"multi", multi}, {"values", shown}, {"all", rows}, {"more", remote ? "remote" : rows.size() > kShown ? "local" : ""}, {"empty", empty}});
        return cols.back();
    };
    const auto list = [&](const Column &c) {
        std::vector<Json> rows;
        if (c.kind == Kind::Genre) {
            Json top = Json::array();
            for (const Json &h : jget(m_info, c.info))
                if (parentOf(h).empty())
                    top.push_back(h);
            rows = rowsOf(c, top);
        } else {
            rows = rowsOf(c, jget(m_info, c.info));
        }
        Json &col = add(c.id, c.title, std::move(rows), c.mode != nullptr, c.list || c.kind == Kind::Genre);
        if (c.dialog)
            col["dialogTitle"] = c.dialog;
    };
    const auto lists = [&](std::initializer_list<const char *> ids) {
        for (const char *id : ids)
            if (const Column *c = columnOf(m_page, id))
                list(*c);
    };
    const auto flags = [&](const std::string &column) {
        std::vector<Json> rows;
        for (const Flag &f : flagsOf(m_page)) {
            const int n = f.count ? jint(m_info, f.count) : -1;
            if (column == f.column && (column != "other" || n > 0 || applied.contains(column + '/' + f.id)))
                rows.push_back(value(f.id, f.text, n));
        }
        return rows;
    };
    const auto fixed = [](std::initializer_list<std::pair<int, const char *>> values) {
        std::vector<Json> rows;
        for (const auto &[n, text] : values)
            rows.push_back(value(std::to_string(n), text));
        return rows;
    };
    const auto tagColumn = [&] {
        const Json all = tags({}, {}, std::nullopt);
        std::vector<Json> rows(all.begin(), all.end());
        add("tags", "Tags", std::move(rows), false, true)["dialogTitle"] = "Focus on tags";
    };

    if (m_page != "albums" && m_page != "tracks") {
        for (const Column &c : columnsOf(m_page))
            list(c);
        for (const Range &r : kRanges)
            if (m_page == r.page) {
                Json &col = add(r.column, r.text, {rangeRow(r, m_info)}, false, false);
                col["group"] = "Inspector";
            }
        add("flags", "Inspector", flags("flags"), false, false)["group"] = "Inspector";
        tagColumn();
        return Json(cols);
    }

    const bool albums = m_page == "albums";
    lists({"genres"});
    {
        // The decades between the oldest and the newest year, at least 30 years of them.
        std::vector<std::pair<int, int>> years;
        int lo = INT_MAX, hi = INT_MIN;
        const int next = Date::currentDate().year + 1;
        for (const Json &h : jget(m_info, "years"))
            if (const int y = jint(h, "value"); y > 0 && jint(h, "count") > 0) {
                years.emplace_back(y, jint(h, "count"));
                lo = std::max(1901, std::min(lo, y));
                hi = std::min(next, std::max(hi, y));
            }
        std::sort(years.begin(), years.end());
        std::vector<Json> rows;
        if (!years.empty() && hi - lo > 1) {
            lo = std::min(lo, hi - 30);
            for (int d = lo / 10 * 10; d <= hi; d += 10)
                rows.push_back(value(std::to_string(d), std::format("{}s", d)));
        }
        Json &col = add("decade", "Release date", std::move(rows), false, false);
        col["dialogTitle"] = "Year";
        col["years"] = Json::array();
        for (const auto &[y, n] : years)
            col["years"].push_back({{"year", y}, {"count", n}});
    }
    lists({"performers", "composers", "production"});
    if (albums)
        add("mostplayed", "Most played",
            fixed({{25, "Top 25 played"}, {50, "Top 50 played"}, {100, "Top 100 played"}, {250, "Top 250 played"}, {500, "Top 500 played"}, {1000, "Top 1000 played"}}), false, false);
    add("played", "Played in the last", fixed({{1, "Day"}, {7, "Week"}, {31, "Month"}, {93, "3 Months"}, {182, "6 Months"}, {365, "Year"}, {7300, "All time"}}), false, false);
    cols.back()["values"] = cols.back()["all"];   // all seven in the column, as Roon has them
    cols.back()["more"] = "";
    add("added", "Added in the last", fixed({{1, "Day"}, {7, "Week"}, {31, "Month"}, {93, "3 Months"}, {182, "6 Months"}, {365, "Year"}}), false, false);
    if (albums) {
        std::vector<Json> rows = fixed({{1, "1+ stars"}, {4, "2+ stars"}, {6, "3+ stars"}, {8, "4+ stars"}, {10, "5 stars"}});
        for (Json &r : rows) {
            int n = 0;
            for (const Json &h : jget(m_info, "rating"))
                if (jint(h, "value") >= number(jstr(r, "id")))
                    n += jint(h, "count");
            r["count"] = n;
        }
        for (Json &pick : flags("rating"))
            rows.push_back(std::move(pick));
        add("rating", "Rating", std::move(rows), false, false);
        lists({"types"});
    }
    add("other", "Other", flags("other"), false, false);
    lists({"labels", "storage"});
    add("inspector", "Inspector", flags("inspector"), false, false);
    if (albums) {
        std::vector<Json> rows;
        for (const auto &[id, text] : {std::pair {"large", "Large Cover"}, {"medium", "Medium Cover"}, {"small", "Small Cover"}}) {
            int n = 0;
            for (const Json &h : jget(m_info, "mainImageSizes"))
                if (toLowerAscii(jstr(h, "value")) == id)
                    n = jint(h, "count");
            rows.push_back(value(id, text, n));
        }
        for (Json &f : flags("inspector2"))
            rows.push_back(std::move(f));
        for (const Range &r : kRanges)
            if (m_page == r.page && r.text)
                rows.push_back(rangeRow(r, m_info));
        add("inspector2", "Inspector", std::move(rows), false, false);
    }
    lists({"format", "samplerate"});
    {
        const auto [lo, hi] = span(jget(m_info, "lossyBitRate"));
        Json limit = {{"min", lo == INT_MAX ? 0 : lo}, {"max", hi == INT_MIN ? 0 : hi}};
        for (const Json &f : jget(v, "focus"))
            if (jstr(f, "column") == "bitrate")
                limit["applied"] = {{"min", jint(f, "min")}, {"max", jint(f, "max")}};
        cols.back()["bitrate"] = limit;
    }
    lists({"bitdepth", "channels"});
    tagColumn();
    return Json(cols);
}

// The QueryInfo has no tags: the synced ones, counted over what the page shows.
Json Focus::tags(const std::string &filter, const std::string &profile, const std::optional<bool> &shared) const
{
    static const std::map<std::string, std::string> types = {{"albums", "album"}, {"tracks", "track"}, {"artists", "artist"}, {"composers", "artist"}, {"works", "composition"}};
    const std::vector<std::string> ids = m_browsers.ids(m_page);
    const std::set<std::string> here(ids.begin(), ids.end());
    std::vector<Json> rows;
    for (const Json &t : m_api.arcRows("tags")) {
        const std::string owner = jstr(t, "profileId");
        if (!contains(jstr(t, "name"), filter) || (owner.empty() ? !shared.value_or(true) : !profile.empty() && owner != profile))
            continue;
        if (!owner.empty() && profile.empty() && owner != jstr(m_api.arc("profileId")))
            continue;   // someone else's
        int n = 0;
        for (const Json &i : jget(t, "items"))
            n += jstr(i, "objectType") == types.at(m_page) && here.contains(jstr(i, "objectId"));
        if (!n)
            continue;
        Json r = value(jstr(t, "tagId"), jstr(t, "name"), n);
        r["profile"] = owner;
        r["shared"] = owner.empty();
        for (const Json &p : m_api.arc("profiles"))
            if (!owner.empty() && jstr(p, "profileId") == owner)
                r["profileName"] = jstr(p, "name");
        rows.push_back(std::move(r));
    }
    sortByCount(rows);
    return Json(rows);
}

void Focus::more(const Json &args, Reply reply)
{
    const std::string id = jstr(args, "column"), filter = trimmed(jstr(args, "filter"));
    const uint64_t seq = ++m_moreSeq;
    const auto done = [this, id](const Json &rows) { m_api.controller().setFocusMore({{"column", id}, {"rows", rows}, {"loading", false}}); };
    if (id == "tags") {
        done(tags(filter, jstr(args, "tagProfile"), args.contains("sharedTags") ? std::optional(jbool(args, "sharedTags")) : std::nullopt));
        return reply(true, Json::object());
    }
    const Column *c = columnOf(m_page, id);
    if (!c || m_info.is_null())
        return reply(false, "Open the Focus panel first.");
    if (!c->list) {
        // The top genres, or with a filter any of them.
        Json found = Json::array();
        for (const Json &h : jget(m_info, c->info))
            if (filter.empty() ? c->kind != Kind::Genre || parentOf(h).empty() : contains(jstr(rowOf(c->kind, h), "text"), filter))
                found.push_back(h);
        done(rowsOf(*c, found));
        return reply(true, Json::object());
    }
    m_api.controller().setFocusMore({{"column", id}, {"loading", true}, {"rows", Json::array()}});
    Json ask = {{"browser", kBrowser.at(m_page)}, {"list", c->list}, {"textFilter", filter}, {"focusCriteria", jget(m_asked, "criteria")}};
    if (std::string_view(c->list) == "artists")
        ask["category"] = id;
    m_api.native("focus", ask, [this, seq, c, done, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (!g)
            return;
        if (seq == m_moreSeq)
            done(ok ? Json(rowsOf(*c, r)) : Json::array());
        reply(ok, ok ? Json::object() : Json(std::format("Roon didn't send the list ({}).", jstr(r))));
    });
}

// The panel's own genres say which one they are under; without a panel the whole library's do.
void Focus::genreTree(const std::string &name, Reply reply)
{
    const auto tree = [this, name](const Json &genres) {
        const auto below = [&genres](const std::string &parent) {
            return std::count_if(genres.begin(), genres.end(), [&parent](const Json &h) { return parentOf(h) == parent; });
        };
        std::vector<Json> rows;
        for (const Json &h : genres)
            if (parentOf(h) == name)
                if (const Json r = rowOf(Kind::Genre, h); !r.is_null()) {
                    const auto n = below(jstr(r, "id"));
                    rows.push_back(Json {{"name", jstr(r, "id")}, {"albums", jint(r, "count")}, {"subgenreCount", n}, {"expandable", n > 0}});
                }
        std::stable_sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) { return jint(a, "albums") > jint(b, "albums"); });
        m_api.state().props.set("genreTree", {{"name", name}, {"status", "ok"}, {"subgenres", rows}});
    };
    if (const Column *c = columnOf(m_page, "genres"); c && m_on && !m_info.is_null()) {
        tree(jget(m_info, c->info));
        return reply(true, Json::object());
    }
    m_api.native("focus", {{"browser", "albumbrowser"}}, [tree, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (!g)
            return;
        if (ok)
            tree(jget(r, "genres"));
        reply(ok, ok ? Json::object() : r);
    });
}

} // namespace arc::loomapi
