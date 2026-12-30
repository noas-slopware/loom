#include "Scenario.h"

#include "base/Strings.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Frame.h"
#include "roon2/intern/Wire.h"

#include <format>
#include <map>
#include <memory>

namespace loom::fake {

using namespace loom::base;
using namespace loom::intern2;
using PT = PropType;

namespace {

const std::string kApi = "Sooloos.Broker.Api.";

// The second profile: Qt's QHash (the oracle) decides which of two Profile objects is "first", so
// the profile in use can differ from the Qt-free daemon's lowest oid. Set to false if a diff shows it.
constexpr bool kSecondProfile = true;

// ---- oids (2000-4999) ---------------------------------------------------------------------------
constexpr uint64_t kBroker = 2000, kUpdates = 2001, kLocations = 2010, kLocationList = 2011, kSettings = 2030, kMobile = 2031,
                   kAccounts = 2032, kAccount = 2033, kBackups = 2040, kBackupList = 2041, kSubnets = 2050;
constexpr uint64_t kRoonApi = 2060, kExtensionList = 2061, kAuthorizationList = 2070;
constexpr uint64_t kTidal = 2100, kQobuz = 2101, kKKBox = 2102, kNugs = 2103, kDropbox = 2104, kProfile2 = 2110, kImageProfile2 = 2111, kImageProfile1 = 2112;
constexpr uint64_t kDisplays = 2200, kAutoZones = 2204, kNoZones = 2205;
constexpr uint64_t kRaatServers = 2300, kRaatDevices = 2303, kOtherLists = 2320;
constexpr uint64_t kZoneSignalPath = 2400, kEndpointSignalPath = 2401, kElementList = 2402, kStageFirst = 2410, kDetailFirst = 2450;
constexpr uint64_t kSwim = 2500, kQueue = 2600, kQueueFirst = 2610;
const char *kEndpointIdHex = "0110203040506070809000aabbccddee17";
constexpr uint64_t kZoneOid = 20, kEndpointOid = 22, kDeviceOid = 23;

const Bytes kProfile2Id = fromHex("01a1a2a3a4a5a6a7a8a9b0b1b2b3b4b5b6");
const Bytes kProfile1Id = fromHex("0104f8f025da53d0498315a4c56ec489e8");   // setupScenario's profile 5

// .NET DateTime.ToBinary of a UTC unix time (Kind in the top two bits).
uint64_t dotnetUtc(int64_t unixSeconds)
{
    return (uint64_t(unixSeconds) * 10000000ULL + 621355968000000000ULL) | (1ULL << 62);
}

// ---- wire helpers -------------------------------------------------------------------------------

// A LengthPrefixed member holding a DataList-style inline list of strings (decodeInlineList(.., String)).
Bytes lpStrings(const std::vector<std::string> &xs)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(xs.size()));
    for (const std::string &s : xs)
        inner.string(s);
    return BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
}

// The same for a list of already encoded elements (inline value objects).
Bytes lpElements(const std::vector<Bytes> &xs)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(xs.size()));
    for (const Bytes &x : xs)
        inner.raw(x);
    return BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
}

struct InlineType {
    int id = 0;
    SceneMembers members;
};

// An inline value object (PropType::Object member, marker 1): typeId, length, sparse fields.
Bytes inlineValue(const InlineType &t, const SceneFields &fields)
{
    BinaryWriter body;
    for (const auto &[name, value] : fields)
        for (size_t i = 0; i < t.members.size(); ++i)
            if (t.members[i].first == name) {
                body.flexInt(int64_t(i + 1)).raw(serializeValue(int(t.members[i].second), value));
                break;
            }
    body.flexInt(0);
    return BinaryWriter().flexLong(1).integer(t.id).integer(int64_t(body.size())).raw(body.data()).data();
}

// ---- the scene ----------------------------------------------------------------------------------

class Scene {
public:
    Scene(FakeCore &core, std::vector<uint64_t> &roots)
        : m_core(core)
        , m_roots(roots)
    {
    }

    FakeCore &core() { return m_core; }

    int type(const std::string &name, const SceneMembers &members) { return m_core.simpleType(kApi + name, members); }
    InlineType inlineType(const std::string &name, const SceneMembers &members) { return {type(name, members), members}; }

    // A DataList<Sooloos.Broker.Api.<element>> type, defined on first use.
    void ensureList(const std::string &element)
    {
        if (!m_lists.contains(element))
            m_lists[element] = m_core.dataListType(kApi + element);
    }

    // root: nothing else of mine points at it (the test hangs it off the root).
    void obj(uint64_t oid, const std::string &typeName, const SceneFields &fields, bool root = false)
    {
        m_core.initial(m_core.pushObject(oid, kApi + typeName, fields));
        if (root)
            m_roots.push_back(oid);
    }
    void list(uint64_t oid, const std::string &element, const std::vector<uint64_t> &refs, bool root = false)
    {
        ensureList(element);
        m_core.initial(m_core.pushList(oid, kApi + "DataList<" + kApi + element + ">", refs));
        if (root)
            m_roots.push_back(oid);
    }
    // DataList<string>: the items are plain strings, not refs.
    void stringList(uint64_t oid, const std::vector<std::string> &items, bool root = false)
    {
        if (!m_stringList)
            m_stringList = m_core.dataListType("string");
        BinaryWriter w;
        w.flexLong(oid).flexInt(m_stringList).integer(int64_t(items.size()));
        for (const std::string &s : items)
            w.string(s);
        m_core.initial(encodeRequest(SrvPushObj, w.data(), std::nullopt));
        if (root)
            m_roots.push_back(oid);
    }

private:
    FakeCore &m_core;
    std::vector<uint64_t> &m_roots;
    std::map<std::string, int> m_lists;
    int m_stringList = 0;
};

// ---- extensions (the Authorize / Pair calls need the objects back) -----------------------------

struct ExtSpec {
    uint64_t oid;
    std::string id, name, version, publisher, status;
    bool statusIsError = false, enabled = true, incompatible = false;
    std::string ip;
};

SceneFields extensionFields(const ExtSpec &e, bool needsAuth, bool needsPairing)
{
    return {{"ExtensionId", e.id},         {"DisplayName", e.name},        {"DisplayVersion", e.version},
            {"Publisher", e.publisher},    {"StatusMessage", e.status},    {"StatusIsError", e.statusIsError},
            {"IsEnabled", e.enabled},      {"IsIncompatible", e.incompatible}, {"NeedsPairing", needsPairing},
            {"NeedsAuthorization", needsAuth}, {"IPAddress", e.ip}};
}

} // namespace

// ---- what setupScenario's types and objects need ----------------------------------------------

SceneMembers extraMembers(const std::string &t)
{
    if (t == "Library")
        return {{"PreferEditedVersions", PT::NullableBool}, {"MqaPreference", PT::String}, {"IsStreamingContentPreferencesSupportedV2", PT::Bool},
                {"SupportsEssentials", PT::Bool},    // declared, never set in the scenario (loomd2Essentials does)
                // the same: what the Core gained up to 2.76 (loomd2NewerFeatures)
                {"SupportsCopyAlbumEdits", PT::Bool}, {"SupportsDisplayDiscMetadata", PT::Bool}, {"SupportsMaintenanceExport", PT::Bool},
                {"SupportsSetAuxFilePreview", PT::Bool}, {"SupportsSetProfilePlayCount", PT::Bool}};
    if (t == "Transport")
        return {{"ZoneDisplays", PT::Object},
                {"RaatServers", PT::Object},
                {"RaatAudioDevices", PT::Object},
                {"SqueezeboxAudioDevices", PT::Object},
                {"AirPlayAudioDevices", PT::Object},
                {"CastAudioDevices", PT::Object},
                {"SonosAudioDevices", PT::Object},
                {"KefAudioDevices", PT::Object},
                {"HQPlayerAudioDevices", PT::Object},
                {"SongcastDirectSubnets", PT::Object},
                {"SupportsSongcastDirectSubnet", PT::Bool},
                {"SongcastDirectSubnet", PT::String},
                {"SupportsAddHQPlayerAudioDevice", PT::Bool}};
    if (t == "Zone")
        return {{"Name", PT::String}, {"Queue", PT::Object}, {"SignalPath", PT::Object}, {"Swim", PT::Object}, {"Loop", PT::Enum},
                {"Mode", PT::Enum},   {"AutoSwim", PT::Bool}, {"CanAutoSwimNow", PT::Bool}, {"State", PT::Enum}, {"NowPlaying", PT::Object},
                {"SeekPosition", PT::NullableInt}, {"Shuffle", PT::Bool}, {"IsSeekAllowed", PT::Bool}, {"IsNextAllowed", PT::Bool},
                {"IsPreviousAllowed", PT::Bool}, {"IsPlayAllowed", PT::Bool}, {"Channel", PT::Object}};
    if (t == "Endpoint")   // Device: declared, never set in the scenario (loomd2DeviceSetup pushes it)
        return {{"Name", PT::String}, {"IsAvailable", PT::Bool}, {"SignalPath", PT::Object}, {"Zone", PT::Object}, {"Device", PT::Object},
                {"MinVolumeDouble", PT::Double}, {"MaxVolumeDouble", PT::Double}, {"EndpointId", PT::Sooid}, {"VolumeControlType", PT::Enum},
                {"SupportsVolumeDouble", PT::Bool}, {"VolumeDouble", PT::Double}, {"VolumeStepDouble", PT::Double}, {"IsMuted", PT::Bool}};
    if (t == "Profile")
        return {{"Image", PT::Object},
                {"LastFmLoginStatus", PT::Enum},
                {"LastFmUsername", PT::String},
                {"ListenBrainzLoginStatus", PT::Enum},
                {"ListenBrainzUsername", PT::String}};
    if (t == "AlbumLite")
        return {{"Source", PT::Int}, {"Type", PT::Int}, {"MainPerformers", PT::Object}, {"ContentSource", PT::Int}, {"ContainsExplicitContent", PT::Bool},
                {"LocalizedTitle", PT::Object}, {"LocalizedPerformedBy", PT::Object}, {"Rating", PT::NullableInt}, {"ProfileRating", PT::ByteArray},
                {"IsPick", PT::Bool}};
    if (t == "PerformerLite")
        return {{"Avatar", PT::Object}, {"Photo", PT::Object}, {"AvatarCount", PT::Int}, {"PhotoCount", PT::Int}, {"Source", PT::Int},
                {"IsClassicalComposer", PT::Bool}, {"Classicalness", PT::Double}, {"LocalizedName", PT::Object}, {"IsFavorite", PT::ByteArray},
                {"IsListenLater", PT::ByteArray}, {"IsBanned", PT::ByteArray}, {"IsDiscoveryStripHidden", PT::ByteArray}, {"BirthDate", PT::ByteArray}};
    return {};
}

SceneFields extraFields(const std::string &t)
{
    using loom::intern2::ObjRef;
    if (t == "Library")
        return {{"PreferEditedVersions", true}, {"MqaPreference", "Prefer"}, {"IsStreamingContentPreferencesSupportedV2", true}};
    if (t == "Transport")
        return {{"ZoneDisplays", ObjRef{kDisplays}},
                {"RaatServers", ObjRef{kRaatServers}},
                {"RaatAudioDevices", ObjRef{kOtherLists + 0}},
                {"SqueezeboxAudioDevices", ObjRef{kOtherLists + 2}},
                {"AirPlayAudioDevices", ObjRef{kOtherLists + 4}},
                {"CastAudioDevices", ObjRef{kOtherLists + 6}},
                {"SonosAudioDevices", ObjRef{kOtherLists + 8}},
                {"KefAudioDevices", ObjRef{kOtherLists + 10}},
                {"HQPlayerAudioDevices", ObjRef{kOtherLists + 12}},
                {"SongcastDirectSubnets", ObjRef{kSubnets}},
                {"SupportsSongcastDirectSubnet", true},
                {"SongcastDirectSubnet", "192.0.2.0/24"},
                {"SupportsAddHQPlayerAudioDevice", true}};
    if (t == "Zone")
        return {{"Name", "Living Room"}, {"Queue", ObjRef{kQueue}}, {"SignalPath", ObjRef{kZoneSignalPath}}, {"Swim", ObjRef{kSwim}},
                {"Loop", 0},             {"Mode", 0},               {"AutoSwim", true},                      {"CanAutoSwimNow", true},
                {"State", 2},            {"NowPlaying", ObjRef{5600}},  {"SeekPosition", 12},                    {"Shuffle", false},
                {"IsSeekAllowed", true}, {"IsNextAllowed", true},      {"IsPreviousAllowed", true},             {"IsPlayAllowed", true}};
    if (t == "Endpoint")
        return {{"Name", "DAC"}, {"IsAvailable", true}, {"SignalPath", ObjRef{kEndpointSignalPath}}, {"Zone", ObjRef{kZoneOid}},
                {"EndpointId", Value(loom::base::fromHex(kEndpointIdHex))}, {"VolumeControlType", 7}, {"SupportsVolumeDouble", true},
                {"MinVolumeDouble", 0.0}, {"MaxVolumeDouble", 100.0}, {"VolumeDouble", 37.0}, {"VolumeStepDouble", 1.0}, {"IsMuted", false}};
    if (t == "Profile")
        return {{"Image", ObjRef{kImageProfile1}},
                {"LastFmLoginStatus", 4},
                {"LastFmUsername", "test_scrobbler"},
                {"ListenBrainzLoginStatus", 2},
                {"ListenBrainzUsername", ""}};
    return {};
}

SceneMembers membersWith(const std::string &t, SceneMembers base)
{
    for (auto &m : extraMembers(t))
        base.push_back(std::move(m));
    return base;
}

SceneFields fieldsWith(const std::string &t, SceneFields base)
{
    for (auto &f : extraFields(t))
        base.push_back(std::move(f));
    return base;
}

// ---- browsing: the Core calls the Library pages make (search, album, artist, ...) ---------------
//
// Types are defined here, once, before the broker starts (the DEFTYPE frames go out with the first
// GETSVC). The handlers push their objects with the answer ("before") and a FLUSH after it, and push
// the same oids again on every call, so a replayed call (reconnect) finds its objects.
// Oids: 5000-6999 and 8000-9999. Invented data only.

namespace {

struct Br {
    FakeCore &core;
    std::map<std::string, int> ids;
    std::map<std::string, SceneMembers> members;
    explicit Br(FakeCore &c)
        : core(c)
    {
    }
    int def(const std::string &name, const SceneMembers &m)
    {
        members[name] = m;
        return ids[name] = core.simpleType(kApi + name, m);
    }
    int list(const std::string &element)
    {
        return ids["DataList<" + element + ">"] = core.dataListType(kApi + element);
    }
    Bytes obj(uint64_t oid, const std::string &type, const SceneFields &f) const { return core.pushObject(oid, kApi + type, f); }
    Bytes refs(uint64_t oid, const std::string &element, const std::vector<uint64_t> &r) const
    {
        return core.pushList(oid, kApi + "DataList<" + kApi + element + ">", r);
    }
    // An inline value object as the Core sends it for an Object member / return value: marker 1, type id, length, fields.
    Bytes inl(const std::string &type, const SceneFields &f) const
    {
        const SceneMembers &ms = members.at(type);
        BinaryWriter body;
        for (const auto &[name, value] : f)
            for (size_t i = 0; i < ms.size(); ++i)
                if (ms[i].first == name) {
                    body.flexInt(int64_t(i + 1)).raw(serializeValue(int(ms[i].second), value.isRef() ? Value(value.refOid()) : value));
                    break;
                }
        body.flexInt(0);
        return BinaryWriter().flexLong(1).integer(ids.at(type)).integer(int64_t(body.size())).raw(body.data()).data();
    }
    // A DataList whose items are inline value objects (or any already encoded Object value).
    Bytes inlineList(uint64_t oid, const std::string &element, const std::vector<Bytes> &items) const
    {
        BinaryWriter w;
        w.flexLong(oid).flexInt(ids.at("DataList<" + element + ">")).integer(int64_t(items.size()));
        for (const Bytes &x : items)
            w.raw(x);
        return encodeRequest(SrvPushObj, w.data(), std::nullopt);
    }
    Bytes strings(uint64_t oid, const std::vector<std::string> &items) const
    {
        BinaryWriter w;
        w.flexLong(oid).flexInt(ids.at("DataList<string>")).integer(int64_t(items.size()));
        for (const std::string &s : items)
            w.string(s);
        return encodeRequest(SrvPushObj, w.data(), std::nullopt);
    }
    Bytes image(uint64_t oid, const std::string &key) const
    {
        return obj(oid, "Image", {{"Url", "broker:///image/" + key + ".__ROON_IMAGE_SIZE__.jpg"}});
    }
    static FakeCore::Reply answer(Bytes before, uint64_t oid)
    {
        FakeCore::Reply r;
        r.before = std::move(before);
        r.payload = BinaryWriter().flexLong(oid).data();
        r.after = FakeCore::flush();
        return r;
    }
    static FakeCore::Reply answerInline(Bytes before, const Bytes &payload)
    {
        FakeCore::Reply r;
        r.before = std::move(before);
        r.payload = payload;
        r.after = FakeCore::flush();
        return r;
    }
};

// NullDate blob: flexInt(year << 16 | month << 8 | day).
Value dateBlob(int y, int m, int d)
{
    return Value(Bytes(BinaryWriter().flexInt((int64_t(y) << 16) | (m << 8) | d).data()));
}

Bytes sooid16(uint8_t tag)
{
    Bytes b = fromHex("01");
    for (int i = 0; i < 16; ++i)
        b += char(tag + i);
    return b;
}

// A LocalizedTextLookup value (what LocalizedName / LocalizedTitle hold): {List: [{Languages, Text, IsNative}], Type}.
struct LocalizedPick {
    std::string language, text;
    bool native = false;
};
Value localizedLookup(const Br &b, const std::string &type, const std::vector<LocalizedPick> &items)
{
    std::vector<Bytes> els;
    for (const LocalizedPick &i : items)
        els.push_back(b.inl("LocalizedText", {{"Languages", Value(lpStrings({i.language}))}, {"Text", i.text}, {"IsNative", i.native}}));
    return Value(b.inl("LocalizedTextLookup", {{"List", Value(lpElements(els))}, {"Type", type}}));
}

// A ProfileData<T> blob with the same entry for both profiles of the scenario: whichever one the daemon is on reads it.
template <class F>
Value perProfile(F each)
{
    BinaryWriter w;
    w.integer(2);
    for (const Bytes &id : {kProfile1Id, kProfile2Id})
        each(w, id);
    return Value(Bytes(w.data()));
}

void defineBrowseTypes(Br &b)
{
    // Lists first: the structs below name them only by member.
    for (const char *el : {"PerformerLite", "AlbumLiteVersions", "AlbumLite", "TrackLiteVersions", "TrackLite", "WorkLite", "Playlist", "ExplicitTag",
                           "Genre", "Channel", "Image", "Track", "Credit", "WorkCounts", "LocalizedDescriptionText", "PerformerAlbumsGroup", "Disc", "AlbumVersion", "WorkBrowserItem", "CatalogSystemCount", "OneBox_WorksByForm",
                           "AlbumBrowserItem", "AlbumWithExtras", "PerformerWithExtras", "RecentItem"})
        b.list(el);
    b.ids["DataList<string>"] = b.core.dataListType("string");

    b.def("UnifiedSearchResults", {{"Performers", PT::Object}, {"Albums", PT::Object}, {"Tracks", PT::Object}, {"Composers", PT::Object},
                                   {"Works", PT::Object}, {"Playlists", PT::Object}, {"Tags", PT::Object}, {"Genres", PT::Object},
                                   {"Channels", PT::Object}, {"TopPerformer", PT::Object}, {"TopComposer", PT::Object}, {"TopAlbum", PT::Object},
                                   {"TopTrack", PT::Object}, {"TopWork", PT::Object}, {"TopLibraryPerformer", PT::Object},
                                   {"TopLibraryComposer", PT::Object}, {"TopLibraryAlbum", PT::Object}, {"TopLibraryTrack", PT::Object},
                                   {"TopLibraryWork", PT::Object}, {"SearchResultState", PT::Enum}});
    b.def("AlbumLiteVersions", {{"Albums", PT::Object}});
    b.def("TrackLiteVersions", {{"Tracks", PT::Object}});
    b.def("WorkLite", {{"Title", PT::String}, {"WorkId", PT::Long}, {"Composers", PT::Object}, {"Images", PT::Object}, {"PerformanceCount", PT::Int},
                       {"Period", PT::String}, {"Form", PT::String}, {"Instrumentation", PT::String}, {"Source", PT::Int}, {"CompositionStartDate", PT::ByteArray},
                       {"CompositionEndDate", PT::ByteArray}, {"Description", PT::Object}});
    b.def("WorkDescription", {{"Text", PT::String}});
    b.def("LocalizedText", {{"Languages", PT::LengthPrefixed}, {"Text", PT::String}, {"SortKey", PT::String}, {"IsNative", PT::Bool}});
    b.def("LocalizedTextLookup", {{"List", PT::LengthPrefixed}, {"Type", PT::String}});
    b.def("WorkBrowserItem", {{"Work", PT::Object}});
    b.def("WorkBrowserFilterInfo", {{"CatalogNumberingSystems", PT::Object}});
    b.def("CatalogSystemCount", {{"Value", PT::String}, {"Count", PT::Int}});
    b.def("PerformerWorksBrowser", {{"Items", PT::Object}, {"FilterInfo", PT::Object}});
    b.def("OneBox_WorksByForm", {{"Form", PT::String}, {"Works", PT::Object}});
    b.def("Playlist", {{"Name", PT::String}, {"PlaylistId", PT::Sooid}, {"TrackCount", PT::Int}, {"Images", PT::Object}, {"Source", PT::Int},
                       {"CuratedBy", PT::String}, {"Type", PT::Int}});
    b.def("ExplicitTag", {{"Name", PT::String}, {"TagId", PT::Sooid}, {"ItemCount", PT::Int}, {"CreatedTime", PT::DateTime},
                          {"ModifiedTime", PT::DateTime}, {"IsReadOnly", PT::Bool}, {"Profile", PT::Object}});
    b.def("SmartTag", {{"Name", PT::String}, {"TagId", PT::Sooid}, {"Profile", PT::Object}});
    b.def("Genre", {{"Name", PT::String}, {"Image", PT::Object}, {"Description", PT::String}, {"AlbumCount", PT::Int},
                    {"MainPerformerCount", PT::Int}, {"Parent", PT::Object}, {"Subgenres", PT::Object}});
    b.def("Channel", {{"Name", PT::String}, {"ChannelId", PT::Sooid}, {"Location", PT::String}, {"Frequency", PT::String}, {"Image", PT::Object}});
    b.def("Album", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"PerformedBy", PT::String}, {"Tracks", PT::Object}, {"Image", PT::Object},
                    {"AlbumFormat", PT::Object}, {"MainPerformers", PT::Object}, {"GenreObjects", PT::Object}, {"LoudnessRange", PT::Double},
                    {"Type", PT::Int}, {"OriginalReleaseDate", PT::ByteArray}, {"ImportDate", PT::DateTime}, {"ExternalAlbumId", PT::Sooid},
                    {"Source", PT::Int}, {"IsFavorite", PT::ByteArray}, {"Rating", PT::Int}, {"ProfileRating", PT::ByteArray}, {"IsPick", PT::Bool},
                    {"IsHidden", PT::Bool}, {"IsDuplicate", PT::Bool}, {"Discs", PT::Object}, {"AlternateAlbumVersions", PT::Object},
                    {"AlternateVersionsReady", PT::Bool}, {"HidesDiscMetadata", PT::Bool}, {"AssociatedDocuments", PT::Object}});
    b.def("Disc", {{"MediaNumber", PT::Int}, {"Title", PT::String}});
    // AlternateAlbumVersion as Roon_Broker_Api_AlternateAlbumVersion_Adapter reads it (Formats, ContentSources and
    // ContentLocations are LengthPrefixed lists; a ContentLocation is an inline object).
    b.def("ContentLocation", {{"LocationId", PT::Guid}, {"RelativePath", PT::String}});
    b.def("AlbumVersion", {{"Album", PT::Object}, {"Version", PT::String}, {"TrackCount", PT::Int}, {"Formats", PT::LengthPrefixed},
                           {"ContentSources", PT::LengthPrefixed}, {"ContentLocations", PT::LengthPrefixed}});
    b.def("AlternateAlbumVersions", {{"LibraryGroupVersions", PT::Object}, {"LibraryOtherVersions", PT::Object}, {"StreamingVersions", PT::Object}});
    b.def("Track", {{"Title", PT::String}, {"TrackId", PT::Long}, {"TrackNumber", PT::Int}, {"MediaNumber", PT::Int}, {"LengthSeconds", PT::Int},
                    {"Format", PT::String}, {"PerformedBy", PT::String}, {"Album", PT::Object}, {"Credits", PT::Object}, {"Performance", PT::Object},
                    {"Source", PT::Int}, {"IsFavorite", PT::ByteArray}, {"PlayInfo", PT::ByteArray}, {"IsPick", PT::Bool}, {"IsHidden", PT::Bool},
                    {"MediaTitle", PT::String}, {"Playlists", PT::Object}, {"Tags", PT::Object}});
    b.def("PerformanceLite", {{"Work", PT::Object}});
    b.def("Credit", {{"Role", PT::String}, {"Type", PT::Enum}, {"Performer", PT::Object}});
    b.def("WorkCounts", {{"Work", PT::Object}, {"LibraryCount", PT::Int}, {"TotalCount", PT::Int}, {"LibraryCompleteCount", PT::Int},
                         {"TotalCompleteCount", PT::Int}});
    b.def("LocalizedDescriptionContainer", {{"Blobs", PT::Object}});
    b.def("LocalizedDescriptionText", {{"Language", PT::String}, {"Source", PT::String}, {"SourceUrl", PT::String}, {"Text", PT::String},
                                       {"Author", PT::String}});
    b.def("OneBox_SimilarAlbums", {{"Albums", PT::Object}});
    b.def("AlbumMoreFromArtist", {{"InLibrary", PT::Object}});
    b.def("Performer", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"Photo", PT::Object}, {"Avatar", PT::Object}, {"Country", PT::String},
                        {"BirthPlace", PT::String}, {"BirthDate", PT::ByteArray}, {"DeathDate", PT::ByteArray}, {"DeathPlace", PT::String},
                        {"ExternalPerformerId", PT::Sooid}, {"Genres", PT::Object}, {"AlsoPerformedAs", PT::Object}, {"MemberOf", PT::Object},
                        {"RelatedUrls", PT::Object}, {"Members", PT::Object}, {"Ensembleness", PT::Double}, {"AvatarCount", PT::Int},
                        {"PhotoCount", PT::Int}, {"IsClassicalComposer", PT::Bool}, {"Classicalness", PT::Double}, {"LocalizedName", PT::Object},
                        {"Type", PT::Enum}});
    b.def("PerformerAlbumsBrowser", {{"Groups", PT::Object}});
    b.def("PerformerAlbumsGroup", {{"Type", PT::String}, {"Items", PT::Object}, {"CollaboratorName", PT::String}});
    b.def("AlbumBrowserItem", {{"Album", PT::Object}, {"LoadState", PT::Enum}});
    b.def("PerformerTopTracks", {{"Popular", PT::Object}, {"InLibrary", PT::Object}});
    b.def("AlbumReview", {{"Text", PT::String}, {"Author", PT::String}});
    b.def("AlbumWithExtras", {{"Album", PT::Object}, {"Review", PT::Object}});
    b.def("PerformerRecommendedAlbums", {{"RecommendedAlbums", PT::Object}, {"LatestAlbums", PT::Object}, {"AppearsOnAlbums", PT::Object}});
    b.def("PerformerWithExtras", {{"Performer", PT::Object}, {"Touchstones", PT::Object}});
    b.def("Query<" + kApi + "Tag>", {});
}

} // namespace


// Home (loadHome / homeAnswer / buildHome): every section's call answers.
static void addHome(FakeCore &core, const std::shared_ptr<Br> &b)
{
    // A time in 2100: "today" whatever day the test runs on.
    const Value farFuture(dotnetUtc(4102444800));
    core.on("Library::GetRecents(", [b, farFuture](const FakeCore::Call &c) {
        BinaryReader rd(c.args);
        rd.flexLong();   // the profile
        const std::string kind = rd.string().value_or("");
        Bytes o;
        o += b->image(5402, "ferry");
        o += b->obj(5401, "AlbumLite", {{"AlbumId", Value(uint64_t(7401))}, {"Title", "Night Ferry"}, {"PerformedBy", "[[31|Marlow Quintet]]"},
                                        {"Image", ObjRef{5402}}, {"Source", 1}, {"Type", 0},
                                        {"LocalizedTitle", localizedLookup(*b, "albumTitle", {{"*", "Night Ferry", true}, {"ja", "夜のフェリー", false}})},
                                        {"LocalizedPerformedBy", localizedLookup(*b, "performedBy", {{"en", "[[31|Marlow Quintet]]", false}, {"ja", "[[31|マーロウ・クインテット]]", true}})}});
        o += b->obj(5403, "AlbumLite", {{"AlbumId", Value(uint64_t(7402))}, {"Title", "Salt Air"}, {"PerformedBy", "Dana Whitcomb"}, {"Source", 1}, {"Type", 0}});
        o += b->obj(5404, "TrackLite", {{"Title", "Harbor Lights (Take 1)"}, {"TrackId", Value(uint64_t(9601))}, {"LengthSeconds", 288},
                                        {"Album", ObjRef{5403}}, {"PerformedBy", "Dana Whitcomb"}, {"Source", 1}});
        std::vector<Bytes> items;
        if (kind == "played") {
            items.push_back(b->inl("RecentItem", {{"Type", "play"}, {"Time", farFuture}, {"Album", ObjRef{5401}}}));
            items.push_back(b->inl("RecentItem", {{"Type", "play"}, {"Time", farFuture}, {"Track", ObjRef{5404}}}));
            items.push_back(b->inl("RecentItem", {{"Type", "radio"}, {"Time", farFuture}}));
        } else if (kind == "added") {
            items.push_back(b->inl("RecentItem", {{"Type", "add_to_library"}, {"Time", farFuture}, {"Album", ObjRef{5403}}}));
        }
        const uint64_t list = kind == "played" ? 5405 : kind == "added" ? 5406 : 5407;
        o += b->inlineList(list, "RecentItem", items);
        return Br::answer(std::move(o), list);
    });
    core.on("Library::GetDailyPicks(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5411, "AlbumLite", {{"AlbumId", Value(uint64_t(7411))}, {"Title", "Harbor Lights"}, {"PerformedBy", "[[31|Marlow Quintet]]"}, {"Source", 1}});
        o += b->obj(5412, "AlbumLite", {{"AlbumId", Value(uint64_t(7412))}, {"Title", "Quiet Orchard"}, {"PerformedBy", "[[32|Dana Whitcomb]]"}, {"Source", 0x80}});
        o += b->obj(5413, "AlbumLite", {{"AlbumId", Value(uint64_t(7413))}, {"Title", "Slow Tide"}, {"PerformedBy", "Marlow Quintet"}, {"Source", 1}});
        o += b->refs(5414, "AlbumLite", {5412, 5413});
        o += b->obj(5415, "PerformerLite", {{"PerformerId", Value(uint64_t(31))}, {"Name", "Marlow Quintet"}});
        o += b->refs(5416, "AlbumLite", {5413});
        o += b->inlineList(5410, "DailyPicksBox",
                           {b->inl("DailyPicksBox", {{"Reason", "Because you played Harbor Lights"}, {"SeedAlbum", ObjRef{5411}},
                                                     {"DisplayAlbums", ObjRef{5414}}, {"GeneratedForDate", "2100-01-01"}}),
                            b->inl("DailyPicksBox", {{"Reason", "More like Marlow Quintet"}, {"SeedPerformer", ObjRef{5415}},
                                                     {"DisplayAlbums", ObjRef{5416}}, {"GeneratedForDate", "2100-01-01"}})});
        return Br::answer(std::move(o), 5410);
    });
    core.on("Library::GetNewReleasesForYou(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5422, "release1");
        o += b->obj(5421, "AlbumLite", {{"AlbumId", Value(uint64_t(7421))}, {"Title", "First Light"}, {"PerformedBy", "Dana Whitcomb"}, {"Image", ObjRef{5422}},
                                        {"Source", 0x80}, {"Type", 0}});
        o += b->obj(5423, "AlbumLite", {{"AlbumId", Value(uint64_t(7422))}, {"Title", "Low Tide (Single)"}, {"PerformedBy", "Marlow Quintet"}, {"Source", 0x100}, {"Type", 1}});
        o += b->inlineList(5420, "AlbumWithExtras",
                           {b->inl("AlbumWithExtras", {{"Album", ObjRef{5421}}, {"Review", Value(b->inl("AlbumReview", {{"Text", "  A\tmade-up\xc2\xa0review\xe3\x80\x80with\xe2\x80\x83odd   spaces\xc2\x85" "and\xe2\x80\xa8" "breaks. [[31|Link]] "}, {"Author", "Test"}}))}}),
                            b->inl("AlbumWithExtras", {{"Album", ObjRef{5423}}})});
        return Br::answer(std::move(o), 5420);
    });
    core.on("Library::GetMixes(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5432, "mix-photo");
        o += b->strings(5433, {"Dana \xf0\x9f\x8e\xb7 Whitcomb", "Ines Varga", "Marlow Quintet", "Fourth Name"});
        o += b->obj(5430, "Mix", {{"PerformerMixDescription", Value(b->inl("PerformerMixDescription", {{"PerformerName", "Marlow Quintet"}, {"Photo", ObjRef{5432}},
                                                                                                       {"Touchstones", ObjRef{5433}}}))}});
        o += b->image(5435, "mix-genre");
        o += b->refs(5436, "Image", {5435});
        o += b->obj(5431, "Mix", {{"GenreMixDescription", Value(b->inl("GenreMixDescription", {{"GenreName", "Jazz"}, {"Images", ObjRef{5436}}}))}});
        o += b->refs(5434, "Mix", {5430, 5431});
        return Br::answer(std::move(o), 5434);
    });
    core.on("Library::GetRoonEditorialPlaylists(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5442, "pl1");
        o += b->refs(5443, "Image", {5442});
        o += b->obj(5441, "Playlist", {{"Name", "Slow Mornings"}, {"CuratedBy", "Test Editors"}, {"Images", ObjRef{5443}}});
        o += b->obj(5444, "Playlist", {{"Name", "Evening Walk"}, {"CuratedBy", "Test Editors"}});
        o += b->refs(5440, "Playlist", {5441, 5444});
        return Br::answer(std::move(o), 5440);
    });
    core.on("Library::GetProfileListening(", [b](const FakeCore::Call &) {
        Bytes o;
        {
            BinaryWriter w;
            w.flexLong(5451).flexInt(b->ids.at("DataList<int>")).integer(14);
            for (int d = 0; d < 14; ++d)
                w.integer(d * 7 % 90);
            o += encodeRequest(SrvPushObj, w.data(), std::nullopt);
        }
        {
            BinaryWriter w;
            w.flexLong(5452).flexInt(b->ids.at("DataList<int>")).integer(2).integer(310).integer(145);
            o += encodeRequest(SrvPushObj, w.data(), std::nullopt);
        }
        o += b->obj(5450, "ProfileListening", {{"DailyPlayTimeMinutes", ObjRef{5451}}, {"WeeklyPlayTimeMinutes", ObjRef{5452}}, {"TotalPlayTimeMinutes", 4520},
                                               {"MaxWeeklyPlayTimeMinutes", 310}, {"MaxDailyPlayTimeMinutes", 84}});
        return Br::answer(std::move(o), 5450);
    });
    core.on("Library::GetProfileStats(", [b](const FakeCore::Call &c) {
        BinaryReader rd(c.args);
        rd.flexLong();
        const std::string period = rd.string().value_or("week");
        Bytes o;
        o += b->strings(5461, {"week", "month", "year", "alltime"});
        o += b->image(5463, "stat-genre");
        o += b->obj(5462, "Genre", {{"Name", "Jazz"}, {"Image", ObjRef{5463}}});
        o += b->obj(5464, "Genre", {{"Name", "Ambient"}});
        o += b->inlineList(5465, "HistogramItem", {b->inl("HistogramItem", {{"Value", ObjRef{5462}}, {"Count", 190}}),
                                                   b->inl("HistogramItem", {{"Value", ObjRef{5464}}, {"Count", 75}})});
        o += b->obj(5466, "PerformerLite", {{"PerformerId", Value(uint64_t(31))}, {"Name", "Marlow Quintet"}});
        o += b->inlineList(5467, "HistogramItem", {b->inl("HistogramItem", {{"Value", ObjRef{5466}}, {"Count", 120}})});
        o += b->obj(5468, "AlbumLite", {{"AlbumId", Value(uint64_t(7468))}, {"Title", "Slow Tide"}, {"PerformedBy", "Marlow Quintet"}, {"Source", 1}});
        o += b->inlineList(5469, "HistogramItem", {b->inl("HistogramItem", {{"Value", ObjRef{5468}}, {"Count", 95}})});
        o += b->obj(5460, "ProfileStats", {{"Period", period}, {"ValidPeriods", ObjRef{5461}}, {"Genres", ObjRef{5465}}, {"TopPerformers", ObjRef{5467}},
                                           {"TopAlbums", ObjRef{5469}}, {"MaxPerformerPlayTimeMinutes", 120}, {"MaxAlbumPlayTimeMinutes", 95}});
        return Br::answer(std::move(o), 5460);
    });
    core.on("Library::GetOneBoxTopPerformers(", [b](const FakeCore::Call &c) {
        if (c.args.find(kProfile2Id) != Bytes::npos)   // the second profile has played nothing
            return FakeCore::Reply{"NotFound", {}, {}, {}};
        Bytes o;
        o += b->image(5472, "recent-artist");
        o += b->obj(5471, "PerformerLite", {{"PerformerId", Value(uint64_t(31))}, {"Name", "Marlow Quintet"}, {"Avatar", ObjRef{5472}}, {"AvatarCount", 1},
                                            {"LocalizedName", localizedLookup(*b, "artistName", {{"en", "Marlow Quintet", false}, {"ja", "マーロウ・クインテット", true}})}});
        o += b->obj(5473, "PerformerLite", {{"PerformerId", Value(uint64_t(32))}, {"Name", "Dana Whitcomb"}});
        o += b->refs(5470, "PerformerLite", {5471, 5473});
        return Br::answer(std::move(o), 5470);
    });
    core.on("Library::GetOneBoxFeaturedCoveredPerformer(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5481, "PerformerLite", {{"PerformerId", Value(uint64_t(33))}, {"Name", "Ines Varga"}});
        o += b->obj(5483, "TrackLite", {{"Title", "Slow Tide (cover)"}, {"TrackId", Value(uint64_t(9701))}, {"LengthSeconds", 200}, {"PerformedBy", "Dana Whitcomb"}});
        o += b->refs(5482, "TrackLite", {5483});
        return Br::answerInline(std::move(o), b->inl("OneBox_FeaturedCoveredPerformer", {{"Performer", ObjRef{5481}}, {"Tracks", ObjRef{5482}}}));
    });
    core.on("Library::GetOneBoxFeaturedCollaboration(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5491, "PerformerLite", {{"PerformerId", Value(uint64_t(31))}, {"Name", "Marlow Quintet"}});
        o += b->obj(5492, "PerformerLite", {{"PerformerId", Value(uint64_t(32))}, {"Name", "Dana Whitcomb"}});
        o += b->refs(5493, "PerformerLite", {5491, 5492});
        o += b->obj(5495, "TrackLite", {{"Title", "Duet for Two Rooms"}, {"TrackId", Value(uint64_t(9702))}, {"LengthSeconds", 240}, {"PerformedBy", "Marlow Quintet & Dana Whitcomb"}});
        o += b->refs(5494, "TrackLite", {5495});
        return Br::answerInline(std::move(o), b->inl("OneBox_FeaturedCollaboration", {{"Performers", ObjRef{5493}}, {"Tracks", ObjRef{5494}}}));
    });
    core.on("Radio::BrowseChannels(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5497, "station1");
        o += b->obj(5496, "Channel", {{"Name", "Test FM"}, {"ChannelId", Value(sooid16(0x60))}, {"Location", "Testville"}, {"Frequency", "99.9 FM"}, {"Image", ObjRef{5497}}});
        o += b->obj(5498, "Channel", {{"Name", "Sample Radio"}, {"ChannelId", Value(sooid16(0x61))}, {"Location", "Exampleton"}, {"Frequency", "101.1 FM"}});
        o += b->refs(5499, "Channel", {5496, 5498});
        return Br::answer(std::move(o), 5499);
    });
}

static void defineHomeTypes(Br &b)
{
    for (const char *el : {"DailyPicksBox", "Mix", "HistogramItem"})
        b.list(el);
    b.ids["DataList<int>"] = b.core.dataListType("int");
    b.def("RecentItem", {{"Type", PT::String}, {"Time", PT::DateTime}, {"Album", PT::Object}, {"Track", PT::Object}});
    b.def("DailyPicksBox", {{"Reason", PT::String}, {"SeedAlbum", PT::Object}, {"SeedPerformer", PT::Object}, {"DisplayAlbums", PT::Object},
                            {"GeneratedForDate", PT::String}});
    b.def("Mix", {{"PerformerMixDescription", PT::Object}, {"GenreMixDescription", PT::Object}});
    b.def("PerformerMixDescription", {{"PerformerName", PT::String}, {"Photo", PT::Object}, {"Avatar", PT::Object}, {"Touchstones", PT::Object}});
    b.def("GenreMixDescription", {{"GenreName", PT::String}, {"Images", PT::Object}, {"Touchstones", PT::Object}});
    b.def("ProfileListening", {{"DailyPlayTimeMinutes", PT::Object}, {"WeeklyPlayTimeMinutes", PT::Object}, {"TotalPlayTimeMinutes", PT::Int},
                               {"MaxWeeklyPlayTimeMinutes", PT::Int}, {"MaxDailyPlayTimeMinutes", PT::Int}});
    b.def("ProfileStats", {{"Period", PT::String}, {"ValidPeriods", PT::Object}, {"Genres", PT::Object}, {"TopPerformers", PT::Object},
                           {"TopAlbums", PT::Object}, {"MaxPerformerPlayTimeMinutes", PT::Int}, {"MaxAlbumPlayTimeMinutes", PT::Int}});
    b.def("HistogramItem", {{"Value", PT::Object}, {"Count", PT::Int}});
    b.def("OneBox_FeaturedCoveredPerformer", {{"Performer", PT::Object}, {"Tracks", PT::Object}});
    b.def("OneBox_FeaturedCollaboration", {{"Performers", PT::Object}, {"Tracks", PT::Object}});
}


// Tags, listen later, genre, a streaming shelf.
static void addLists(FakeCore &core, const std::shared_ptr<Br> &b)
{
    // Library::TagQuery(Sooid, TagQueryCriteria) -> Query<Tag>: count at wire index 1, then the items.
    core.on("Library::TagQuery(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5510, "ExplicitTag", {{"Name", "Late Night"}, {"TagId", Value(sooid16(0x50))}, {"ItemCount", 4},
                                          {"CreatedTime", Value(dotnetUtc(1796040000))}, {"ModifiedTime", Value(dotnetUtc(1796126400))}, {"Profile", ObjRef{5}}});
        o += b->obj(5511, "ExplicitTag", {{"Name", "Shared Favourites"}, {"TagId", Value(sooid16(0x51))}, {"ItemCount", 9}, {"IsReadOnly", true},
                                          {"CreatedTime", Value(dotnetUtc(1795000000))}, {"ModifiedTime", Value(dotnetUtc(1796200000))}});
        o += b->obj(5512, "SmartTag", {{"Name", "Recently Added"}, {"TagId", Value(sooid16(0x52))}, {"Profile", ObjRef{5}}});
        BinaryWriter w;
        w.flexLong(5500).flexInt(b->ids.at("Query<Sooloos.Broker.Api.Tag>")).flexInt(1).integer(3).flexInt(0).flexLong(5510).flexLong(5511).flexLong(5512);
        o += encodeRequest(SrvPushObj, w.data(), std::nullopt);
        return Br::answer(std::move(o), 5500);
    });

    // Library::GetListenLater(Profile, IList<string>) -> DataList<ListenLaterItem>
    core.on("Library::GetListenLater(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5521, "AlbumLite", {{"AlbumId", Value(uint64_t(7521))}, {"Title", "Slow Tide"}, {"PerformedBy", "Marlow Quintet"}, {"Source", 1}});
        o += b->obj(5522, "TrackLite", {{"Title", "Duet for Two Rooms"}, {"TrackId", Value(uint64_t(9722))}, {"LengthSeconds", 240}, {"Album", ObjRef{5521}},
                                        {"PerformedBy", "Marlow Quintet"}, {"Source", 1}});
        o += b->obj(5523, "PerformerLite", {{"PerformerId", Value(uint64_t(32))}, {"Name", "Dana Whitcomb"}});
        const uint64_t base = dotnetUtc(4102444800);
        // ListenLaterItem is [ByVal]: the real Core sends the items inline in the list (verified against a Core
        // 2.75 build 1728, issue #9), never as references.
        o += b->inlineList(5520, "ListenLaterItem",
                           {b->inl("ListenLaterItem", {{"State", 1}, {"Timestamp", Value(base + 1 * 600000000ULL)}, {"Album", ObjRef{5521}}}),
                            b->inl("ListenLaterItem", {{"State", 1}, {"Timestamp", Value(base + 2 * 600000000ULL)}, {"Track", ObjRef{5522}}}),
                            b->inl("ListenLaterItem", {{"State", 2}, {"Timestamp", Value(base + 3 * 600000000ULL)}, {"Performer", ObjRef{5523}}}),
                            // neither waiting nor played: not shown
                            b->inl("ListenLaterItem", {{"State", 3}, {"Timestamp", Value(base)}})});
        return Br::answer(std::move(o), 5520);
    });

    // Library::GetGenre(GetGenreParameters, string) -> Genre, and the genre's one-box sections.
    core.on("Library::GetGenre(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5532, "jazz-16x7");
        o += b->obj(5533, "Genre", {{"Name", "Pop/Rock"}});
        o += b->image(5535, "sub1");
        o += b->obj(5534, "Genre", {{"Name", "Hard Bop"}, {"AlbumCount", 5}, {"Image", ObjRef{5535}}});
        o += b->obj(5536, "Genre", {{"Name", "Cool Jazz"}, {"AlbumCount", 9}});
        o += b->obj(5537, "Genre", {{"Name", "Empty Subgenre"}, {"AlbumCount", 0}});
        o += b->refs(5538, "Genre", {5534, 5536, 5537});
        o += b->obj(5530, "Genre", {{"Name", "Jazz"}, {"Description", "A made-up description with [[11|a link]]."}, {"Image", ObjRef{5532}}, {"AlbumCount", 3},
                                    {"MainPerformerCount", 2}, {"Parent", ObjRef{5533}}, {"Subgenres", ObjRef{5538}}});
        return Br::answer(std::move(o), 5530);
    });
    auto releases = [b](uint64_t base) {
        Bytes o;
        o += b->obj(base + 1, "AlbumLite", {{"AlbumId", Value(base + 7000)}, {"Title", base == 5540 ? "Fresh Cut" : "Gentle Rain"}, {"PerformedBy", "Dana Whitcomb"}, {"Source", 0x80}});
        o += b->inlineList(base, "AlbumWithExtras", {b->inl("AlbumWithExtras", {{"Album", ObjRef{base + 1}},
                                                                                {"Review", Value(b->inl("AlbumReview", {{"Text", "A made-up review."}}))}})});
        return Br::answer(std::move(o), base);
    };
    core.on("Library::GetOneBoxGenreNewReleases(", [releases](const FakeCore::Call &) { return releases(5540); });
    core.on("Library::GetOneBoxGenreRecommendedAlbums(", [releases](const FakeCore::Call &) { return releases(5550); });
    core.on("Library::GetOneBoxGenreRecommendedPerformers(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5561, "PerformerLite", {{"PerformerId", Value(uint64_t(34))}, {"Name", "Orla Penn"}});
        o += b->strings(5562, {"Marlow Quintet", "Dana Whitcomb"});
        o += b->inlineList(5560, "PerformerWithExtras", {b->inl("PerformerWithExtras", {{"Performer", ObjRef{5561}}, {"Touchstones", ObjRef{5562}}})});
        return Br::answer(std::move(o), 5560);
    });

    // A TIDAL shelf: Tidal::GetNewAlbums(int, int, cb<PartialList<AlbumLite>>) -> {Items, TotalCount}
    core.on("Tidal::GetNewAlbums(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5572, "shelf1");
        o += b->obj(5571, "AlbumLite", {{"AlbumId", Value(uint64_t(7571))}, {"Title", "Open Water"}, {"PerformedBy", "Marlow Quintet"}, {"Image", ObjRef{5572}},
                                        {"Source", 0x80}, {"ContentSource", 0x80}, {"ContainsExplicitContent", true}});
        o += b->obj(5573, "AlbumLite", {{"AlbumId", Value(uint64_t(7572))}, {"Title", "Harbor Fog"}, {"PerformedBy", "Dana Whitcomb"}, {"Source", 0x80}, {"ContentSource", 0x80}});
        o += b->refs(5574, "AlbumLite", {5571, 5573});
        o += b->obj(5570, "PartialList<" + kApi + "AlbumLite>", {{"Items", ObjRef{5574}}, {"TotalCount", 2}});
        return Br::answer(std::move(o), 5570);
    });
}

static void defineListTypes(Br &b)
{
    b.list("ListenLaterItem");
    b.def("ListenLaterItem", {{"State", PT::Enum}, {"Timestamp", PT::DateTime}, {"Album", PT::Object}, {"Track", PT::Object}, {"Performer", PT::Object}});
    b.def("PartialList<" + kApi + "AlbumLite>", {{"Items", PT::Object}, {"TotalCount", PT::Int}});
}


// What plays now (Zone.NowPlaying, part of the initial graph) and what Now Playing's detail pages ask for.
static void defineNowPlayingTypes(Br &b)
{
    b.list("NowPlayingTrack");
    b.def("NowPlaying", {{"Tracks", PT::Object}});
    b.def("NowPlayingTrack", {{"IsCurrent", PT::Bool}, {"Track", PT::Object}});
    b.def("Work", {{"Title", PT::String}, {"WorkId", PT::Long}, {"ExternalWorkId", PT::Sooid}});
    b.def("Lyrics", {{"Text", PT::String}, {"LRC", PT::String}, {"Author", PT::String}});
}

static void addNowPlaying(FakeCore &core, const std::shared_ptr<Br> &b)
{
    auto init = [&core](const Bytes &frames) { core.initial(frames); };
    init(b->image(5622, "np-album"));
    init(b->obj(5621, "AlbumFormat", {{"FormatString", "FLAC 44.1kHz 16bit"}}));
    init(b->obj(5630, "PerformerLite", {{"PerformerId", Value(uint64_t(11))}, {"Name", "John Coltrane"}}));
    init(b->refs(5623, "PerformerLite", {5630}));
    init(b->obj(5620, "AlbumLite", {{"AlbumId", Value(uint64_t(7600))}, {"Title", "Blue Train"}, {"PerformedBy", "[[11|John Coltrane]]"},
                                    {"Image", ObjRef{5622}}, {"AlbumFormat", ObjRef{5621}}, {"MainPerformers", ObjRef{5623}}, {"Source", 1}}));
    init(b->inlineList(5611, "Credit", {b->inl("Credit", {{"Role", "Tenor Saxophone"}, {"Type", 3}, {"Performer", ObjRef{5630}}}),
                                        b->inl("Credit", {{"Role", "Composer"}, {"Type", 1}, {"Performer", ObjRef{5630}}})}));
    init(b->obj(5613, "WorkLite", {{"Title", "Moment's Notice"}, {"WorkId", Value(uint64_t(9801))}}));
    init(b->obj(5612, "PerformanceLite", {{"Work", ObjRef{5613}}}));
    init(b->obj(5610, "Track", {{"Title", "Moment's Notice"}, {"TrackId", Value(uint64_t(9800))}, {"TrackNumber", 2}, {"MediaNumber", 1}, {"LengthSeconds", 549},
                                {"Format", "FLAC 44.1kHz 16bit"}, {"PerformedBy", "John Coltrane"}, {"Album", ObjRef{5620}}, {"Credits", ObjRef{5611}},
                                {"Performance", ObjRef{5612}}, {"Source", 1}}));
    init(b->obj(5602, "NowPlayingTrack", {{"IsCurrent", true}, {"Track", ObjRef{5610}}}));
    init(b->refs(5601, "NowPlayingTrack", {5602}));
    init(b->obj(5600, "NowPlaying", {{"Tracks", ObjRef{5601}}}));

    core.on("Library::GetWork(", [b](const FakeCore::Call &) {
        return Br::answer(b->obj(5640, "Work", {{"Title", "Moment's Notice"}, {"WorkId", Value(uint64_t(9801))}, {"ExternalWorkId", Value(sooid16(0x90))}}), 5640);
    });
    core.on("Library::GetLyrics(", [b](const FakeCore::Call &) {
        return Br::answerInline(Bytes(), b->inl("Lyrics", {{"Text", "A made-up line\nand another one"}, {"LRC", "[00:01.00]A made-up line\n[00:05.50]and another one"},
                                                      {"Author", "Test Lyrics"}}));
    });
}

// Search, album, artist.
static void addBrowse(FakeCore &core)
{
    auto b = std::make_shared<Br>(core);
    defineBrowseTypes(*b);
    defineHomeTypes(*b);
    addHome(core, b);
    defineListTypes(*b);
    addLists(core, b);
    defineNowPlayingTypes(*b);
    addNowPlaying(core, b);

    // ---- search: Library::UnifiedSearch(SearchParameters, cb<UnifiedSearchResults>) ----
    core.on("Library::UnifiedSearch(", [b](const FakeCore::Call &) {
        Bytes o;
        // people
        o += b->image(5013, "avatar31");
        o += b->obj(5010, "PerformerLite", {{"PerformerId", Value(uint64_t(31))}, {"Name", "Marlow Quintet"}, {"Avatar", ObjRef{5013}}, {"AvatarCount", 1}, {"Source", 1}});
        o += b->obj(5011, "PerformerLite", {{"PerformerId", Value(uint64_t(32))}, {"Name", "Dana Whitcomb"}, {"Source", 1}});
        o += b->obj(5012, "PerformerLite", {{"PerformerId", Value(uint64_t(33))}, {"Name", "Ines Varga"}, {"Source", 1}});
        o += b->refs(5001, "PerformerLite", {5010, 5011});
        o += b->refs(5004, "PerformerLite", {5012});
        // albums: a streaming copy first, the library copy second (the Core's preferred copy leads)
        o += b->image(5045, "harbor");
        o += b->obj(5044, "AlbumFormat", {{"FormatString", "FLAC 44.1/16"}});
        o += b->refs(5046, "PerformerLite", {5010, 5011});
        o += b->obj(5041, "AlbumLite", {{"AlbumId", Value(uint64_t(7102))}, {"Title", "Harbor Lights"},
                                        {"PerformedBy", "[[31|Marlow Quintet]] feat. [[32|Dana Whitcomb]], [[x|nope]] [[33|]] [[34|Orla [Penn]] \xe2\x80"},
                                        {"Image", ObjRef{5045}}, {"AlbumFormat", ObjRef{5044}}, {"Source", 0x80}, {"MainPerformers", ObjRef{5046}}});
        o += b->obj(5040, "AlbumLite", {{"AlbumId", Value(uint64_t(7101))}, {"Title", "Harbor Lights"}, {"PerformedBy", "[[31|Marlow Quintet]]"},
                                        {"Image", ObjRef{5045}}, {"AlbumFormat", ObjRef{5044}}, {"Source", 1}, {"MainPerformers", ObjRef{5046}}});
        o += b->obj(5042, "AlbumLite", {{"AlbumId", Value(uint64_t(7103))}, {"Title", "Quiet Orchard"}, {"PerformedBy", "[[32|Dana Whitcomb]] & Friends"},
                                        {"Image", ObjRef{5045}}, {"Source", 0x100}});
        o += b->refs(5030, "AlbumLite", {5041, 5040});
        o += b->refs(5031, "AlbumLite", {5042});
        o += b->obj(5020, "AlbumLiteVersions", {{"Albums", ObjRef{5030}}});
        o += b->obj(5021, "AlbumLiteVersions", {{"Albums", ObjRef{5031}}});
        o += b->refs(5002, "AlbumLiteVersions", {5020, 5021});
        // tracks
        o += b->obj(5052, "TrackLite", {{"Title", "Harbor Lights (Take 2)"}, {"TrackId", Value(uint64_t(9101))}, {"LengthSeconds", 301},
                                        {"Album", ObjRef{5040}}, {"PerformedBy", "Marlow Quintet"}, {"Source", 1}, {"TrackNumber", 2}});
        o += b->obj(5053, "TrackLite", {{"Title", "Harbor Lights (Take 2)"}, {"TrackId", Value(uint64_t(9102))}, {"LengthSeconds", 301},
                                        {"Album", ObjRef{5041}}, {"PerformedBy", "Marlow Quintet"}, {"Source", 0x80}, {"TrackNumber", 2}});
        o += b->refs(5051, "TrackLite", {5053, 5052});
        o += b->obj(5050, "TrackLiteVersions", {{"Tracks", ObjRef{5051}}});
        o += b->refs(5003, "TrackLiteVersions", {5050});
        // compositions
        o += b->refs(5061, "PerformerLite", {5012});
        o += b->image(5062, "suite");
        o += b->refs(5063, "Image", {5062});
        o += b->obj(5060, "WorkLite", {{"Title", "Suite for Quiet Rooms"}, {"WorkId", Value(uint64_t(9201))}, {"Composers", ObjRef{5061}},
                                       {"Images", ObjRef{5063}}, {"PerformanceCount", 3}, {"Period", "Modern"}, {"Form", "Suite"}});
        o += b->refs(5005, "WorkLite", {5060});
        // playlists, tags, genres, stations
        o += b->image(5072, "rainy");
        o += b->refs(5073, "Image", {5072});
        o += b->obj(5070, "Playlist", {{"Name", "  Rainy \xf0\x9f\x8c\xa7 Day \xffMix\t "}, {"PlaylistId", Value(sooid16(0x40))}, {"TrackCount", 12}, {"Images", ObjRef{5073}}, {"Source", 1}});
        o += b->refs(5006, "Playlist", {5070});
        o += b->obj(5080, "ExplicitTag", {{"Name", "Late Night"}, {"TagId", Value(sooid16(0x50))}, {"ItemCount", 4}});
        o += b->refs(5007, "ExplicitTag", {5080});
        o += b->image(5092, "genre-jazz");
        o += b->obj(5090, "Genre", {{"Name", "Jazz"}, {"Image", ObjRef{5092}}});
        o += b->refs(5008, "Genre", {5090});
        o += b->image(5096, "testfm");
        o += b->obj(5095, "Channel", {{"Name", "Test FM"}, {"ChannelId", Value(sooid16(0x60))}, {"Location", "Testville"}, {"Frequency", "99.9 FM"},
                                      {"Image", ObjRef{5096}}});
        o += b->refs(5009, "Channel", {5095});
        o += b->obj(5000, "UnifiedSearchResults",
                    {{"Performers", ObjRef{5001}}, {"Albums", ObjRef{5002}}, {"Tracks", ObjRef{5003}}, {"Composers", ObjRef{5004}},
                     {"Works", ObjRef{5005}}, {"Playlists", ObjRef{5006}}, {"Tags", ObjRef{5007}}, {"Genres", ObjRef{5008}},
                     {"Channels", ObjRef{5009}}, {"TopPerformer", ObjRef{5010}}, {"TopLibraryAlbum", ObjRef{5020}}});
        return Br::answer(std::move(o), 5000);
    });

    // ---- album: Library::GetAlbum(AlbumBase) -> Album, Album::GetWorkCounts, the album's one-box sections ----
    const auto versionsLater = std::make_shared<Bytes>();
    core.on("Library::GetAlbum(", [&core, b, versionsLater](const FakeCore::Call &c) {
        // ProfileData blobs: the same value for both profiles of the scenario, so the one the daemon picks does not matter.
        auto both = [](auto &&each) {
            BinaryWriter w;
            w.integer(2);
            for (const Bytes &id : {kProfile1Id, kProfile2Id})
                each(w, id);
            return Value(Bytes(w.data()));
        };
        const Value favorite = both([](BinaryWriter &w, const Bytes &id) { w.sooid(id).boolean(true); });
        const Value rating = both([](BinaryWriter &w, const Bytes &id) { w.sooid(id).boolean(true).integer(8); });
        const Value plays = both([](BinaryWriter &w, const Bytes &id) { w.sooid(id).flexLong(dotnetUtc(1796040000)).integer(24); });
        Bytes o;
        o += b->image(5203, "blue-train");
        o += b->obj(5204, "AlbumFormat", {{"FormatString", "FLAC 44.1kHz 16bit"}});
        o += b->obj(5230, "PerformerLite", {{"PerformerId", Value(uint64_t(11))}, {"Name", "John Coltrane"}});
        o += b->obj(5231, "PerformerLite", {{"PerformerId", Value(uint64_t(15))}, {"Name", "Lee Morgan"}});
        o += b->obj(5232, "PerformerLite", {{"PerformerId", Value(uint64_t(16))}, {"Name", "Ines Varga"}});
        o += b->refs(5205, "PerformerLite", {5230});
        o += b->obj(5240, "Genre", {{"Name", "Jazz"}});
        o += b->obj(5241, "Genre", {{"Name", "Hard Bop"}});
        o += b->refs(5206, "Genre", {5240, 5241});
        // tracks with their credits; the second belongs to a composition, the first sits on a 2nd disc
        o += b->obj(5250, "WorkLite", {{"Title", "Moment's Notice"}, {"WorkId", Value(uint64_t(9301))}});
        o += b->obj(5251, "PerformanceLite", {{"Work", ObjRef{5250}}});
        o += b->inlineList(5260, "Credit", {b->inl("Credit", {{"Role", "Tenor Saxophone"}, {"Type", 3}, {"Performer", ObjRef{5230}}}),
                                            b->inl("Credit", {{"Role", "Composer"}, {"Type", 1}, {"Performer", ObjRef{5230}}}),
                                            b->inl("Credit", {{"Role", "Trumpet"}, {"Type", 4}, {"Performer", ObjRef{5231}}}),
                                            b->inl("Credit", {{"Role", "Lyricist"}, {"Type", 4}, {"Performer", ObjRef{5232}}}),
                                            b->inl("Credit", {{"Role", "Arranger"}, {"Type", 4}, {"Performer", ObjRef{5232}}}),
                                            b->inl("Credit", {{"Role", "Horn Ensemble"}, {"Type", 5}, {"Performer", ObjRef{5231}}})});
        o += b->obj(5262, "Playlist", {{"Name", "Rainy Day Mix"}});
        o += b->refs(5263, "Playlist", {5262});
        o += b->obj(5264, "ExplicitTag", {{"Name", "Late Night"}, {"TagId", Value(sooid16(0x50))}});
        o += b->refs(5265, "ExplicitTag", {5264});
        const struct { const char *title; int len; int disc; } tracks[] = {{"Blue Train", 647, 1}, {"Moment's Notice", 549, 1}, {"Locomotion", 437, 2}};
        std::vector<uint64_t> trackOids;
        for (int i = 0; i < 3; ++i) {
            const uint64_t t = 5210 + uint64_t(i);
            SceneFields f = {{"Title", tracks[i].title}, {"TrackId", Value(uint64_t(9400 + i))}, {"TrackNumber", i + 1}, {"MediaNumber", tracks[i].disc},
                             {"LengthSeconds", tracks[i].len}, {"Format", i == 2 ? "FLAC 96kHz 24bit" : "FLAC 44.1kHz 16bit"}, {"PerformedBy", "John Coltrane"},
                             {"Credits", ObjRef{5260}}, {"Source", 1}, {"IsFavorite", i == 1 ? favorite : Value()}, {"PlayInfo", plays}};
            if (i == 1) {
                f.emplace_back("Performance", ObjRef{5251});
                f.emplace_back("Playlists", ObjRef{5263});
                f.emplace_back("Tags", ObjRef{5265});
                f.emplace_back("IsPick", true);
            }
            if (i == 2)
                f.emplace_back("MediaTitle", "Side B");
            o += b->obj(t, "Track", f);
            trackOids.push_back(t);
        }
        o += b->refs(5201, "Track", trackOids);
        o += b->inlineList(5207, "Disc", {b->inl("Disc", {{"MediaNumber", 1}, {"Title", "Side A"}}), b->inl("Disc", {{"MediaNumber", 2}})});
        // the versions tab: a library group copy, another library copy and a streaming one
        o += b->obj(5271, "AlbumLite", {{"AlbumId", Value(uint64_t(7001))}, {"Title", "Blue Train"}, {"PerformedBy", "[[11|John Coltrane]]"}, {"Source", 1}});
        o += b->obj(5272, "AlbumLite", {{"AlbumId", Value(uint64_t(7211))}, {"Title", "Blue Train (Remaster)"}, {"PerformedBy", "[[11|John Coltrane]]"}, {"Source", 1}});
        o += b->obj(5273, "AlbumLite", {{"AlbumId", Value(uint64_t(7212))}, {"Title", "Blue Train (Stream)"}, {"PerformedBy", "[[11|John Coltrane]]"}, {"Source", 0x80}});
        o += b->inlineList(5274, "AlbumVersion", {b->inl("AlbumVersion", {{"Album", ObjRef{5271}}, {"TrackCount", 3}})});
        o += b->inlineList(5275, "AlbumVersion",
                           {b->inl("AlbumVersion", {{"Album", ObjRef{5272}}, {"Version", "Remaster"}, {"TrackCount", 4},
                                                    {"Formats", Value(lpStrings({"FLAC 96kHz 24bit", "FLAC 44.1kHz 16bit"}))},
                                                    {"ContentSources", Value(lpElements({BinaryWriter().integer(0x80).data()}))},
                                                    {"ContentLocations", Value(lpElements({b->inl("ContentLocation",
                                                        {{"RelativePath", "Jazz/Coltrane/Blue Train (Remaster)"}})}))}})});
        o += b->inlineList(5276, "AlbumVersion", {b->inl("AlbumVersion", {{"Album", ObjRef{5273}}, {"TrackCount", 3}})});
        SceneFields album = {{"AlbumId", Value(uint64_t(7001))}, {"Title", "Blue Train"}, {"PerformedBy", "[[11|John Coltrane]]"},
                             {"Tracks", ObjRef{5201}}, {"Image", ObjRef{5203}}, {"AlbumFormat", ObjRef{5204}}, {"MainPerformers", ObjRef{5205}},
                             {"GenreObjects", ObjRef{5206}}, {"LoudnessRange", 12.4}, {"Type", 0},
                             {"OriginalReleaseDate", dateBlob(1957, 9, 15)}, {"ImportDate", Value(dotnetUtc(1670241600))},
                             {"ExternalAlbumId", Value(sooid16(0x70))}, {"Source", 1}, {"IsFavorite", favorite}, {"Rating", 7}, {"ProfileRating", rating},
                             {"IsPick", true}, {"Discs", ObjRef{5207}}};
        album.insert(album.end(), core.albumExtra.begin(), core.albumExtra.end());
        if (core.versionsLate)
            o += b->obj(5200, "Album", album);
        album.push_back({"AlternateAlbumVersions", Value(b->inl("AlternateAlbumVersions", {{"LibraryGroupVersions", ObjRef{5274}},
                                                                                           {"LibraryOtherVersions", ObjRef{5275}},
                                                                                           {"StreamingVersions", ObjRef{5276}}}))});
        album.push_back({"AlternateVersionsReady", true});
        (core.versionsLate ? *versionsLater : o) += b->obj(5200, "Album", album);
        FakeCore::Reply reply = Br::answer(std::move(o), 5200);
        if (c.signature.find("GetAlbum(long") != std::string::npos)
            reply.after += std::exchange(*versionsLater, Bytes()) + FakeCore::flush();
        return reply;
    });
    core.on("Album::GetWorkCounts(", [b, versionsLater](const FakeCore::Call &) {
        Bytes o = std::exchange(*versionsLater, Bytes());
        o += b->obj(5250, "WorkLite", {{"Title", "Moment's Notice"}, {"WorkId", Value(uint64_t(9301))}});
        o += b->inlineList(5270, "WorkCounts", {b->inl("WorkCounts", {{"Work", ObjRef{5250}}, {"LibraryCount", 2}, {"TotalCount", 9},
                                                                     {"LibraryCompleteCount", 1}, {"TotalCompleteCount", 5}})});
        return Br::answer(std::move(o), 5270);
    });
    core.on("Library::GetOneBoxSimilarAlbums(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5282, "similar1");
        o += b->obj(5281, "AlbumLite", {{"AlbumId", Value(uint64_t(7201))}, {"Title", "Night Ferry"}, {"PerformedBy", "Marlow Quintet"}, {"Image", ObjRef{5282}}});
        o += b->refs(5280, "AlbumLite", {5281});
        return Br::answerInline(std::move(o), b->inl("OneBox_SimilarAlbums", {{"Albums", ObjRef{5280}}}));
    });
    core.on("Library::GetOneBoxAlbumRecommendedForYou(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5291, "AlbumLite", {{"AlbumId", Value(uint64_t(7202))}, {"Title", "Salt Air"}, {"PerformedBy", "Dana Whitcomb"}});
        o += b->refs(5290, "AlbumLite", {5291});
        return Br::answer(std::move(o), 5290);
    });
    core.on("Library::GetOneBoxAlbumMoreFromArtist(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5296, "AlbumLite", {{"AlbumId", Value(uint64_t(7203))}, {"Title", "Lush Life"}, {"PerformedBy", "[[11|John Coltrane]]"}});
        o += b->refs(5295, "AlbumLite", {5296});
        return Br::answerInline(std::move(o), b->inl("AlbumMoreFromArtist", {{"InLibrary", ObjRef{5295}}}));
    });
    // The text of an album review / an artist biography: Library::GetLocalizedEntityText(...) -> {Blobs: list of text structs}.
    core.on("Library::GetLocalizedEntityText(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->inlineList(5299, "LocalizedDescriptionText",
                           {b->inl("LocalizedDescriptionText", {{"Language", "en"}, {"Source", "Wikipedia"}, {"SourceUrl", "https://example.invalid/wiki"},
                                                                {"Text", "A made-up text for the test, with a [[11|link]] in it."}, {"Author", "Test Author"}})});
        return Br::answerInline(std::move(o), b->inl("LocalizedDescriptionContainer", {{"Blobs", ObjRef{5299}}}));
    });

    // ---- artist: GetPerformerLite(long) -> GetPerformer(PerformerBase), the discography and the one-box sections ----
    core.on("Library::GetPerformerLite(", [b](const FakeCore::Call &c) {
        BinaryReader rd(c.args);
        const uint64_t id = rd.flexLong();
        Bytes o;
        const Value yes = perProfile([](BinaryWriter &w, const Bytes &pid) { w.sooid(pid).boolean(true); });
        const std::vector<LocalizedPick> names = {{"en", "John Coltrane", false}, {"ja", "ジョン・コルトレーン", true}};
        o += b->obj(5300, "PerformerLite", {{"PerformerId", Value(id)}, {"Name", "John Coltrane"}, {"Source", 1}, {"IsClassicalComposer", true},
                                            {"Classicalness", 0.9}, {"LocalizedName", localizedLookup(*b, "artistName", names)}, {"IsFavorite", yes},
                                            {"IsListenLater", yes}, {"IsDiscoveryStripHidden", yes}});
        return Br::answer(std::move(o), 5300);
    });
    core.on("Library::GetPerformer(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5302, "coltrane-photo");
        o += b->image(5303, "coltrane-avatar");
        o += b->strings(5304, {"Jazz", "Hard Bop"});
        o += b->strings(5305, {"https://example.invalid/coltrane", "not a link"});
        o += b->obj(5306, "PerformerLite", {{"PerformerId", Value(uint64_t(14))}, {"Name", "Trane"}});
        o += b->refs(5307, "PerformerLite", {5306});
        o += b->obj(5301, "Performer", {{"PerformerId", Value(uint64_t(11))}, {"Name", "John Coltrane"}, {"Type", 1}, {"Photo", ObjRef{5302}}, {"Avatar", ObjRef{5303}},
                                        {"AvatarCount", 1}, {"PhotoCount", 1}, {"Country", "United States"}, {"BirthPlace", "Hamlet, North Carolina"},
                                        {"BirthDate", dateBlob(1926, 9, 23)}, {"DeathDate", dateBlob(1967, 7, 17)}, {"DeathPlace", "Huntington, New York"},
                                        {"ExternalPerformerId", Value(sooid16(0x80))}, {"Genres", ObjRef{5304}}, {"RelatedUrls", ObjRef{5305}},
                                        {"AlsoPerformedAs", ObjRef{5307}},
                                        {"LocalizedName", localizedLookup(*b, "artistName", {{"en", "John Coltrane", false}, {"ja", "ジョン・コルトレーン", true}})}});
        return Br::answer(std::move(o), 5301);
    });
    core.on("Library::BrowsePerformerAlbums(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->image(5312, "disc1");
        o += b->obj(5311, "AlbumLite", {{"AlbumId", Value(uint64_t(7301))}, {"Title", "Giant Steps"}, {"PerformedBy", "[[11|John Coltrane]]"}, {"Image", ObjRef{5312}}});
        o += b->obj(5313, "AlbumLite", {{"AlbumId", Value(uint64_t(7302))}, {"Title", "A Love Supreme"}, {"PerformedBy", "[[11|John Coltrane]]"}});
        o += b->obj(5314, "AlbumBrowserItem", {{"Album", ObjRef{5311}}});
        o += b->obj(5315, "AlbumBrowserItem", {{"Album", ObjRef{5313}}});
        o += b->refs(5316, "AlbumBrowserItem", {5314, 5315});
        o += b->obj(5317, "PerformerAlbumsGroup", {{"Type", "MainAlbums"}, {"Items", ObjRef{5316}}});
        o += b->refs(5318, "PerformerAlbumsGroup", {5317});
        o += b->obj(5310, "PerformerAlbumsBrowser", {{"Groups", ObjRef{5318}}});
        return Br::answer(std::move(o), 5310);
    });
    core.on("PerformerAlbumsGroup::Load(", [](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.after = FakeCore::flush();
        return r;
    });
    core.on("Library::GetOneBoxPerformerTopTracksV2(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5322, "TrackLite", {{"Title", "Naima"}, {"TrackId", Value(uint64_t(9501))}, {"LengthSeconds", 262}, {"PerformedBy", "John Coltrane"}});
        o += b->refs(5320, "TrackLite", {5322});
        o += b->refs(5321, "TrackLite", {5322});
        return Br::answerInline(std::move(o), b->inl("PerformerTopTracks", {{"Popular", ObjRef{5320}}, {"InLibrary", ObjRef{5321}}}));
    });
    core.on("Library::GetOneBoxPerformerNewReleases(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5331, "AlbumLite", {{"AlbumId", Value(uint64_t(7311))}, {"Title", "Newly Found Session"}, {"PerformedBy", "[[11|John Coltrane]]"}, {"Source", 0x80}, {"Type", 0}});
        o += b->inlineList(5330, "AlbumWithExtras",
                           {b->inl("AlbumWithExtras", {{"Album", ObjRef{5331}}, {"Review", Value(b->inl("AlbumReview", {{"Text", "A made-up review."}, {"Author", "Test"}}))}})});
        return Br::answer(std::move(o), 5330);
    });
    core.on("Library::GetOneBoxPerformerRecommendedAlbums(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->refs(5340, "AlbumLite", {5313});
        o += b->refs(5341, "AlbumLite", {5311});
        o += b->refs(5342, "AlbumLite", {5331});
        return Br::answerInline(std::move(o), b->inl("PerformerRecommendedAlbums",
                                                     {{"RecommendedAlbums", ObjRef{5340}}, {"LatestAlbums", ObjRef{5341}}, {"AppearsOnAlbums", ObjRef{5342}}}));
    });
    core.on("Library::GetOneBoxSimilarPerformers(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5351, "PerformerLite", {{"PerformerId", Value(uint64_t(12))}, {"Name", "Miles Davis"}});
        o += b->strings(5352, {"Wayne Shorter", "McCoy Tyner", "Eric Dolphy"});
        o += b->inlineList(5350, "PerformerWithExtras", {b->inl("PerformerWithExtras", {{"Performer", ObjRef{5351}}, {"Touchstones", ObjRef{5352}}})});
        return Br::answer(std::move(o), 5350);
    });
    // The works browser (COMPOSITIONS tab, and "in my library" for composers) and the composer overview.
    core.on("Library::BrowsePerformerWorks(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5381, "PerformerLite", {{"PerformerId", Value(uint64_t(11))}, {"Name", "John Coltrane"}});
        o += b->refs(5382, "PerformerLite", {5381});
        o += b->image(5383, "work1");
        o += b->refs(5384, "Image", {5383});
        o += b->obj(5385, "WorkLite", {{"Title", "Suite for Quiet Rooms"}, {"WorkId", Value(uint64_t(9201))}, {"Composers", ObjRef{5382}}, {"Images", ObjRef{5384}},
                                       {"Form", "Suite"}, {"Period", "Modern"}, {"CompositionStartDate", dateBlob(1951, 0, 0)},
                                       {"CompositionEndDate", dateBlob(1953, 5, 0)},
                                       {"Description", Value(b->inl("WorkDescription", {{"Text", "A made-up blurb that is cut mid wo"}}))}});
        o += b->obj(5386, "WorkLite", {{"Title", "Etude in Grey"}, {"WorkId", Value(uint64_t(9202))}, {"Composers", ObjRef{5382}}, {"Form", "Etude"},
                                       {"CompositionStartDate", dateBlob(1960, 1, 2)}});
        o += b->obj(5387, "WorkBrowserItem", {{"Work", ObjRef{5385}}});
        o += b->obj(5388, "WorkBrowserItem", {{"Work", ObjRef{5386}}});
        o += b->refs(5389, "WorkBrowserItem", {5387, 5388});
        o += b->inlineList(5390, "CatalogSystemCount", {b->inl("CatalogSystemCount", {{"Value", "Opus"}, {"Count", 2}}), b->inl("CatalogSystemCount", {{"Value", "BWV"}, {"Count", 0}}),
                                                       b->inl("CatalogSystemCount", {{"Count", 1}})});
        o += b->obj(5391, "WorkBrowserFilterInfo", {{"CatalogNumberingSystems", ObjRef{5390}}});
        o += b->obj(5380, "PerformerWorksBrowser", {{"Items", ObjRef{5389}}, {"FilterInfo", ObjRef{5391}}});
        return Br::answer(std::move(o), 5380);
    });
    core.on("PerformerWorksBrowser::Load(", [](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.after = FakeCore::flush();
        return r;
    });
    core.on("Library::GetOneBoxComposerWorksByForm(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5395, "WorkLite", {{"Title", "Etude in Grey"}, {"WorkId", Value(uint64_t(9202))}, {"Form", "Etude"}});
        o += b->obj(5396, "WorkLite", {{"Title", ""}, {"WorkId", Value(uint64_t(9203))}});
        o += b->refs(5397, "WorkLite", {5395});
        o += b->refs(5398, "WorkLite", {});
        o += b->inlineList(5394, "OneBox_WorksByForm", {b->inl("OneBox_WorksByForm", {{"Form", "Etude"}, {"Works", ObjRef{5397}}}),
                                                         b->inl("OneBox_WorksByForm", {{"Form", "Empty form"}, {"Works", ObjRef{5398}}})});
        return Br::answer(std::move(o), 5394);
    });
    core.on("Library::GetOneBoxSimilarComposers(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5371, "PerformerLite", {{"PerformerId", Value(uint64_t(17))}, {"Name", "Ines Varga"}});
        o += b->strings(5372, {});
        o += b->inlineList(5370, "PerformerWithExtras", {b->inl("PerformerWithExtras", {{"Performer", ObjRef{5371}}, {"Touchstones", ObjRef{5372}}})});
        return Br::answer(std::move(o), 5370);
    });
    core.on("Library::GetOneBoxComposerTopConductors(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5375, "PerformerLite", {{"PerformerId", Value(uint64_t(18))}, {"Name", "Orla Penn"}});
        o += b->refs(5374, "PerformerLite", {5375});
        return Br::answer(std::move(o), 5374);
    });
    core.on("Library::GetOneBoxComposerTopPerformers(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5378, "PerformerLite", {{"PerformerId", Value(uint64_t(19))}, {"Name", "Dana Whitcomb"}});
        o += b->inlineList(5377, "PerformerWithExtras", {b->inl("PerformerWithExtras", {{"Performer", ObjRef{5378}}})});
        return Br::answer(std::move(o), 5377);
    });
    core.on("Library::GetOneBoxPerformerNotableBandMembers(", [b](const FakeCore::Call &) {
        Bytes o;
        o += b->obj(5361, "PerformerLite", {{"PerformerId", Value(uint64_t(13))}, {"Name", "McCoy Tyner"}});
        o += b->refs(5360, "PerformerLite", {5361});
        return Br::answer(std::move(o), 5360);
    });
}

// ---- the objects ------------------------------------------------------------------------------

void addCoreObjects(FakeCore &core, std::vector<uint64_t> &rootRefs)
{
    using loom::intern2::ObjRef;
    Scene s(core, rootRefs);

    // ---- types ----
    // (type names are short; Scene prefixes the Sooloos.Broker.Api namespace)
    // Inline value objects.
    const InlineType versionInfo = s.inlineType("VersionInfo", {{"DisplayValue", PT::String}});
    const InlineType swimSeedAlbum = s.inlineType("SwimSeedAlbum", {{"Title", PT::String}});
    const InlineType swimDescription = s.inlineType("SwimDescription", {{"Performers", PT::LengthPrefixed},
                                                                         {"Genres", PT::LengthPrefixed},
                                                                         {"Albums", PT::LengthPrefixed},
                                                                         {"LimitToSeed", PT::Bool}});

    // Broker: the service the Settings pages hang off.
    s.type("Broker", {{"Updates", PT::Object},
                      {"Locations", PT::Object},
                      {"Settings", PT::Object},
                      {"Transport", PT::Object},
                      {"Mobile", PT::Object},
                      {"Accounts", PT::Object},
                      {"Dropbox", PT::Object},
                      {"Backups", PT::Object},
                      {"HardwareVendor", PT::String},
                      {"HardwareModel", PT::String},
                      {"Platform", PT::String},
                      {"RoonOSDisplayVersion", PT::String},
                      {"FirmwareDisplayVersion", PT::String},
                      {"Name", PT::String}});
    s.type("Updates", {{"IsSupported", PT::Bool},
                       {"IsDisabled", PT::Bool},
                       {"CurrentVersion", PT::Object},
                       {"AvailableVersion", PT::Object},
                       {"Status", PT::Enum},
                       {"Progress", PT::Double},
                       {"WasJustUpdated", PT::Bool},
                       {"HasChangeLog", PT::Bool}});
    s.type("Locations", {{"Locations", PT::Object}, {"DefaultIgnorePatterns", PT::LengthPrefixed}, {"StorageIssues", PT::LengthPrefixed}});
    s.type("Location", {{"Category", PT::Int},
                        {"Config", PT::Object},
                        {"LocationId", PT::Sooid},
                        {"DisplayName", PT::String},
                        {"Name", PT::String},
                        {"Type", PT::Int},
                        {"IsOnline", PT::Bool},
                        {"IsEnabled", PT::Bool},
                        {"OfflineReason", PT::String},
                        {"IsScanning", PT::Bool},
                        {"ScannedFileCount", PT::Int},
                        {"MusicFileCount", PT::Int},
                        {"LastScanTime", PT::DateTime},
                        {"SupportsRealTimeWatching", PT::Bool},
                        {"SupportsRemove", PT::Bool},
                        {"SupportsEnableDisable", PT::Bool},
                        {"SupportsForceScan", PT::Bool},
                        {"SupportsLocationEdit", PT::Bool},
                        {"SupportsOptionsEdit", PT::Bool}});
    s.type("StorageConfig", {{"Location", PT::Object},
                             {"IgnorePatterns", PT::LengthPrefixed},
                             {"IgnoreItunes", PT::Bool},
                             {"IgnorePlaylists", PT::Bool},
                             {"RescanDelay", PT::Int},
                             {"RespectBgWorkSchedule", PT::Bool}});
    s.type("FileSystemEntry", {{"Name", PT::String},
                               {"DisplayPath", PT::String},
                               {"IsDirectory", PT::Bool},
                               {"IsHidden", PT::Bool},
                               {"IsRoot", PT::Bool},
                               {"IsRestrictedAccess", PT::Bool},
                               {"IsReadOnly", PT::Bool}});
    s.type("Settings", {{"ContinueListeningSupported", PT::Bool},   // both never set in the scenario
                        {"ContinueListeningEnabled", PT::Bool},
                        {"MachineNameBase", PT::String},
                        {"MachineNameDefault", PT::String},
                        {"DeviceClass", PT::Enum},
                        {"DeviceType", PT::Int},
                        {"EnableSqueezeboxSupported", PT::Bool},
                        {"EnableSqueezebox", PT::Bool},
                        {"EnableSqueezeboxDefault", PT::Bool},
                        {"NetworkHasSqueezeboxActivity", PT::Bool},
                        {"EnableServerSupported", PT::Bool},
                        {"EnableServer", PT::Bool},
                        {"EnableServerDefault", PT::Bool},
                        {"UpdatesSupported", PT::Bool},
                        {"UpdateMode", PT::Enum},
                        {"UpdateModeDefault", PT::Enum},
                        {"AnalysisSupported", PT::Bool},
                        {"AnalysisSpeed", PT::Enum},
                        {"AnalysisSpeedDefault", PT::Enum},
                        {"OnDemandAnalysisSpeedSupported", PT::Bool},
                        {"OnDemandAnalysisSpeed", PT::Enum},
                        {"OnDemandAnalysisSpeedDefault", PT::Enum},
                        {"ParallelAnalysisSupported", PT::Bool},
                        {"ParallelAnalysis", PT::Int},
                        {"ParallelAnalysisDefault", PT::Int},
                        {"ParallelAnalysisMaxValue", PT::Int},
                        {"BackgroundWorkScheduledStartSecondsAfterMidnight", PT::Int},
                        {"BackgroundWorkScheduledEndSecondsAfterMidnight", PT::Int},
                        {"BackgroundWorkSchedulingDisabled", PT::Bool}});
    s.type("Mobile", {{"IsSupported", PT::Bool},
                      {"TailscaleStatus", PT::Enum},
                      {"RemoteAccessStatus", PT::Enum},
                      {"PortSelectMode", PT::Enum},
                      {"CurrentPort", PT::NullableInt},
                      {"LocalIPAddress", PT::String},
                      {"PhysicalAddress", PT::String},
                      {"ExternalIPAddress", PT::String},
                      {"ExternalIPv6Address", PT::String},
                      {"RouterExternalIPAddress", PT::String},
                      {"ReasonForNotReady", PT::String},
                      {"RouterSupportsUPnP", PT::Bool},
                      {"RouterSupportsNatPmp", PT::Bool},
                      {"RouterSupportsPCP", PT::Bool}});
    s.type("Accounts", {{"AccountStatus", PT::Enum}, {"MachineStatus", PT::Enum}, {"Account", PT::Object}, {"BumpMachines", PT::Object}, {"IsSSOSupported", PT::Bool}});
    s.type("Account", {{"Email", PT::String}, {"FirstName", PT::String}, {"LastName", PT::String}, {"Country2ISO", PT::String}});
    s.type("Backups", {{"AutomaticBackups", PT::Object}, {"ImmediateBackup", PT::Object}, {"RestoreProgress", PT::Object}});
    s.type("AutomaticBackupDestination", {{"SecondsAfterMidnightLocal", PT::Int},
                                          {"SecondsAfterMidnightUtc", PT::Int},
                                          {"SecondsBetweenBackups", PT::Int},
                                          {"NumberOfBackupsKept", PT::Int},
                                          {"Location", PT::Object},
                                          {"Status", PT::Object}});
    s.type("ImmediateBackupDestination", {{"Status", PT::Object}});
    s.type("BackupStatus", {{"ProgressState", PT::String},
                            {"ProgressPercent", PT::NullableInt},
                            {"LastSuccessfulBackupTimeUtc", PT::NullableDateTime},
                            {"LastSuccessfulAutoBackupTimeUtc", PT::NullableDateTime},
                            {"LastFailedBackupTimeUtc", PT::NullableDateTime},
                            {"LastFailedBackupError", PT::String},
                            {"RetentionStalled", PT::Bool}});
    s.type("RestoreStatus", {{"ProgressState", PT::String}, {"ResultStatus", PT::String}, {"ProgressPercent", PT::NullableInt}});

    // Extensions.
    s.type("RoonApi", {{"Extensions", PT::Object}, {"Authorizations", PT::Object}});
    s.type("RoonApiExtension", {{"ExtensionId", PT::String},
                                {"DisplayName", PT::String},
                                {"DisplayVersion", PT::String},
                                {"Publisher", PT::String},
                                {"StatusMessage", PT::String},
                                {"StatusIsError", PT::Bool},
                                {"IsEnabled", PT::Bool},
                                {"IsIncompatible", PT::Bool},
                                {"NeedsPairing", PT::Bool},
                                {"NeedsAuthorization", PT::Bool},
                                {"IPAddress", PT::String}});
    s.type("RoonApiAuthorization", {{"ExtensionId", PT::String},
                                    {"DisplayName", PT::String},
                                    {"DisplayVersion", PT::String},
                                    {"Publisher", PT::String},
                                    {"LastIPAddress", PT::String},
                                    {"Extension", PT::Object}});

    // Streaming services.
    s.type("Dropbox", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});   // NotSupported unless a test says otherwise
    s.type("Tidal", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("Qobuz", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("KKBox", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("Nugs", {{"LoginStatus", PT::Enum}, {"Username", PT::String}, {"IsStreamingCapable", PT::Bool}, {"HasValidSubscription", PT::Bool}});

    // Displays and audio devices.
    s.type("ZoneDisplay", {{"Name", PT::String},
                           {"ActiveZone", PT::Object},
                           {"Type", PT::String},   // "string Sooloos.Broker.Api.ZoneDisplay::Type" (TypeDirectory.cs)
                           {"SupportsIsEnabled", PT::Bool},
                           {"IsEnabled", PT::Bool},
                           {"SupportsEnableLyrics", PT::Bool},
                           {"EnableLyrics", PT::Bool},
                           {"AutomaticZones", PT::Object}});
    s.type("RaatServer", {{"MachineName", PT::String},
                          {"IPAddress", PT::String},
                          {"OSVersion", PT::String},
                          {"RaatVersion", PT::String},
                          {"Devices", PT::Object}});
    const SceneMembers deviceMembers = {{"Name", PT::String},   {"IsEnabled", PT::Bool}, {"Status", PT::String}, {"Type", PT::String},
                                        {"Model", PT::String},  {"IPAddress", PT::String}, {"Endpoint", PT::Object}};
    static const char *const kDeviceTypes[] = {"RaatServerAudioDevice", "RaatAudioDevice",  "SqueezeboxAudioDevice", "AirPlayAudioDevice",
                                               "CastAudioDevice",        "SonosAudioDevice", "KefAudioDevice",        "HQPlayerAudioDevice"};
    for (const char *name : kDeviceTypes)
        s.type(name, deviceMembers);

    // Signal path.
    s.type("SignalPath", {{"Quality", PT::Enum},
                          {"IsClipping", PT::Bool},
                          {"ProcessingSpeed", PT::Double},
                          {"DropoutCount", PT::Int},
                          {"DropoutSeconds", PT::Double},
                          {"Elements", PT::Object}});
    s.type("SignalPathElement", {{"UniqueId", PT::Int},
                                 {"Quality", PT::Enum},
                                 {"Source", PT::Object},
                                 {"UpgradeBitDepth", PT::Object},
                                 {"VolumeNormalization", PT::Object},
                                 {"CrossFade", PT::Object},
                                 {"SampleRateConversion", PT::Object},
                                 {"ParametricEQ", PT::Object},
                                 {"Convolution", PT::Object},
                                 {"DigitalVolume", PT::Object},
                                 {"Dither", PT::Object},
                                 {"Output", PT::Object},
                                 {"Raat", PT::Object}});
    s.type("SignalPathStage", {{"ContentSource", PT::Int},
                               {"Format", PT::String},
                               {"SampleRate", PT::Long},
                               {"BitsPerSample", PT::Int},
                               {"Channels", PT::Int},
                               {"BitRate", PT::Int},
                               {"IsDts", PT::Bool},
                               {"MQASampleRate", PT::Long},
                               {"FromBitsPerSample", PT::Int},
                               {"ToBitsPerSample", PT::Int},
                               {"FromSampleRate", PT::Long},
                               {"ToSampleRate", PT::Long},
                               {"GainDb", PT::Double},
                               {"SubType", PT::String},
                               {"Milliseconds", PT::Int},
                               {"SignificantBits", PT::Int},
                               {"PathCount", PT::Int},
                               {"TapCount", PT::Int},
                               {"FilterCount", PT::Int},
                               {"PresetName", PT::String},
                               {"Model", PT::String},
                               {"OutputType", PT::Enum},
                               {"Device", PT::Object},
                               {"Method", PT::String}});

    // Roon Radio and the queue.
    s.type("Swim", {{"IsEnabled", PT::Bool},
                    {"LibraryOnly", PT::Bool},
                    {"SwimStatus", PT::String},
                    {"IsRecomputing", PT::Bool},
                    {"SupportsLibraryOnly", PT::Bool},
                    {"SupportsExplicitFilter", PT::Bool},
                    {"ExplicitFilter", PT::Bool},
                    {"SupportsFeedback", PT::Bool},
                    {"DebugId", PT::String},
                    {"Description", PT::Object}});
    s.type("Queue", {{"CurrentItemIndex", PT::NullableInt},
                     {"Count", PT::Int},
                     {"TrackCountRemaining", PT::Int},
                     {"LengthSecondsRemaining", PT::Double},
                     {"LengthSeconds", PT::Double}});
    s.type("TransportItem", {{"Tracks", PT::Object}, {"IsFromSwim", PT::Bool}, {"IsThumbsUp", PT::Bool}});
    s.type("TransportTrack", {{"Track", PT::Object}, {"ProfileId", PT::Sooid}, {"LastPlayed", PT::NullableDateTime},
                              {"SecondsPlayed", PT::Int}, {"IsCurrent", PT::Bool}});
    s.type("TrackLite", {{"Title", PT::String}, {"LengthSeconds", PT::Int}, {"Album", PT::Object}, {"PerformedBy", PT::String}, {"Image", PT::Object},
                         {"TrackId", PT::Long}, {"Source", PT::Int}, {"TrackNumber", PT::Int}, {"Performance", PT::Object}});
    s.type("QueueAlbum", {{"Title", PT::String}, {"PerformedBy", PT::String}, {"Image", PT::Object}});

    // ---- Settings > About / Setup / ARC / Library maintenance (the Broker and what it holds) ----
    s.obj(kBroker, "Broker",
          {{"Updates", ObjRef{kUpdates}},
           {"Locations", ObjRef{kLocations}},
           {"Settings", ObjRef{kSettings}},
           {"Transport", ObjRef{11}},   // the Transport service itself: its songcast fields are in extraFields("Transport")
           {"Mobile", ObjRef{kMobile}},
           {"Accounts", ObjRef{kAccounts}},
           {"Dropbox", ObjRef{kDropbox}},
           {"Backups", ObjRef{kBackups}},
           {"HardwareVendor", "Example Hardware"},
           {"HardwareModel", "Test Server 1"},
           {"Platform", "Linux"},
           {"RoonOSDisplayVersion", "2.0 (build 1500)"},
           {"FirmwareDisplayVersion", "1.2.3"},
           {"Name", "Fake Core"}},
          true);
    s.obj(kUpdates, "Updates",
          {{"IsSupported", true},
           {"IsDisabled", false},
           {"CurrentVersion", Value(inlineValue(versionInfo, {{"DisplayValue", "2.75 (build 1726) earlyaccess"}}))},
           {"AvailableVersion", Value(inlineValue(versionInfo, {{"DisplayValue", "2.76 (build 1790) earlyaccess"}}))},
           {"Status", 4},
           {"Progress", 0.35},
           {"WasJustUpdated", true},
           {"HasChangeLog", true}});
    s.obj(kSettings, "Settings",
          {{"MachineNameBase", "Test Core"},
           {"MachineNameDefault", "test-core"},
           {"DeviceClass", 2},
           {"DeviceType", 3},
           {"EnableSqueezeboxSupported", true},
           {"EnableSqueezebox", true},
           {"EnableSqueezeboxDefault", false},
           {"NetworkHasSqueezeboxActivity", true},
           {"EnableServerSupported", true},
           {"EnableServer", true},
           {"EnableServerDefault", true},
           {"UpdatesSupported", true},
           {"UpdateMode", 1},
           {"UpdateModeDefault", 0},
           {"AnalysisSupported", true},
           {"AnalysisSpeed", 2},
           {"AnalysisSpeedDefault", 1},
           {"OnDemandAnalysisSpeedSupported", true},
           {"OnDemandAnalysisSpeed", 1},
           {"OnDemandAnalysisSpeedDefault", 2},
           {"ParallelAnalysisSupported", true},
           {"ParallelAnalysis", 2},
           {"ParallelAnalysisDefault", 1},
           {"ParallelAnalysisMaxValue", 4},
           {"BackgroundWorkScheduledStartSecondsAfterMidnight", 3600},
           {"BackgroundWorkScheduledEndSecondsAfterMidnight", 21600},
           {"BackgroundWorkSchedulingDisabled", false}});
    s.obj(kMobile, "Mobile",
          {{"IsSupported", true},
           {"TailscaleStatus", 3},
           {"RemoteAccessStatus", 4},
           {"PortSelectMode", 1},
           {"CurrentPort", 55000},
           {"LocalIPAddress", "192.0.2.10"},
           {"PhysicalAddress", "02:00:00:00:00:01"},
           {"ExternalIPAddress", "203.0.113.7"},
           {"ExternalIPv6Address", "2001:db8::7"},
           {"RouterExternalIPAddress", "203.0.113.1"},
           {"ReasonForNotReady", "The test router does not forward the port."},
           {"RouterSupportsUPnP", true},
           {"RouterSupportsNatPmp", false},
           {"RouterSupportsPCP", true}});
    s.obj(kAccounts, "Accounts", {{"AccountStatus", 1}, {"MachineStatus", 0}, {"Account", ObjRef{kAccount}}});
    s.obj(kAccount, "Account", {{"Email", "user@example.com"}, {"FirstName", "Test"}, {"LastName", "User"}, {"Country2ISO", "US"}});

    // ---- Settings > Storage ----
    s.stringList(kSubnets, {"192.0.2.0/24", "198.51.100.0/24"}, true);
    s.obj(kLocations, "Locations",
          {{"Locations", ObjRef{kLocationList}},
           {"DefaultIgnorePatterns", Value(lpStrings({"*.tmp", ".DS_Store", "Thumbs.db"}))}},
          true);
    s.list(kLocationList, "Location", {2012, 2015, 2018});
    // 2012: a folder on the Core, scanned.
    s.obj(2012, "Location",
          {{"Category", 100},
           {"Config", ObjRef{2013}},
           {"LocationId", Value(fromHex("01c0c1c2c3c4c5c6c7c8c9d0d1d2d3d4d5"))},
           {"DisplayName", "Test Music"},
           {"Name", "music"},
           {"Type", 104},
           {"IsOnline", true},
           {"IsEnabled", true},
           {"OfflineReason", ""},
           {"IsScanning", false},
           {"ScannedFileCount", 1200},
           {"MusicFileCount", 1100},
           {"LastScanTime", Value(dotnetUtc(1795921200))},
           {"SupportsRealTimeWatching", true},
           {"SupportsRemove", true},
           {"SupportsEnableDisable", true},
           {"SupportsForceScan", true},
           {"SupportsLocationEdit", true},
           {"SupportsOptionsEdit", true}});
    s.obj(2013, "StorageConfig",
          {{"Location", ObjRef{2014}},
           {"IgnorePatterns", Value(lpStrings({"*.tmp", "cache/*"}))},
           {"IgnoreItunes", true},
           {"IgnorePlaylists", false},
           {"RescanDelay", 30},
           {"RespectBgWorkSchedule", true}});
    s.obj(2014, "FileSystemEntry",
          {{"Name", "music"}, {"DisplayPath", "/srv/test/music"}, {"IsDirectory", true}, {"IsHidden", false}, {"IsRoot", false},
           {"IsRestrictedAccess", false}, {"IsReadOnly", false}});
    // 2015: a network share that is offline, scanning stopped.
    s.obj(2015, "Location",
          {{"Category", 100},
           {"Config", ObjRef{2016}},
           {"LocationId", Value(fromHex("01e0e1e2e3e4e5e6e7e8e9f0f1f2f3f4f5"))},
           {"DisplayName", ""},
           {"Name", "Test Share"},
           {"Type", 106},
           {"IsOnline", false},
           {"IsEnabled", false},
           {"OfflineReason", "Host not found."},
           {"IsScanning", true},
           {"ScannedFileCount", 40},
           {"MusicFileCount", 38},
           {"LastScanTime", Value(dotnetUtc(1795143600))},
           {"SupportsRealTimeWatching", false},
           {"SupportsRemove", true},
           {"SupportsEnableDisable", true},
           {"SupportsForceScan", false},
           {"SupportsLocationEdit", false},
           {"SupportsOptionsEdit", true}});
    s.obj(2016, "StorageConfig",
          {{"Location", ObjRef{2017}},
           {"IgnorePatterns", Value(lpStrings({}))},
           {"IgnoreItunes", false},
           {"IgnorePlaylists", true},
           {"RescanDelay", 0},
           {"RespectBgWorkSchedule", false}});
    s.obj(2017, "FileSystemEntry",
          {{"Name", "share"}, {"DisplayPath", "//test-nas/share"}, {"IsDirectory", true}, {"IsHidden", false}, {"IsRoot", true},
           {"IsRestrictedAccess", true}, {"IsReadOnly", true}});
    // 2018: a service (category 101): not a watched folder, so Settings > Storage skips it.
    s.obj(2018, "Location",
          {{"Category", 101},
           {"LocationId", Value(fromHex("01f0f1f2f3f4f5f6f7f8f9a0a1a2a3a4a5"))},
           {"DisplayName", "Test Service"},
           {"Name", "service"},
           {"Type", 105},
           {"IsOnline", true},
           {"IsEnabled", true}});

    // ---- Settings > Backups ----
    s.obj(kBackups, "Backups", {{"AutomaticBackups", ObjRef{kBackupList}}, {"ImmediateBackup", ObjRef{2045}}, {"RestoreProgress", ObjRef{2047}}}, true);
    s.list(kBackupList, "AutomaticBackupDestination", {2042});
    s.obj(2042, "AutomaticBackupDestination",
          {{"SecondsAfterMidnightLocal", 10800},
           {"SecondsAfterMidnightUtc", 7200},
           {"SecondsBetweenBackups", 86400},
           {"NumberOfBackupsKept", 7},
           {"Location", ObjRef{2044}},
           {"Status", ObjRef{2043}}});
    s.obj(2043, "BackupStatus",
          {{"ProgressState", "Idle"},
           {"LastSuccessfulBackupTimeUtc", Value(dotnetUtc(1795581000))},
           {"LastSuccessfulAutoBackupTimeUtc", Value(dotnetUtc(1795921200))},
           {"LastFailedBackupTimeUtc", Value(dotnetUtc(1795143600))},
           {"LastFailedBackupError", "The destination was not writable."},
           {"RetentionStalled", false}});
    s.obj(2044, "FileSystemEntry",
          {{"Name", "backups"}, {"DisplayPath", "/srv/test/backups"}, {"IsDirectory", true}, {"IsHidden", false}, {"IsRoot", false},
           {"IsRestrictedAccess", false}, {"IsReadOnly", false}});
    s.obj(2045, "ImmediateBackupDestination", {{"Status", ObjRef{2046}}});
    s.obj(2046, "BackupStatus",
          {{"ProgressState", "Running"}, {"ProgressPercent", 42}, {"LastSuccessfulBackupTimeUtc", Value(dotnetUtc(1796040000))},
           {"RetentionStalled", true}});
    s.obj(2047, "RestoreStatus", {{"ProgressState", "Idle"}, {"ResultStatus", "None"}, {"ProgressPercent", 100}});

    // ---- Settings > Extensions ----
    s.obj(kRoonApi, "RoonApi", {{"Extensions", ObjRef{kExtensionList}}, {"Authorizations", ObjRef{kAuthorizationList}}}, true);
    const std::vector<ExtSpec> extensions = {
        {2062, "com.example.sample", "Example Extension", "1.2.3", "Example Publisher", "Connected", false, true, false, "192.0.2.20"},
        {2063, "com.example.pending", "Pending Extension", "0.9.0", "Example Publisher", "Waiting for authorization", false, false, false, "192.0.2.21"},
        {2064, "com.example.broken", "Broken Extension", "2.0.0", "Example Publisher", "Failed to start", true, true, true, "192.0.2.22"},
        // The two the daemon approves by itself: Authorize (then Pair) and Pair alone. Both calls are answered below.
        {2065, "codes.noa.loom.example", "Example Loom Extension", "1.0.0", "Example Publisher", "Waiting for authorization", false, false, false, "192.0.2.23"},
        {2066, "codes.noa.duxroon.example", "Example Duxroon Extension", "1.0.1", "Example Publisher", "Waiting for pairing", false, true, false, "192.0.2.24"},
    };
    s.list(kExtensionList, "RoonApiExtension", {2062, 2063, 2064, 2065, 2066});
    for (const ExtSpec &e : extensions) {
        const bool auth = e.id == "codes.noa.loom.example" || e.id == "com.example.pending";
        const bool pair = e.id == "com.example.sample" || e.id == "codes.noa.loom.example" || e.id == "codes.noa.duxroon.example";
        s.obj(e.oid, "RoonApiExtension", extensionFields(e, auth, pair));
    }
    s.list(kAuthorizationList, "RoonApiAuthorization", {2071, 2072});
    s.obj(2071, "RoonApiAuthorization",
          {{"ExtensionId", "com.example.sample"}, {"DisplayName", "Example Extension"}, {"DisplayVersion", "1.2.3"},
           {"Publisher", "Example Publisher"}, {"LastIPAddress", "192.0.2.20"}, {"Extension", ObjRef{2062}}});
    s.obj(2072, "RoonApiAuthorization",
          {{"ExtensionId", "com.example.offline"}, {"DisplayName", ""}, {"DisplayVersion", "0.1.0"},
           {"Publisher", "Example Publisher"}, {"LastIPAddress", "192.0.2.30"}});

    auto extState = std::make_shared<std::map<uint64_t, ExtSpec>>();
    for (const ExtSpec &e : extensions)
        extState->emplace(e.oid, e);
    // Authorize -> the Core now waits for the pairing; Pair -> done. Both answer with the object's update first.
    core.on("RoonApiExtension::Authorize(", [&core, extState](const FakeCore::Call &c) {
        FakeCore::Reply r;
        const auto it = extState->find(c.oid);
        if (it == extState->end()) {
            r.status = "NotFound";
            return r;
        }
        r.before = core.updateObject(c.oid, kApi + "RoonApiExtension", extensionFields(it->second, false, true)) + FakeCore::flush();
        return r;
    });
    core.on("RoonApiExtension::Pair(", [&core, extState](const FakeCore::Call &c) {
        FakeCore::Reply r;
        const auto it = extState->find(c.oid);
        if (it == extState->end()) {
            r.status = "NotFound";
            return r;
        }
        ExtSpec paired = it->second;
        paired.status = "Connected";
        r.before = core.updateObject(c.oid, kApi + "RoonApiExtension", extensionFields(paired, false, false)) + FakeCore::flush();
        return r;
    });

    // ---- streaming services (updateServices, Settings > Services) ----
    s.obj(kDropbox, "Dropbox", {{"LoginStatus", 0}}, true);
    s.obj(kTidal, "Tidal", {{"LoginStatus", 4}, {"Username", "tidal-user@example.com"}}, true);
    s.obj(kQobuz, "Qobuz", {{"LoginStatus", 2}, {"Username", ""}}, true);
    s.obj(kKKBox, "KKBox", {{"LoginStatus", 5}, {"Username", "kkbox-user@example.com"}}, true);
    s.obj(kNugs, "Nugs", {{"LoginStatus", 4}, {"Username", "nugs-user@example.com"}, {"IsStreamingCapable", false}, {"HasValidSubscription", false}}, true);

    // ---- profiles ----
    s.obj(kImageProfile1, "Image", {{"Url", "broker:///image/profile1.__ROON_IMAGE_SIZE__.jpg"}}, true);
    if (kSecondProfile) {
        s.obj(kImageProfile2, "Image", {{"Url", "broker:///image/profile2.__ROON_IMAGE_SIZE__.jpg"}});
        s.obj(kProfile2, "Profile",
              {{"ProfileId", Value(kProfile2Id)},
               {"Name", "Second Profile"},
               {"Image", ObjRef{kImageProfile2}},
               {"LastFmLoginStatus", 5},
               {"LastFmUsername", "other_scrobbler"},
               {"ListenBrainzLoginStatus", 4},
               {"ListenBrainzUsername", "other_brainz"}},
              true);
    }

    // ---- displays ----
    s.list(kDisplays, "ZoneDisplay", {2201, 2202, 2203, 2206}, true);
    s.list(kAutoZones, "Zone", {kZoneOid});
    s.list(kNoZones, "Zone", {});
    s.obj(2201, "ZoneDisplay",
          {{"Name", "Test Chromecast"}, {"ActiveZone", ObjRef{kZoneOid}}, {"Type", "cast"}, {"SupportsIsEnabled", true}, {"IsEnabled", true},
           {"SupportsEnableLyrics", true}, {"EnableLyrics", true}, {"AutomaticZones", ObjRef{kAutoZones}}});
    s.obj(2202, "ZoneDisplay",
          {{"Name", "Test Web Display"}, {"Type", "roonapi"}, {"SupportsIsEnabled", true}, {"IsEnabled", false}, {"SupportsEnableLyrics", true},
           {"EnableLyrics", false}, {"AutomaticZones", ObjRef{kNoZones}}});
    s.obj(2203, "ZoneDisplay", {{"Name", "Test Display"}, {"Type", "rock"}, {"SupportsIsEnabled", false}, {"IsEnabled", false}});
    s.obj(2206, "ZoneDisplay", {{"Type", "cast"}});   // nameless: skipped

    // ---- audio devices ----
    s.list(kRaatServers, "RaatServer", {2301, 2302}, true);
    s.obj(2301, "RaatServer",
          {{"MachineName", "test-desktop"}, {"IPAddress", "192.0.2.40"}, {"OSVersion", "Linux 6.0"}, {"RaatVersion", "1.1.60"},
           {"Devices", ObjRef{kRaatDevices}}});
    s.obj(2302, "RaatServer",
          {{"MachineName", "test-bridge"}, {"IPAddress", "192.0.2.41"}, {"OSVersion", "Linux 5.15"}, {"RaatVersion", "1.1.58"},
           {"Devices", ObjRef{2306}}});
    s.list(kRaatDevices, "RaatServerAudioDevice", {2304, 2305, 2307});
    s.obj(2304, "RaatServerAudioDevice",
          {{"Name", "USB DAC"}, {"IsEnabled", true}, {"Status", "Enabled"}, {"Type", "Local_Usb"}, {"Model", "Example DAC"},
           {"IPAddress", "192.0.2.40"}, {"Endpoint", ObjRef{kEndpointOid}}});
    s.obj(2305, "RaatServerAudioDevice",
          {{"Name", "Spare Output"}, {"IsEnabled", false}, {"Status", ""}, {"Type", ""}, {"Model", "Example Output"}, {"IPAddress", "192.0.2.40"}});
    s.obj(2307, "RaatServerAudioDevice",
          {{"Name", "Fresh Output"}, {"IsEnabled", true}, {"Status", ""}, {"Type", ""}, {"Model", ""}, {"IPAddress", "192.0.2.40"}});
    s.list(2306, "RaatServerAudioDevice", {2308});
    s.obj(2308, "RaatServerAudioDevice", {{"Name", ""}, {"IsEnabled", true}});   // nameless: the whole server is skipped
    static const char *const kOtherNames[] = {"Test Roon Ready", "Test Squeezebox", "Test AirPlay", "Test Cast", "Test Sonos", "Test KEF", "Test HQPlayer"};
    for (int i = 0; i < 7; ++i) {
        const uint64_t listOid = kOtherLists + uint64_t(i) * 2, dev = listOid + 1;
        const std::string type = kDeviceTypes[i + 1];
        s.list(listOid, type, {dev}, true);
        SceneFields f = {{"Name", kOtherNames[i]}, {"IsEnabled", i % 2 == 0}, {"Status", i % 3 == 0 ? "Enabled" : ""},
                         {"Type", ""},             {"Model", std::format("Example Model {}", i + 1)},
                         {"IPAddress", std::format("192.0.2.{}", 50 + i)}};
        if (i == 0)
            f.emplace_back("Endpoint", ObjRef{kEndpointOid});
        s.obj(dev, type, f);
    }

    // ---- signal path ----
    s.list(kElementList, "SignalPathElement", {2410, 2411, 2412, 2413, 2414, 2415, 2416, 2417, 2418, 2419, 2420, 2421});
    s.obj(kZoneSignalPath, "SignalPath",
          {{"Quality", 4}, {"IsClipping", false}, {"ProcessingSpeed", 12.5}, {"DropoutCount", 1}, {"DropoutSeconds", 0.25},
           {"Elements", ObjRef{kElementList}}},
          true);
    s.obj(kEndpointSignalPath, "SignalPath",
          {{"Quality", 3}, {"IsClipping", false}, {"ProcessingSpeed", 8.0}, {"DropoutCount", 0}, {"DropoutSeconds", 0.0},
           {"Elements", ObjRef{kElementList}}},
          true);
    struct Stage {
        const char *kind;
        int quality;
        SceneFields detail;
    };
    const std::vector<Stage> stages = {
        {"Source", 3, {{"ContentSource", 0x80}, {"Format", "flac"}, {"SampleRate", 96000}, {"BitsPerSample", 24}, {"Channels", 2}}},
        {"UpgradeBitDepth", 4, {{"FromBitsPerSample", 24}, {"ToBitsPerSample", 64}}},
        {"VolumeNormalization", 4, {{"GainDb", -2.5}}},
        {"CrossFade", 4, {{"Milliseconds", 2000}}},
        {"SampleRateConversion", 4, {{"FromSampleRate", 96000}, {"ToSampleRate", 192000}}},
        {"ParametricEQ", 4, {{"FilterCount", 3}, {"PresetName", "Test Preset"}}},
        {"Convolution", 4, {{"PathCount", 2}, {"TapCount", 4096}}},
        {"DigitalVolume", 4, {{"SubType", "leedh"}, {"GainDb", -6.0}}},
        {"Dither", 4, {{"SignificantBits", 24}}},
        {"Output", 3, {{"Model", "USB DAC"}, {"OutputType", 19}}},
        {"Raat", 3, {{"Device", ObjRef{kDeviceOid}}}},
    };
    for (size_t i = 0; i < stages.size(); ++i) {
        const uint64_t detail = kDetailFirst + i;
        s.obj(detail, "SignalPathStage", stages[i].detail);
        s.obj(kStageFirst + i, "SignalPathElement",
              {{"UniqueId", int(i + 1)}, {"Quality", stages[i].quality}, {stages[i].kind, ObjRef{detail}}});
    }
    // No stage object at all: the daemon shows it as an unknown element.
    s.obj(kStageFirst + stages.size(), "SignalPathElement", {{"UniqueId", int(stages.size() + 1)}, {"Quality", 5}});

    // ---- Roon Radio ----
    const Value seed(inlineValue(swimDescription, {{"Performers", Value(lpStrings({"Example Artist"}))},
                                                   {"Genres", Value(lpStrings({"Jazz"}))},
                                                   {"Albums", Value(lpElements({inlineValue(swimSeedAlbum, {{"Title", "Test Album One"}})}))},
                                                   {"LimitToSeed", false}}));
    s.obj(kSwim, "Swim",
          {{"IsEnabled", true},
           {"LibraryOnly", true},
           {"SwimStatus", "Playing"},
           {"IsRecomputing", false},
           {"SupportsLibraryOnly", true},
           {"SupportsExplicitFilter", true},
           {"ExplicitFilter", true},
           {"SupportsFeedback", true},
           {"DebugId", "swim-test-1"},
           {"Description", seed}},
          true);

    // ---- the queue ----
    struct QueueEntry {
        const char *title;
        int length;
        uint64_t album;   // 0: none, the track carries its own artist and image
        bool played, fromRadio, thumbsUp;
        int profile;      // 0 none, 1 or 2
    };
    const std::vector<QueueEntry> queue = {
        {"Test Track One", 215, 2650, true, false, false, 1},
        {"Test Track Two", 187, 2650, false, false, false, 2},
        {"Test Track Three", 301, 2651, false, false, false, 1},
        {"Test Track Four", 254, 2651, false, true, true, 0},
        {"Test Track Five", 199, 0, false, true, false, 2},
    };
    s.obj(2652, "Image", {{"Url", "broker:///image/queue1.__ROON_IMAGE_SIZE__.jpg"}});
    s.obj(2653, "Image", {{"Url", "broker:///image/queue2.__ROON_IMAGE_SIZE__.jpg"}});
    s.obj(2654, "Image", {{"Url", "broker:///image/queue3.__ROON_IMAGE_SIZE__.jpg"}});
    s.obj(2650, "QueueAlbum", {{"Title", "Test Album One"}, {"PerformedBy", "[[11|Example Artist]]"}, {"Image", ObjRef{2652}}});
    s.obj(2651, "QueueAlbum", {{"Title", "Test Album Two"}, {"PerformedBy", "[[12|Other Artist]] & Friends"}, {"Image", ObjRef{2653}}});
    s.obj(kQueue, "Queue",
          {{"CurrentItemIndex", 2},
           {"Count", int(queue.size())},
           {"TrackCountRemaining", 3},
           {"LengthSecondsRemaining", 754.0},
           {"LengthSeconds", 1156.0}},
          true);
    std::vector<uint64_t> itemOids;
    for (size_t i = 0; i < queue.size(); ++i) {
        const QueueEntry &q = queue[i];
        const uint64_t base = kQueueFirst + i * 5, item = base, tracks = base + 1, track = base + 2, lite = base + 3;
        SceneFields liteFields = {{"Title", q.title}, {"LengthSeconds", q.length}};
        if (q.album)
            liteFields.emplace_back("Album", ObjRef{q.album});
        else {
            liteFields.emplace_back("PerformedBy", "[[13|Solo Artist]]");
            liteFields.emplace_back("Image", ObjRef{2654});
        }
        s.obj(lite, "TrackLite", liteFields);
        SceneFields trackFields = {{"Track", ObjRef{lite}}};
        if (q.profile)
            trackFields.emplace_back("ProfileId", Value(q.profile == 1 ? kProfile1Id : kProfile2Id));
        if (q.played)
            trackFields.emplace_back("LastPlayed", Value(dotnetUtc(1796040000)));
        s.obj(track, "TransportTrack", trackFields);
        s.list(tracks, "TransportTrack", {track});
        s.obj(item, "TransportItem", {{"Tracks", ObjRef{tracks}}, {"IsFromSwim", q.fromRadio}, {"IsThumbsUp", q.thumbsUp}}, true);
        itemOids.push_back(item);
    }
    core.on("Queue::GetItems(", [itemOids](const FakeCore::Call &) {
        BinaryWriter inner;
        inner.flexInt(int64_t(itemOids.size()));
        for (uint64_t o : itemOids)
            inner.flexLong(o);
        FakeCore::Reply r;
        r.payload = BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
        return r;
    });

    // The "track menu" step opens an item menu on oid 1110 (kind "album"): an AlbumLite none of the Library
    // pages pushes, held by the root so the sweep keeps it.
    core.initial(core.pushObject(1110, kApi + "AlbumLite",
                                 {{"AlbumId", Value(uint64_t(7510))}, {"Title", "Harbor Lights"}, {"PerformedBy", "[[31|Marlow Quintet]]"}, {"Source", 1}}));
    rootRefs.push_back(1110);

    addBrowse(core);
}

} // namespace loom::fake
