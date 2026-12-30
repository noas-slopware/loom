#include "GapCalls.h"

#include "Wire.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::intern2::calls {

using namespace loom::base;

namespace {

const std::string kLibrary = "Library";
const std::string kRes = "ResultCallback";
const std::string kApi = "Sooloos.Broker.Api.";

// IList<T> struct member: integer(bodyLen) + flexInt(count) + the inline structs / values.
Bytes memberList(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

Bytes memberStrings(const std::vector<std::string> &xs)
{
    std::vector<Bytes> els;
    for (const std::string &s : xs)
        els.push_back(BinaryWriter().string(s).data());
    return memberList(els);
}

Bytes optInt(std::optional<int> v)
{
    BinaryWriter w;
    w.boolean(v.has_value());
    if (v)
        w.integer(*v);
    return w.data();
}
Bytes optDouble(std::optional<double> v)
{
    BinaryWriter w;
    w.boolean(v.has_value());
    if (v)
        w.f64(*v);
    return w.data();
}

// The five members shared by EditOptionalVal / EditOptionalRef, ascending as the client adapter writes them.
Fields optionalFields(const EditUnit &u, bool hasValue)
{
    Fields f;
    switch (u.kind) {
    case EditUnit::None:
        break;
    case EditUnit::Quick:
        f.push_back({"EditValue", u.value});
        break;
    case EditUnit::ClearEdits:
        f.push_back({"ClearEdits", true});
        break;
    case EditUnit::Custom:
        f.push_back({"ClearBaseValue", true});
        f.push_back({"ClearEdits", true});
        if (u.preferLocal.isValid())
            f.push_back({"PreferLocalValue", u.preferLocal.toBool()});
        if (hasValue && u.value.isValid())
            f.push_back({"EditValue", u.value});
        break;
    case EditUnit::Revert:
        f.push_back({"ClearBaseValue", false});
        f.push_back({"ClearEdits", true});
        if (u.preferLocal.isValid())
            f.push_back({"PreferLocalValue", u.preferLocal.toBool()});
        break;
    }
    return f;
}

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args,
        bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

} // namespace

Bytes nullDateValue(int year, int month, int day)
{
    BinaryWriter inner;
    inner.integer(year == 0 ? 0 : (int64_t(year) << 16) | (month << 8) | day);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

Bytes editOptionalValUnit(Remoting &rem, const std::string &typeArg, const EditUnit &u)
{
    return buildStruct(rem, kApi + "EditOptionalVal<" + typeArg + ">", optionalFields(u, true));
}

Bytes editOptionalRefUnit(Remoting &rem, const std::string &typeArg, const EditUnit &u)
{
    return buildStruct(rem, kApi + "EditOptionalRef<" + typeArg + ">", optionalFields(u, true));
}

Bytes editRequiredRefUnit(Remoting &rem, const EditUnit &u)
{
    Fields f;
    if (u.preferLocal.isValid() && (u.kind == EditUnit::Revert || u.kind == EditUnit::Custom))
        f.push_back({"PreferLocalValue", u.preferLocal.toBool()});
    if (u.kind == EditUnit::Revert || u.kind == EditUnit::ClearEdits)
        f.insert(f.begin(), {"ClearEdits", true});
    else if (u.kind == EditUnit::Custom || u.kind == EditUnit::Quick)
        f.push_back({"EditValue", u.value});
    return buildStruct(rem, kApi + "EditRequiredRef<string>", f);
}

Bytes editStringListUnit(Remoting &rem, const std::vector<std::string> &add, const std::vector<std::string> &remove)
{
    Fields f{{"ClearEdits", true}};
    if (!add.empty())
        f.push_back({"AddValues", memberStrings(add)});
    if (!remove.empty())
        f.push_back({"RemoveValues", memberStrings(remove)});
    return buildStruct(rem, kApi + "EditList<string>", f);
}

Bytes albumEditStruct(Remoting &rem, uint64_t albumId, const std::vector<EditMember> &members)
{
    Fields f{{"AlbumId", albumId}};
    for (const auto &[name, bytes] : members)
        f.push_back({name, bytes});
    return buildStruct(rem, kApi + "AlbumEdit", f);
}

Bytes trackEditStruct(Remoting &rem, uint64_t trackId, const std::vector<EditMember> &members)
{
    Fields f{{"TrackId", trackId}};
    for (const auto &[name, bytes] : members)
        f.push_back({name, bytes});
    return buildStruct(rem, kApi + "TrackEdit", f);
}

Call libraryEdit(Remoting &rem, const std::vector<Bytes> &albumEdits, const std::vector<Bytes> &trackEdits)
{
    Fields f;
    if (!albumEdits.empty())
        f.push_back({"Albums", memberList(albumEdits)});
    if (!trackEdits.empty())
        f.push_back({"Tracks", memberList(trackEdits)});
    return mk(kLibrary, "Edit", {"LibraryEdit", kRes}, buildStruct(rem, kApi + "LibraryEdit", f));
}

std::vector<Call> hideAlbums(Remoting &rem, const Oids &ids, bool hide)
{
    std::vector<Call> out;
    for (size_t i = 0; i < ids.size(); i += 10) {
        std::vector<Bytes> edits;
        for (size_t j = i; j < std::min(i + 10, ids.size()); ++j)
            edits.push_back(albumEditStruct(
                rem, ids[j], {{"IsUserHidden", editOptionalValUnit(rem, "bool", hide ? quickEdit(true) : clearEdits())}}));
        out.push_back(libraryEdit(rem, edits, {}));
    }
    return out;
}

std::vector<Call> hideTracks(Remoting &rem, const Oids &ids, bool hide)
{
    std::vector<Call> out;
    for (size_t i = 0; i < ids.size(); i += 100) {
        std::vector<Bytes> edits;
        for (size_t j = i; j < std::min(i + 100, ids.size()); ++j)
            edits.push_back(trackEditStruct(
                rem, ids[j], {{"IsUserHidden", editOptionalValUnit(rem, "bool", hide ? quickEdit(true) : clearEdits())}}));
        out.push_back(libraryEdit(rem, {}, edits));
    }
    return out;
}

Call libraryRefsCall(const std::string &method, const std::string &baseType, const Oids &oids)
{
    return mk(kLibrary, method, {"IEnumerable<" + baseType + ">", kRes}, Args().refCollection(oids).data());
}

Call setProfileRating(const Bytes &profile, uint64_t album, std::optional<int> halfStars)
{
    return mk(kLibrary, "SetProfileRating", {"Sooid", "AlbumBase", "int?", kRes},
              Args().sooid(profile).ref(album).raw(optInt(halfStars)).data());
}

Call setProfilePlayCount(const Bytes &profile, uint64_t track, std::optional<int> plays)
{
    return mk(kLibrary, "SetProfilePlayCount", {"Sooid", "TrackBase", "int?", kRes},
              Args().sooid(profile).ref(track).raw(optInt(plays)).data());
}

Call copyAlbumEdits(uint64_t from, uint64_t to)
{
    return mk(kLibrary, "CopyAlbumEdits", {"AlbumBase", "AlbumBase", "ResultCallback<IList<string>>"}, Args().ref(from).ref(to).data());
}

Call exportMaintenanceAlbums() { return mk(kLibrary, "ExportMaintenanceAlbums", {"ResultCallback<DumpToExcelResult>"}, {}); }

Call setAuxFilePreview(uint64_t auxFile, const Bytes &jpeg)
{
    return mk(kLibrary, "SetAuxFilePreview", {"AuxFile", "byte[]", kRes}, Args().ref(auxFile).bytes(jpeg).data());
}

// A long is written as an oid is.
Call getTrackLitesById(const std::vector<uint64_t> &trackIds)
{
    return mk(kLibrary, "GetTrackLites", {"IEnumerable<long>", "ResultCallback<IList<TrackLite>>"}, Args().refCollection(trackIds).data());
}
Call getPerformerLitesById(const std::vector<uint64_t> &performerIds)
{
    return mk(kLibrary, "GetPerformerLites", {"IEnumerable<long>", "ResultCallback<IList<PerformerLite>>"},
              Args().refCollection(performerIds).data());
}
Call getAlbumLiteById(uint64_t albumId)
{
    return mk(kLibrary, "GetAlbumLite", {"long", "ResultCallback<AlbumLite>"}, Args().int64(albumId).data());
}

Call getContinueListening(const Bytes &profile, const std::string &askingZoneId)
{
    return mk("Transport", "GetContinueListening", {"Sooid", "string", "ResultCallback<string>"},
              Args().sooid(profile).str(askingZoneId).data());
}
Call playContinueListening(uint64_t zone, const Bytes &profile, const std::string &sessionZoneId)
{
    return mk("Transport", "PlayContinueListening", {"Zone", "Sooid", "string", kRes},
              Args().ref(zone).sooid(profile).str(sessionZoneId).data());
}
Call dismissContinueListening(const Bytes &profile, const std::string &zoneId, uint64_t startedAt)
{
    return mk("Transport", "DismissContinueListening", {"Sooid", "string", "DateTime", kRes},
              Args().sooid(profile).str(zoneId).int64(startedAt).data());
}
Call settingsSetContinueListeningEnabled(bool on)
{
    return mk("Settings", "SetContinueListeningEnabled", {"bool"}, Args().boolean(on).data(), false);
}
Call locationsSnoozeStorageIssue(const std::string &key)
{
    return mk("Locations", "SnoozeStorageIssue", {"string"}, Args().str(key).data(), false);
}

Call albumPick(Remoting &rem, uint64_t albumId, std::optional<bool> value)
{
    const EditUnit u = value ? customEdit(*value) : revertEdit();
    return libraryEdit(rem, {albumEditStruct(rem, albumId, {{"IsPick", editOptionalValUnit(rem, "bool", u)}})}, {});
}

Call versionsMakePrimary(Remoting &rem, const VersionAlbum &primary, const std::vector<VersionAlbum> &all)
{
    std::vector<Bytes> edits;
    // The primary is cleared of any DuplicateOf; every other version points at it.
    edits.push_back(albumEditStruct(rem, primary.albumId,
                                    {{"DuplicateOf", editOptionalRefUnit(rem, "Sooloos.Broker.Api.AlbumLite", customEdit())}}));
    for (const VersionAlbum &a : all)
        if (a.albumId != primary.albumId)
            edits.push_back(albumEditStruct(
                rem, a.albumId,
                {{"DuplicateOf", editOptionalRefUnit(rem, "Sooloos.Broker.Api.AlbumLite", quickEdit(primary.oid))}}));
    return libraryEdit(rem, edits, {});
}

Call versionsRemove(Remoting &rem, uint64_t albumId)
{
    return libraryEdit(
        rem, {albumEditStruct(rem, albumId, {{"DuplicateOf", editOptionalRefUnit(rem, "Sooloos.Broker.Api.AlbumLite", customEdit())}})},
        {});
}

Call getAlternateAlbumVersions(const Oids &albums)
{
    return mk(kLibrary, "GetAlternateAlbumVersions", {"IEnumerable<AlbumBase>", "ResultCallback<IList<AlternateAlbumVersion>>"},
              Args().refCollection(albums).data());
}

Call deleteHistory(const Oids &plays)
{
    return mk(kLibrary, "DeleteHistory", {"IEnumerable<HistoryPlayBase>"}, Args().refCollection(plays).data(), false);
}

Call moveHistory(const Oids &plays, uint64_t profileOid)
{
    return mk(kLibrary, "MoveHistory", {"IEnumerable<HistoryPlayBase>", "Profile", kRes},
              Args().refCollection(plays).ref(profileOid).data());
}

Call setListenLaterBulk(const Bytes &profile, const std::string &baseType, const Oids &oids, int state)
{
    return mk(kLibrary, "SetListenLaterState", {"Sooid", "IEnumerable<" + baseType + ">", "ListenLaterState", kRes},
              Args().sooid(profile).refCollection(oids).enumValue(state).data());
}

Call zoneSetIconKey(const std::string &key)
{
    return mk("Zone", "SetIconKey", {"string", kRes}, Args().str(key).data());
}

Call beginSetup(Remoting &rem, const std::string &deviceType, bool avoidDisruption)
{
    return mk(deviceType, "BeginSetup", {"BeginSetupParameters", "ResultCallback<AudioDeviceSetup>"},
              buildStruct(rem, kApi + "BeginSetupParameters", {{"AvoidDisruption", avoidDisruption}}));
}

Call setupSetAutoSleep(std::optional<int> seconds)
{
    return mk("AudioDeviceSetup", "SetAutoSleepSeconds", {"int?", kRes}, optInt(seconds));
}

Call setupSetVolumeLimits(std::optional<double> hardMin, std::optional<double> hardMax, std::optional<double> soft)
{
    return mk("AudioDeviceSetup", "SetVolumeLimits", {"double?", "double?", "double?", kRes},
              optDouble(hardMin) + optDouble(hardMax) + optDouble(soft));
}

Call setupSetProduct(uint64_t product)
{
    return mk("AudioDeviceSetup", "SetProduct", {"Product", kRes}, Args().ref(product).data());
}

Call setupCommit() { return mk("AudioDeviceSetup", "Commit", {kRes}, {}); }
Call setupAbort() { return mk("AudioDeviceSetup", "Abort", {kRes}, {}); }

Call deviceDbGetProducts(Remoting &rem, const std::string &textFilter)
{
    return mk("DeviceDb", "GetProducts", {"ProductCriteria", "ResultCallback<DataList<Product>>"},
              buildStruct(rem, kApi + "ProductCriteria", {{"TextFilter", textFilter}}));
}

Call zonePause() { return mk("Zone", "Pause", {}, {}, false); }
Call endpointSetMute(bool mute) { return mk("Endpoint", "SetMute", {"bool"}, Args().boolean(mute).data(), false); }

Call settingsSetMachineName(const std::string &name) { return mk("Settings", "SetMachineName", {"string", kRes}, Args().str(name).data()); }
Call settingsSetEnableSqueezebox(bool on) { return mk("Settings", "SetEnableSqueezebox", {"bool"}, Args().boolean(on).data(), false); }
Call settingsSetEnableServer(bool on) { return mk("Settings", "SetEnableServer", {"bool"}, Args().boolean(on).data(), false); }
Call settingsSetUpdateMode(int mode) { return mk("Settings", "SetUpdateMode", {"UpdateMode", kRes}, Args().enumValue(mode).data()); }
Call transportSetSongcastSubnet(const std::string &subnet) { return mk("Transport", "SetSongcastDirectSubnet", {"string", kRes}, Args().str(subnet).data()); }
Call transportAddHQPlayer(const std::string &host) { return mk("Transport", "AddHQPlayerAudioDevice", {"string", kRes}, Args().str(host).data()); }
Call settingsSetAnalysisSpeed(int speed) { return mk("Settings", "SetAnalysisSpeed", {"AnalysisSpeed"}, Args().enumValue(speed).data(), false); }
Call settingsSetOnDemandAnalysisSpeed(int speed) { return mk("Settings", "SetOnDemandAnalysisSpeed", {"AnalysisSpeed"}, Args().enumValue(speed).data(), false); }
Call settingsSetParallelAnalysis(int cores) { return mk("Settings", "SetParallelAnalysis", {"int"}, Args().integer(cores).data(), false); }
Call settingsSetBackgroundWorkSchedule(int start, int end)
{
    return mk("Settings", "SetBackgroundWorkSchedule", {"int", "int"}, Args().integer(start).integer(end).data(), false);
}
Call settingsSetBackgroundWorkSchedulingDisabled(bool disabled)
{
    return mk("Settings", "SetBackgroundWorkSchedulingDisabled", {"bool"}, Args().boolean(disabled).data(), false);
}

Call backupsGetRestoreItems(uint64_t location)
{
    return mk("Backups", "GetRestoreItems", {"FileSystemEntry", "ResultCallback<IList<RestoreItem>>"}, Args().ref(location).data());
}
Call backupsStartAutomaticNow(uint64_t destination)
{
    return mk("Backups", "StartAutomaticBackupNow", {"AutomaticBackupDestination"}, Args().ref(destination).data(), false);
}
Call backupsStartImmediateNow(uint64_t location)
{
    return mk("Backups", "StartImmediateBackupNow", {"FileSystemEntry"}, Args().ref(location).data(), false);
}

Call libraryGetMaintenanceInfo() { return mk(kLibrary, "GetMaintenanceInfo", {"ResultCallback<LibraryMaintenanceInfo>"}, {}); }
Call libraryPerformMaintenance(Remoting &rem, bool deleted, bool unconfigured, bool disabled)
{
    return mk(kLibrary, "PerformMaintenance", {"LibraryMaintenance", kRes},
              buildStruct(rem, kApi + "LibraryMaintenance",
                          {{"CleanUpDeletedTracks", deleted}, {"CleanUpUnconfiguredStorageTracks", unconfigured},
                           {"CleanUpDisabledStorageTracks", disabled}}));
}
Call libraryGetSkippedFiles() { return mk(kLibrary, "GetSkippedFiles", {"ResultCallback<IList<SkippedFile>>"}, {}); }
Call libraryGetSettingsInfo() { return mk(kLibrary, "GetSettingsInfo", {"ResultCallback<LibrarySettingsInfo>"}, {}); }
Call libraryEditSettings(Remoting &rem, const Json &changed)
{
    Fields f;
    if (const auto *schema = structSchema(kApi + "LibrarySettingsEdit"))
        for (const StructMember &m : *schema)   // schema order, like the client writes it
            if (jhas(changed, m.shortName))
                f.push_back({m.shortName, Value::fromJson(jget(changed, m.shortName))});
    return mk(kLibrary, "EditSettings", {"LibrarySettingsEdit", kRes}, buildStruct(rem, kApi + "LibrarySettingsEdit", f));
}

Call unifiedAutocomplete(Remoting &rem, const Bytes &profile, const std::string &terms, int maxCount, bool includeHidden,
                         const std::string &cancelKey, int timeoutMs)
{
    return mk(kLibrary, "UnifiedAutocomplete", {"AutocompleteParameters", "ResultCallback<UnifiedAutocompleteSearchResults>"},
              buildStruct(rem, kApi + "AutocompleteParameters",
                          {{"ProfileId", profile}, {"Terms", terms}, {"MaxCount", maxCount}, {"IncludeHidden", includeHidden},
                           {"CancelKey", cancelKey}, {"RequestTimeoutInMs", timeoutMs}}));
}

Call getArtistDrops(uint64_t performerId, const Bytes &profile)
{
    return mk(kLibrary, "GetArtistDrops", {"long", "Sooid", "ResultCallback<ArtistDrops>"},
              Args().int64(performerId).sooid(profile).data());
}
Call setDiscoveryStripHidden(const Bytes &profile, uint64_t performer, bool hidden)
{
    return mk(kLibrary, "SetDiscoveryStripHidden", {"Sooid", "PerformerBase", "bool", kRes},
              Args().sooid(profile).ref(performer).boolean(hidden).data());
}
Call songkickArtistEvents(uint64_t performerId)
{
    return mk("Songkick", "GetArtistEvents", {"long", "ResultCallback<SongkickArtistEvents>"}, Args().int64(performerId).data());
}

Call swimFeedback(uint64_t item, const std::string &key)
{
    return mk("Swim", "Feedback", {"TransportItem", "string"}, Args().ref(item).str(key).data(), false);
}
Call swimThumbsDown(uint64_t item) { return mk("Swim", "ThumbsDown", {"TransportItem"}, Args().ref(item).data(), false); }

Call getAlbumEditInfo(uint64_t album)
{
    return mk(kLibrary, "GetAlbumEditInfo", {"AlbumBase", "ResultCallback<AlbumEditInfo>"}, Args().ref(album).data());
}
Call getTrackEditInfo(uint64_t track)
{
    return mk(kLibrary, "GetTrackEditInfo", {"TrackBase", "ResultCallback<TrackEditInfo>"}, Args().ref(track).data());
}

namespace {
Bytes radioCriteria(Remoting &rem, int ordering, std::optional<int> maxDistance, const std::vector<std::string> &languages)
{
    Fields f{{"Ordering", ordering}};
    if (!languages.empty())
        f.push_back({"RequireLanguages", memberStrings(languages)});
    if (maxDistance)
        f.push_back({"MaxDistance", *maxDistance});
    return buildStruct(rem, kApi + "RadioBrowseCriteria", f);
}
} // namespace

Call radioBrowseChannels(Remoting &rem, const Bytes &profile, int ordering, std::optional<int> maxDistance,
                         const std::vector<std::string> &languages, std::optional<int> count)
{
    return mk("Radio", "BrowseChannels", {"Sooid", "RadioBrowseCriteria", "int?", "ResultCallback<DataList<Channel>>"},
              Args().sooid(profile).data() + radioCriteria(rem, ordering, maxDistance, languages) + optInt(count));
}
Call radioBrowseLanguages(Remoting &rem, const Bytes &profile, int ordering, std::optional<int> maxDistance)
{
    return mk("Radio", "BrowseLanguages", {"Sooid", "RadioBrowseCriteria", "ResultCallback<DataList<string>>"},
              Args().sooid(profile).data() + radioCriteria(rem, ordering, maxDistance, {}));
}
Call radioRecentlyPlayed(Remoting &rem, const Bytes &profile)
{
    // ChannelOrdering: Name 0, MostPlayed 1, ImportDate 2, LastPlayed 3; OrderingDirection: Default 0, Ascending 1, Descending 2.
    const Bytes ordering = buildStruct(rem, kApi + "ChannelQueryOrdering", {{"Ordering", 3}, {"Direction", 2}});
    return mk("Radio", "ChannelQuery", {"Sooid", "ChannelQueryCriteria", "ResultCallback<Query<Channel>>"},
              Args().sooid(profile).data()
                  + buildStruct(rem, kApi + "ChannelQueryCriteria", {{"Ordering", ordering}, {"RequireIsPlayed", true}}));
}
Call radioGetChannelData(const Bytes &channelId)
{
    return mk("Radio", "GetChannelData", {"Sooid", "ResultCallback<ChannelData>"}, Args().sooid(channelId).data());
}
Call radioEditStation(Remoting &rem, const ValueMap &received, const Json &changes)
{
    ValueMap m = received;
    for (const char *k : {"Name", "Description", "Website", "Location", "Frequency", "Band"})
        if (jhas(changes, k))
            m[k] = jstr(jget(changes, k));
    // Received list members are the bodies the graph decoded (the length prefix is consumed): put the prefix back.
    for (const char *k : {"MediaUrls", "Languages", "SourceIds"}) {
        const auto it = m.find(k);
        if (it != m.end() && it->second.isBytes()) {
            const Bytes body = it->second.toByteArray();
            it->second = BinaryWriter().integer(int64_t(body.size())).raw(body).data();
        }
    }
    if (jhas(changes, "MediaUrls"))
        m["MediaUrls"] = memberStrings(jstringList(jget(changes, "MediaUrls")));
    if (jhas(changes, "Languages"))
        m["Languages"] = memberStrings(jstringList(jget(changes, "Languages")));
    return mk("Radio", "CreateOrEdit", {"ChannelData", kRes}, rebuildStruct(rem, kApi + "ChannelData", m));
}

const std::vector<ShelfSpec> &allShelfSpecs()
{
    static const std::vector<ShelfSpec> t = [] {
        std::vector<ShelfSpec> l;
        auto add = [&](const char *svc, const char *method, const char *el, bool filter) { l.push_back({svc, method, el, filter}); };
        // Qobuz (TD:1056-1074): every album / playlist shelf takes the genre filter; "My Qobuz" does not.
        for (const char *m : {"GetNewAlbums", "GetStillTrendingAlbums", "GetPressAwardsAlbums", "GetTopAlbums",
                              "GetQobuzissimesAlbums", "GetIdealDiscographyAlbums"})
            add("Qobuz", m, "AlbumLite", true);
        for (const char *m : {"GetAllEditorPickPlaylists", "GetNewPlaylists", "GetFocusPlaylists", "GetListeningWithPlaylists",
                              "GetLabelStoriesPlaylists", "GetMoodPlaylists", "GetArtistPlaylists", "GetEventPlaylists",
                              "GetHiFiAudioPartnerPlaylists"})
            add("Qobuz", m, "Playlist", true);
        add("Qobuz", "GetMyPlaylists", "Playlist", false);
        add("Qobuz", "GetFavoriteArtists", "PerformerLite", false);
        add("Qobuz", "GetFavoriteAlbums", "AlbumLite", false);
        add("Qobuz", "GetFavoriteTracks", "TrackLite", false);
        // KKBOX (TD:1023-1033): all (int, int); GetGenres / GetMoods / GetRadioCategories / GetRecommendedSeeds return playlists.
        add("KKBox", "GetFavoriteTracks", "TrackLite", false);
        add("KKBox", "GetFavoriteAlbums", "AlbumLite", false);
        for (const char *m : {"GetCollectedPlaylists", "GetNewHitsPlaylists", "GetFeaturedPlaylists", "GetSessionPlaylists",
                              "GetRecommendedSeeds", "GetGenres", "GetMoods", "GetRadioCategories"})
            add("KKBox", m, "Playlist", false);
        // nugs (TD:975-993): the (int, int) ones; the artist / year / venue / song ones need an argument of their own.
        for (const char *m : {"GetFeaturedReleases", "GetRecentlyPlayedReleases", "GetRecentReleases", "GetPopularReleases",
                              "GetRecommendedReleases", "GetFavoriteReleases"})
            add("Nugs", m, "AlbumLite", false);
        for (const char *m : {"GetRecommendedArtists", "GetFavoriteArtists", "GetFeaturedArtists", "GetAllArtists"})
            add("Nugs", m, "NugsArtist", false);
        // TIDAL (TD:1027-1057): the (int, int) shelves of Roon's TIDAL page (desktoptidal.broo), its MY TIDAL COLLECTION tab
        // (GetFavoriteArtists / GetFavoriteAlbums / GetFavoriteTracks) and the rest of the same shape. Not here: GetPromotions
        // (PartialList<TidalPromotion>, no Roon page uses it) and the genre / mood ones, which take a TidalGenre / TidalMood
        // first (LiveSource2::loadShelf builds those).
        for (const char *m : {"GetNewPlaylists", "GetRecommendedPlaylists", "GetExclusivePlaylists", "GetMastersPlaylists",
                              "GetPopularPlaylists", "GetEssentialPlaylists", "GetHiResHeadphoneClassicsPlaylists",
                              "GetRecentlyUpdatedPlaylists", "GetForgottenFavoritePlaylists", "GetDailyMixes", "GetHistoryMixes"})
            add("Tidal", m, "Playlist", false);
        for (const char *m : {"GetNewAlbums", "GetRecommendedAlbums", "GetTopAlbums", "GetRisingAlbums", "GetMastersAlbums", "GetFavoriteAlbums"})
            add("Tidal", m, "AlbumLite", false);
        for (const char *m : {"GetNewTracks", "GetRecommendedTracks", "GetTopTracks", "GetRisingTracks", "GetFavoriteTracks"})
            add("Tidal", m, "TrackLite", false);
        add("Tidal", "GetFavoriteArtists", "PerformerLite", false);
        return l;
    }();
    return t;
}

std::optional<ShelfSpec> shelfSpec(const std::string &service, const std::string &method)
{
    for (const ShelfSpec &s : allShelfSpecs())
        if (equalsIgnoreCaseAscii(s.service, service) && s.method == method)
            return s;
    return std::nullopt;
}

Call shelfCall(const ShelfSpec &spec, int offset, int count, const std::vector<std::string> &genres)
{
    std::vector<std::string> types{"int", "int"};
    Args a;
    a.integer(offset).integer(count);
    if (spec.genreFilter) {
        types.push_back("IList<string>");
        std::vector<Bytes> els;
        for (const std::string &g : genres)
            els.push_back(BinaryWriter().string(g).data());
        a.collection(els);   // the client always sends a list, an empty one for "All genres"
    }
    types.push_back("ResultCallback<PartialList<" + spec.element + ">>");
    return mk(spec.service, spec.method, types, a.data());
}

Call qobuzGenres(const std::string &parentId)
{
    Args a;
    if (parentId.empty())
        a.nullStr();
    else
        a.str(parentId);
    return mk("Qobuz", "GetGenres", {"string", "ResultCallback<IList<QobuzGenre>>"}, a.data());
}

} // namespace loom::intern2::calls
