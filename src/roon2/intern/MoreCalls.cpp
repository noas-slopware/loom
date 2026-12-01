#include "MoreCalls.h"

#include "Wire.h"

#include "base/Strings.h"
#include "base/Unicode.h"

#include <algorithm>
#include <format>

namespace loom::intern2::calls {

using namespace loom::base;

namespace {

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args, bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

// Transport PlayParameters: Priority 0 now, 3 next, 4 queue (deep-roon control.ts); Shuffle. The same fields LiveSource::play() sends.
Bytes playParameters(Remoting &rem, const std::string &how)
{
    Fields m;
    if (how == "next")
        m.push_back({"Priority", 3});
    else if (how == "queue")
        m.push_back({"Priority", 4});
    if (how == "shuffle")
        m.push_back({"Shuffle", true});
    return buildStruct(rem, "Sooloos.Broker.Api.PlayParameters", m);
}

// Performer-valued kinds all share PerformerQueryCriteria.
std::string criteriaType(const std::string &kind)
{
    return (kind == "Composer" ? std::string("Performer") : kind) + "QueryCriteria";
}

} // namespace

Call getQueryInfo(const std::string &kind, const Bytes &profile, const Bytes &criteria)
{
    return mk("Library", "Get" + kind + "QueryInfo", {"Sooid", kind + "QueryCriteria", "ResultCallback<" + kind + "QueryInfo>"},
              Args().sooid(profile).raw(criteria).data());
}

Call disposeQueryInfo(const std::string &kind)
{
    return mk(kind + "QueryInfo", "Dispose", {}, {}, false);
}

Call playQuery(Remoting &rem, const std::string &kind, uint64_t zone, const Bytes &profile, const std::string &how, const Bytes &criteria)
{
    return mk("Transport", "Play" + kind + "Query",
              {"Zone", "Sooid", "PlayParameters", criteriaType(kind), "ResultCallback<PlayFeedback>"},
              Args().ref(zone).sooid(profile).raw(playParameters(rem, how)).raw(criteria).data());
}

Call playViewRadio(Remoting &rem, const std::string &kind, uint64_t zone, const Bytes &profile, const Bytes &brokerId,
                   const Bytes &criteria, bool includeHidden)
{
    const Bytes swim = swimParameters(rem, kind + "Criteria", criteria, brokerId, "radio", includeHidden);
    return mk("Transport", "PlaySwim", {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"},
              Args().ref(zone).sooid(profile).raw(swim).data());
}

Call zoneDisplaySetName(const std::string &name)
{
    return mk("ZoneDisplay", "SetName", {"string", "ResultCallback"}, Args().str(name).data());
}
Call zoneDisplayAddAutomaticZone(uint64_t zone)
{
    return mk("ZoneDisplay", "AddAutomaticZone", {"Zone", "ResultCallback"}, Args().ref(zone).data());
}
Call zoneDisplayRemoveAutomaticZone(uint64_t zone)
{
    return mk("ZoneDisplay", "RemoveAutomaticZone", {"Zone", "ResultCallback"}, Args().ref(zone).data());
}
Call zoneDisplaySetIsEnabled(bool on)
{
    return mk("ZoneDisplay", "SetIsEnabled", {"bool", "ResultCallback"}, Args().boolean(on).data());
}
Call zoneDisplaySetEnableLyrics(bool on)
{
    return mk("ZoneDisplay", "SetEnableLyrics", {"bool", "ResultCallback"}, Args().boolean(on).data());
}

Call getTrackExportInfoForTracks(const Oids &tracks)
{
    return mk("Library", "GetTrackExportInfoForTracks", {"IEnumerable<TrackBase>", "ResultCallback<IList<TrackExportInfo>>"},
              Args().refCollection(tracks).data());
}

Call getTrackExportInfoFor(const std::string &what, const Oids &items)
{
    const std::string base = what == "Albums"         ? "AlbumBase"
                             : what == "Performers"   ? "PerformerBase"
                             : what == "Composers"    ? "PerformerBase"
                             : what == "Works"        ? "WorkBase"
                             : what == "Performances" ? "PerformanceBase"
                                                      : "TrackBase";
    return mk("Library", "GetTrackExportInfoFor" + what, {"IEnumerable<" + base + ">", "ResultCallback<IList<TrackExportInfo>>"},
              Args().refCollection(items).data());
}

Call reportJunkContent(const Oids &albums)
{
    return mk("Library", "ReportJunkContent", {"IList<AlbumBase>", "ResultCallback"}, Args().refCollection(albums).data());
}

Call setMainImage(uint64_t album, uint64_t auxFile)
{
    return mk("Library", "SetMainImage", {"AlbumBase", "AuxFileBase", "ResultCallback"}, Args().ref(album).ref(auxFile).data());
}

Call radioLibrary(bool add, const Oids &channels)
{
    return mk("Radio", add ? "AddToLibrary" : "RemoveFromLibrary", {"IList<Channel>", "ResultCallback"}, Args().refCollection(channels).data());
}

std::string exportCleanPath(std::string_view text)
{
    static constexpr std::string_view kKept = "()[]{}_, -.&'";
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        const char32_t cp = utf8Next(text, i);
        if (cp >= 0x10000)
            out += "__";   // QChar saw two surrogates, each neither a letter nor a digit
        else if (isLetter(cp) || isDigit(cp) || (cp != 0 && cp < 0x80 && kKept.find(char(cp)) != std::string_view::npos))
            appendUtf8(out, cp);
        else
            out += '_';
    }
    out = trimmed(utf16Left(out, 70));
    size_t lead = 0;
    while (lead < out.size() && out[lead] == '.')
        ++lead;
    out.erase(0, lead);
    while (!out.empty() && out.back() == '.')
        out.pop_back();
    return out;
}

std::string exportOutputDir(const std::optional<std::string> &albumArtist, const std::optional<std::string> &album,
                            const std::string &albumVersion)
{
    const std::string artistDir = exportCleanPath(albumArtist ? *albumArtist : "Unknown Artist");
    const std::string albumDir = exportCleanPath(album ? *album : "Unknown Album");
    const std::string version = albumVersion.empty() ? std::string() : " (" + exportCleanPath(albumVersion) + ")";
    return artistDir + "/" + albumDir + version;
}

std::string exportOutputFile(const std::optional<std::string> &title, int trackNumber, int mediaNumber, bool mqa,
                             const std::string &sourcePath)
{
    const std::string name = exportCleanPath(title ? *title : "Unknown Title");
    std::string file = mediaNumber <= 0 ? std::format("{:02} {}", trackNumber, name)
                                        : std::format("{}-{:02} {}", mediaNumber, trackNumber, name);
    if (mqa)
        file += ".mqa";
    // LongPath.GetExtension of the file the Core serves (".flac"), "" when it has none.
    const size_t dot = sourcePath.rfind('.');
    const size_t slash = sourcePath.find_last_of("/\\");
    const bool hasSlash = slash != std::string::npos;
    const std::string ext = dot != std::string::npos && (!hasSlash || dot > slash) && dot + 1 < sourcePath.size()
                                ? sourcePath.substr(dot)
                                : std::string();
    return file + ext;
}

std::string exportOutputPath(const std::optional<std::string> &albumArtist, const std::optional<std::string> &album,
                             const std::string &albumVersion, const std::optional<std::string> &title, int trackNumber,
                             int mediaNumber, bool mqa, const std::string &sourcePath)
{
    return normalizeNfc(exportOutputDir(albumArtist, album, albumVersion) + "/"
                        + exportOutputFile(title, trackNumber, mediaNumber, mqa, sourcePath));
}

Call getDiscoverData(Remoting &rem, const Bytes &profile, int birthYear, int maxCount)
{
    const Bytes p = buildStruct(rem, "Sooloos.Broker.Api.GetDiscoverDataParameters",
                                {{"ProfileId", profile}, {"BirthYear", birthYear}, {"MaxCount", maxCount}});
    return mk("Library", "GetDiscoverData", {"GetDiscoverDataParameters", "ResultCallback<DiscoverResult>"}, p);
}
Call discoverResultDispose()
{
    return mk("DiscoverResult", "Dispose", {}, {}, false);
}
Call getProfileStats(uint64_t profileObject, const std::string &period)
{
    return mk("Library", "GetProfileStats", {"Profile", "string", "ResultCallback<ProfileStats>"},
              Args().ref(profileObject).str(period).data());
}
Call profileStatsDiscard()
{
    return mk("ProfileStats", "Discard", {}, {}, false);
}

Call getShareLink(const Bytes &profile, const std::string &baseType, uint64_t item)
{
    return mk("Sharing", "GetShareLink", {"Sooid", baseType, "ResultCallback<string>"}, Args().sooid(profile).ref(item).data());
}
Call showDiscoveryStripForAll(const Bytes &profile)
{
    return mk("Library", "ShowDiscoveryStripForAllPerformers", {"Sooid", "ResultCallback"}, Args().sooid(profile).data());
}
Call getHiddenDiscoveryStripCount(const Bytes &profile)
{
    return mk("Library", "GetHiddenDiscoveryStripCount", {"Sooid", "ResultCallback<int>"}, Args().sooid(profile).data());
}

Call mixGetItems()
{
    return mk("Mix", "GetItems", {"ResultCallback<DataList<MixItem>>"}, {});
}

} // namespace loom::intern2::calls
