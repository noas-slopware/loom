#include "LibraryPrefs.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::intern2 {

using namespace loom::base;

BrowsePrefs BrowsePrefs::fromMap(const Json &prefs)
{
    BrowsePrefs p;
    p.artistsByLastName = jstr(prefs, "artistSort") == "last";
    p.composersByLastName = jstrOr(prefs, "composerSort", "last") != "first";
    p.compilationsByTitle = jstrOr(prefs, "compilationSort", "title") != "various";
    p.releaseDate = jstr(prefs, "albumDates") == "release";
    p.includeHidden = jbool(prefs, "showHidden");
    return p;
}

Fields performerOrderingFields(const BrowsePrefs &p)
{
    return {{"OrderByLastFirstName", p.artistsByLastName},
            {"OrderComposersByLastFirstName", p.composersByLastName},
            {"AlbumDatePreference", p.releaseDate ? 1 : 0}};
}

Fields trackOrderingFields(const BrowsePrefs &p)
{
    return performerOrderingFields(p);   // TrackQueryOrdering carries the same three members
}

Fields workOrderingFields(const BrowsePrefs &p)
{
    return performerOrderingFields(p);   // and so does WorkQueryOrdering
}

Fields composerListOrderingFields(const BrowsePrefs &p)
{
    return {{"OrderByLastFirstName", p.composersByLastName},
            {"OrderComposersByLastFirstName", p.composersByLastName},
            {"AlbumDatePreference", p.releaseDate ? 1 : 0}};
}

Fields albumOrderingFields(const BrowsePrefs &p)
{
    Fields f = performerOrderingFields(p);
    f.push_back({"OrderVariousArtistsByAlbumTitle", p.compilationsByTitle});
    // The key only for "Use \"Various Artists\"": with album-title sorting the Core sorts by
    // title anyway (LibraryAlbum.GetPerformedBySortKey), but VirtualAlbumLiteQuery.OnComputeSections
    // would still file every compilation under the key's first letter, "V".
    if (!p.compilationsByTitle)
        f.push_back({"VariousArtistsSortKey", "Various Artists"});
    return f;
}

const std::vector<std::string> &mqaPreferences()
{
    static const std::vector<std::string> all{"Prefer", "Default", "Avoid", "ReallyAvoid"};
    return all;
}

std::string normalizeMqaPreference(const std::string &core)
{
    for (const std::string &m : mqaPreferences())
        if (equalsIgnoreCaseAscii(m, core))
            return m;
    return "Default";
}

std::optional<LibraryCall> corePrefCall(const std::string &key, const Json &value)
{
    if (key == "preferEdited" && value.is_boolean())
        return LibraryCall{"SetPreferEditedVersions", {"bool", "ResultCallback"}, Args().boolean(value.get<bool>()).data()};
    if (key == "mqa" && std::ranges::find(mqaPreferences(), jstr(value)) != mqaPreferences().end())
        return LibraryCall{"SetMqaPreference", {"string", "ResultCallback"}, Args().str(jstr(value)).data()};
    return std::nullopt;
}

std::optional<LibraryCall> listenLaterDurationCall(const Bytes &profileId, int seconds)
{
    static const int allowed[] = {0, 900, 1800, 3600, 7200};
    if (profileId.size() != 17 || std::ranges::find(allowed, seconds) == std::end(allowed))
        return std::nullopt;
    return LibraryCall{"SetListenLaterDurationPreference", {"Sooid", "int", "ResultCallback"},
                       Args().sooid(profileId).integer(seconds).data()};
}

std::optional<LibraryCall> listenLaterPercentCall(const Bytes &profileId, double percent)
{
    static const double allowed[] = {0.0, 0.25, 0.5, 0.75, 1.0};
    if (profileId.size() != 17 || std::ranges::find(allowed, percent) == std::end(allowed))
        return std::nullopt;
    return LibraryCall{"SetListenLaterPercentPreference", {"Sooid", "double", "ResultCallback"},
                       Args().sooid(profileId).f64(percent).data()};
}

} // namespace loom::intern2
