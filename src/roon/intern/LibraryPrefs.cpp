#include "LibraryPrefs.h"

#include "Args.h"

namespace loom::intern {

BrowsePrefs BrowsePrefs::fromMap(const QVariantMap &prefs)
{
    BrowsePrefs p;
    p.artistsByLastName = prefs.value(QStringLiteral("artistSort")).toString() == QLatin1String("last");
    p.composersByLastName = prefs.value(QStringLiteral("composerSort"), QStringLiteral("last")).toString() != QLatin1String("first");
    p.compilationsByTitle = prefs.value(QStringLiteral("compilationSort"), QStringLiteral("title")).toString() != QLatin1String("various");
    p.releaseDate = prefs.value(QStringLiteral("albumDates")).toString() == QLatin1String("release");
    p.includeHidden = prefs.value(QStringLiteral("showHidden")).toBool();
    return p;
}

Fields performerOrderingFields(const BrowsePrefs &p)
{
    return {{QStringLiteral("OrderByLastFirstName"), p.artistsByLastName},
            {QStringLiteral("OrderComposersByLastFirstName"), p.composersByLastName},
            {QStringLiteral("AlbumDatePreference"), p.releaseDate ? 1 : 0}};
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
    return {{QStringLiteral("OrderByLastFirstName"), p.composersByLastName},
            {QStringLiteral("OrderComposersByLastFirstName"), p.composersByLastName},
            {QStringLiteral("AlbumDatePreference"), p.releaseDate ? 1 : 0}};
}

Fields albumOrderingFields(const BrowsePrefs &p)
{
    Fields f = performerOrderingFields(p);
    f.append({QStringLiteral("OrderVariousArtistsByAlbumTitle"), p.compilationsByTitle});
    // The key only for "Use \"Various Artists\"": with album-title sorting the Core sorts by
    // title anyway (LibraryAlbum.GetPerformedBySortKey), but VirtualAlbumLiteQuery.OnComputeSections
    // would still file every compilation under the key's first letter, "V".
    if (!p.compilationsByTitle)
        f.append({QStringLiteral("VariousArtistsSortKey"), QStringLiteral("Various Artists")});
    return f;
}

const QStringList &mqaPreferences()
{
    static const QStringList all{QStringLiteral("Prefer"), QStringLiteral("Default"), QStringLiteral("Avoid"), QStringLiteral("ReallyAvoid")};
    return all;
}

QString normalizeMqaPreference(const QString &core)
{
    for (const QString &m : mqaPreferences())
        if (m.compare(core, Qt::CaseInsensitive) == 0)
            return m;
    return QStringLiteral("Default");
}

std::optional<LibraryCall> corePrefCall(const QString &key, const QVariant &value)
{
    if (key == QLatin1String("preferEdited") && value.metaType() == QMetaType::fromType<bool>())
        return LibraryCall{QStringLiteral("SetPreferEditedVersions"), {QStringLiteral("bool"), QStringLiteral("ResultCallback")},
                           Args().boolean(value.toBool()).data()};
    if (key == QLatin1String("mqa") && mqaPreferences().contains(value.toString()))
        return LibraryCall{QStringLiteral("SetMqaPreference"), {QStringLiteral("string"), QStringLiteral("ResultCallback")},
                           Args().str(value.toString()).data()};
    return std::nullopt;
}

std::optional<LibraryCall> listenLaterDurationCall(const QByteArray &profileId, int seconds)
{
    static const QList<int> allowed{0, 900, 1800, 3600, 7200};
    if (profileId.size() != 17 || !allowed.contains(seconds))
        return std::nullopt;
    return LibraryCall{QStringLiteral("SetListenLaterDurationPreference"),
                       {QStringLiteral("Sooid"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                       Args().sooid(profileId).integer(seconds).data()};
}

std::optional<LibraryCall> listenLaterPercentCall(const QByteArray &profileId, double percent)
{
    static const QList<double> allowed{0.0, 0.25, 0.5, 0.75, 1.0};
    if (profileId.size() != 17 || !allowed.contains(percent))
        return std::nullopt;
    return LibraryCall{QStringLiteral("SetListenLaterPercentPreference"),
                       {QStringLiteral("Sooid"), QStringLiteral("double"), QStringLiteral("ResultCallback")},
                       Args().sooid(profileId).f64(percent).data()};
}

} // namespace loom::intern
