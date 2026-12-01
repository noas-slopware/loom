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
constexpr uint64_t kTidal = 2100, kQobuz = 2101, kKKBox = 2102, kNugs = 2103, kProfile2 = 2110, kImageProfile2 = 2111, kImageProfile1 = 2112;
constexpr uint64_t kDisplays = 2200, kAutoZones = 2204, kNoZones = 2205;
constexpr uint64_t kRaatServers = 2300, kRaatDevices = 2303, kOtherLists = 2320;
constexpr uint64_t kZoneSignalPath = 2400, kEndpointSignalPath = 2401, kElementList = 2402, kStageFirst = 2410, kDetailFirst = 2450;
constexpr uint64_t kSwim = 2500, kQueue = 2600, kQueueFirst = 2610;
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
        return {{"PreferEditedVersions", PT::NullableBool}, {"MqaPreference", PT::String}, {"IsStreamingContentPreferencesSupportedV2", PT::Bool}};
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
                {"Mode", PT::Enum},   {"AutoSwim", PT::Bool}, {"CanAutoSwimNow", PT::Bool}, {"State", PT::Enum}};
    if (t == "Endpoint")
        return {{"Name", PT::String}, {"IsAvailable", PT::Bool}, {"SignalPath", PT::Object}, {"Zone", PT::Object}};
    if (t == "Profile")
        return {{"Image", PT::Object},
                {"LastFmLoginStatus", PT::Enum},
                {"LastFmUsername", PT::String},
                {"ListenBrainzLoginStatus", PT::Enum},
                {"ListenBrainzUsername", PT::String}};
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
                {"State", 2}};
    if (t == "Endpoint")
        return {{"Name", "DAC"}, {"IsAvailable", true}, {"SignalPath", ObjRef{kEndpointSignalPath}}, {"Zone", ObjRef{kZoneOid}}};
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
    s.type("Locations", {{"Locations", PT::Object}, {"DefaultIgnorePatterns", PT::LengthPrefixed}});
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
    s.type("Settings", {{"MachineNameBase", PT::String},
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
    s.type("Accounts", {{"AccountStatus", PT::Enum}, {"MachineStatus", PT::Enum}, {"Account", PT::Object}});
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
    s.type("Tidal", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("Qobuz", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("KKBox", {{"LoginStatus", PT::Enum}, {"Username", PT::String}});
    s.type("Nugs", {{"LoginStatus", PT::Enum}, {"Username", PT::String}, {"IsStreamingCapable", PT::Bool}, {"HasValidSubscription", PT::Bool}});

    // Displays and audio devices.
    s.type("ZoneDisplay", {{"Name", PT::String},
                           {"ActiveZone", PT::Object},
                           {"Type", PT::Int},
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
    s.type("TransportTrack", {{"Track", PT::Object}, {"ProfileId", PT::Sooid}, {"LastPlayed", PT::NullableDateTime}});
    s.type("TrackLite", {{"Title", PT::String}, {"LengthSeconds", PT::Int}, {"Album", PT::Object}, {"PerformedBy", PT::String}, {"Image", PT::Object}});
    s.type("QueueAlbum", {{"Title", PT::String}, {"PerformedBy", PT::String}, {"Image", PT::Object}});

    // ---- Settings > About / Setup / ARC / Library maintenance (the Broker and what it holds) ----
    s.obj(kBroker, "Broker",
          {{"Updates", ObjRef{kUpdates}},
           {"Locations", ObjRef{kLocations}},
           {"Settings", ObjRef{kSettings}},
           {"Transport", ObjRef{11}},   // the Transport service itself: its songcast fields are in extraFields("Transport")
           {"Mobile", ObjRef{kMobile}},
           {"Accounts", ObjRef{kAccounts}},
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
          {{"Name", "Test Chromecast"}, {"ActiveZone", ObjRef{kZoneOid}}, {"Type", 1}, {"SupportsIsEnabled", true}, {"IsEnabled", true},
           {"SupportsEnableLyrics", true}, {"EnableLyrics", true}, {"AutomaticZones", ObjRef{kAutoZones}}});
    s.obj(2202, "ZoneDisplay",
          {{"Name", "Test Web Display"}, {"Type", 2}, {"SupportsIsEnabled", true}, {"IsEnabled", false}, {"SupportsEnableLyrics", true},
           {"EnableLyrics", false}, {"AutomaticZones", ObjRef{kNoZones}}});
    s.obj(2203, "ZoneDisplay", {{"Name", "Test Display"}, {"Type", 0}, {"SupportsIsEnabled", false}, {"IsEnabled", false}});
    s.obj(2206, "ZoneDisplay", {{"Type", 1}});   // nameless: skipped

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
}

} // namespace loom::fake
