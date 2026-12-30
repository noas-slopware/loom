// The single editors with every field Roon's have (Roon.Client.Models.AlbumEdit / TrackEdit / PerformerEdit / WorkEdit),
// per-field revert (RevertAlbumEdit / RevertTrackEdit / RevertPerformerEdit / RevertWorkEdit), created artists
// (FakePerformer), images (Images::AddImage before Library::Edit, like AlbumEdit.method_save), the disc list (DiscEdit),
// and the pickers. docs/ipc-protocol.md "Editors".
#include "LiveEditors2.h"
#include "LiveRows2.h"
#include "PageProps2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/LibraryPrefs.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <unordered_map>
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

// ---- helpers shared by the editor files -----------------------------------------------------------------------

namespace editors {

std::string imageKey(const std::string &url)
{
    static const std::string prefix = "broker:///image/";
    if (url.starts_with(prefix)) {
        const size_t dot = url.find('.', prefix.size());
        return url.substr(prefix.size(), dot == std::string::npos ? std::string::npos : dot - prefix.size());
    }
    return url.starts_with("http://") || url.starts_with("https://") ? url : std::string();
}

Json imageJson(const ObjectGraph &g, uint64_t imageOid)
{
    const RoonObject *im = imageOid ? g.object(imageOid) : nullptr;
    if (!im)
        return nullptr;
    // ImageFormat: the enum's name is Roon's "width x height format" caption; the number goes out as it is.
    Json j{{"oid", std::to_string(imageOid)}, {"key", imageKey(im->str("Url"))}};
    if (im->field("OriginalWidth").isValid())
        j["width"] = im->field("OriginalWidth").toInt();
    if (im->field("OriginalHeight").isValid())
        j["height"] = im->field("OriginalHeight").toInt();
    if (im->field("OriginalFormat").isValid()) {
        static const char *const formats[] = {"Unknown", "Jpeg", "Png", "Gif", "Bmp", "Tiff", "Webp"};
        const int f = im->field("OriginalFormat").toInt();
        j["format"] = f >= 0 && f < int(std::size(formats)) ? Json(formats[f]) : Json(f);
    }
    return j;
}

std::string nullDateText(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return {};
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    const int y = int(n >> 16), m = int((n >> 8) & 0xff), d = int(n & 0xff);
    if (!r.ok() || y <= 0)
        return {};
    std::string s = std::format("{:0>4}", y);
    if (m)
        s += std::format("-{:02}", m);
    if (m && d)
        s += std::format("-{:02}", d);
    return s;
}

Bytes nullDateBlob(const std::string &text, bool *ok)
{
    static const std::regex re("^\\s*(\\d{4})(?:-(\\d{1,2}))?(?:-(\\d{1,2}))?\\s*$");
    *ok = true;
    if (loom::base::trimmed(text).empty())
        return {};
    std::smatch m;
    if (!std::regex_match(text, m, re)) {
        *ok = false;
        return {};
    }
    const int mo = loom::base::parseInt32(m[2].str()).value_or(0), d = loom::base::parseInt32(m[3].str()).value_or(0);
    if (mo > 12 || d > 31) {
        *ok = false;
        return {};
    }
    return C::nullDateValue(loom::base::parseInt32(m[1].str()).value_or(0), mo, d);
}

namespace {
constexpr int64_t kTicksAt1970 = 621355968000000000LL;
constexpr uint64_t kKindMask = 0xC000000000000000ULL;
constexpr uint64_t kKindUtc = 0x4000000000000000ULL;
constexpr uint64_t kKindLocal = 0x8000000000000000ULL;
constexpr int64_t kTicksCeiling = 0x4000000000000000LL;
} // namespace

std::string dotnetLocalText(const Value &v)
{
    if (!v.isValid())
        return {};
    const loom::base::DateTime dt = loom::base::fromDotnetTicks(int64_t(v.toULongLong()));
    if (!dt.isValid())
        return {};
    return std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}", dt.date.year, dt.date.month, dt.date.day, dt.hour, dt.minute, dt.second);
}

int64_t dotnetFromLocalText(const std::string &text, int64_t like)
{
    static const std::regex re("^\\s*(\\d{4})-(\\d{1,2})-(\\d{1,2})[T ](\\d{1,2}):(\\d{1,2})(?::(\\d{1,2}))?\\s*$");
    std::smatch m;
    if (!std::regex_match(text, m, re))
        return 0;
    std::tm tm{};
    tm.tm_year = std::stoi(m[1].str()) - 1900;
    tm.tm_mon = std::stoi(m[2].str()) - 1;
    tm.tm_mday = std::stoi(m[3].str());
    tm.tm_hour = std::stoi(m[4].str());
    tm.tm_min = std::stoi(m[5].str());
    tm.tm_sec = m[6].length() ? std::stoi(m[6].str()) : 0;
    tm.tm_isdst = -1;
    if (tm.tm_mon < 0 || tm.tm_mon > 11 || tm.tm_mday < 1 || tm.tm_mday > 31 || tm.tm_hour > 23 || tm.tm_min > 59 || tm.tm_sec > 59)
        return 0;
    std::tm copy = tm;
    const time_t utc = mktime(&copy);   // the local wall clock time as seconds since the epoch
    if (utc == time_t(-1))
        return 0;
    const int64_t utcTicks = int64_t(utc) * 10000000LL + kTicksAt1970;
    const uint64_t kind = uint64_t(like) & kKindMask;
    if (kind == kKindUtc)
        return int64_t(uint64_t(utcTicks) | kKindUtc);
    if (kind == kKindLocal) {
        // DateTime.ToBinary of a Local time: UTC ticks (wrapped into the 62 bits) with the Local kind.
        int64_t t = utcTicks;
        if (t < 0)
            t += kTicksCeiling;
        return int64_t(uint64_t(t) | kKindLocal);
    }
    // Unspecified: the wall clock ticks as they are.
    const int64_t localTicks = (int64_t(timegm(&tm)) * 10000000LL) + kTicksAt1970;
    return localTicks;
}

bool looksLikeImage(const Bytes &b)
{
    return (b.size() > 3 && uint8_t(b[0]) == 0xFF && uint8_t(b[1]) == 0xD8 && uint8_t(b[2]) == 0xFF)
           || (b.size() > 8 && b.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0);
}

} // namespace editors

using namespace editors;

// ---- the field tables ------------------------------------------------------------------------------------------

namespace {

enum class UK { ReqRef, OptRef, ReqVal, OptVal, List };
enum class VK { String, Date, Int, Bool, AlbumType, PerformerType, DateTime, Image, Grouping, Strings, Performers, Credits };
enum class LM { None, AddRemove, UseBase, Full };   // EditListUnit(onlyaddremove, onlyusebase)

struct Field {
    const char *key;      // IPC
    const char *member;   // *Edit / *EditInfo member
    UK unit;
    VK value;
    const char *typeArg;  // the closed type's argument (lists: the element of EditList<>)
    const char *label;    // Roon's label
    bool canBase = false;
    LM list = LM::None;
};

const std::vector<Field> &albumFields()
{
    static const std::vector<Field> f{
        {"title", "Title", UK::ReqRef, VK::String, "string", "Title"},
        {"performedBy", "PerformedBy", UK::ReqRef, VK::String, "string", "Album artist"},
        {"mainPerformers", "MainPerformers", UK::List, VK::Performers, "long", "Primary artist links", false, LM::AddRemove},
        {"version", "Version", UK::OptRef, VK::String, "string", "Version"},
        {"type", "Type", UK::OptVal, VK::AlbumType, "Sooloos.Broker.Api.AlbumType", "Album type"},
        {"genres", "Genres", UK::List, VK::Strings, "string", "Genres", false, LM::AddRemove},
        {"labels", "Labels", UK::List, VK::Strings, "string", "Labels", false, LM::Full},
        {"country", "Country", UK::OptRef, VK::String, "string", "Release country"},
        {"productCode", "ProductCode", UK::OptRef, VK::String, "string", "Product code"},
        {"catalogNumber", "CatalogNumber", UK::OptRef, VK::String, "string", "Catalog number"},
        {"releaseDate", "ReleaseDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Release date"},
        {"originalReleaseDate", "OriginalReleaseDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Original release date"},
        {"recordingStartDate", "RecordingStartDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Recording start date"},
        {"recordingEndDate", "RecordingEndDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Recording end date"},
        {"credits", "Credits", UK::List, VK::Credits, "Sooloos.Broker.Api.CreditEdit", "Credits", false, LM::UseBase},
        {"live", "IsLive", UK::OptVal, VK::Bool, "bool", "Live"},
        {"pick", "IsPick", UK::OptVal, VK::Bool, "bool", "Pick"},
        {"explicit", "ContainsExplicitContent", UK::OptVal, VK::Bool, "bool", "Contains explicit lyrics"},
        {"bootleg", "IsBootleg", UK::OptVal, VK::Bool, "bool", "Bootleg"},
        {"compilation", "IsCompilation", UK::OptVal, VK::Bool, "bool", "Compilation"},
        {"performanceGrouping", "PerformanceGrouping", UK::OptRef, VK::Grouping, "Sooloos.Broker.Api.PerformanceGrouping",
         "Multi-part composition grouping"},
        {"mainImage", "MainImage", UK::OptRef, VK::Image, "Sooloos.Broker.Api.Image", "Album artwork", true},
        {"hidden", "IsUserHidden", UK::OptVal, VK::Bool, "bool", "Hidden"},
        {"rating", "Rating", UK::OptVal, VK::Int, "int", "Rating"},
        {"displayDiscMetadata", "DisplayDiscMetadata", UK::OptVal, VK::Bool, "bool", "Disc metadata", true},
    };
    return f;
}

const std::vector<Field> &trackFields()
{
    static const std::vector<Field> f{
        {"title", "Title", UK::ReqRef, VK::String, "string", "Title"},
        {"trackNumber", "TrackNumber", UK::ReqVal, VK::Int, "int", "Track number"},
        {"mediaNumber", "MediaNumber", UK::ReqVal, VK::Int, "int", "Media number"},
        {"performanceLocation", "PerformanceLocation", UK::OptRef, VK::String, "string", "Recording location"},
        {"performanceStartDate", "PerformanceStartDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Recording start date"},
        {"performanceEndDate", "PerformanceEndDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Recording end date"},
        {"credits", "Credits", UK::List, VK::Credits, "Sooloos.Broker.Api.CreditEdit", "Credits", false, LM::UseBase},
        {"live", "IsLive", UK::OptVal, VK::Bool, "bool", "Live"},
        {"pick", "IsPick", UK::OptVal, VK::Bool, "bool", "Pick"},
        {"explicit", "ContainsExplicitContent", UK::OptVal, VK::Bool, "bool", "Contains explicit lyrics"},
        {"importDate", "ImportDate", UK::ReqVal, VK::DateTime, "System.DateTime", "Import date"},
        {"hidden", "IsUserHidden", UK::OptVal, VK::Bool, "bool", "Hidden"},
    };
    return f;
}

const std::vector<Field> &performerFields()
{
    static const std::vector<Field> f{
        {"name", "Name", UK::ReqRef, VK::String, "string", "Name"},
        {"lastFirstName", "LastFirstName", UK::OptRef, VK::String, "string", "Last-first sort name"},
        {"type", "Type", UK::OptVal, VK::PerformerType, "Sooloos.Broker.Api.PerformerType", "Individual or group"},
        {"birthPlace", "BirthPlace", UK::OptRef, VK::String, "string", "Birth/formed place"},
        {"birthDate", "BirthDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Birth/formed date"},
        {"deathPlace", "DeathPlace", UK::OptRef, VK::String, "string", "Death/disbanded place"},
        {"deathDate", "DeathDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Death/disbanded date"},
        {"country", "Country", UK::OptRef, VK::String, "string", "Country"},
        {"genres", "Genres", UK::List, VK::Strings, "string", "Genres", false, LM::AddRemove},
        {"classicalComposer", "IsClassicalComposer", UK::OptVal, VK::Bool, "bool", "Is classical composer?"},
        {"mainImage", "MainImage", UK::OptRef, VK::Image, "Sooloos.Broker.Api.Image", "Photo"},
    };
    return f;
}

const std::vector<Field> &workFields()
{
    static const std::vector<Field> f{
        {"title", "Title", UK::ReqRef, VK::String, "string", "Title"},
        {"composers", "Composers", UK::List, VK::Performers, "long", "Composers", false, LM::AddRemove},
        {"period", "Period", UK::OptRef, VK::String, "string", "Period"},
        {"form", "Form", UK::OptRef, VK::String, "string", "Form"},
        {"type", "Type", UK::OptRef, VK::String, "string", "Type"},
        {"compositionStartDate", "CompositionStartDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Composition start date"},
        {"compositionEndDate", "CompositionEndDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Composition end date"},
    };
    return f;
}

bool isPerformerKind(const std::string &k) { return k == "artist" || k == "composer"; }

const std::vector<Field> &fieldsOf(const std::string &kind)
{
    if (kind == "track")
        return trackFields();
    if (isPerformerKind(kind))
        return performerFields();
    if (kind == "work")
        return workFields();
    return albumFields();
}

// The revert dialogs' rows, in Roon's order (dialog_revert_album_edits / _track_ / _performer_ / _work_), each a field key.
std::vector<std::pair<std::string, std::string>> revertRows(const std::string &kind)
{
    if (kind == "track")
        return {{"title", "Title"}, {"mediaNumber", "Media number"}, {"trackNumber", "Track number"}, {"credits", "Credits"},
                {"importDate", "Import date"}, {"pick", "Pick"}, {"live", "Live"}, {"explicit", "Explicit"},
                {"performanceLocation", "Recording location"}, {"performanceStartDate", "Recording start date"},
                {"performanceEndDate", "Recording end date"}};
    if (isPerformerKind(kind))
        return {{"name", "Name"}, {"mainImage", "Photo"}, {"genres", "Genres"}, {"lastFirstName", "Last-first sort name"},
                {"type", "Type"}, {"birthPlace", "Birth place"}, {"birthDate", "Birth date"}, {"deathPlace", "Death place"},
                {"deathDate", "Death date"}, {"country", "Country"}, {"classicalComposer", "Is classical composer"}};
    if (kind == "work")
        return {{"title", "Title"}, {"period", "Period"}, {"form", "Form"}, {"composers", "Composers"},
                {"compositionStartDate", "Composition start date"}, {"compositionEndDate", "Composition end date"}};
    return {{"title", "Title"}, {"mainPerformers", "Primary artist links"}, {"performedBy", "Album artist"}, {"mainImage", "Artwork"},
            {"genres", "Genres"}, {"credits", "Credits"}, {"version", "Version"}, {"labels", "Labels"},
            {"originalReleaseDate", "Original release date"}, {"releaseDate", "Release date"},
            {"recordingStartDate", "Recording start date"}, {"recordingEndDate", "Recording end date"}, {"type", "Album type"},
            {"country", "Country"}, {"productCode", "Product code"}, {"catalogNumber", "Catalog number"},
            {"performanceGrouping", "Multi-part grouping"}, {"pick", "Pick"}, {"live", "Live"}, {"compilation", "Compilation"},
            {"bootleg", "Bootleg"}, {"explicit", "Explicit"}, {"displayDiscMetadata", "Disc metadata"}};
}

std::string closedType(const Field &f)
{
    switch (f.unit) {
    case UK::ReqRef: return std::string("EditRequiredRef<") + f.typeArg + ">";
    case UK::OptRef: return std::string("EditOptionalRef<") + f.typeArg + ">";
    case UK::ReqVal: return std::string("EditRequiredVal<") + f.typeArg + ">";
    case UK::OptVal: return std::string("EditOptionalVal<") + f.typeArg + ">";
    case UK::List: return std::string("EditList<") + f.typeArg + ">";
    }
    return {};
}

// AlbumType / PerformerType names (Roon.Broker.Api enums); the editor's choices (edit.broo:3761: "Main", "Single",
// "ExtendedPlay", "Soundtrack", "Other"; dialog_edit_performers: "Individual", "Group").
const std::map<int, std::string> &albumTypes()
{
    static const std::map<int, std::string> m{{0, "Main"}, {1, "Single"}, {2, "Compilation"}, {3, "Other"}, {4, "Unknown"},
                                              {5, "ExtendedPlay"}, {6, "Soundtrack"}, {7, "Show"}};
    return m;
}
const std::map<int, std::string> &performerTypes()
{
    static const std::map<int, std::string> m{{0, "Unknown"}, {1, "Individual"}, {2, "Group"}};
    return m;
}
std::optional<int> enumOf(const std::map<int, std::string> &m, const Json &v)
{
    if (v.is_number())
        return jint(v);
    for (const auto &[n, name] : m)
        if (name == jstr(v))
            return n;
    return std::nullopt;
}

const Value &vat(const ValueMap &m, std::string_view key)
{
    static const Value none;
    const auto it = m.find(std::string(key));
    return it == m.end() ? none : it->second;
}

bool isType(const RoonObject *o, std::initializer_list<const char *> names)
{
    if (!o)
        return false;
    for (const char *n : names)
        if (o->typeName.ends_with(n))   // "AlbumLite" also covers a test Core's own lite types
            return true;
    return false;
}

bool kindMatches(const std::string &kind, const RoonObject *o)
{
    if (kind == "album")
        return isType(o, {"AlbumLite", "Album"});
    if (kind == "track")
        return isType(o, {"TrackLite", "Track"});
    if (isPerformerKind(kind))
        return isType(o, {"PerformerLite", "Performer"});
    if (kind == "work")
        return isType(o, {"WorkLite", "Work"});
    return false;
}

std::string idMember(const std::string &kind)
{
    if (kind == "track")
        return "TrackId";
    if (isPerformerKind(kind))
        return "PerformerId";
    if (kind == "work")
        return "WorkId";
    return "AlbumId";
}

std::string editType(const std::string &kind)
{
    if (kind == "track")
        return "TrackEdit";
    if (isPerformerKind(kind))
        return "PerformerEdit";
    if (kind == "work")
        return "WorkEdit";
    return "AlbumEdit";
}

// Every object a received value points at (the editor holds them until it closes).
void collectRefs(const ObjectGraph &g, const Value &v, std::set<uint64_t> &out, int depth = 0)
{
    if (depth > 8)
        return;
    if (v.isRef()) {
        if (v.refOid())
            out.insert(v.refOid());
    } else if (v.isMap()) {
        for (const auto &[k, x] : v.mapRef())
            collectRefs(g, x, out, depth + 1);
    } else if (v.isList()) {
        for (const Value &x : v.listRef())
            collectRefs(g, x, out, depth + 1);
    }
}

Json performerJson(const ObjectGraph &g, uint64_t oid)
{
    const RoonObject *p = g.object(oid);
    if (!p)
        return Json{{"oid", std::to_string(oid)}};
    return Json{{"oid", std::to_string(oid)}, {"id", p->field("PerformerId").toString()}, {"name", performerName(*p)},
                {"image", imageKeyOf(g, *p, "Avatar")}};
}

// One element of a received EditListInfo list.
Json elementJson(const ObjectGraph &g, VK kind, const Value &v)
{
    if (kind == VK::Strings)
        return v.toString();
    if (kind == VK::Performers)
        return performerJson(g, v.refOid());
    if (kind == VK::Credits) {
        // Credit {Role, Type (CreditType), Performer}
        return Json{{"performer", performerJson(g, v.get("Performer").refOid())}, {"role", v.get("Role").toString()},
                    {"type", v.get("Type").toInt()}};
    }
    return v.toJson();
}

// The identity Roon's lists compare by: the string, the PerformerId, the performer + role.
std::string elementKey(VK kind, const Json &e)
{
    if (kind == VK::Strings)
        return jstr(e);
    if (kind == VK::Performers)
        return jstr(e, "id").empty() ? "new:" + jstr(e, "name") : jstr(e, "id");
    const Json p = jget(e, "performer");
    const std::string who = jstr(p, "id").empty() ? "new:" + jstr(p, "name") : jstr(p, "id");
    return who + '\x1f' + jstr(e, "role");
}

ValueList listOf(const ObjectGraph &g, VK kind, const Value &blob)
{
    return g.decodeInlineList(blob.toByteArray(), kind == VK::Strings ? PropType::String : PropType::Object);
}

Json jsonList(const ObjectGraph &g, VK kind, const Value &blob, std::set<uint64_t> &refs)
{
    Json a = Json::array();
    for (const Value &v : listOf(g, kind, blob)) {
        collectRefs(g, v, refs);
        a.push_back(elementJson(g, kind, v));
    }
    return a;
}

Json scalarJson(const ObjectGraph &g, VK kind, const Value &v)
{
    switch (kind) {
    case VK::String: return v.isValid() ? Json(v.toString()) : Json(nullptr);
    case VK::Date: {
        const std::string t = nullDateText(v);
        return t.empty() ? Json(nullptr) : Json(t);
    }
    case VK::Int: return v.isValid() ? Json(v.toInt()) : Json(nullptr);
    case VK::Bool: return v.isValid() ? Json(v.toBool()) : Json(nullptr);
    case VK::AlbumType:
    case VK::PerformerType: {
        if (!v.isValid())
            return nullptr;
        const auto &m = kind == VK::AlbumType ? albumTypes() : performerTypes();
        const auto it = m.find(v.toInt());
        return it == m.end() ? Json(v.toInt()) : Json(it->second);
    }
    case VK::DateTime: {
        const std::string t = dotnetLocalText(v);
        return t.empty() ? Json(nullptr) : Json(t);
    }
    case VK::Image: return v.isRef() ? imageJson(g, v.refOid()) : Json(nullptr);
    case VK::Grouping:
        if (!v.isMap())
            return nullptr;
        return Json{{"trackCount", v.get("TrackCount").toInt()}, {"performanceCount", v.get("PerformanceCount").toInt()}};
    default: break;
    }
    return v.toJson();
}

const char *kindName(VK k)
{
    switch (k) {
    case VK::String: return "string";
    case VK::Date: return "date";
    case VK::Int: return "int";
    case VK::Bool: return "bool";
    case VK::AlbumType:
    case VK::PerformerType: return "enum";
    case VK::DateTime: return "datetime";
    case VK::Image: return "image";
    case VK::Grouping: return "grouping";
    case VK::Strings: return "strings";
    case VK::Performers: return "performers";
    case VK::Credits: return "credits";
    }
    return "";
}

// EditRefUnit.Init / EditValUnit.Init: where the field's value comes from.
std::string preferenceOf(const Field &f, const ValueMap &u)
{
    const bool optional = f.unit == UK::OptRef || f.unit == UK::OptVal;
    const Value &edit = vat(u, "EditValue");
    const bool hasEdit = edit.isValid() || (optional && vat(u, "ClearBaseValue").toBool());
    if (hasEdit)
        return "edit";
    const Value &pl = vat(u, "PreferLocalValue");
    if (f.canBase && !pl.isValid())
        return "base";
    const bool preferLocal = pl.isValid() ? pl.toBool() : vat(u, "BasePreferLocalValue").toBool();
    return vat(u, "HasMetadataLayer").toBool() && !preferLocal ? "meta" : "file";
}

Json unitJson(const ObjectGraph &g, const Field &f, const ValueMap &u, std::set<uint64_t> &refs)
{
    collectRefs(g, Value(u), refs);
    Json j{{"label", f.label}, {"kind", kindName(f.value)}, {"hasFile", vat(u, "HasLocalLayer").toBool()},
           {"hasMeta", vat(u, "HasMetadataLayer").toBool()}, {"hasEdit", vat(u, "HasEditLayer").toBool()}};
    if (f.unit == UK::List) {
        j["values"] = jsonList(g, f.value, vat(u, "Values"), refs);
        j["file"] = jsonList(g, f.value, vat(u, "LocalValues"), refs);
        j["meta"] = jsonList(g, f.value, vat(u, "MetadataValues"), refs);
        j["base"] = jsonList(g, f.value, vat(u, "BaseValues"), refs);
        j["adds"] = jsonList(g, f.value, vat(u, "AddValues"), refs);
        j["removes"] = jsonList(g, f.value, vat(u, "RemoveValues"), refs);
        if (f.list == LM::Full) {
            const Value &pl = vat(u, "PreferLocalValues");
            const bool preferLocal = pl.isValid() ? pl.toBool() : vat(u, "BasePreferLocalValues").toBool();
            j["preference"] = vat(u, "HasMetadataLayer").toBool() && !preferLocal ? "meta" : "file";
        }
        return j;
    }
    j["value"] = scalarJson(g, f.value, vat(u, "Value"));
    j["file"] = scalarJson(g, f.value, vat(u, "LocalValue"));
    j["meta"] = scalarJson(g, f.value, vat(u, "MetadataValue"));
    j["base"] = scalarJson(g, f.value, vat(u, "BaseValue"));
    j["edit"] = scalarJson(g, f.value, vat(u, "EditValue"));
    j["preference"] = preferenceOf(f, u);
    // The value shown now: Roon's client never reads the unit's Value (the Core leaves it empty for MainImage); it is
    // ScalarEditUnit.property_value_final, the preferred layer, file and Roon standing in for each other.
    if (j["value"].is_null()) {
        const std::string pref = jstr(j, "preference");
        const auto has = [&](const char *k) { return !j[k].is_null(); };
        j["value"] = pref == "edit" ? j["edit"]
                   : pref == "base" ? j["base"]
                   : pref == "meta" ? (has("meta") ? j["meta"] : j["file"])
                                    : (has("file") ? j["file"] : j["meta"]);
    }
    j["required"] = f.unit == UK::ReqRef || f.unit == UK::ReqVal;
    if (f.canBase)
        j["canBase"] = true;
    if (f.value == VK::AlbumType)
        j["choices"] = Json::array({"Main", "Single", "ExtendedPlay", "Soundtrack", "Other"});
    if (f.value == VK::PerformerType)
        j["choices"] = Json::array({"Individual", "Group"});
    return j;
}

// DiscEditInfo -> the disc list row (dialog_edit_discs): number, tracks, title / year / artwork units, the linked album.
Json discJson(const ObjectGraph &g, const ValueMap &d, std::set<uint64_t> &refs)
{
    collectRefs(g, Value(d), refs);
    static const Field title{"title", "Title", UK::OptRef, VK::String, "string", "Disc title"};
    static const Field year{"releaseDate", "ReleaseDate", UK::OptRef, VK::Date, "Sooloos.NullDate", "Release date"};
    static const Field art{"artwork", "Artwork", UK::OptRef, VK::Image, "Sooloos.Broker.Api.Image", "Disc artwork", true};
    const int n = vat(d, "MediaNumber").toInt();
    Json j{{"mediaNumber", n}, {"trackCount", vat(d, "TrackCount").toInt()}, {"lengthSeconds", vat(d, "LengthSeconds").toInt()},
           {"title", unitJson(g, title, vat(d, "Title").toMap(), refs)},
           {"releaseDate", unitJson(g, year, vat(d, "ReleaseDate").toMap(), refs)},
           {"artwork", unitJson(g, art, vat(d, "Artwork").toMap(), refs)},
           {"image", vat(d, "Image").isRef() ? imageJson(g, vat(d, "Image").refOid()) : Json(nullptr)},
           {"hasLinkEdit", vat(d, "HasLinkEdit").toBool()}};
    if (vat(d, "MemberAlbumId").isValid())
        j["memberAlbumId"] = vat(d, "MemberAlbumId").toString();
    if (vat(d, "LinkSource").isValid()) {
        static const char *const sources[] = {"IndexContainment", "LocalMerge", "UserIdentified"};
        const int s = vat(d, "LinkSource").toInt();
        j["linkSource"] = s >= 0 && s < 3 ? Json(sources[s]) : Json(s);
    }
    if (!vat(d, "MemberAlbumTitle").toString().empty())
        j["memberAlbumTitle"] = vat(d, "MemberAlbumTitle").toString();
    if (!vat(d, "MemberAlbumArtist").toString().empty())
        j["memberAlbumArtist"] = vat(d, "MemberAlbumArtist").toString();
    if (vat(d, "MemberAlbumYear").isValid())
        j["memberAlbumYear"] = vat(d, "MemberAlbumYear").toInt();
    j["identified"] = vat(d, "MemberAlbumId").isValid();
    j["displayTitle"] = !jstr(jget(j["title"], "value")).empty() ? jstr(jget(j["title"], "value")) : "Disc " + std::to_string(n);
    return j;
}

} // namespace

// ---- state and dispatch -----------------------------------------------------------------------------------------

// artistPicker {filter} -> prop artistPicker {filter, loading, total, rows}: that browser's first page, for the pickers that
// don't show a paged model.
struct ArtistMatches {
    PagedQuery2 people;
    std::string filter;
    loom::base::Timer publish;   // once per turn of the loop: the rows come one by one
    loom::base::ScopedConnection reset, rows, busy;
    explicit ArtistMatches(loom::base::Loop &loop) : people("Performer", kArtistRoles, artistRow, loop), publish(loop) {}
};

EditorsState &EditorsImpl::state(LiveSource2 &s)
{
    if (!s.m_editors)
        s.m_editors = std::make_shared<EditorsState>();
    return *s.m_editors;
}

bool EditorsImpl::handle(LiveSource2 &s, const std::string &command, const Json &args)
{
    const std::string kind = jstr(args, "kind");
    if (command == "editLoad" && (isPerformerKind(kind) || kind == "work")) {
        uint64_t oid = juint64(args, "oid");
        if (!oid)
            if (const Json l = asArray(jget(args, "oids")); l.size() == 1)
                oid = juint64(l[0]);
        load(s, kind, oid);
        return true;
    }
    if (command == "editSave" && (isPerformerKind(s.m_editKind) || s.m_editKind == "work") && juint64(args, "oid") == s.m_editOid
        && s.m_editOid) {
        save(s, args);
        return true;
    }
    if (command == "editRevert") {
        revert(s, args);
        return true;
    }
    if (command == "editPicker") {
        picker(s, args);
        return true;
    }
    if (command == "artistPicker") {
        artistPicker(s, loom::base::trimmed(jstr(args, "filter")));
        return true;
    }
    if (command == "artistPickerClear") {
        state(s).artistMatches.reset();
        pset(s.m_roon, "artistPicker", Json::object({{"filter", ""}, {"rows", Json::array()}}));
        return true;
    }
    if (command == "editPickerClear") {
        clearPicker(s);
        return true;
    }
    if (command == "libraryMappingsLoad") {
        loadMappings(s, args);
        return true;
    }
    if (command == "libraryMappingsClear") {
        clearMappings(s);
        return true;
    }
    if (command == "unmerge") {
        unmerge(s, args);
        return true;
    }
    if (command == "genreMappingSet" || command == "genreMappingHide" || command == "genreMappingReset") {
        genreMapping(s, command, args);
        return true;
    }
    return handleIdentify(s, command, args) || handleAlbumizer(s, command, args);
}

// ---- load ---------------------------------------------------------------------------------------------------------

// editInfo for one album / track / artist / composer / work: {kind, oid, loading, failed?, <id member>, header, order,
// <key>: unit ..., revert: [{key, label}], discs?, images?, importDate?}. See docs/ipc-protocol.md "Editors".
void EditorsImpl::load(LiveSource2 &s, const std::string &kind, uint64_t oid)
{
    // Every editLoad gets an answer: a frontend shows "Loading..." until editInfo names this oid.
    const auto refuse = [&](const char *status) {
        s.clearEditInfo();
        s.m_roon.setEditInfo(Json{{"kind", kind}, {"oid", std::to_string(oid)}, {"failed", true}, {"status", status}});
    };
    if (!s.m_session || s.m_session->state() != Session::State::Ready) {
        refuse("NotConnected");
        return;
    }
    const ObjectGraph &g = s.m_session->graph();
    const RoonObject *target = g.object(oid);
    if (!kindMatches(kind, target)) {
        refuse("NotFound");
        return;
    }
    s.clearEditInfo();
    s.m_editKind = kind;
    s.m_editOid = oid;
    const int seq = s.m_editSeq;
    s.m_roon.setEditInfo(Json{{"kind", kind}, {"oid", std::to_string(oid)}, {"loading", true}});
    const RoonObject *lib = g.object(s.m_session->serviceOid("Library"));
    Call c;
    if (kind == "album")
        c = lib && lib->field("SupportsGetAlbumEditInfoV2").toBool() ? C::getAlbumEditInfoV2(s.m_session->remoting(), oid, g_nameLanguages)
                                                                     : calls::getAlbumEditInfo(oid);
    else if (kind == "track")
        c = calls::getTrackEditInfo(oid);
    else if (isPerformerKind(kind))
        c = lib && lib->field("SupportsGetPerformerEditInfoV2").toBool()
                ? C::getPerformerEditInfoV2(s.m_session->remoting(), oid, g_nameLanguages)
                : C::getPerformerEditInfo(oid);
    else
        c = C::getWorkEditInfo(oid);
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                      [self, life, seq, kind, oid](const CallResult &r) {
        if (!life || seq != self->m_editSeq)
            return;
        LiveSource2 &s = *self;
        const ObjectGraph &g = s.m_session->graph();
        const ValueMap info = r.success ? g.decodeReturnValue(r.payload).toMap() : ValueMap();
        const RoonObject *subject = g.object(oid);
        if (info.empty() || !subject) {
            s.m_roon.setEditInfo(Json{{"kind", kind}, {"oid", std::to_string(oid)}, {"failed", true}, {"status", r.status}});
            s.m_roon.notify(loom::base::replaceAll("Roon didn't send the editor (%1).", "%1", r.status));
            return;
        }
        s.m_editInfoRaw = info;
        std::set<uint64_t> refs;
        Json out{{"kind", kind}, {"oid", std::to_string(oid)}, {"loading", false}};
        const std::string idm = idMember(kind);
        out[loom::base::lowerFirst(idm)] = subject->field(idm).toString();
        Json order = Json::array();
        for (const Field &f : fieldsOf(kind)) {
            if (!info.contains(f.member))
                continue;
            // Only an album with discs of its own has the choice: the Core sends the unit's edit layer then.
            if (std::string(f.key) == "displayDiscMetadata" && !vat(vat(info, f.member).toMap(), "HasEditLayer").toBool())
                continue;
            out[f.key] = unitJson(g, f, vat(info, f.member).toMap(), refs);
            order.push_back(f.key);
        }
        out["order"] = order;
        Json rv = Json::array();
        for (const auto &[key, label] : revertRows(kind))
            if (out.contains(key))
                rv.push_back(Json{{"key", key}, {"label", label}});
        out["revert"] = rv;
        Json header = Json::object();
        if (kind == "album" || kind == "track") {
            header["title"] = subject->str("Title");
            header["performedBy"] = plainCredits(subject->str("PerformedBy"));
        } else if (kind == "work") {
            header["title"] = subject->str("Title");
        } else {
            header["title"] = performerName(*subject);
        }
        out["header"] = header;
        if (kind == "album") {
            // AlbumEdit.property_images: every image the album has (file, metadata and added ones), the choices of
            // "Album artwork"; AlbumEdit.property_discs (BoxSetsBit on, the Core sends DiscEditInfo).
            const ValueMap images = vat(info, "Images").toMap();
            Json imgs = Json::array();
            for (const char *layer : {"LocalValues", "MetadataValues", "AddValues"})
                for (const Value &v : g.decodeInlineList(vat(images, layer).toByteArray(), PropType::Object)) {
                    collectRefs(g, v, refs);
                    if (v.isRef())
                        imgs.push_back(imageJson(g, v.refOid()));
                }
            out["images"] = imgs;
            Json discs = Json::array();
            int identified = 0;
            for (const Value &d : g.decodeInlineList(vat(info, "Discs").toByteArray(), PropType::Object))
                if (d.isMap()) {
                    Json dj = discJson(g, d.toMap(), refs);
                    identified += jbool(dj, "identified") ? 1 : 0;
                    discs.push_back(std::move(dj));
                }
            if (!discs.empty()) {
                // The "Disc metadata" row (edit.broo, Gboxsets_enabled): status and the link text.
                const int n = int(discs.size());
                out["discs"] = discs;
                out["discStatus"] = std::format("{} discs · {}", n, identified ? std::to_string(identified) + " identified"
                                                                                       : std::string("none identified"));
                out["discText"] = identified ? "Edit disc titles, years and artwork" : "Add disc titles, years and artwork";
            }
            out["albumOptions"] = Json{{"identify", true}, {"missingTracks", true}};
        }
        if (kind == "track") {
            // ImportDateTimeEditUnit: the links "Set from file creation date" / "Set from file modification date".
            Json imp = Json::object();
            if (const std::string t = dotnetLocalText(vat(info, "FileCreationTime")); !t.empty())
                imp["fromCreation"] = t;
            if (const std::string t = dotnetLocalText(vat(info, "FileModificationTime")); !t.empty())
                imp["fromModification"] = t;
            if (out.contains("importDate"))
                out["importDate"]["fileTimes"] = imp;
        }
        for (uint64_t o : refs) {
            s.m_session->retain(o);
            s.m_editHeld.push_back(o);
        }
        s.m_roon.setEditInfo(out);
    }, 20000);
}

// ---- save -------------------------------------------------------------------------------------------------------

namespace {

struct Pending {
    // Images to upload first (Images::AddImage): the unit's member and where it goes.
    struct Upload {
        Bytes data;
        std::string member;      // "MainImage", or a disc's "Image"
        int disc = -1;           // index into discs, -1: the editor's own MainImage
    };
    std::vector<Upload> uploads;
};

// Image bytes from {path} (a file on this machine) or {data} (base64), checked like dialog_edit_image.
std::optional<Bytes> uploadBytes(LiveSource2 &, const Json &up, std::string *error)
{
    Bytes b;
    if (!jstr(up, "path").empty()) {
        const auto f = loom::base::readFile(jstr(up, "path"));
        if (!f) {
            *error = "Failed to load image from file browser";
            return std::nullopt;
        }
        b = *f;
    } else {
        bool ok = false;
        b = loom::base::base64Decode(jstr(up, "data"), &ok);
        if (b.empty()) {
            *error = "Failed to load image from clipboard";
            return std::nullopt;
        }
    }
    if (int64_t(b.size()) > editors::kMaxAddImageBytes) {
        *error = "This image is too large";
        return std::nullopt;
    }
    if (!editors::looksLikeImage(b)) {
        *error = "The following files did not get added. Are they valid JPG or PNG files?";
        return std::nullopt;
    }
    return b;
}

} // namespace

// editSave {kind, oid, fields: {<key>: {pref, value} | {values: [...], pref?} | {pref: "edit", upload: {path|data}}},
//           discs?: [...]}: only the fields present are written (the client saves what changed).
void EditorsImpl::save(LiveSource2 &s, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready || s.m_editKind.empty() || juint64(args, "oid") != s.m_editOid)
        return;
    const ObjectGraph &g = s.m_session->graph();
    const std::string kind = s.m_editKind;
    const RoonObject *subject = g.object(s.m_editOid);
    const uint64_t id = subject ? subject->field(idMember(kind)).toULongLong() : 0;
    if (!id)
        return;
    Remoting &rem = s.m_session->remoting();
    const Json fields = asObject(jget(args, "fields"));
    const ValueMap &info = s.m_editInfoRaw;
    std::vector<C::Member> members;
    std::map<std::string, uint64_t> fakes;   // created artists by name: PerformerEdit with a temporary id
    C::LibraryEditParts parts;
    Pending pending;
    bool bad = false;

    auto fakeId = [&](const std::string &name) {
        const auto it = fakes.find(name);
        if (it != fakes.end())
            return it->second;
        const uint64_t pid = C::newEditId("PerformerEdit");
        fakes[name] = pid;
        parts.performers.push_back(C::editStruct(rem, "PerformerEdit", pid,
                                                 {{"Name", C::requiredRefSave(rem, "string", {C::Choice::Edit, Value(name)})}}));
        return pid;
    };
    // A performer element of a save: {id} (PerformerId) or {name, create: true} (popup_create_artist's new artist).
    auto performerId = [&](const Json &p) -> uint64_t {
        if (const uint64_t pid = loom::base::parseUInt64(jstr(p, "id")).value_or(0))
            return pid;
        const std::string name = loom::base::trimmed(jstr(p, "name"));
        if (name.empty()) {
            s.m_roon.notify("Invalid artist name");
            bad = true;
            return 0;
        }
        return fakeId(name);
    };

    for (const Field &f : fieldsOf(kind)) {
        if (!jhas(fields, f.key) || !info.contains(f.member))
            continue;
        const Json fv = jget(fields, f.key);
        const ValueMap u = vat(info, f.member).toMap();
        if (f.unit == UK::List) {
            // EditListUnit.Save: the set the editor ends with against the layers it started from.
            const Json want = asArray(jget(fv, "values"));
            std::set<uint64_t> refsUnused;
            std::vector<Json> layer;
            auto addLayer = [&](const char *member) {
                for (const Value &v : listOf(g, f.value, vat(u, member)))
                    layer.push_back(elementJson(g, f.value, v));
            };
            const C::Choice pref = C::choiceOf(jstr(fv, "pref").empty()
                                                   ? std::string(vat(u, "HasMetadataLayer").toBool() ? "meta" : "file")
                                                   : jstr(fv, "pref"));
            if (f.list == LM::UseBase) {
                addLayer("BaseValues");
            } else if (f.list == LM::AddRemove) {
                addLayer("MetadataValues");
                addLayer("LocalValues");
            } else {
                addLayer("BaseValues");
                addLayer(pref == C::Choice::File ? "LocalValues" : "MetadataValues");
            }
            std::set<std::string> layerKeys, wantKeys;
            for (const Json &e : layer)
                layerKeys.insert(elementKey(f.value, e));
            for (const Json &e : want)
                wantKeys.insert(elementKey(f.value, e));
            auto element = [&](const Json &e) -> Bytes {
                if (f.value == VK::Strings)
                    return C::stringElement(jstr(e));
                if (f.value == VK::Performers)
                    return C::longElement(performerId(e));
                return C::creditEdit(rem, performerId(jget(e, "performer")), jstr(e, "role"));
            };
            std::vector<Bytes> adds, removes;
            std::set<std::string> seen;
            for (const Json &e : want) {
                const std::string k = elementKey(f.value, e);
                if (!layerKeys.contains(k) && seen.insert(k).second)
                    adds.push_back(element(e));
            }
            seen.clear();
            for (const Json &e : layer) {
                const std::string k = elementKey(f.value, e);
                if (!wantKeys.contains(k) && seen.insert(k).second)
                    removes.push_back(element(e));
            }
            std::optional<bool> preferLocal;
            if (f.list == LM::Full)
                preferLocal = pref == C::Choice::File;
            members.push_back({f.member, C::listSave(rem, f.typeArg, adds, removes, preferLocal)});
            continue;
        }
        if (std::string(f.key) == "hidden" && fv.is_boolean()) {
            // The older form: hidden true / false as Roon's Hide / Unhide buttons (libHide's units).
            members.push_back({f.member, calls::editOptionalValUnit(rem, "bool", jbool(fv) ? calls::quickEdit(true) : calls::clearEdits())});
            continue;
        }
        C::UnitSave us;
        us.pref = C::choiceOf(jstr(fv, "pref"));
        us.bothLayers = vat(u, "HasLocalLayer").toBool() && vat(u, "HasMetadataLayer").toBool();
        if (us.pref == C::Choice::Base && !f.canBase)
            us.pref = C::Choice::Meta;
        const Json v = jget(fv, "value");
        if (us.pref == C::Choice::Edit) {
            switch (f.value) {
            case VK::String: {
                const std::string t = jstr(v);
                if ((f.unit == UK::ReqRef) && loom::base::trimmed(t).empty()) {
                    s.m_roon.notify(std::string(f.label) + " can't be empty.");
                    bad = true;
                }
                if (!t.empty())
                    us.value = Value(t);
                break;
            }
            case VK::Date: {
                bool ok = false;
                const Bytes b = nullDateBlob(jstr(v), &ok);
                if (!ok) {
                    s.m_roon.notify("Roon needs a date like 1999-12-31 (month and day are optional).");
                    bad = true;
                }
                if (!b.empty())
                    us.value = Value(b);
                break;
            }
            case VK::Int:
                if (!v.is_null())
                    us.value = Value(jint(v));
                else if (f.unit == UK::ReqVal) {
                    s.m_roon.notify(std::string(f.label) + " can't be empty.");
                    bad = true;
                }
                break;
            case VK::Bool:
                if (!v.is_null())
                    us.value = Value(jbool(v));
                break;
            case VK::AlbumType:
            case VK::PerformerType:
                if (!v.is_null()) {
                    const auto e = enumOf(f.value == VK::AlbumType ? albumTypes() : performerTypes(), v);
                    if (e)
                        us.value = Value(*e);
                }
                break;
            case VK::DateTime: {
                // DateTimeEditUnit (allfieldsrequired for the required import date): every part, a real time.
                int64_t like = int64_t(vat(u, "Value").toULongLong());
                const int64_t raw = editors::dotnetFromLocalText(jstr(v), like);
                if (!raw) {
                    s.m_roon.notify("Roon needs a date and time like 1999-12-31 23:59:59.");
                    bad = true;
                } else {
                    us.value = Value(uint64_t(raw));
                }
                break;
            }
            case VK::Grouping:
                if (v.is_object())
                    us.value = Value(buildStruct(rem, "Sooloos.Broker.Api.PerformanceGrouping",
                                                 {{"TrackCount", jint(v, "trackCount")}, {"PerformanceCount", jint(v, "performanceCount")}}));
                break;
            case VK::Image:
                if (jhas(fv, "upload")) {
                    std::string error;
                    const auto b = uploadBytes(s, asObject(jget(fv, "upload")), &error);
                    if (!b) {
                        s.m_roon.notify(error);
                        bad = true;
                    } else {
                        pending.uploads.push_back({*b, f.member, -1});
                        continue;   // the unit is built once the image is uploaded
                    }
                } else if (v.is_object() && juint64(v, "oid")) {
                    us.value = Value(juint64(v, "oid"));   // one of `images` (an Image the Core already has)
                }
                break;
            default:
                break;
            }
        }
        Bytes unit;
        switch (f.unit) {
        case UK::ReqRef: unit = C::requiredRefSave(rem, f.typeArg, us); break;
        case UK::OptRef: unit = C::optionalRefSave(rem, f.typeArg, us); break;
        case UK::ReqVal: unit = C::requiredValSave(rem, f.typeArg, us); break;
        case UK::OptVal: unit = C::optionalValSave(rem, f.typeArg, us); break;
        case UK::List: break;
        }
        members.push_back({f.member, unit});
    }

    // The disc list (AlbumEdit.Discs, DiscEditUnit.ToEdit): only the discs that changed.
    struct DiscOut {
        int number;
        std::vector<C::Member> members;
        std::optional<int> link;
        std::optional<uint64_t> memberAlbum;
    };
    std::vector<DiscOut> discs;
    if (kind == "album")
        for (const Json &d : asArray(jget(args, "discs"))) {
            DiscOut out{jint(d, "mediaNumber"), {}, std::nullopt, std::nullopt};
            if (!out.number)
                continue;
            if (jhas(d, "title")) {
                const Json t = jget(d, "title");
                C::UnitSave us{C::choiceOf(jstr(t, "pref")), Value()};
                if (!jstr(t, "value").empty())
                    us.value = Value(jstr(t, "value"));
                out.members.push_back({"Title", C::optionalRefSave(rem, "string", us)});
            }
            if (jhas(d, "releaseDate")) {
                const Json t = jget(d, "releaseDate");
                C::UnitSave us{C::choiceOf(jstr(t, "pref")), Value()};
                bool ok = false;
                const Bytes b = nullDateBlob(jstr(t, "value"), &ok);
                if (!ok) {
                    s.m_roon.notify("Roon needs a date like 1999-12-31 (month and day are optional).");
                    bad = true;
                }
                if (!b.empty())
                    us.value = Value(b);
                out.members.push_back({"ReleaseDate", C::optionalRefSave(rem, "Sooloos.NullDate", us)});
            }
            if (jhas(d, "artwork")) {
                const Json t = jget(d, "artwork");
                if (jhas(t, "upload") && C::choiceOf(jstr(t, "pref")) == C::Choice::Edit) {
                    std::string error;
                    const auto b = uploadBytes(s, asObject(jget(t, "upload")), &error);
                    if (!b) {
                        s.m_roon.notify(error);
                        bad = true;
                    } else {
                        pending.uploads.push_back({*b, "Image", int(discs.size())});
                    }
                } else {
                    out.members.push_back({"Image", C::optionalRefSave(rem, "Sooloos.Broker.Api.Image", {C::choiceOf(jstr(t, "pref")), Value()})});
                }
            }
            const std::string link = jstr(d, "link");
            if (link == "identify")
                out.link = 0;
            else if (link == "deny")
                out.link = 1;
            else if (link == "revert")
                out.link = 2;
            if (const uint64_t m = loom::base::parseUInt64(jstr(d, "memberAlbumId")).value_or(0))
                out.memberAlbum = m;
            discs.push_back(std::move(out));
        }
    if (bad)
        return;
    const bool importFlags = kind == "track" && (jstr(args, "importDate") == "creation" || jstr(args, "importDate") == "modification");
    // `prefs` on one album or track: the same Preferences table as the multi editor (artwork, grouping, the album's tracks,
    // import date: Many*Edit's units), as their own Library::Edit calls on this one id.
    const std::vector<Call> prefCalls = (kind == "album" || kind == "track") && jget(args, "prefs").is_object()
                                            ? manyPrefCalls(s, kind == "track", jget(args, "prefs"), {id}) : std::vector<Call>{};
    if (!prefCalls.empty())
        s.sendLibraryCalls(prefCalls, "Roon couldn't save the edits (%1).");
    if (members.empty() && discs.empty() && pending.uploads.empty() && !importFlags)
        return;

    // Images first (AlbumEdit.method_save: disc artwork, then the main image), each AddImage's Image into its unit,
    // then the one Library::Edit.
    struct Job {
        std::vector<C::Member> members;
        std::vector<DiscOut> discs;
        C::LibraryEditParts parts;
        std::vector<Pending::Upload> uploads;
        std::vector<uint64_t> images;   // what AddImage returned, in upload order
        size_t next = 0;
    };
    auto job = std::make_shared<Job>();
    job->members = std::move(members);
    job->discs = std::move(discs);
    job->parts = std::move(parts);
    job->uploads = std::move(pending.uploads);
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    const uint64_t oid = s.m_editOid;
    const bool setFromCreation = jstr(args, "importDate") == "creation";
    const bool setFromModification = jstr(args, "importDate") == "modification";
    auto finish = [self, life, job, kind, id, oid, setFromCreation, setFromModification] {
        if (!life || !self->m_session)
            return;
        LiveSource2 &s = *self;
        Remoting &rem = s.m_session->remoting();
        for (size_t i = 0; i < job->uploads.size() && i < job->images.size(); ++i) {
            const Bytes unit = C::optionalRefSave(rem, "Sooloos.Broker.Api.Image", {C::Choice::Edit, Value(job->images[i])});
            if (job->uploads[i].disc < 0)
                job->members.push_back({job->uploads[i].member, unit});
            else if (size_t(job->uploads[i].disc) < job->discs.size())
                job->discs[size_t(job->uploads[i].disc)].members.push_back({"Image", unit});
        }
        if (!job->discs.empty()) {
            std::vector<Bytes> ds;
            for (const auto &d : job->discs)
                ds.push_back(C::discEdit(rem, d.number, d.members, d.link, d.memberAlbum));
            job->members.push_back({"Discs", C::listMember(ds)});
        }
        // TrackEdit.SetImportDateToFileCreationTime / ...ModificationTime: ImportDateTimeEditUnit's two links.
        Fields extra;
        if (setFromCreation)
            extra.push_back({"SetImportDateToFileCreationTime", true});
        else if (setFromModification)
            extra.push_back({"SetImportDateToFileModificationTime", true});
        const Bytes edit = C::editStruct(rem, editType(kind), id, job->members, false, extra);
        if (kind == "album")
            job->parts.albums.push_back(edit);
        else if (kind == "track")
            job->parts.tracks.push_back(edit);
        else if (kind == "work")
            job->parts.works.push_back(edit);
        else
            job->parts.performers.push_back(edit);
        s.sendLibraryCalls({C::libraryEditParts(rem, job->parts)}, "Roon couldn't save the edits (%1).", [self, life, job, kind, oid] {
            if (!life || !self->m_session)
                return;
            for (uint64_t im : job->images)
                self->m_session->release(im);
            if (self->m_editOid == oid)
                EditorsImpl::load(*self, kind, oid);   // what the editor shows now
        });
    };
    auto upload = std::make_shared<std::function<void()>>();
    *upload = [self, life, job, finish, upload] {
        if (!life || !self->m_session)
            return;
        if (job->next >= job->uploads.size()) {
            finish();
            return;
        }
        LiveSource2 &s = *self;
        const uint64_t images = s.m_session->serviceOid("Images");
        if (!images) {
            s.m_roon.notify("There was an Unexpected error: no Images service");
            return;
        }
        const Call c = C::imagesAddImage(job->uploads[job->next].data);
        s.m_session->call(images, c.service, c.method, c.types, c.args, [self, life, job, upload](const CallResult &r) {
            if (!life || !self->m_session)
                return;
            const Value v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef() || !v.refOid()) {
                self->m_roon.notify("There was an Unexpected error: " + (r.status.empty() ? std::string("NoImage") : r.status));
                return;
            }
            self->m_session->retain(v.refOid());
            job->images.push_back(v.refOid());
            ++job->next;
            (*upload)();
        }, 60000);
    };
    (*upload)();
}

// ---- the multi editor's lists ---------------------------------------------------------------------------------------

void EditorsImpl::multiLists(LiveSource2 &s, const std::vector<ValueMap> &infos, bool tracks, Json &fields)
{
    const ObjectGraph &g = s.m_session->graph();
    std::vector<std::pair<const char *, VK>> lists{{"Credits", VK::Credits}};
    if (!tracks)
        lists.insert(lists.begin(), {"MainPerformers", VK::Performers});
    for (const auto &[member, kind] : lists) {
        std::set<std::string> seen;
        std::set<uint64_t> refs;
        Json values = Json::array();
        for (const ValueMap &i : infos)
            for (const Value &v : listOf(g, kind, vat(vat(i, member).toMap(), "Values"))) {
                collectRefs(g, v, refs);
                Json e = elementJson(g, kind, v);
                if (seen.insert(elementKey(kind, e)).second)
                    values.push_back(std::move(e));
            }
        for (uint64_t o : refs) {
            s.m_session->retain(o);
            s.m_editHeld.push_back(o);
        }
        fields[kind == VK::Credits ? "credits" : "mainPerformers"] = Json{{"values", values}, {"adds", Json::array()}, {"removes", Json::array()}};
    }
}

std::vector<Bytes> EditorsImpl::multiListMembers(LiveSource2 &s, const Json &fields, bool tracks,
                                                 std::vector<std::pair<std::string, Bytes>> &members)
{
    Remoting &rem = s.m_session->remoting();
    std::vector<Bytes> performers;
    std::map<std::string, uint64_t> fakes;
    auto performerId = [&](const Json &p) -> uint64_t {
        if (const uint64_t pid = loom::base::parseUInt64(jstr(p, "id")).value_or(0))
            return pid;
        const std::string name = loom::base::trimmed(jstr(p, "name"));
        if (name.empty())
            return 0;
        if (const auto it = fakes.find(name); it != fakes.end())
            return it->second;
        const uint64_t pid = C::newEditId("PerformerEdit");
        fakes[name] = pid;
        performers.push_back(C::editStruct(rem, "PerformerEdit", pid, {{"Name", C::requiredRefSave(rem, "string", {C::Choice::Edit, Value(name)})}}));
        return pid;
    };
    std::vector<std::pair<const char *, const char *>> lists{{"credits", "Credits"}};
    if (!tracks)
        lists.insert(lists.begin(), {"mainPerformers", "MainPerformers"});
    for (const auto &[key, member] : lists) {
        const Json f = asObject(jget(fields, key));
        const Json adds = asArray(jget(f, "adds")), removes = asArray(jget(f, "removes"));
        if (adds.empty() && removes.empty())
            continue;
        const bool credits = std::string(key) == "credits";
        auto element = [&](const Json &e) {
            return credits ? C::creditEdit(rem, performerId(jget(e, "performer")), jstr(e, "role")) : C::longElement(performerId(e));
        };
        std::vector<Bytes> a, r;
        for (const Json &e : adds)
            a.push_back(element(e));
        for (const Json &e : removes)
            r.push_back(element(e));
        // MultiCreditsEditUnit / MultiPerformersEditUnit.Save: AddValues and RemoveValues, nothing else.
        Fields lf{{"AddValues", Value(C::listMember(a))}, {"RemoveValues", Value(C::listMember(r))}};
        members.push_back({member, buildStruct(rem, std::string("Sooloos.Broker.Api.EditList<") + (credits ? "Sooloos.Broker.Api.CreditEdit" : "long") + ">", lf)});
    }
    return performers;
}

std::vector<Call> EditorsImpl::manyPrefCalls(LiveSource2 &s, bool tracks, const Json &prefs, const std::vector<uint64_t> &ids)
{
    Remoting &rem = s.m_session->remoting();
    auto pref = [&](const char *k) { return jstr(prefs, k); };
    auto prefUnit = [&](const std::string &closed, const std::string &v) -> Bytes {
        if (v == "meta" || v == "file")
            return buildStruct(rem, "Sooloos.Broker.Api." + closed, {{"PreferLocalValue", Value(v == "file")}});
        if (v == "base")
            return buildStruct(rem, "Sooloos.Broker.Api." + closed, {{"ClearPreferLocalValue", true}});
        return {};
    };
    // ImportDate: "modification" / "creation" (TrackEdit's flags) or "roon" (ImportDate.ClearEdits, "Prefer Roon import time").
    auto importDate = [&](const std::string &v, std::vector<C::Member> &ms, Fields &extra) {
        if (v == "modification")
            extra.push_back({"SetImportDateToFileModificationTime", true});
        else if (v == "creation")
            extra.push_back({"SetImportDateToFileCreationTime", true});
        else if (v == "roon")
            ms.push_back({"ImportDate", C::clearEditsUnit(rem, "EditRequiredVal<System.DateTime>")});
    };
    std::vector<Call> out;
    if (tracks) {
        std::vector<C::Member> ms;
        Fields extra;
        importDate(pref("importDate"), ms, extra);
        if (ms.empty() && extra.empty())
            return out;
        for (size_t i = 0; i < ids.size(); i += 100) {
            C::LibraryEditParts parts;
            for (size_t j = i; j < std::min(i + 100, ids.size()); ++j)
                parts.tracks.push_back(C::editStruct(rem, "TrackEdit", ids[j], ms, false, extra));
            out.push_back(C::libraryEditParts(rem, parts));
        }
        return out;
    }
    std::vector<C::Member> albumMs;
    if (const Bytes u = prefUnit("EditOptionalRef<Sooloos.Broker.Api.Image>", pref("mainImage")); !u.empty())
        albumMs.push_back({"MainImage", u});
    if (const Bytes u = prefUnit("EditOptionalRef<Sooloos.Broker.Api.PerformanceGrouping>", pref("performanceGrouping")); !u.empty() && pref("performanceGrouping") != "base")
        albumMs.push_back({"PerformanceGrouping", u});
    // "Disc metadata" for all of them: Display / Hide, as an edit of each album.
    if (const std::string v = pref("displayDiscMetadata"); (v == "display" || v == "hide") && jbool(jget(s.m_roon.props().get("coreFeatures"), "displayDiscMetadata")))
        albumMs.push_back({"DisplayDiscMetadata", calls::editOptionalValUnit(rem, "bool", calls::quickEdit(v == "display"))});
    std::vector<C::Member> trackMs;
    static const std::vector<std::array<const char *, 3>> trackPrefs{
        {"trackTitle", "Title", "EditRequiredRef<string>"}, {"trackMediaNumber", "MediaNumber", "EditRequiredVal<int>"},
        {"trackTrackNumber", "TrackNumber", "EditRequiredVal<int>"},
        {"trackPerformanceLocation", "PerformanceLocation", "EditOptionalRef<string>"},
        {"trackPerformanceStartDate", "PerformanceStartDate", "EditOptionalRef<Sooloos.NullDate>"},
        {"trackPerformanceEndDate", "PerformanceEndDate", "EditOptionalRef<Sooloos.NullDate>"}};
    for (const auto &[key, member, closed] : trackPrefs)
        if (pref(key) == "meta" || pref(key) == "file")
            trackMs.push_back({member, prefUnit(closed, pref(key))});
    Fields trackExtra;
    importDate(pref("trackImportDate"), trackMs, trackExtra);
    if (albumMs.empty() && trackMs.empty() && trackExtra.empty())
        return out;
    // ManyAlbumEdit.method_save: ten albums to a Library::Edit, each album's tracks as one TrackEdit{TracksFromAlbumId}.
    for (size_t i = 0; i < ids.size(); i += 10) {
        C::LibraryEditParts parts;
        for (size_t j = i; j < std::min(i + 10, ids.size()); ++j) {
            if (!albumMs.empty())
                parts.albums.push_back(C::editStruct(rem, "AlbumEdit", ids[j], albumMs));
            if (!trackMs.empty() || !trackExtra.empty()) {
                Fields extra{{"TracksFromAlbumId", Value(ids[j])}};
                extra.insert(extra.end(), trackExtra.begin(), trackExtra.end());
                parts.tracks.push_back(C::editStruct(rem, "TrackEdit", 0, trackMs, false, extra));
            }
        }
        out.push_back(C::libraryEditParts(rem, parts));
    }
    return out;
}

// ---- revert ------------------------------------------------------------------------------------------------------

// editRevert {kind, oids | oid, fields: [<key>...]}: Roon's Revert edits dialogs, ClearEdits on each chosen field of every
// item, albums ten / tracks a hundred / artists ten / works fifty to a Library::Edit.
void EditorsImpl::revert(LiveSource2 &s, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = s.m_session->graph();
    std::string kind = jstr(args, "kind");
    if (kind.empty())
        kind = s.m_editKind;
    std::vector<uint64_t> oids;
    for (const Json &o : asArray(jget(args, "oids")))
        oids.push_back(juint64(o));
    if (oids.empty() && juint64(args, "oid"))
        oids.push_back(juint64(args, "oid"));
    if (oids.empty() && s.m_editOid && kind == s.m_editKind)
        oids.push_back(s.m_editOid);
    std::vector<std::string> keys;
    for (const Json &k : asArray(jget(args, "fields")))
        keys.push_back(jstr(k));
    Remoting &rem = s.m_session->remoting();
    std::vector<C::Member> units;
    for (const Field &f : fieldsOf(kind))
        if (std::find(keys.begin(), keys.end(), f.key) != keys.end())
            units.push_back({f.member, C::clearEditsUnit(rem, closedType(f))});
    if (units.empty())
        return;
    const size_t batch = kind == "track" ? 100 : kind == "work" ? 50 : 10;
    std::vector<Call> cs;
    C::LibraryEditParts parts;
    auto flush = [&] {
        if (parts.albums.empty() && parts.tracks.empty() && parts.performers.empty() && parts.works.empty())
            return;
        cs.push_back(C::libraryEditParts(rem, parts));
        parts = {};
    };
    size_t n = 0;
    for (uint64_t o : oids) {
        const RoonObject *obj = g.object(o);
        if (!kindMatches(kind, obj))
            continue;
        const uint64_t id = obj->field(idMember(kind)).toULongLong();
        if (!id)
            continue;
        const Bytes e = C::editStruct(rem, editType(kind), id, units);
        (kind == "album" ? parts.albums : kind == "track" ? parts.tracks : kind == "work" ? parts.works : parts.performers).push_back(e);
        if (++n % batch == 0)
            flush();
    }
    flush();
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    const uint64_t open = s.m_editOid;
    const std::string openKind = s.m_editKind;
    s.sendLibraryCalls(cs, "Roon couldn't revert the edits (%1).", [self, life, open, openKind, oids] {
        if (life && open && self->m_editOid == open && std::find(oids.begin(), oids.end(), open) != oids.end())
            EditorsImpl::load(*self, openKind, open);
    });
}

// ---- pickers -------------------------------------------------------------------------------------------------------

void EditorsImpl::clearPicker(LiveSource2 &s)
{
    EditorsState &st = state(s);
    ++st.pickerSeq;
    if (st.pickerRoot && s.m_session)
        s.m_session->release(st.pickerRoot);
    st.pickerRoot = 0;
    st.pickerKind.clear();
    if (st.pickerArtists)
        st.pickerArtists->clear();
    s.m_roon.setEditPicker(Json::object());
}

// popup_artist_picker (edit.broo:5233-5248): app.new_virtual_people_browser() with a new focus, order 'Name', direction
// 'Ascending'; typing sets focus.text_filter and refreshes. Library::VirtualPerformerQuery paged like the Artists browser
// (rows {key, oid, name, image, subtitle}).
void EditorsImpl::browsePeople(LiveSource2 &s, PagedQuery2 &q, const std::string &filter)
{
    Remoting &rem = s.m_session->remoting();
    Fields order{{"Ordering", Value(0)}, {"Direction", Value(1)}};   // PerformerQueryOrdering Name, Ascending
    const Fields prefs = performerOrderingFields(s.m_browse);
    order.insert(order.end(), prefs.begin(), prefs.end());
    Fields c{{"Ordering", Value(buildStruct(rem, "Sooloos.Broker.Api.PerformerQueryOrdering", order))}};
    if (!filter.empty())
        c.emplace_back("TextFilter", Value(filter));
    if (s.showHidden())
        c.emplace_back("IncludeHidden", Value(true));
    q.start(s.m_session.get(), c);
}

void EditorsImpl::artistPicker(LiveSource2 &s, const std::string &filter)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    std::unique_ptr<ArtistMatches> &m = state(s).artistMatches;
    if (!m) {
        m = std::make_unique<ArtistMatches>(s.m_loop);
        ArtistMatches *a = m.get();
        a->publish.setSingleShot(true);
        a->publish.setCallback([a, &s] {
            const int shown = std::min(a->people.count(), PagedQuery2::kPageSize);
            Json rows = Json::array();
            for (int i = 0; i < shown; ++i)
                if (Json row = a->people.get(i); !jstr(row, "name").empty()) {
                    row["title"] = row["name"];
                    rows.push_back(std::move(row));
                }
            const bool loading = a->people.loading() || int(rows.size()) < shown;
            pset(s.m_roon, "artistPicker", Json::object({{"filter", a->filter}, {"loading", loading}, {"total", a->people.total()}, {"rows", std::move(rows)}}));
        });
        a->reset = a->people.modelReset.scoped([a] {
            a->people.ensureRange(0, PagedQuery2::kPageSize);
            a->publish.start(0);
        });
        a->rows = a->people.dataChanged.scoped([a](int first, int) {
            if (first < PagedQuery2::kPageSize)
                a->publish.start(0);
        });
        a->busy = a->people.loadingChanged.scoped([a] { a->publish.start(0); });
    }
    m->filter = filter;
    browsePeople(s, m->people, filter);
}

// editPicker {kind: "artists" | "roles" | "genres" | "places" | "countries" | "labels", filter} -> prop editPicker
// {kind, filter, loading, items, total}. Artists: popup_artist_picker (PerformerQuery); roles: popup_role_picker
// (CreditRoleBrowser); genres: the genre tree of dialog_edit_parent_genre / dialog_edit_genre_mapping
// (RootBase.method_get_genres_tree); places / countries / labels: the editors' autocomplete (Place/Country/LabelBrowser).
void EditorsImpl::picker(LiveSource2 &s, const Json &args)
{
    if (!s.m_session || s.m_session->state() != Session::State::Ready)
        return;
    EditorsState &st = state(s);
    const std::string kind = jstr(args, "kind");
    const std::string filter = loom::base::trimmed(jstr(args, "filter"));
    Remoting &rem = s.m_session->remoting();
    const Bytes profile = s.m_session->profileId();
    if (kind == "artists") {
        if (!st.pickerArtists) {
            st.pickerArtists = std::make_unique<PagedQuery2>("Performer", kArtistRoles, artistRow, s.m_loop);
            s.m_roon.setLibraryModel("editPickerArtists", st.pickerArtists.get());
        }
        ++st.pickerSeq;
        st.pickerKind = kind;
        browsePeople(s, *st.pickerArtists, filter);
        s.m_roon.setEditPicker(Json{{"kind", kind}, {"filter", filter}, {"loading", false}, {"model", "library:editPickerArtists"},
                                    {"items", Json::array()}});
        return;
    }
    Call c;
    if (kind == "roles")
        c = C::creditRoleQuery(rem, profile, filter);
    else if (kind == "genres")
        c = C::genreQuery(rem, profile, "en");
    else if (kind == "places")
        c = C::textQuery(rem, "Place", profile, filter);
    else if (kind == "countries")
        c = C::textQuery(rem, "Country", profile, filter);
    else if (kind == "labels")
        c = C::textQuery(rem, "Label", profile, filter);
    else
        return;
    const int seq = ++st.pickerSeq;
    st.pickerKind = kind;
    s.m_roon.setEditPicker(Json{{"kind", kind}, {"filter", filter}, {"loading", true}, {"items", Json::array()}});
    const auto life = s.m_life.guard();
    LiveSource2 *self = &s;
    s.m_session->call(s.m_session->serviceOid("Library"), c.service, c.method, c.types, c.args,
                      [self, life, seq, kind, filter](const CallResult &r) {
        if (!life || !self->m_session)
            return;
        LiveSource2 &s = *self;
        EditorsState &st = state(s);
        if (seq != st.pickerSeq)
            return;
        const Value v = r.success ? s.m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isRef()) {
            s.m_roon.setEditPicker(Json{{"kind", kind}, {"filter", filter}, {"loading", false}, {"failed", true}, {"items", Json::array()}});
            return;
        }
        if (st.pickerRoot)
            s.m_session->release(st.pickerRoot);
        st.pickerRoot = v.refOid();
        s.m_session->retain(st.pickerRoot);
        const uint64_t root = st.pickerRoot;
        s.untilComplete([self, life, seq, kind, filter, root] {
            if (!life || !self->m_session)
                return true;
            LiveSource2 &s = *self;
            if (seq != state(s).pickerSeq)
                return true;
            const ObjectGraph &g = s.m_session->graph();
            bool complete = g.object(root) != nullptr;
            constexpr size_t kMax = 500;   // a picker list, not a browser: the first rows
            std::vector<const RoonObject *> rows = g.resolveItems(g.object(root));
            Json items = Json::array();
            if (kind == "genres") {
                // method_get_genres_tree: the genres that match the filter plus their parents; top level by name, each
                // subgenre right under its parent, ordered by level and then by name.
                std::set<uint64_t> keep;
                const std::string needle = filter;
                for (const RoonObject *gen : rows) {
                    if (gen->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    if (!needle.empty() && !loom::base::containsCaseInsensitive(gen->str("Name"), needle))
                        continue;
                    for (const RoonObject *p = gen; p && keep.insert(p->oid).second; p = g.object(p->ref("Parent"))) {
                    }
                }
                struct Genre {
                    const RoonObject *o;
                    std::string name;
                    uint64_t parent;
                    int level;
                };
                std::vector<Genre> top, deeper;
                for (uint64_t o : keep)
                    if (const RoonObject *gen = g.object(o)) {
                        const int level = gen->field("Level").toInt();
                        (level == 0 ? top : deeper).push_back({gen, gen->str("Name"), gen->ref("Parent"), level});
                    }
                std::sort(top.begin(), top.end(), [](const Genre &a, const Genre &b) { return a.name < b.name; });
                std::stable_sort(deeper.begin(), deeper.end(), [](const Genre &a, const Genre &b) {
                    return a.level != b.level ? a.level < b.level : loom::base::compareCaseInsensitive(a.name, b.name) > 0;
                });
                std::unordered_map<uint64_t, std::vector<const Genre *>> under;   // the last one comes first
                for (const Genre &gen : deeper)
                    under[gen.parent].push_back(&gen);
                std::vector<const Genre *> open;   // still to come, the next one at the end
                for (auto it = top.rbegin(); it != top.rend(); ++it)
                    open.push_back(&*it);
                while (!open.empty()) {
                    const Genre &gen = *open.back();
                    open.pop_back();
                    Json row = Json::object();
                    row["oid"] = std::to_string(gen.o->oid);
                    row["name"] = gen.name;
                    row["level"] = gen.level;
                    row["isDefault"] = gen.o->field("IsDefaultGenre").toBool();
                    row["parent"] = gen.parent ? Json(std::to_string(gen.parent)) : Json(nullptr);
                    items.push_back(std::move(row));
                    if (const auto it = under.find(gen.o->oid); it != under.end()) {
                        open.insert(open.end(), it->second.begin(), it->second.end());
                        under.erase(it);
                    }
                }
            } else {
                for (const RoonObject *o : rows) {
                    if (items.size() >= kMax)
                        break;
                    if (o->str("Name").empty()) {
                        complete = false;
                        continue;
                    }
                    if (kind == "artists")
                        items.push_back(Json{{"oid", std::to_string(o->oid)}, {"id", o->field("PerformerId").toString()},
                                             {"name", performerName(*o)}, {"image", imageKeyOf(g, *o, "Avatar")}});
                    else if (kind == "roles")
                        items.push_back(Json{{"name", o->str("Name")}, {"type", o->field("Type").toInt()}});
                    else
                        items.push_back(Json{{"name", o->str("Name")}});
                }
            }
            Json picker{{"kind", kind}, {"filter", filter}, {"loading", !complete}, {"total", int(rows.size())}};
            picker["items"] = std::move(items);
            s.m_roon.setEditPicker(std::move(picker));
            return complete;
        }, 20);
    }, 20000);
}

} // namespace loom::daemon2
