#include "MoreCalls.h"

#include "Wire.h"

#include <QFileInfo>

namespace loom::intern::calls {
namespace {

QString S(const char *s) { return QString::fromLatin1(s); }

Call mk(const QString &service, const QString &method, const QStringList &types, const QByteArray &args, bool reply = true)
{
    return {service, method, types, args, reply};
}

// Transport PlayParameters: Priority 0 now, 3 next, 4 queue (deep-roon control.ts); Shuffle. The same fields LiveSource::play() sends.
QByteArray playParameters(Remoting &rem, const QString &how)
{
    QList<std::pair<QString, QVariant>> m;
    if (how == QLatin1String("next"))
        m.append({S("Priority"), 3});
    else if (how == QLatin1String("queue"))
        m.append({S("Priority"), 4});
    if (how == QLatin1String("shuffle"))
        m.append({S("Shuffle"), true});
    return buildStruct(rem, S("Sooloos.Broker.Api.PlayParameters"), m);
}

// Performer-valued kinds all share PerformerQueryCriteria.
QString criteriaType(const QString &kind)
{
    return (kind == QLatin1String("Composer") ? QStringLiteral("Performer") : kind) + QStringLiteral("QueryCriteria");
}

} // namespace

Call getQueryInfo(const QString &kind, const QByteArray &profile, const QByteArray &criteria)
{
    return mk(S("Library"), QStringLiteral("Get%1QueryInfo").arg(kind),
              {S("Sooid"), kind + QStringLiteral("QueryCriteria"), QStringLiteral("ResultCallback<%1QueryInfo>").arg(kind)},
              Args().sooid(profile).raw(criteria).data());
}

Call disposeQueryInfo(const QString &kind)
{
    return mk(kind + QStringLiteral("QueryInfo"), S("Dispose"), {}, {}, false);
}

Call playQuery(Remoting &rem, const QString &kind, quint64 zone, const QByteArray &profile, const QString &how, const QByteArray &criteria)
{
    return mk(S("Transport"), QStringLiteral("Play%1Query").arg(kind),
              {S("Zone"), S("Sooid"), S("PlayParameters"), criteriaType(kind), S("ResultCallback<PlayFeedback>")},
              Args().ref(zone).sooid(profile).raw(playParameters(rem, how)).raw(criteria).data());
}

Call playViewRadio(Remoting &rem, const QString &kind, quint64 zone, const QByteArray &profile, const QByteArray &brokerId,
                   const QByteArray &criteria, bool includeHidden)
{
    const QByteArray swim = swimParameters(rem, kind + QStringLiteral("Criteria"), criteria, brokerId, S("radio"), includeHidden);
    return mk(S("Transport"), S("PlaySwim"), {S("Zone"), S("Sooid"), S("SwimParameters"), S("ResultCallback<PlayFeedback>")},
              Args().ref(zone).sooid(profile).raw(swim).data());
}

Call zoneDisplaySetName(const QString &name)
{
    return mk(S("ZoneDisplay"), S("SetName"), {S("string"), S("ResultCallback")}, Args().str(name).data());
}
Call zoneDisplayAddAutomaticZone(quint64 zone)
{
    return mk(S("ZoneDisplay"), S("AddAutomaticZone"), {S("Zone"), S("ResultCallback")}, Args().ref(zone).data());
}
Call zoneDisplayRemoveAutomaticZone(quint64 zone)
{
    return mk(S("ZoneDisplay"), S("RemoveAutomaticZone"), {S("Zone"), S("ResultCallback")}, Args().ref(zone).data());
}
Call zoneDisplaySetIsEnabled(bool on)
{
    return mk(S("ZoneDisplay"), S("SetIsEnabled"), {S("bool"), S("ResultCallback")}, Args().boolean(on).data());
}
Call zoneDisplaySetEnableLyrics(bool on)
{
    return mk(S("ZoneDisplay"), S("SetEnableLyrics"), {S("bool"), S("ResultCallback")}, Args().boolean(on).data());
}

Call getTrackExportInfoForTracks(const QList<quint64> &tracks)
{
    return mk(S("Library"), S("GetTrackExportInfoForTracks"), {S("IEnumerable<TrackBase>"), S("ResultCallback<IList<TrackExportInfo>>")},
              Args().refCollection(tracks).data());
}

QString exportCleanPath(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        if (c.isLetter() || c.isDigit() || QStringLiteral("()[]{}_, -.&'").contains(c))
            out.append(c);
        else
            out.append(QLatin1Char('_'));
    }
    out = out.left(70).trimmed();
    while (out.startsWith(QLatin1Char('.')))
        out.remove(0, 1);
    while (out.endsWith(QLatin1Char('.')))
        out.chop(1);
    return out;
}

QString exportOutputPath(const QString &albumArtist, const QString &album, const QString &albumVersion, const QString &title, int trackNumber,
                         int mediaNumber, bool mqa, const QString &sourcePath)
{
    const QString artistDir = exportCleanPath(albumArtist.isNull() ? QStringLiteral("Unknown Artist") : albumArtist);
    const QString albumDir = exportCleanPath(album.isNull() ? QStringLiteral("Unknown Album") : album);
    const QString version = albumVersion.isEmpty() ? QString() : QStringLiteral(" (") + exportCleanPath(albumVersion) + QLatin1Char(')');
    const QString name = exportCleanPath(title.isNull() ? QStringLiteral("Unknown Title") : title);
    QString file = mediaNumber <= 0 ? QStringLiteral("%1 %2").arg(trackNumber, 2, 10, QLatin1Char('0')).arg(name)
                                    : QStringLiteral("%1-%2 %3").arg(mediaNumber).arg(trackNumber, 2, 10, QLatin1Char('0')).arg(name);
    if (mqa)
        file += QStringLiteral(".mqa");
    // LongPath.GetExtension of the file the Core serves (".flac"), "" when it has none.
    const int dot = sourcePath.lastIndexOf(QLatin1Char('.'));
    const int slash = qMax(sourcePath.lastIndexOf(QLatin1Char('/')), sourcePath.lastIndexOf(QLatin1Char('\\')));
    const QString ext = dot > slash && dot < sourcePath.size() - 1 ? sourcePath.mid(dot) : QString();
    return (artistDir + QLatin1Char('/') + albumDir + version + QLatin1Char('/') + file + ext).normalized(QString::NormalizationForm_C);
}

Call getDiscoverData(Remoting &rem, const QByteArray &profile, int birthYear, int maxCount)
{
    const QByteArray p = buildStruct(rem, S("Sooloos.Broker.Api.GetDiscoverDataParameters"),
                                     {{S("ProfileId"), profile}, {S("BirthYear"), birthYear}, {S("MaxCount"), maxCount}});
    return mk(S("Library"), S("GetDiscoverData"), {S("GetDiscoverDataParameters"), S("ResultCallback<DiscoverResult>")}, p);
}
Call discoverResultDispose()
{
    return mk(S("DiscoverResult"), S("Dispose"), {}, {}, false);
}
Call getProfileStats(quint64 profileObject, const QString &period)
{
    return mk(S("Library"), S("GetProfileStats"), {S("Profile"), S("string"), S("ResultCallback<ProfileStats>")},
              Args().ref(profileObject).str(period).data());
}
Call profileStatsDiscard()
{
    return mk(S("ProfileStats"), S("Discard"), {}, {}, false);
}

Call getShareLink(const QByteArray &profile, const QString &baseType, quint64 item)
{
    return mk(S("Sharing"), S("GetShareLink"), {S("Sooid"), baseType, S("ResultCallback<string>")}, Args().sooid(profile).ref(item).data());
}
Call showDiscoveryStripForAll(const QByteArray &profile)
{
    return mk(S("Library"), S("ShowDiscoveryStripForAllPerformers"), {S("Sooid"), S("ResultCallback")}, Args().sooid(profile).data());
}
Call getHiddenDiscoveryStripCount(const QByteArray &profile)
{
    return mk(S("Library"), S("GetHiddenDiscoveryStripCount"), {S("Sooid"), S("ResultCallback<int>")}, Args().sooid(profile).data());
}

Call mixGetItems()
{
    return mk(S("Mix"), S("GetItems"), {S("ResultCallback<DataList<MixItem>>")}, {});
}

} // namespace loom::intern::calls
