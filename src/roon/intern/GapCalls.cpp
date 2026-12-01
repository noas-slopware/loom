#include "GapCalls.h"

#include "Wire.h"

namespace loom::intern::calls {
namespace {

const QString kLibrary = QStringLiteral("Library");
const QString kRes = QStringLiteral("ResultCallback");
const QString kApi = QStringLiteral("Sooloos.Broker.Api.");

QString S(const char *s) { return QString::fromLatin1(s); }

// IList<T> struct member: integer(bodyLen) + flexInt(count) + the inline structs / values.
QByteArray memberList(const QList<QByteArray> &els)
{
    BinaryWriter inner;
    inner.flexInt(els.size());
    for (const QByteArray &e : els)
        inner.raw(e);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

QByteArray memberStrings(const QStringList &xs)
{
    QList<QByteArray> els;
    for (const QString &s : xs)
        els.append(BinaryWriter().string(s).data());
    return memberList(els);
}

QByteArray optInt(std::optional<int> v)
{
    BinaryWriter w;
    w.boolean(v.has_value());
    if (v)
        w.integer(*v);
    return w.data();
}
QByteArray optDouble(std::optional<double> v)
{
    BinaryWriter w;
    w.boolean(v.has_value());
    if (v)
        w.f64(*v);
    return w.data();
}

using Fields = QList<std::pair<QString, QVariant>>;

// The five members shared by EditOptionalVal / EditOptionalRef, ascending as the client adapter writes them.
Fields optionalFields(const EditUnit &u, bool hasValue)
{
    Fields f;
    switch (u.kind) {
    case EditUnit::None:
        break;
    case EditUnit::Quick:
        f.append({S("EditValue"), u.value});
        break;
    case EditUnit::ClearEdits:
        f.append({S("ClearEdits"), true});
        break;
    case EditUnit::Custom:
        f.append({S("ClearBaseValue"), true});
        f.append({S("ClearEdits"), true});
        if (u.preferLocal.isValid())
            f.append({S("PreferLocalValue"), u.preferLocal.toBool()});
        if (hasValue && u.value.isValid())
            f.append({S("EditValue"), u.value});
        break;
    case EditUnit::Revert:
        f.append({S("ClearBaseValue"), false});
        f.append({S("ClearEdits"), true});
        if (u.preferLocal.isValid())
            f.append({S("PreferLocalValue"), u.preferLocal.toBool()});
        break;
    }
    return f;
}

Call mk(const QString &service, const QString &method, const QStringList &types, const QByteArray &args, bool reply = true)
{
    return {service, method, types, args, reply};
}

} // namespace

QByteArray nullDateValue(int year, int month, int day)
{
    BinaryWriter inner;
    inner.integer(year == 0 ? 0 : (qint64(year) << 16) | (month << 8) | day);
    BinaryWriter out;
    out.integer(inner.size()).raw(inner.data());
    return out.data();
}

QByteArray editOptionalValUnit(Remoting &rem, const QString &typeArg, const EditUnit &u)
{
    return buildStruct(rem, kApi + QStringLiteral("EditOptionalVal<%1>").arg(typeArg), optionalFields(u, true));
}

QByteArray editOptionalRefUnit(Remoting &rem, const QString &typeArg, const EditUnit &u)
{
    return buildStruct(rem, kApi + QStringLiteral("EditOptionalRef<%1>").arg(typeArg), optionalFields(u, true));
}

QByteArray editRequiredRefUnit(Remoting &rem, const EditUnit &u)
{
    Fields f;
    if (u.preferLocal.isValid() && (u.kind == EditUnit::Revert || u.kind == EditUnit::Custom))
        f.append({S("PreferLocalValue"), u.preferLocal.toBool()});
    if (u.kind == EditUnit::Revert || u.kind == EditUnit::ClearEdits)
        f.prepend({S("ClearEdits"), true});
    else if (u.kind == EditUnit::Custom || u.kind == EditUnit::Quick)
        f.append({S("EditValue"), u.value});
    return buildStruct(rem, kApi + QStringLiteral("EditRequiredRef<string>"), f);
}

QByteArray editStringListUnit(Remoting &rem, const QStringList &add, const QStringList &remove)
{
    Fields f{{S("ClearEdits"), true}};
    if (!add.isEmpty())
        f.append({S("AddValues"), memberStrings(add)});
    if (!remove.isEmpty())
        f.append({S("RemoveValues"), memberStrings(remove)});
    return buildStruct(rem, kApi + QStringLiteral("EditList<string>"), f);
}

QByteArray albumEditStruct(Remoting &rem, quint64 albumId, const QList<EditMember> &members)
{
    Fields f{{S("AlbumId"), qulonglong(albumId)}};
    for (const auto &[name, bytes] : members)
        f.append({name, bytes});
    return buildStruct(rem, kApi + QStringLiteral("AlbumEdit"), f);
}

QByteArray trackEditStruct(Remoting &rem, quint64 trackId, const QList<EditMember> &members)
{
    Fields f{{S("TrackId"), qulonglong(trackId)}};
    for (const auto &[name, bytes] : members)
        f.append({name, bytes});
    return buildStruct(rem, kApi + QStringLiteral("TrackEdit"), f);
}

Call libraryEdit(Remoting &rem, const QList<QByteArray> &albumEdits, const QList<QByteArray> &trackEdits)
{
    Fields f;
    if (!albumEdits.isEmpty())
        f.append({S("Albums"), memberList(albumEdits)});
    if (!trackEdits.isEmpty())
        f.append({S("Tracks"), memberList(trackEdits)});
    return mk(kLibrary, S("Edit"), {S("LibraryEdit"), kRes}, buildStruct(rem, kApi + QStringLiteral("LibraryEdit"), f));
}

QList<Call> hideAlbums(Remoting &rem, const QList<quint64> &ids, bool hide)
{
    QList<Call> out;
    for (qsizetype i = 0; i < ids.size(); i += 10) {
        QList<QByteArray> edits;
        for (qsizetype j = i; j < qMin<qsizetype>(i + 10, ids.size()); ++j)
            edits.append(albumEditStruct(rem, ids.at(j), {{S("IsUserHidden"), editOptionalValUnit(rem, S("bool"), hide ? quickEdit(true) : clearEdits())}}));
        out.append(libraryEdit(rem, edits, {}));
    }
    return out;
}

QList<Call> hideTracks(Remoting &rem, const QList<quint64> &ids, bool hide)
{
    QList<Call> out;
    for (qsizetype i = 0; i < ids.size(); i += 100) {
        QList<QByteArray> edits;
        for (qsizetype j = i; j < qMin<qsizetype>(i + 100, ids.size()); ++j)
            edits.append(trackEditStruct(rem, ids.at(j), {{S("IsUserHidden"), editOptionalValUnit(rem, S("bool"), hide ? quickEdit(true) : clearEdits())}}));
        out.append(libraryEdit(rem, {}, edits));
    }
    return out;
}

Call libraryRefsCall(const QString &method, const QString &baseType, const QList<quint64> &oids)
{
    return mk(kLibrary, method, {QStringLiteral("IEnumerable<%1>").arg(baseType), kRes}, Args().refCollection(oids).data());
}

Call setProfileRating(const QByteArray &profile, quint64 album, std::optional<int> halfStars)
{
    return mk(kLibrary, S("SetProfileRating"), {S("Sooid"), S("AlbumBase"), S("int?"), kRes},
              Args().sooid(profile).ref(album).raw(optInt(halfStars)).data());
}

Call albumPick(Remoting &rem, quint64 albumId, std::optional<bool> value)
{
    const EditUnit u = value ? customEdit(*value) : revertEdit();
    return libraryEdit(rem, {albumEditStruct(rem, albumId, {{S("IsPick"), editOptionalValUnit(rem, S("bool"), u)}})}, {});
}

Call versionsMakePrimary(Remoting &rem, const VersionAlbum &primary, const QList<VersionAlbum> &all)
{
    QList<QByteArray> edits;
    // The primary is cleared of any DuplicateOf; every other version points at it.
    edits.append(albumEditStruct(rem, primary.albumId,
                                 {{S("DuplicateOf"), editOptionalRefUnit(rem, S("Sooloos.Broker.Api.AlbumLite"), customEdit())}}));
    for (const VersionAlbum &a : all)
        if (a.albumId != primary.albumId)
            edits.append(albumEditStruct(rem, a.albumId,
                                         {{S("DuplicateOf"), editOptionalRefUnit(rem, S("Sooloos.Broker.Api.AlbumLite"), quickEdit(qulonglong(primary.oid)))}}));
    return libraryEdit(rem, edits, {});
}

Call versionsRemove(Remoting &rem, quint64 albumId)
{
    return libraryEdit(rem, {albumEditStruct(rem, albumId,
                             {{S("DuplicateOf"), editOptionalRefUnit(rem, S("Sooloos.Broker.Api.AlbumLite"), customEdit())}})}, {});
}

Call getAlternateAlbumVersions(const QList<quint64> &albums)
{
    return mk(kLibrary, S("GetAlternateAlbumVersions"), {S("IEnumerable<AlbumBase>"), S("ResultCallback<IList<AlternateAlbumVersion>>")},
              Args().refCollection(albums).data());
}

Call deleteHistory(const QList<quint64> &plays)
{
    return mk(kLibrary, S("DeleteHistory"), {S("IEnumerable<HistoryPlayBase>")}, Args().refCollection(plays).data(), false);
}

Call moveHistory(const QList<quint64> &plays, quint64 profileOid)
{
    return mk(kLibrary, S("MoveHistory"), {S("IEnumerable<HistoryPlayBase>"), S("Profile"), kRes},
              Args().refCollection(plays).ref(profileOid).data());
}

Call setListenLaterBulk(const QByteArray &profile, const QString &baseType, const QList<quint64> &oids, int state)
{
    return mk(kLibrary, S("SetListenLaterState"),
              {S("Sooid"), QStringLiteral("IEnumerable<%1>").arg(baseType), S("ListenLaterState"), kRes},
              Args().sooid(profile).refCollection(oids).enumValue(state).data());
}

Call zoneSetIconKey(const QString &key)
{
    return mk(S("Zone"), S("SetIconKey"), {S("string"), kRes}, Args().str(key).data());
}

Call beginSetup(Remoting &rem, const QString &deviceType, bool avoidDisruption)
{
    return mk(deviceType, S("BeginSetup"), {S("BeginSetupParameters"), S("ResultCallback<AudioDeviceSetup>")},
              buildStruct(rem, kApi + QStringLiteral("BeginSetupParameters"), {{S("AvoidDisruption"), avoidDisruption}}));
}

Call setupSetAutoSleep(std::optional<int> seconds)
{
    return mk(S("AudioDeviceSetup"), S("SetAutoSleepSeconds"), {S("int?"), kRes}, optInt(seconds));
}

Call setupSetVolumeLimits(std::optional<double> hardMin, std::optional<double> hardMax, std::optional<double> soft)
{
    return mk(S("AudioDeviceSetup"), S("SetVolumeLimits"), {S("double?"), S("double?"), S("double?"), kRes},
              optDouble(hardMin) + optDouble(hardMax) + optDouble(soft));
}

Call setupSetProduct(quint64 product)
{
    return mk(S("AudioDeviceSetup"), S("SetProduct"), {S("Product"), kRes}, Args().ref(product).data());
}

Call setupCommit() { return mk(S("AudioDeviceSetup"), S("Commit"), {kRes}, {}); }
Call setupAbort() { return mk(S("AudioDeviceSetup"), S("Abort"), {kRes}, {}); }

Call deviceDbGetProducts(Remoting &rem, const QString &textFilter)
{
    return mk(S("DeviceDb"), S("GetProducts"), {S("ProductCriteria"), S("ResultCallback<DataList<Product>>")},
              buildStruct(rem, kApi + QStringLiteral("ProductCriteria"), {{S("TextFilter"), textFilter}}));
}

Call zonePause() { return mk(S("Zone"), S("Pause"), {}, {}, false); }
Call endpointSetMute(bool mute) { return mk(S("Endpoint"), S("SetMute"), {S("bool")}, Args().boolean(mute).data(), false); }

Call settingsSetMachineName(const QString &name) { return mk(S("Settings"), S("SetMachineName"), {S("string"), kRes}, Args().str(name).data()); }
Call settingsSetEnableSqueezebox(bool on) { return mk(S("Settings"), S("SetEnableSqueezebox"), {S("bool")}, Args().boolean(on).data(), false); }
Call settingsSetEnableServer(bool on) { return mk(S("Settings"), S("SetEnableServer"), {S("bool")}, Args().boolean(on).data(), false); }
Call settingsSetUpdateMode(int mode) { return mk(S("Settings"), S("SetUpdateMode"), {S("UpdateMode"), kRes}, Args().enumValue(mode).data()); }
Call transportSetSongcastSubnet(const QString &subnet) { return mk(S("Transport"), S("SetSongcastDirectSubnet"), {S("string"), kRes}, Args().str(subnet).data()); }
Call transportAddHQPlayer(const QString &host) { return mk(S("Transport"), S("AddHQPlayerAudioDevice"), {S("string"), kRes}, Args().str(host).data()); }
Call settingsSetAnalysisSpeed(int speed) { return mk(S("Settings"), S("SetAnalysisSpeed"), {S("AnalysisSpeed")}, Args().enumValue(speed).data(), false); }
Call settingsSetOnDemandAnalysisSpeed(int speed) { return mk(S("Settings"), S("SetOnDemandAnalysisSpeed"), {S("AnalysisSpeed")}, Args().enumValue(speed).data(), false); }
Call settingsSetParallelAnalysis(int cores) { return mk(S("Settings"), S("SetParallelAnalysis"), {S("int")}, Args().integer(cores).data(), false); }
Call settingsSetBackgroundWorkSchedule(int start, int end)
{
    return mk(S("Settings"), S("SetBackgroundWorkSchedule"), {S("int"), S("int")}, Args().integer(start).integer(end).data(), false);
}
Call settingsSetBackgroundWorkSchedulingDisabled(bool disabled)
{
    return mk(S("Settings"), S("SetBackgroundWorkSchedulingDisabled"), {S("bool")}, Args().boolean(disabled).data(), false);
}

Call backupsGetRestoreItems(quint64 location)
{
    return mk(S("Backups"), S("GetRestoreItems"), {S("FileSystemEntry"), S("ResultCallback<IList<RestoreItem>>")}, Args().ref(location).data());
}
Call backupsStartAutomaticNow(quint64 destination)
{
    return mk(S("Backups"), S("StartAutomaticBackupNow"), {S("AutomaticBackupDestination")}, Args().ref(destination).data(), false);
}
Call backupsStartImmediateNow(quint64 location)
{
    return mk(S("Backups"), S("StartImmediateBackupNow"), {S("FileSystemEntry")}, Args().ref(location).data(), false);
}

Call libraryGetMaintenanceInfo() { return mk(kLibrary, S("GetMaintenanceInfo"), {S("ResultCallback<LibraryMaintenanceInfo>")}, {}); }
Call libraryPerformMaintenance(Remoting &rem, bool deleted, bool unconfigured, bool disabled)
{
    return mk(kLibrary, S("PerformMaintenance"), {S("LibraryMaintenance"), kRes},
              buildStruct(rem, kApi + QStringLiteral("LibraryMaintenance"),
                          {{S("CleanUpDeletedTracks"), deleted}, {S("CleanUpUnconfiguredStorageTracks"), unconfigured},
                           {S("CleanUpDisabledStorageTracks"), disabled}}));
}
Call libraryGetSkippedFiles() { return mk(kLibrary, S("GetSkippedFiles"), {S("ResultCallback<IList<SkippedFile>>")}, {}); }
Call libraryGetSettingsInfo() { return mk(kLibrary, S("GetSettingsInfo"), {S("ResultCallback<LibrarySettingsInfo>")}, {}); }
Call libraryEditSettings(Remoting &rem, const QVariantMap &changed)
{
    Fields f;
    const auto *schema = structSchema(kApi + QStringLiteral("LibrarySettingsEdit"));
    if (schema)
        for (const StructMember &m : *schema)   // schema order, like the client writes it
            if (changed.contains(m.shortName))
                f.append({m.shortName, changed.value(m.shortName)});
    return mk(kLibrary, S("EditSettings"), {S("LibrarySettingsEdit"), kRes}, buildStruct(rem, kApi + QStringLiteral("LibrarySettingsEdit"), f));
}

Call unifiedAutocomplete(Remoting &rem, const QByteArray &profile, const QString &terms, int maxCount, bool includeHidden,
                         const QString &cancelKey, int timeoutMs)
{
    return mk(kLibrary, S("UnifiedAutocomplete"), {S("AutocompleteParameters"), S("ResultCallback<UnifiedAutocompleteSearchResults>")},
              buildStruct(rem, kApi + QStringLiteral("AutocompleteParameters"),
                          {{S("ProfileId"), profile}, {S("Terms"), terms}, {S("MaxCount"), maxCount}, {S("IncludeHidden"), includeHidden},
                           {S("CancelKey"), cancelKey}, {S("RequestTimeoutInMs"), timeoutMs}}));
}

Call getArtistDrops(quint64 performerId, const QByteArray &profile)
{
    return mk(kLibrary, S("GetArtistDrops"), {S("long"), S("Sooid"), S("ResultCallback<ArtistDrops>")},
              Args().int64(performerId).sooid(profile).data());
}
Call setDiscoveryStripHidden(const QByteArray &profile, quint64 performer, bool hidden)
{
    return mk(kLibrary, S("SetDiscoveryStripHidden"), {S("Sooid"), S("PerformerBase"), S("bool"), kRes},
              Args().sooid(profile).ref(performer).boolean(hidden).data());
}
Call songkickArtistEvents(quint64 performerId)
{
    return mk(S("Songkick"), S("GetArtistEvents"), {S("long"), S("ResultCallback<SongkickArtistEvents>")}, Args().int64(performerId).data());
}

Call swimFeedback(quint64 item, const QString &key)
{
    return mk(S("Swim"), S("Feedback"), {S("TransportItem"), S("string")}, Args().ref(item).str(key).data(), false);
}
Call swimThumbsDown(quint64 item) { return mk(S("Swim"), S("ThumbsDown"), {S("TransportItem")}, Args().ref(item).data(), false); }

Call getAlbumEditInfo(quint64 album)
{
    return mk(kLibrary, S("GetAlbumEditInfo"), {S("AlbumBase"), S("ResultCallback<AlbumEditInfo>")}, Args().ref(album).data());
}
Call getTrackEditInfo(quint64 track)
{
    return mk(kLibrary, S("GetTrackEditInfo"), {S("TrackBase"), S("ResultCallback<TrackEditInfo>")}, Args().ref(track).data());
}

namespace {
QByteArray radioCriteria(Remoting &rem, int ordering, std::optional<int> maxDistance, const QStringList &languages)
{
    Fields f{{S("Ordering"), ordering}};
    if (!languages.isEmpty())
        f.append({S("RequireLanguages"), memberStrings(languages)});
    if (maxDistance)
        f.append({S("MaxDistance"), *maxDistance});
    return buildStruct(rem, kApi + QStringLiteral("RadioBrowseCriteria"), f);
}
} // namespace

Call radioBrowseChannels(Remoting &rem, const QByteArray &profile, int ordering, std::optional<int> maxDistance,
                         const QStringList &languages, std::optional<int> count)
{
    return mk(S("Radio"), S("BrowseChannels"), {S("Sooid"), S("RadioBrowseCriteria"), S("int?"), S("ResultCallback<DataList<Channel>>")},
              Args().sooid(profile).data() + radioCriteria(rem, ordering, maxDistance, languages) + optInt(count));
}
Call radioBrowseLanguages(Remoting &rem, const QByteArray &profile, int ordering, std::optional<int> maxDistance)
{
    return mk(S("Radio"), S("BrowseLanguages"), {S("Sooid"), S("RadioBrowseCriteria"), S("ResultCallback<DataList<string>>")},
              Args().sooid(profile).data() + radioCriteria(rem, ordering, maxDistance, {}));
}
Call radioRecentlyPlayed(Remoting &rem, const QByteArray &profile)
{
    // ChannelOrdering: Name 0, MostPlayed 1, ImportDate 2, LastPlayed 3; OrderingDirection: Default 0, Ascending 1, Descending 2.
    const QByteArray ordering = buildStruct(rem, kApi + QStringLiteral("ChannelQueryOrdering"), {{S("Ordering"), 3}, {S("Direction"), 2}});
    return mk(S("Radio"), S("ChannelQuery"), {S("Sooid"), S("ChannelQueryCriteria"), S("ResultCallback<Query<Channel>>")},
              Args().sooid(profile).data()
                  + buildStruct(rem, kApi + QStringLiteral("ChannelQueryCriteria"), {{S("Ordering"), ordering}, {S("RequireIsPlayed"), true}}));
}
Call radioGetChannelData(const QByteArray &channelId)
{
    return mk(S("Radio"), S("GetChannelData"), {S("Sooid"), S("ResultCallback<ChannelData>")}, Args().sooid(channelId).data());
}
Call radioEditStation(Remoting &rem, const QVariantMap &received, const QVariantMap &changes)
{
    QVariantMap m = received;
    for (const char *k : {"Name", "Description", "Website"})
        if (changes.contains(QLatin1String(k)))
            m.insert(QLatin1String(k), changes.value(QLatin1String(k)).toString());
    // Received list members are the bodies the graph decoded (the length prefix is consumed): put the prefix back.
    for (const char *k : {"MediaUrls", "Languages", "SourceIds"})
        if (m.value(QLatin1String(k)).metaType() == QMetaType::fromType<QByteArray>()) {
            const QByteArray body = m.value(QLatin1String(k)).toByteArray();
            m.insert(QLatin1String(k), BinaryWriter().integer(body.size()).raw(body).data());
        }
    if (changes.contains(S("MediaUrls")))
        m.insert(S("MediaUrls"), memberStrings(changes.value(S("MediaUrls")).toStringList()));
    return mk(S("Radio"), S("CreateOrEdit"), {S("ChannelData"), kRes}, rebuildStruct(rem, kApi + QStringLiteral("ChannelData"), m));
}

const QList<ShelfSpec> &allShelfSpecs()
{
    static const QList<ShelfSpec> t = [] {
        QList<ShelfSpec> l;
        auto add = [&](const char *svc, const char *method, const char *el, bool filter) {
            l.append({QLatin1String(svc), QLatin1String(method), QLatin1String(el), filter});
        };
        // Qobuz (TD:1056-1074): every album / playlist shelf takes the genre filter; "My Qobuz" does not.
        for (const char *m : {"GetNewAlbums", "GetStillTrendingAlbums", "GetPressAwardsAlbums", "GetTopAlbums", "GetQobuzissimesAlbums", "GetIdealDiscographyAlbums"})
            add("Qobuz", m, "AlbumLite", true);
        for (const char *m : {"GetAllEditorPickPlaylists", "GetNewPlaylists", "GetFocusPlaylists", "GetListeningWithPlaylists", "GetLabelStoriesPlaylists",
                              "GetMoodPlaylists", "GetArtistPlaylists", "GetEventPlaylists", "GetHiFiAudioPartnerPlaylists"})
            add("Qobuz", m, "Playlist", true);
        add("Qobuz", "GetMyPlaylists", "Playlist", false);
        add("Qobuz", "GetFavoriteArtists", "PerformerLite", false);
        add("Qobuz", "GetFavoriteAlbums", "AlbumLite", false);
        add("Qobuz", "GetFavoriteTracks", "TrackLite", false);
        // KKBOX (TD:1023-1033): all (int, int); GetGenres / GetMoods / GetRadioCategories / GetRecommendedSeeds return playlists.
        add("KKBox", "GetFavoriteTracks", "TrackLite", false);
        add("KKBox", "GetFavoriteAlbums", "AlbumLite", false);
        for (const char *m : {"GetCollectedPlaylists", "GetNewHitsPlaylists", "GetFeaturedPlaylists", "GetSessionPlaylists", "GetRecommendedSeeds",
                              "GetGenres", "GetMoods", "GetRadioCategories"})
            add("KKBox", m, "Playlist", false);
        // nugs (TD:975-993): the (int, int) ones; the artist / year / venue / song ones need an argument of their own.
        for (const char *m : {"GetFeaturedReleases", "GetRecentlyPlayedReleases", "GetRecentReleases", "GetPopularReleases", "GetRecommendedReleases", "GetFavoriteReleases"})
            add("Nugs", m, "AlbumLite", false);
        for (const char *m : {"GetRecommendedArtists", "GetFavoriteArtists", "GetFeaturedArtists", "GetAllArtists"})
            add("Nugs", m, "NugsArtist", false);
        return l;
    }();
    return t;
}

std::optional<ShelfSpec> shelfSpec(const QString &service, const QString &method)
{
    for (const ShelfSpec &s : allShelfSpecs())
        if (s.service.compare(service, Qt::CaseInsensitive) == 0 && s.method == method)
            return s;
    return std::nullopt;
}

Call shelfCall(const ShelfSpec &spec, int offset, int count, const QStringList &genres)
{
    QStringList types{S("int"), S("int")};
    Args a;
    a.integer(offset).integer(count);
    if (spec.genreFilter) {
        types << S("IList<string>");
        QList<QByteArray> els;
        for (const QString &g : genres)
            els.append(BinaryWriter().string(g).data());
        a.collection(els);   // the client always sends a list, an empty one for "All genres"
    }
    types << QStringLiteral("ResultCallback<PartialList<%1>>").arg(spec.element);
    return mk(spec.service, spec.method, types, a.data());
}

Call qobuzGenres(const QString &parentId)
{
    Args a;
    if (parentId.isEmpty())
        a.nullStr();
    else
        a.str(parentId);
    return mk(S("Qobuz"), S("GetGenres"), {S("string"), S("ResultCallback<IList<QobuzGenre>>")}, a.data());
}

} // namespace loom::intern::calls
