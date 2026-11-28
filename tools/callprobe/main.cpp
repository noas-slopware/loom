#include "Sood.h"
#include "intern/AlbumFocus.h"
#include "intern/Args.h"
#include "intern/Localization.h"
#include "intern/Session.h"
#include "intern/TagCalls.h"
#include "intern/Wire.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>

using namespace loom;
using namespace loom::intern;

namespace {
Session *s = nullptr;
QSet<quint64> seen;
std::pair<QString, QString> tidalGenre, tidalMood;   // first GetGenres/GetMoods entry (Name, Path)
QString show(const QVariant &v)
{
    if (!v.isValid()) return QStringLiteral("null");
    if (v.metaType() == QMetaType::fromType<ObjRef>()) return QStringLiteral("@%1").arg(v.value<ObjRef>().oid);
    if (v.metaType() == QMetaType::fromType<QByteArray>()) return QStringLiteral("0x") + QString::fromLatin1(v.toByteArray().toHex().left(40));
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        QStringList parts;
        const auto m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            parts << it.key() + QLatin1Char('=') + show(it.value());
        return QLatin1Char('{') + parts.join(QStringLiteral(", ")) + QLatin1Char('}');
    }
    QString t = v.toString();
    return t.size() > 70 ? t.left(67) + QStringLiteral("...") : t;
}
void dump(quint64 oid, int depth, const QString &ind)
{
    const ObjectGraph &g = s->graph();
    const RoonObject *o = g.object(oid);
    if (!o) { std::printf("%s@%llu (not here)\n", qPrintable(ind), oid); return; }
    std::printf("%s%s @%llu%s\n", qPrintable(ind), qPrintable(o->typeName), oid,
                o->isCollection ? qPrintable(QStringLiteral(" [%1/%2]").arg(o->items.size()).arg(o->count)) : "");
    if (seen.contains(oid) || depth <= 0) return;
    seen.insert(oid);
    static const QRegularExpression priv(QStringLiteral("Email|Password|Token|Secret|Username"), QRegularExpression::CaseInsensitiveOption);
    QStringList keys = o->fields.keys();
    keys.sort();
    for (const QString &k : keys) {
        const QVariant v = o->fields.value(k);
        std::printf("%s  %s = %s\n", qPrintable(ind), qPrintable(k), priv.match(k).hasMatch() ? "(hidden)" : qPrintable(show(v)));
        if (v.metaType() == QMetaType::fromType<ObjRef>() && depth > 1)
            dump(v.value<ObjRef>().oid, depth - 1, ind + QStringLiteral("    "));
    }
    int n = 0;
    for (const QVariant &it : o->items) {
        if (n++ >= qMax(2, qEnvironmentVariableIntValue("DUXROON_ITEMS"))) { std::printf("%s  ... %lld items\n", qPrintable(ind), qlonglong(o->items.size())); break; }
        if (it.metaType() == QMetaType::fromType<ObjRef>()) dump(it.value<ObjRef>().oid, depth - 1, ind + QStringLiteral("  - "));
        else {
            std::printf("%s  - %s\n", qPrintable(ind), qPrintable(show(it)));
            // Inline structs (AlbumWithExtras {Album: ref}): follow their refs too.
            const QVariantMap m = it.toMap();
            for (auto f = m.cbegin(); f != m.cend() && depth > 1; ++f)
                if (f.value().metaType() == QMetaType::fromType<ObjRef>())
                    dump(f.value().value<ObjRef>().oid, depth - 1, ind + QStringLiteral("    ") + f.key() + QStringLiteral(": "));
        }
    }
}
quint64 profileObject()
{
    for (const RoonObject *p : s->graph().byType(QStringLiteral("Profile")))
        if (p->field(QStringLiteral("ProfileId")).toByteArray() == s->profileId()) return p->oid;
    return 0;
}
struct Call { QString service, method; QStringList types; std::function<QByteArray()> args; std::function<void(const QVariant &)> report = {}; };
// Her name languages as the official client sends them (MetadataLocalization.LanguagePreferences:
// enabled tags in order, then ">" + UI language). DUXROON_LANGS overrides, comma separated.
QStringList langPrefs()
{
    return qEnvironmentVariable("DUXROON_LANGS", QStringLiteral("en,ko,ja,>en")).split(QLatin1Char(','), Qt::SkipEmptyParts);
}
QList<QByteArray> langArgs()
{
    QList<QByteArray> out;
    for (const QString &l : langPrefs()) out << Args().str(l).data();
    return out;
}
// One LocalizedTextLookup field: every entry, then what the client's picker returns.
QString lookupDump(const QVariant &f)
{
    const QVariantMap m = f.toMap();
    QStringList parts;
    for (const LocalizedText &t : decodeLocalizedList(m.value(QStringLiteral("List")).toByteArray()))
        parts << QStringLiteral("%1[%2%3]").arg(t.text, t.languages.join(QLatin1Char('|')), t.isNative ? QStringLiteral(" native") : QString());
    QStringList pick = langPrefs();
    pick.removeIf([](const QString &l) { return l.startsWith(QLatin1Char('>')); });
    return QStringLiteral("type=%1 {%2} pick=%3").arg(m.value(QStringLiteral("Type")).toString(), parts.join(QStringLiteral(", ")),
                                                      localizedName(f, pick, QStringLiteral("(fallback)")));
}
void listItems(const QVariant &v, const std::function<void(const RoonObject *, const QVariant &)> &each)
{
    const RoonObject *l = s->graph().object(v.value<ObjRef>().oid);
    if (!l) { std::printf("  (list not here)\n"); return; }
    for (const QVariant &it : l->items)
        each(it.metaType() == QMetaType::fromType<ObjRef>() ? s->graph().object(it.value<ObjRef>().oid) : nullptr, it);
}
void reportStats(const QVariant &v)
{
    const RoonObject *st = s->graph().object(v.value<ObjRef>().oid);
    if (!st) { std::printf("  (not here)\n"); return; }
    QStringList periods;
    if (const RoonObject *vp = s->graph().object(st->ref(QStringLiteral("ValidPeriods"))))
        for (const QVariant &p : vp->items) periods << p.toString();
    auto count = [&](const char *f) { const RoonObject *l = s->graph().object(st->ref(QLatin1String(f))); return l ? l->items.size() : -1; };
    std::printf("  Period=%s ValidPeriods=[%s] IsProfileEmpty=%s genres=%lld artists=%lld albums=%lld maxArtistMin=%s\n",
                qPrintable(st->str(QStringLiteral("Period"))), qPrintable(periods.join(QLatin1Char(','))),
                qPrintable(show(st->field(QStringLiteral("IsProfileEmpty")))), qlonglong(count("Genres")), qlonglong(count("TopPerformers")),
                qlonglong(count("TopAlbums")), qPrintable(show(st->field(QStringLiteral("MaxPerformerPlayTimeMinutes")))));
    if (const RoonObject *tp = s->graph().object(st->ref(QStringLiteral("TopPerformers"))))
        for (int i = 0; i < qMin(3, int(tp->items.size())); ++i) {
            const QVariantMap hi = tp->items.at(i).toMap();
            const RoonObject *p = s->graph().object(hi.value(QStringLiteral("Value")).value<ObjRef>().oid);
            std::printf("    #%d %s %d min\n", i + 1, p ? qPrintable(p->str(QStringLiteral("Name"))) : "?", hi.value(QStringLiteral("Count")).toInt());
        }
}
void reportMixes(const QVariant &v)
{
    listItems(v, [](const RoonObject *m, const QVariant &) {
        if (!m) return;
        const QVariantMap pd = m->field(QStringLiteral("PerformerMixDescription")).toMap();
        const QVariantMap gd = m->field(QStringLiteral("GenreMixDescription")).toMap();
        std::printf("  %s: %s\n", qPrintable(m->str(QStringLiteral("DescriptionType"))),
                    qPrintable(pd.isEmpty() ? gd.value(QStringLiteral("GenreName")).toString() : pd.value(QStringLiteral("PerformerName")).toString()));
    });
}
void reportNewReleases(const QVariant &v)
{
    int n = 0;
    listItems(v, [&n](const RoonObject *, const QVariant &it) {
        if (n++ >= qEnvironmentVariableIntValue("DUXROON_NR_MAX") + 12) return;
        const QVariantMap x = it.toMap();
        const RoonObject *a = s->graph().object(x.value(QStringLiteral("Album")).value<ObjRef>().oid);
        if (!a) { std::printf("  (album not here)\n"); return; }
        std::printf("  %s | PerformedBy=%s\n    LocalizedPerformedBy %s\n", qPrintable(a->str(QStringLiteral("Title"))),
                    qPrintable(a->str(QStringLiteral("PerformedBy"))), qPrintable(lookupDump(a->field(QStringLiteral("LocalizedPerformedBy")))));
        for (const RoonObject *p : s->graph().resolveItems(s->graph().object(a->ref(QStringLiteral("MainPerformers")))))
            std::printf("    MainPerformer %s: LocalizedName %s\n", qPrintable(p->str(QStringLiteral("Name"))), qPrintable(lookupDump(p->field(QStringLiteral("LocalizedName")))));
        const QVariantMap rv = x.value(QStringLiteral("Review")).toMap();
        std::printf("    Review by %s: %s\n", qPrintable(rv.value(QStringLiteral("Author")).toString()), qPrintable(rv.value(QStringLiteral("Text")).toString().left(60)));
    });
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList only = app.arguments().mid(1);
    Sood sood;
    QList<Call> calls;
    auto lib = [](const QString &m, QStringList t, std::function<QByteArray()> a) { return Call{QStringLiteral("Library"), m, t, a}; };
    const auto sooid = [] { return Args().sooid(s->profileId()).data(); };
    const QString now = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    calls << lib(QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
                 [] { return Args().ref(profileObject()).str(QStringLiteral("added")).data(); })
          << lib(QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
                 [] { return Args().ref(profileObject()).str(QStringLiteral("played")).data(); })
          // The search popup's RECENT list (RecentsList mode "searches", LibraryApi.cs).
          << lib(QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")},
                 [] { return Args().ref(profileObject()).str(QStringLiteral("searches")).data(); })
          // Read-only: UnifiedSearch for DUXROON_TERMS (records nothing; recents come from AddRecentSearch only).
          << lib(QStringLiteral("UnifiedSearch"), {QStringLiteral("SearchParameters"), QStringLiteral("ResultCallback<UnifiedSearchResults>")},
                 [] { return buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.SearchParameters"),
                                         {{QStringLiteral("ProfileId"), s->profileId()},
                                          {QStringLiteral("Terms"), qEnvironmentVariable("DUXROON_TERMS", QStringLiteral("Mitsukiyo"))},
                                          {QStringLiteral("MaxCount"), 50}, {QStringLiteral("MaxTopResultCount"), 20}}); })
          << lib(QStringLiteral("GetDailyPicks"), {QStringLiteral("Sooid"), QStringLiteral("DailyPicksParameters"), QStringLiteral("ResultCallback<DataList<DailyPicksBox>>")},
                 [now] { return Args().sooid(s->profileId()).data() + buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.DailyPicksParameters"), {{QStringLiteral("LocalTime"), now}}); })
          << Call{QStringLiteral("Library"), QStringLiteral("GetNewReleasesForYou"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")}, sooid, reportNewReleases}
          // The official client's call (brooexposure_BROKERLibrary.method_get_new_releases_for_you): editorial sources joined by ",".
          << Call{QStringLiteral("Library"), QStringLiteral("GetNewReleasesForYouLocalized"), {QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
                  [] { return Args().sooid(s->profileId()).str(qEnvironmentVariable("DUXROON_TEXTSOURCES", QStringLiteral("Wikipedia:ko,Rovi-albums:en,Rovi-artists:en,Rovi-compositions:en,Wikipedia:en,Wikipedia:ja"))).data(); }, reportNewReleases}
          << Call{QStringLiteral("Library"), QStringLiteral("GetMixes"), {QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<Mix>>")},
                  [now] { return Args().sooid(s->profileId()).str(now).data(); }, reportMixes}
          // The official client's call (method_get_mixes): + IList<string> LanguagePreferences after the callback.
          << Call{QStringLiteral("Library"), QStringLiteral("GetMixes"), {QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<Mix>>"), QStringLiteral("IList<string>")},
                  [now] { std::printf("  languages=%s\n", qPrintable(langPrefs().join(QLatin1Char(',')))); return Args().sooid(s->profileId()).str(now).collection(langArgs()).data(); }, reportMixes}
          << lib(QStringLiteral("GetRoonEditorialPlaylists"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<Playlist>>")}, sooid)
          << lib(QStringLiteral("GetProfileListening"), {QStringLiteral("Profile"), QStringLiteral("DateTime"), QStringLiteral("ResultCallback<ProfileListening>")},
                 [] {
                     const QDateTime local = QDateTime::currentDateTime();
                     const qint64 wallMs = local.toMSecsSinceEpoch() + qint64(local.offsetFromUtc()) * 1000;
                     return Args().ref(profileObject()).int64(quint64(wallMs * 10000 + 621355968000000000LL)).data();
                 })
          ;
    // What you've been listening to: one call per period string the Core's ProfileStats knows (week|month|year|alltime).
    for (const QString &period : qEnvironmentVariable("DUXROON_PERIODS", QStringLiteral("week,month,year,alltime")).split(QLatin1Char(',')))
        calls << Call{QStringLiteral("Library"), QStringLiteral("GetProfileStats"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<ProfileStats>")},
                      [period] { std::printf("  period=%s\n", qPrintable(period)); return Args().ref(profileObject()).str(period).data(); }, reportStats};
    calls
          << lib(QStringLiteral("GetOneBoxTopPerformers"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<PerformerLite>>")}, sooid)
          << lib(QStringLiteral("GetOneBoxGenresForYou"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<OneBox_GenreForYou>>")}, sooid)
          << lib(QStringLiteral("GetOneBoxFeaturedCoveredPerformer"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<OneBox_FeaturedCoveredPerformer>")}, sooid)
          << lib(QStringLiteral("GetOneBoxFeaturedCollaboration"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<OneBox_FeaturedCollaboration>")}, sooid);
    // An artist page's header: GetPerformerLite(long id) -> GetPerformer(PerformerBase). Id from DUXROON_PERFORMER.
    calls << lib(QStringLiteral("GetPerformerLite"), {QStringLiteral("long"), QStringLiteral("ResultCallback<PerformerLite>")},
                 [] { return Args().int64(qEnvironmentVariable("DUXROON_PERFORMER", QStringLiteral("10208606")).toULongLong()).data(); })
          << lib(QStringLiteral("GetPerformer"), {QStringLiteral("PerformerBase"), QStringLiteral("ResultCallback<Performer>")},
                 [] {
                     quint64 oid = 0;
                     for (const RoonObject *p : s->graph().byType(QStringLiteral("PerformerLite")))
                         if (p->field(QStringLiteral("PerformerId")).toULongLong() == qEnvironmentVariable("DUXROON_PERFORMER", QStringLiteral("10208606")).toULongLong())
                             oid = p->oid;
                     return Args().ref(oid).data();
                 });
    calls << lib(QStringLiteral("GetLocalizedEntityText"), {QStringLiteral("Sooid?"), QStringLiteral("long"), QStringLiteral("string"), QStringLiteral("IList<string>"), QStringLiteral("ResultCallback<LocalizedDescriptionContainer>")},
                 [] {
                     QByteArray ext;
                     for (const RoonObject *p : s->graph().byType(QStringLiteral("Performer")))
                         if (p->field(QStringLiteral("PerformerId")).toULongLong() == qEnvironmentVariable("DUXROON_PERFORMER").toULongLong())
                             ext = p->field(QStringLiteral("ExternalPerformerId")).toByteArray();
                     std::printf("  external=%s\n", ext.toHex().constData());
                     QList<QByteArray> src;
                     for (const char *x : {"Wikipedia:ko", "Rovi-artists:en", "Wikipedia:en", "Wikipedia:ja"}) src << Args().str(QLatin1String(x)).data();
                     return Args().sooid(ext).int64(qEnvironmentVariable("DUXROON_PERFORMER").toULongLong()).str(QStringLiteral("biography")).collection(src).data();
                 });
    // Artist page OneBoxes for DUXROON_PERFORMER (PerformerLite from GetPerformerLite above).
    auto perfLite = [] {
        quint64 oid = 0;
        for (const RoonObject *p : s->graph().byType(QStringLiteral("PerformerLite")))
            if (p->field(QStringLiteral("PerformerId")).toULongLong() == qEnvironmentVariable("DUXROON_PERFORMER").toULongLong())
                oid = p->oid;
        return oid;
    };
    for (const auto &[m, ret] : QList<std::pair<QString, QString>>{
             {QStringLiteral("GetOneBoxSimilarPerformers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxPerformerRecommendedAlbums"), QStringLiteral("ResultCallback<PerformerRecommendedAlbums>")},
             {QStringLiteral("GetOneBoxPerformerNewReleases"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
             {QStringLiteral("GetOneBoxPerformerNotableBandMembers"), QStringLiteral("ResultCallback<DataList<PerformerLite>>")}})
        calls << lib(m, {QStringLiteral("PerformerLite"), QStringLiteral("Sooid"), ret}, [perfLite] { return Args().ref(perfLite()).sooid(s->profileId()).data(); });
    calls << lib(QStringLiteral("GetWork"), {QStringLiteral("long"), QStringLiteral("ResultCallback<Work>")},
                 [] { return Args().int64(qEnvironmentVariable("DUXROON_WORK").toLongLong()).data(); });
    // Artist Discography tab: BrowsePerformerAlbums(Profile, PerformerLite, AlbumBrowserSpec) for DUXROON_PERFORMER.
    calls << lib(QStringLiteral("BrowsePerformerAlbums"), {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("AlbumBrowserSpec"), QStringLiteral("ResultCallback<PerformerAlbumsBrowser>")},
                 [] {
                     quint64 lite = 0;
                     for (const RoonObject *p : s->graph().byType(QStringLiteral("PerformerLite")))
                         if (p->field(QStringLiteral("PerformerId")).toULongLong() == qEnvironmentVariable("DUXROON_PERFORMER").toULongLong()) lite = p->oid;
                     // DUXROON_DISCO_FILTER_FLAGS: comma list of bool AlbumBrowserFilter members to set (RequireInLibrary, ...).
                     QList<std::pair<QString, QVariant>> ff;
                     for (const QString &flag : qEnvironmentVariable("DUXROON_DISCO_FILTER_FLAGS").split(QLatin1Char(','), Qt::SkipEmptyParts))
                         ff.append({flag, true});
                     const QByteArray filter = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserFilter"), ff);
                     // DUXROON_DISCO_VERSION (default 2 like the official client), DUXROON_DISCO_LANGS (comma list -> LanguagePreferences).
                     // OrderingIsAscending false like the client's BuildSpec (a non-null bool); DUXROON_DISCO_ASC_NULL=1 leaves it out.
                     QList<std::pair<QString, QVariant>> f{{QStringLiteral("UiLanguage"), QStringLiteral("en")},
                          {QStringLiteral("DiscographyVersion"), qEnvironmentVariableIntValue("DUXROON_DISCO_VERSION") ? qEnvironmentVariableIntValue("DUXROON_DISCO_VERSION") : 2},
                          {QStringLiteral("Grouping"), QStringLiteral("Auto")}, {QStringLiteral("Ordering"), QStringLiteral("Popularity")},
                          {QStringLiteral("Filter"), filter}};
                     if (!qEnvironmentVariableIsSet("DUXROON_DISCO_ASC_NULL"))
                         f.append({QStringLiteral("OrderingIsAscending"), false});
                     // DUXROON_DISCO_FLAGS: comma list of bool spec members to set (IncludeHidden, DisableEquivalenceBasedDuplicateHandling).
                     for (const QString &flag : qEnvironmentVariable("DUXROON_DISCO_FLAGS").split(QLatin1Char(','), Qt::SkipEmptyParts))
                         f.append({flag, true});
                     if (qEnvironmentVariableIsSet("DUXROON_DISCO_LANGS")) {
                         const QStringList langs = qEnvironmentVariable("DUXROON_DISCO_LANGS").split(QLatin1Char(','));
                         BinaryWriter inner;
                         inner.flexInt(langs.size());
                         for (const QString &l : langs) inner.string(l);
                         BinaryWriter out;
                         out.integer(inner.size()).raw(inner.data());
                         f.append({QStringLiteral("LanguagePreferences"), out.data()});
                     }
                     const QByteArray spec = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserSpec"), f);
                     return Args().ref(profileObject()).ref(lite).raw(spec).data();
                 });
    // DUXROON_SEARCH_CHECK: after the run, every UnifiedSearch section with each item's source fields
    // (what the Library-only toggle filters on) and the Top* / TopLibrary* picks.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        if (!qEnvironmentVariableIsSet("DUXROON_SEARCH_CHECK") || !s) return;
        const ObjectGraph &g = s->graph();
        auto line = [&](const RoonObject *o) {
            if (!o) return QStringLiteral("(null)");
            QString name = o->str(QStringLiteral("Title"));
            if (name.isEmpty()) name = o->str(QStringLiteral("Name"));
            return QStringLiteral("%1 @%2 Source=%3 ContentSource=%4 LibraryAlbumId=%5 LibraryTrackId=%6 \"%7\"")
                .arg(o->typeName.section(QLatin1Char('.'), -1)).arg(o->oid).arg(show(o->field(QStringLiteral("Source"))))
                .arg(show(o->field(QStringLiteral("ContentSource")))).arg(show(o->field(QStringLiteral("LibraryAlbumId"))))
                .arg(show(o->field(QStringLiteral("LibraryTrackId")))).arg(name);
        };
        for (const RoonObject *res : g.byType(QStringLiteral("UnifiedSearchResults"))) {
            std::printf("== UnifiedSearchResults @%llu fields=%s\n", (unsigned long long)res->oid,
                        qPrintable(QStringList(res->fields.keys()).join(QLatin1Char(','))));
            for (const char *f : {"TopPerformer", "TopComposer", "TopAlbum", "TopTrack", "TopWork", "TopLibraryPerformer",
                                  "TopLibraryComposer", "TopLibraryAlbum", "TopLibraryTrack", "TopLibraryWork"})
                if (res->ref(QLatin1String(f))) std::printf("  %s -> %s\n", f, qPrintable(line(g.object(res->ref(QLatin1String(f))))));
            for (const char *f : {"Performers", "Composers", "Albums", "Tracks", "Works", "Playlists", "Tags", "Genres", "Channels", "Labels"}) {
                const RoonObject *l = g.object(res->ref(QLatin1String(f)));
                std::printf("  [%s] %s\n", f, l ? qPrintable(QStringLiteral("%1/%2").arg(l->items.size()).arg(l->count)) : "null");
                for (const RoonObject *it : g.resolveItems(l)) {
                    const RoonObject *versions = g.object(it->ref(QStringLiteral("Albums")) ? it->ref(QStringLiteral("Albums")) : it->ref(QStringLiteral("Tracks")));
                    if (!versions) { std::printf("    %s\n", qPrintable(line(it))); continue; }
                    std::printf("    versions:\n");
                    for (const RoonObject *v : g.resolveItems(versions)) std::printf("      %s\n", qPrintable(line(v)));
                }
            }
        }
    });
    // DUXROON_DISCO_CHECK: after the run, report each discography item's Album state.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        if (!qEnvironmentVariableIsSet("DUXROON_DISCO_CHECK") || !s) return;
        for (const RoonObject *grp : s->graph().byType(QStringLiteral("PerformerAlbumsGroup"))) {
            for (const RoonObject *item : s->graph().resolveItems(s->graph().object(grp->ref(QStringLiteral("Items"))))) {
                const QVariant a = item->field(QStringLiteral("Album"));
                const RoonObject *al = s->graph().object(item->ref(QStringLiteral("Album")));
                QStringList srcs;
                if (const RoonObject *sl = s->graph().object(item->ref(QStringLiteral("Sources"))))
                    for (const QVariant &x : sl->items) srcs << x.toString();
                std::printf("ITEM %s album-field-type=%s oid=%llu inGraph=%d id=%llu title=%s localized=%s sources=%s\n", qPrintable(grp->str(QStringLiteral("Type"))),
                            a.typeName(), (unsigned long long)item->ref(QStringLiteral("Album")), !!al,
                            al ? (unsigned long long)al->field(QStringLiteral("AlbumId")).toULongLong() : 0ULL,
                            al ? qPrintable(al->str(QStringLiteral("Title"))) : "-", al ? qPrintable(show(al->field(QStringLiteral("LocalizedTitle")))) : "-",
                            qPrintable(srcs.join(QLatin1Char(','))));
                if (const RoonObject *im = al ? s->graph().object(al->ref(QStringLiteral("Image"))) : nullptr)
                    std::printf("    image %s\n", qPrintable(im->str(QStringLiteral("Url"))));
                if (al && grp->str(QStringLiteral("Type")) == qEnvironmentVariable("DUXROON_DISCO_DUMP")) {
                    seen.clear();
                    dump(al->oid, 1, QStringLiteral("    "));
                }
            }
        }
    });
    // Genre page for DUXROON_GENRE (default Electronic): GetGenre(GetGenreParameters, string) and the
    // genre OneBoxes (string genre, Sooid profile) the client's genre_browser asks for.
    const auto genre = [] { return qEnvironmentVariable("DUXROON_GENRE", QStringLiteral("Electronic")); };
    calls << lib(QStringLiteral("GetGenre"), {QStringLiteral("GetGenreParameters"), QStringLiteral("string"), QStringLiteral("ResultCallback<Genre>")},
                 [genre] { return buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.GetGenreParameters"), {}) + Args().str(genre()).data(); });
    for (const auto &[m, ret] : QList<std::pair<QString, QString>>{
             {QStringLiteral("GetOneBoxGenreNewReleases"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
             {QStringLiteral("GetOneBoxGenreTopPerformers"), QStringLiteral("ResultCallback<DataList<PerformerLite>>")},
             {QStringLiteral("GetOneBoxGenreTopAlbums"), QStringLiteral("ResultCallback<DataList<AlbumLite>>")},
             {QStringLiteral("GetOneBoxGenreTopTracks"), QStringLiteral("ResultCallback<DataList<TrackLite>>")},
             {QStringLiteral("GetOneBoxGenreRecommendedAlbums"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
             {QStringLiteral("GetOneBoxGenreRecommendedPerformers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxGenreTopComposers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")}})
        calls << lib(m, {QStringLiteral("string"), QStringLiteral("Sooid"), ret}, [genre] { return Args().str(genre()).sooid(s->profileId()).data(); });
    // What the official client actually asks for on the genre page: the Localized new releases
    // (ContentPreferences joined by ","), RecommendedPerformers with LanguagePreferences, and the
    // genre editor's GetGenreEditInfo (read-only; the Edit dialog's starting values).
    calls << lib(QStringLiteral("GetOneBoxGenreNewReleasesLocalized"), {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<AlbumWithExtras>>")},
                 [genre] { return Args().str(genre()).sooid(s->profileId()).str(QStringLiteral("Wikipedia:ko,Rovi-albums:en,Wikipedia:en,Wikipedia:ja")).data(); })
          << lib(QStringLiteral("GetOneBoxGenreRecommendedPerformers"), {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("IList<string>"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
                 [genre] {
                     QList<QByteArray> langs;
                     for (const char *x : {"en", "ko", "ja"}) langs << Args().str(QLatin1String(x)).data();
                     return Args().str(genre()).sooid(s->profileId()).collection(langs).data();
                 })
          << lib(QStringLiteral("GetGenreEditInfo"), {QStringLiteral("string"), QStringLiteral("ResultCallback<GenreEditInfo>")},
                 [genre] { return Args().str(genre()).data(); });
    // Folders: Library::GetFolderBrowserToplevel(Sooid) -> {RootFolders, FavoriteFolders};
    // then FolderPages below runs VirtualFolderItemQuery on a root folder and drills
    // DUXROON_FOLDER_DRILL levels into its first subfolder.
    calls << lib(QStringLiteral("GetFolderBrowserToplevel"), {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<FolderBrowserToplevel>")}, sooid);
    calls << Call{QStringLiteral("FolderPages"), QStringLiteral("FolderPages"), {}, [] { return QByteArray(); }};
    // GetFolder(Guid locationid, string relativepath): a folder by its ContentLocation
    // (the first root's location, DUXROON_FOLDER_PATH relative to it; "" = the root).
    calls << lib(QStringLiteral("GetFolder"), {QStringLiteral("Guid"), QStringLiteral("string"), QStringLiteral("ResultCallback<Folder>")},
                 [] {
                     QByteArray loc;
                     for (const RoonObject *f : s->graph().byType(QStringLiteral("Folder")))
                         if (loc.isEmpty()) loc = f->field(QStringLiteral("ContentLocation")).toMap().value(QStringLiteral("LocationId")).toByteArray();
                     std::printf("  location=%s path=%s\n", loc.toHex().constData(), qPrintable(qEnvironmentVariable("DUXROON_FOLDER_PATH")));
                     if (loc.size() != 16) loc = QByteArray(16, '\0');
                     return Args().raw(loc).str(qEnvironmentVariable("DUXROON_FOLDER_PATH")).data();
                 });
    // Track ⋯ "View file info…": GetExtendedTrackInfo(TrackIds, Display).
    calls << lib(QStringLiteral("GetExtendedTrackInfo"), {QStringLiteral("IEnumerable<long>"), QStringLiteral("ExtendedTrackInfoIntent"), QStringLiteral("ResultCallback<IList<ExtendedTrackInfo>>")},
                 [] {
                     QList<QByteArray> ids;
                     for (const RoonObject *t : s->graph().byType(QStringLiteral("Track")))
                         if (ids.size() < 2 && t->field(QStringLiteral("TrackId")).isValid()) {
                             std::printf("  track %s id=%llu source=%s\n", qPrintable(t->str(QStringLiteral("Title"))), t->field(QStringLiteral("TrackId")).toULongLong(),
                                         qPrintable(show(t->field(QStringLiteral("Source")))));
                             ids << BinaryWriter().flexLong(t->field(QStringLiteral("TrackId")).toULongLong()).data();
                         }
                     return Args().collection(ids).enumValue(0).data();
                 });
    // Work page for DUXROON_WORK: GetWorkLite(long) -> GetWork(WorkBase), the All recordings browsers
    // and the work OneBoxes. Composer page for DUXROON_PERFORMER: BrowsePerformerWorks + composer OneBoxes.
    auto workLite = [] {
        for (const RoonObject *w : s->graph().byType(QStringLiteral("WorkLite")))
            if (w->field(QStringLiteral("WorkId")).toLongLong() == qEnvironmentVariable("DUXROON_WORK").toLongLong()) return w->oid;
        return quint64(0);
    };
    calls << lib(QStringLiteral("GetWorkLite"), {QStringLiteral("long"), QStringLiteral("ResultCallback<WorkLite>")},
                 [] { return Args().int64(qEnvironmentVariable("DUXROON_WORK").toLongLong()).data(); })
          << lib(QStringLiteral("GetWorkFull"), {QStringLiteral("WorkBase"), QStringLiteral("ResultCallback<Work>")},
                 [workLite] { return Args().ref(workLite()).data(); });
    calls << lib(QStringLiteral("BrowseWorkTracks"), {QStringLiteral("Profile"), QStringLiteral("WorkLite"), QStringLiteral("TrackBrowserSpec"), QStringLiteral("ResultCallback<WorkTracksBrowser>")},
                 [workLite] {
                     const QByteArray filter = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.TrackBrowserFilter"),
                                                           {{QStringLiteral("RequireIsCompletePerformance"), !qEnvironmentVariableIsSet("DUXROON_INCOMPLETE")}});
                     const QByteArray spec = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.TrackBrowserSpec"),
                         {{QStringLiteral("UiLanguage"), QStringLiteral("en")}, {QStringLiteral("Ordering"), QStringLiteral("Popularity")}, {QStringLiteral("Filter"), filter}});
                     return Args().ref(profileObject()).ref(workLite()).raw(spec).data();
                 })
          << lib(QStringLiteral("BrowseWorkAlbums"), {QStringLiteral("Profile"), QStringLiteral("WorkLite"), QStringLiteral("AlbumBrowserSpec"), QStringLiteral("ResultCallback<WorkAlbumsBrowser>")},
                 [workLite] {
                     const QByteArray filter = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserFilter"), {});
                     const QByteArray spec = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumBrowserSpec"),
                         {{QStringLiteral("UiLanguage"), QStringLiteral("en")}, {QStringLiteral("DiscographyVersion"), 1},
                          {QStringLiteral("Ordering"), QStringLiteral("Popularity")}, {QStringLiteral("Filter"), filter}});
                     return Args().ref(profileObject()).ref(workLite()).raw(spec).data();
                 });
    for (const auto &[m, ret] : QList<std::pair<QString, QString>>{
             {QStringLiteral("GetOneBoxWorkTopPerformers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxWorkTopTracks"), QStringLiteral("ResultCallback<DataList<TrackLite>>")},
             {QStringLiteral("GetOneBoxWorkMoreForm"), QStringLiteral("ResultCallback<OneBox_WorksByForm>")},
             {QStringLiteral("GetOneBoxWorkTopConductors"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxWorkTopEnsembles"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")}})
        calls << lib(m, {QStringLiteral("WorkLite"), QStringLiteral("Sooid"), ret}, [workLite] { return Args().ref(workLite()).sooid(s->profileId()).data(); });
    for (const auto &[m, ret] : QList<std::pair<QString, QString>>{
             {QStringLiteral("GetOneBoxComposerTopWorks"), QStringLiteral("ResultCallback<DataList<WorkLite>>")},
             {QStringLiteral("GetOneBoxComposerWorksByForm"), QStringLiteral("ResultCallback<DataList<OneBox_WorksByForm>>")},
             {QStringLiteral("GetOneBoxSimilarComposers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxComposerTopConductors"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxComposerTopPerformers"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxComposerTopEnsembles"), QStringLiteral("ResultCallback<DataList<PerformerWithExtras>>")},
             {QStringLiteral("GetOneBoxComposerTopPerformances"), QStringLiteral("ResultCallback<DataList<TrackLite>>")}})
        calls << lib(m, {QStringLiteral("PerformerLite"), QStringLiteral("Sooid"), ret}, [perfLite] { return Args().ref(perfLite()).sooid(s->profileId()).data(); });
    calls << lib(QStringLiteral("BrowsePerformerWorks"), {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("WorkBrowserSpec"), QStringLiteral("ResultCallback<PerformerWorksBrowser>")},
                 [perfLite] {
                     const QByteArray filter = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.WorkBrowserFilter"),
                                                           {{QStringLiteral("RequireInLibrary"), qEnvironmentVariableIsSet("DUXROON_LIBONLY")}});
                     QList<std::pair<QString, QVariant>> fields{{QStringLiteral("Ordering"), qEnvironmentVariable("DUXROON_WORKS_ORDER", QStringLiteral("Popularity"))}, {QStringLiteral("Filter"), filter}};
                     if (qEnvironmentVariableIsSet("DUXROON_CATALOG"))
                         fields.append({QStringLiteral("CatalogNumberingSystem"), qEnvironmentVariable("DUXROON_CATALOG")});
                     const QByteArray spec = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.WorkBrowserSpec"), fields);
                     return Args().ref(profileObject()).ref(perfLite()).raw(spec).data();
                 });
    // Tags page (read-only): TagQuery(Sooid, TagQueryCriteria) as Roon's TagBrowser sends it, for
    // each ordering with Shared Tags on, then off; GetAllTagLites; GetTag(Profile, Sooid) on a
    // made-up id (expects NotFound); the Broker object (its BrokerId goes into PlaySwim).
    auto tagQuery = [](int ordering, int direction, bool shared, const QString &filter = {}) {
        return [ordering, direction, shared, filter] {
            return tagQueryCall(s->remoting(), s->profileId(), ordering, direction, s->profileId(), shared, filter).args;
        };
    };
    const QStringList tq{QStringLiteral("Sooid"), QStringLiteral("TagQueryCriteria"), QStringLiteral("ResultCallback<Query<Tag>>")};
    calls << lib(QStringLiteral("TagQuery"), tq, tagQuery(0, 1, true)) << lib(QStringLiteral("TagQuery"), tq, tagQuery(1, 2, true))
          << lib(QStringLiteral("TagQuery"), tq, tagQuery(2, 2, true)) << lib(QStringLiteral("TagQuery"), tq, tagQuery(0, 1, false))
          << lib(QStringLiteral("TagQuery"), tq, tagQuery(0, 1, true, QStringLiteral("夜")))
          << lib(QStringLiteral("GetAllTagLites"), {QStringLiteral("Profile"), QStringLiteral("ResultCallback<DataList<TagLite>>")},
                 [] { return Args().ref(profileObject()).data(); })
          << lib(QStringLiteral("GetTag"), getTagCall(0, {}).paramTypes,
                 [] { return getTagCall(profileObject(), QByteArray::fromHex("0b00000000000000000000000000000001")).args; });
    // TIDAL browser shelves (Roon's desktoptidal.broo): Tidal::Get<X>(int offset, int count, cb<PartialList<T>>),
    // GetGenres/GetMoods (cb<IList<TidalGenre|TidalMood>>), and the genre/mood pages (struct first).
    for (const auto &[m, of] : QList<std::pair<QString, QString>>{
             {QStringLiteral("GetDailyMixes"), QStringLiteral("Playlist")}, {QStringLiteral("GetNewTracks"), QStringLiteral("TrackLite")},
             {QStringLiteral("GetNewAlbums"), QStringLiteral("AlbumLite")}, {QStringLiteral("GetPopularPlaylists"), QStringLiteral("Playlist")},
             {QStringLiteral("GetHistoryMixes"), QStringLiteral("Playlist")}, {QStringLiteral("GetRecentlyUpdatedPlaylists"), QStringLiteral("Playlist")},
             {QStringLiteral("GetForgottenFavoritePlaylists"), QStringLiteral("Playlist")},
             {QStringLiteral("GetHiResHeadphoneClassicsPlaylists"), QStringLiteral("Playlist")}, {QStringLiteral("GetRecommendedAlbums"), QStringLiteral("AlbumLite")},
             {QStringLiteral("GetRecommendedPlaylists"), QStringLiteral("Playlist")}, {QStringLiteral("GetRecommendedTracks"), QStringLiteral("TrackLite")},
             {QStringLiteral("GetTopAlbums"), QStringLiteral("AlbumLite")}, {QStringLiteral("GetTopTracks"), QStringLiteral("TrackLite")},
             {QStringLiteral("GetRisingAlbums"), QStringLiteral("AlbumLite")}, {QStringLiteral("GetRisingTracks"), QStringLiteral("TrackLite")},
             {QStringLiteral("GetNewPlaylists"), QStringLiteral("Playlist")}, {QStringLiteral("GetExclusivePlaylists"), QStringLiteral("Playlist")},
             {QStringLiteral("GetEssentialPlaylists"), QStringLiteral("Playlist")}, {QStringLiteral("GetMastersPlaylists"), QStringLiteral("Playlist")},
             {QStringLiteral("GetFavoriteArtists"), QStringLiteral("PerformerLite")}, {QStringLiteral("GetFavoriteAlbums"), QStringLiteral("AlbumLite")},
             {QStringLiteral("GetFavoriteTracks"), QStringLiteral("TrackLite")}})
        calls << Call{QStringLiteral("Tidal"), m, {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback<PartialList<%1>>").arg(of)},
                      [] { return Args().integer(0).integer(qEnvironmentVariableIntValue("DUXROON_TIDAL_COUNT") ? qEnvironmentVariableIntValue("DUXROON_TIDAL_COUNT") : 10).data(); }};
    calls << Call{QStringLiteral("Tidal"), QStringLiteral("GetGenres"), {QStringLiteral("ResultCallback<IList<TidalGenre>>")}, [] { return QByteArray(); }}
          << Call{QStringLiteral("Tidal"), QStringLiteral("GetMoods"), {QStringLiteral("ResultCallback<IList<TidalMood>>")}, [] { return QByteArray(); }};
    for (const auto &[m, of] : QList<std::pair<QString, QString>>{{QStringLiteral("GetGenrePlaylists"), QStringLiteral("Playlist")},
                                                                {QStringLiteral("GetGenreAlbums"), QStringLiteral("AlbumLite")},
                                                                {QStringLiteral("GetGenreTracks"), QStringLiteral("TrackLite")}})
        calls << Call{QStringLiteral("Tidal"), m, {QStringLiteral("TidalGenre"), QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback<PartialList<%1>>").arg(of)},
                      [] { return buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.TidalGenre"), {{QStringLiteral("Name"), tidalGenre.first}, {QStringLiteral("Path"), tidalGenre.second}})
                                  + Args().integer(0).integer(10).data(); }};
    calls << Call{QStringLiteral("Tidal"), QStringLiteral("GetMoodPlaylists"), {QStringLiteral("TidalMood"), QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback<PartialList<Playlist>>")},
                  [] { return buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.TidalMood"), {{QStringLiteral("Name"), tidalMood.first}, {QStringLiteral("Path"), tidalMood.second}})
                              + Args().integer(0).integer(10).data(); }};
    calls << Call{QStringLiteral("Group"), QStringLiteral("Load"), {}, [] { return QByteArray(); }};
    // Read-only: the Playlists service object (Supports* flags, RootFolder) and the playlists' fields.
    calls << Call{QStringLiteral("Dump"), QStringLiteral("PlaylistsDump"), {}, [] { return QByteArray(); }};
    // Read-only: every playlist folder (type, Roon folder or not, count, parent) and each service's LoginStatus.
    calls << Call{QStringLiteral("Dump"), QStringLiteral("FoldersDump"), {}, [] { return QByteArray(); }};
    // Album page for DUXROON_ALBUM: GetAlbumLite(long) -> GetAlbum(AlbumBase) -> Album::GetWorkCounts(All, onlyComplete)
    // (official client AlbumDetail: the ◉N per track = TotalCount / LibraryCount, *Complete* when asked).
    auto albumLiteOid = [] {
        for (const RoonObject *a : s->graph().byType(QStringLiteral("AlbumLite")))
            if (a->field(QStringLiteral("AlbumId")).toULongLong() == qEnvironmentVariable("DUXROON_ALBUM").toULongLong()) return a->oid;
        return quint64(0);
    };
    calls << lib(QStringLiteral("GetAlbumLite"), {QStringLiteral("long"), QStringLiteral("ResultCallback<AlbumLite>")},
                 [] { return Args().int64(qEnvironmentVariable("DUXROON_ALBUM").toULongLong()).data(); })
          << lib(QStringLiteral("GetAlbum"), {QStringLiteral("AlbumBase"), QStringLiteral("ResultCallback<Album>")},
                 [albumLiteOid] { return Args().ref(albumLiteOid()).data(); })
          << Call{QStringLiteral("AlbumObj"), QStringLiteral("GetWorkCounts"), {}, [] { return QByteArray(); }};
    // DUXROON_PERFORMER_IMAGES=1: at exit, one line per performer: counts + Avatar/Photo image keys.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        if (!qEnvironmentVariableIsSet("DUXROON_PERFORMER_IMAGES") || !s) return;
        const ObjectGraph &g = s->graph();
        auto key = [&](const RoonObject *p, const char *f) {
            const RoonObject *im = g.object(p->ref(QLatin1String(f)));
            static const QRegularExpression re(QStringLiteral("^broker:///image/([^.]+)\\."));
            const auto m = re.match(im ? im->str(QStringLiteral("Url")) : QString());
            return m.hasMatch() ? m.captured(1) : QStringLiteral("-");
        };
        for (const RoonObject *p : g.byType(QStringLiteral("PerformerLite")))
            std::printf("PERF\t%s\t%s\t%s\t%s\t%s\t%s\n", qPrintable(p->str(QStringLiteral("Name"))),
                        qPrintable(show(p->field(QStringLiteral("AvatarCount")))), qPrintable(show(p->field(QStringLiteral("PhotoCount")))),
                        qPrintable(show(p->field(QStringLiteral("HasLegacyImage")))), qPrintable(key(p, "Avatar")), qPrintable(key(p, "Photo")));
    });
    // DUXROON_IMAGE_SCAN=key1,key2: at exit, print every object that points at an Image whose Url has the key.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        if (!qEnvironmentVariableIsSet("DUXROON_IMAGE_SCAN") || !s) return;
        const ObjectGraph &g = s->graph();
        for (const QString &key : qEnvironmentVariable("DUXROON_IMAGE_SCAN").split(QLatin1Char(','))) {
            QSet<quint64> images;
            for (quint64 oid : g.allOids())
                if (const RoonObject *o = g.object(oid); o && o->str(QStringLiteral("Url")).contains(key)) {
                    images.insert(oid);
                    std::printf("IMAGE %s @%llu %s url=%s\n", qPrintable(key), (unsigned long long)oid, qPrintable(o->typeName), qPrintable(o->str(QStringLiteral("Url"))));
                    QStringList keys = o->fields.keys();
                    keys.sort();
                    for (const QString &k : keys) std::printf("    %s = %s\n", qPrintable(k), qPrintable(show(o->fields.value(k))));
                }
            std::function<bool(const QVariant &)> hits = [&](const QVariant &v) {
                if (v.metaType() == QMetaType::fromType<ObjRef>()) return images.contains(v.value<ObjRef>().oid);
                if (v.metaType() == QMetaType::fromType<QVariantMap>()) { for (const QVariant &x : v.toMap()) if (hits(x)) return true; }
                if (v.metaType() == QMetaType::fromType<QVariantList>()) { for (const QVariant &x : v.toList()) if (hits(x)) return true; }
                return false;
            };
            for (quint64 oid : g.allOids()) {
                const RoonObject *o = g.object(oid);
                if (!o) continue;
                for (auto it = o->fields.cbegin(); it != o->fields.cend(); ++it)
                    if (hits(it.value())) {
                        std::printf("REF %s <- %s @%llu .%s\n", qPrintable(key), qPrintable(o->typeName), (unsigned long long)oid, qPrintable(it.key()));
                        seen.clear();
                        dump(oid, 1, QStringLiteral("    "));
                    }
                for (const QVariant &x : o->items)
                    if (hits(x)) std::printf("REF %s <- item of %s @%llu\n", qPrintable(key), qPrintable(o->typeName), (unsigned long long)oid);
            }
        }
    });
    int next = 0;
    std::function<void()> run = [&] {
        while (next < calls.size() && !only.isEmpty() && !only.contains(calls.at(next).method)) ++next;
        if (next >= calls.size()) {
            const RoonObject *libObj = s->graph().first(QStringLiteral("Library"));
            std::printf("== Library service counts\n");
            for (const char *f : {"AlbumCount", "TrackCount", "PerformerCount", "MainPerformerCount", "ComposerCount", "ClassicalComposerCount", "WorkCount", "MqaPreference", "PreferEditedVersions"})
                std::printf("  %s = %s\n", f, libObj ? qPrintable(show(libObj->field(QLatin1String(f)))) : "?");
            // DUXROON_HOLD=<s>: keep the session (and its image keys) alive a while.
            QTimer::singleShot(qEnvironmentVariableIntValue("DUXROON_HOLD") * 1000, [] { QCoreApplication::exit(0); });
            return;
        }
        const Call c = calls.at(next++);
        std::printf("== %s::%s\n", qPrintable(c.service), qPrintable(c.method));
        if (c.service == QLatin1String("AlbumObj")) {
            quint64 album = 0;
            for (const RoonObject *a : s->graph().byType(QStringLiteral("Album")))
                if (a->field(QStringLiteral("AlbumId")).toULongLong() == qEnvironmentVariable("DUXROON_ALBUM").toULongLong()) album = a->oid;
            const bool complete = qEnvironmentVariable("DUXROON_ONLY_COMPLETE", QStringLiteral("1")) == QLatin1String("1");
            // catalog: Album::GetWorkCounts(GetWorkCountsMode, bool, ResultCallback<DataList<WorkCounts>>); All = 1.
            s->call(album, QStringLiteral("Album"), QStringLiteral("GetWorkCounts"),
                    {QStringLiteral("GetWorkCountsMode"), QStringLiteral("bool"), QStringLiteral("ResultCallback<DataList<WorkCounts>>")},
                    Args().enumValue(1).boolean(complete).data(), [&run](const CallResult &r) {
                std::printf("  GetWorkCounts -> %s\n", r.success ? "Success" : qPrintable(r.status));
                QTimer::singleShot(2500, [r, &run] {
                    const QVariant v = s->graph().decodeReturnValue(r.payload);
                    std::printf("  -> %s\n", qPrintable(show(v)));
                    const RoonObject *list = s->graph().object(v.value<ObjRef>().oid);
                    for (const QVariant &it : list ? list->items : QVariantList{}) {
                        const QVariantMap m = it.toMap();
                        const RoonObject *w = s->graph().object(m.value(QStringLiteral("Work")).value<ObjRef>().oid);
                        std::printf("  WORK %s lib=%d total=%d libComplete=%d totalComplete=%d workPerfCount=%s\n",
                                    w ? qPrintable(w->str(QStringLiteral("Title"))) : qPrintable(show(m.value(QStringLiteral("Work")))),
                                    m.value(QStringLiteral("LibraryCount")).toInt(), m.value(QStringLiteral("TotalCount")).toInt(),
                                    m.value(QStringLiteral("LibraryCompleteCount")).toInt(), m.value(QStringLiteral("TotalCompleteCount")).toInt(),
                                    w ? qPrintable(show(w->field(QStringLiteral("PerformanceCount")))) : "-");
                    }
                    run();
                });
            }, 20000);
            return;
        }
        if (c.service == QLatin1String("FolderPages")) {
            // Storage locations: what a root folder's breadcrumb is built from.
            for (const RoonObject *l : s->graph().byType(QStringLiteral("Location")))
                std::printf("  Location @%llu id=%s Name=%s DisplayName=%s FocusDisplayName=%s Type=%s Category=%s\n", (unsigned long long)l->oid,
                            l->field(QStringLiteral("LocationId")).toByteArray().toHex().constData(), qPrintable(l->str(QStringLiteral("Name"))),
                            qPrintable(l->str(QStringLiteral("DisplayName"))), qPrintable(l->str(QStringLiteral("FocusDisplayName"))),
                            qPrintable(show(l->field(QStringLiteral("Type")))), qPrintable(show(l->field(QStringLiteral("Category")))));
            for (const RoonObject *l : s->graph().byType(QStringLiteral("Location")))
                if (l->field(QStringLiteral("Category")).toInt() == 100) dump(l->ref(QStringLiteral("Config")), 4, QStringLiteral("  "));
            quint64 folder = 0;
            for (const RoonObject *f : s->graph().byType(QStringLiteral("Folder")))
                if (!folder) folder = f->oid;
            auto levels = std::make_shared<int>(qEnvironmentVariableIntValue("DUXROON_FOLDER_DRILL"));
            auto query = std::make_shared<std::function<void(quint64)>>();
            *query = [levels, query, &run](quint64 folderOid) {
                const RoonObject *fo = s->graph().object(folderOid);
                std::printf("  -- VirtualFolderItemQuery on @%llu %s\n", (unsigned long long)folderOid, fo ? qPrintable(fo->str(QStringLiteral("PathName"))) : "?");
                const QByteArray ordering = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.FolderItemQueryOrdering"),
                    {{QStringLiteral("Ordering"), 1}, {QStringLiteral("Direction"), 1}});
                const QByteArray crit = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.FolderItemQueryCriteria"),
                    {{QStringLiteral("Ordering"), ordering}, {QStringLiteral("UiLanguage"), QStringLiteral("en")}});
                const QByteArray params = buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.VirtualQueryParameters"), {{QStringLiteral("PageSize"), 100}});
                s->call(s->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("VirtualFolderItemQuery"),
                        {QStringLiteral("Sooid"), QStringLiteral("Folder"), QStringLiteral("FolderItemQueryCriteria"), QStringLiteral("VirtualQueryParameters"),
                         QStringLiteral("ResultCallback<VirtualFolderItemQuery>")},
                        Args().sooid(s->profileId()).ref(folderOid).raw(crit).raw(params).data(), [levels, query, &run](const CallResult &r) {
                    if (!r.success) { std::printf("  FAILED: %s\n", qPrintable(r.status)); run(); return; }
                    BinaryReader rd(r.payload);
                    const quint64 q = rd.flexLong();
                    s->retain(q);
                    dump(q, 1, QStringLiteral("  "));
                    auto conn = std::make_shared<QMetaObject::Connection>();
                    *conn = QObject::connect(&s->graph(), &ObjectGraph::eventReceived, [q, conn, levels, query, &run](quint64 oid, const QString &name, const QByteArray &a) {
                        if (oid != q || !name.endsWith(QLatin1String("::Page"))) return;
                        QObject::disconnect(*conn);
                        BinaryReader er(a);
                        const int page = er.integer();
                        er.flexInt();
                        const quint32 n = er.flexInt();
                        QList<quint64> els;
                        for (quint32 i = 0; i < n && er.ok(); ++i) els.append(er.flexLong());
                        std::printf("  Page %d: %u elements\n", page, n);
                        QTimer::singleShot(2500, [els, levels, query, &run] {
                            quint64 sub = 0;
                            int shown = 0;
                            for (quint64 e : els) {
                                const RoonObject *el = s->graph().object(e);
                                const quint64 d = el ? el->ref(QStringLiteral("Data")) : 0;
                                const RoonObject *data = s->graph().object(d);
                                if (data && data->typeName.endsWith(QLatin1String(".Folder")) && !sub) sub = d;
                                if (shown++ < 4 || (data && !data->typeName.endsWith(QLatin1String(".Folder")) && shown < 8)) dump(e, 3, QStringLiteral("    "));
                            }
                            if (sub && (*levels)-- > 0) (*query)(sub);
                            else run();
                        });
                    });
                    s->call(q, QStringLiteral("VirtualFolderItemQuery"), QStringLiteral("RetainPage"), {QStringLiteral("int"), QStringLiteral("ResultCallback")},
                            Args().integer(0).data(), [](const CallResult &rr) { std::printf("  RetainPage -> %s\n", rr.success ? "Success" : qPrintable(rr.status)); }, 20000);
                }, 20000);
            };
            if (!folder) { std::printf("  no Folder objects\n"); run(); return; }
            (*query)(folder);
            return;
        }
        if (c.method == QLatin1String("FoldersDump")) {
            const ObjectGraph &g = s->graph();
            for (const RoonObject *f : g.byType(QStringLiteral("PlaylistFolder"))) {
                const RoonObject *par = g.object(f->ref(QStringLiteral("Parent")));
                std::printf("  folder @%llu name=%s type=%d roon=%d total=%d deleted=%d parent=%s playlists=%lld children=%lld\n",
                            (unsigned long long)f->oid, qPrintable(f->str(QStringLiteral("Name"))), f->field(QStringLiteral("FolderType")).toInt(),
                            f->field(QStringLiteral("IsRoonFolder")).toBool(), f->field(QStringLiteral("TotalPlaylistCount")).toInt(),
                            f->field(QStringLiteral("IsDeleted")).toBool(), par ? qPrintable(par->str(QStringLiteral("Name"))) : "-",
                            qlonglong(g.resolveItems(g.object(f->ref(QStringLiteral("Playlists")))).size()),
                            qlonglong(g.resolveItems(g.object(f->ref(QStringLiteral("Children")))).size()));
            }
            for (const char *svc : {"Tidal", "Qobuz", "KKBox", "Nugs"})
                if (const RoonObject *o = g.first(QLatin1String(svc)))
                    std::printf("  %s LoginStatus=%s\n", svc, qPrintable(show(o->field(QStringLiteral("LoginStatus")))));
            if (const RoonObject *pl = g.first(QStringLiteral("Playlists")))
                if (const RoonObject *all = g.object(pl->ref(QStringLiteral("AllPlaylists"))))
                    std::printf("  AllPlaylists fields=%s count=%d items=%lld\n", qPrintable(QStringList(all->fields.keys()).join(QLatin1Char(','))),
                                all->count, qlonglong(all->items.size()));
            QTimer::singleShot(0, run);
            return;
        }
        if (c.service == QLatin1String("Dump")) {
            if (const RoonObject *svc = s->graph().first(QStringLiteral("Playlists")))
                dump(svc->oid, 3, QStringLiteral("  "));
            QTimer::singleShot(0, run);
            return;
        }
        if (c.service == QLatin1String("Group")) {
            // Browser<TSelf, TItem>::Load(int offset, int count, ResultCallback) on each discography group.
            const QString iface = QStringLiteral("PerformerAlbumsGroup");   // catalog: PerformerAlbumsGroup::Load(int, int, Base.ResultCallback)
            for (const RoonObject *grp : s->graph().byType(QStringLiteral("PerformerAlbumsGroup")))
                s->call(grp->oid, iface, QStringLiteral("Load"), {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")},
                        Args().integer(0).integer(100).data(), [t = grp->str(QStringLiteral("Type"))](const CallResult &r) {
                    std::printf("  Load %s -> %s\n", qPrintable(t), r.success ? "Success" : qPrintable(r.status));
                }, 20000);
            QTimer::singleShot(5000, run);
            return;
        }
        s->call(s->serviceOid(c.service), c.service, c.method == QLatin1String("GetWorkFull") ? QStringLiteral("GetWork") : c.method, c.types, c.args(), [&run, c](const CallResult &r) {
            if (!r.success) {
                std::printf("  FAILED: %s\n", qPrintable(r.status));
                QTimer::singleShot(200, run);
                return;
            }
            // Give pushed objects a moment to land, then dump (DUXROON_TIDAL_WAIT ms for TIDAL shelves).
            QTimer::singleShot(c.service == QLatin1String("Tidal") && qEnvironmentVariableIntValue("DUXROON_TIDAL_WAIT") ? qEnvironmentVariableIntValue("DUXROON_TIDAL_WAIT") : 2500, [r, c, &run] {
                if (c.service == QLatin1String("Tidal")) {
                    if (c.method == QLatin1String("GetGenres") || c.method == QLatin1String("GetMoods")) {
                        const QVariantList l = s->graph().decodeListReturn(r.payload);
                        std::printf("  %lld entries\n", qlonglong(l.size()));
                        for (const QVariant &e : l)
                            std::printf("  - %s\n", qPrintable(show(e)));
                        if (!l.isEmpty()) {
                            const QVariantMap m0 = l.first().toMap();
                            (c.method == QLatin1String("GetGenres") ? tidalGenre : tidalMood) = std::make_pair(m0.value(QStringLiteral("Name")).toString(), m0.value(QStringLiteral("Path")).toString());
                        }
                        run();
                        return;
                    }
                    const QVariant v = s->graph().decodeReturnValue(r.payload);
                    QVariantMap root = v.toMap();
                    if (v.metaType() == QMetaType::fromType<ObjRef>())
                        if (const RoonObject *o = s->graph().object(v.value<ObjRef>().oid))
                            for (auto it = o->fields.cbegin(); it != o->fields.cend(); ++it) root.insert(it.key(), it.value());
                    std::printf("  TotalCount=%s keys=%s\n", qPrintable(show(root.value(QStringLiteral("TotalCount")))), qPrintable(QStringList(root.keys()).join(QLatin1Char(','))));
                    QList<quint64> refs;
                    const QVariant items = root.value(QStringLiteral("Items"));
                    if (items.metaType() == QMetaType::fromType<ObjRef>()) {
                        for (const RoonObject *o : s->graph().resolveItems(s->graph().object(items.value<ObjRef>().oid))) refs << o->oid;
                    } else if (items.metaType() == QMetaType::fromType<QByteArray>()) {
                        BinaryReader rd(items.toByteArray());
                        const quint32 n = rd.flexInt();
                        for (quint32 i = 0; i < n && rd.ok(); ++i) refs << rd.flexLong();
                    }
                    std::printf("  %lld items\n", qlonglong(refs.size()));
                    for (quint64 oid : std::as_const(refs))
                        s->retain(oid);   // hold them like the app does
                    int shown = 0;
                    for (quint64 oid : refs) {
                        if (shown++ < qMax(2, qEnvironmentVariableIntValue("DUXROON_TIDAL_SHOW"))) { seen.clear(); seen.insert(3); dump(oid, qEnvironmentVariableIntValue("DUXROON_TIDAL_DEPTH") ? qEnvironmentVariableIntValue("DUXROON_TIDAL_DEPTH") : 2, QStringLiteral("    ")); }
                        else if (const RoonObject *o = s->graph().object(oid)) std::printf("    . %s\n", qPrintable(o->str(QStringLiteral("Title")) + o->str(QStringLiteral("Name"))));
                    }
                    run();
                    return;
                }
                // IList<T> returns come inline: int(bodyLen) + flexInt(n) + n refs (like Queue::GetItems).
                if (qEnvironmentVariableIsSet("DUXROON_ILIST")) {
                    std::printf("  payload %s\n", r.payload.toHex().left(80).constData());
                    BinaryReader rd(r.payload);
                    rd.integer();
                    const quint32 n = rd.flexInt();
                    for (quint32 i = 0; i < n && rd.ok(); ++i)
                        dump(rd.flexLong(), 3, QStringLiteral("  "));
                    run();
                    return;
                }
                const QVariant v = s->graph().decodeReturnValue(r.payload);
                if (v.metaType() == QMetaType::fromType<ObjRef>())
                    s->retain(v.value<ObjRef>().oid);   // hold it like the app does (the sweep would drop it)
                std::printf("  -> %s\n", qPrintable(show(v)));
                if (c.report) {
                    c.report(v);
                } else if (v.metaType() == QMetaType::fromType<ObjRef>())
                    dump(v.value<ObjRef>().oid, qEnvironmentVariableIsSet("DUXROON_DEPTH") ? qEnvironmentVariableIntValue("DUXROON_DEPTH") : 4, QStringLiteral("  "));
                else
                    for (const QVariant &f : v.toMap())
                        if (f.metaType() == QMetaType::fromType<ObjRef>())
                            dump(f.value<ObjRef>().oid, 3, QStringLiteral("  "));
                run();
            });
        }, 20000);
    };
    // "Focus": Library::GetAlbumQueryInfo (read-only) with each Focus value's criteria,
    // FilteredTotalCount per case, then one View more list's raw reply.
    std::function<void()> focus = [&] {
        struct Case { QString label; QVariantList filters; QVariantMap modes; };
        auto f = [](const char *col, const QString &id, bool ex = false) {
            return QVariant(QVariantMap{{QStringLiteral("column"), QLatin1String(col)}, {QStringLiteral("id"), id}, {QStringLiteral("exclude"), ex}});
        };
        auto cases = std::make_shared<QList<Case>>();
        auto name = [](const RoonObject &o) { return o.str(QStringLiteral("Name")); };
        auto info = [](const QList<std::pair<QString, QVariant>> &crit, std::function<void(quint64)> done) {
            QList<std::pair<QString, QVariant>> c = crit;
            c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
            s->call(s->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbumQueryInfo"),
                    {QStringLiteral("Sooid"), QStringLiteral("AlbumQueryCriteria"), QStringLiteral("ResultCallback<AlbumQueryInfo>")},
                    Args().sooid(s->profileId()).data() + buildStruct(s->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), c),
                    [done](const CallResult &r) {
                if (!r.success) { std::printf("  FAILED: %s\n", qPrintable(r.status)); done(0); return; }
                const QVariant v = s->graph().decodeReturnValue(r.payload);
                const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
                s->retain(oid);
                QTimer::singleShot(2500, [oid, done] { done(oid); });
            }, 30000);
        };
        info(focusCriteria({}, {}), [=, &app](quint64 whole) {
            const RoonObject *w = s->graph().object(whole);
            if (!w) { std::printf("no AlbumQueryInfo\n"); app.exit(3); return; }
            bool complete = true;
            const QVariantList cols = focusColumns(s->graph(), *w, {}, name, &complete);
            std::printf("== whole library: FilteredTotalCount=%d complete=%d\n", w->field(QStringLiteral("FilteredTotalCount")).toInt(), complete);
            QHash<QString, QString> firstId;
            for (const QVariant &cv : cols) {
                const QVariantMap c = cv.toMap();
                QStringList vals;
                for (const QVariant &v : c.value(QStringLiteral("values")).toList()) {
                    const QVariantMap m = v.toMap();
                    vals << QStringLiteral("%1 (%2)").arg(m.value(QStringLiteral("text")).toString()).arg(m.value(QStringLiteral("count")).toInt());
                    if (!firstId.contains(c.value(QStringLiteral("id")).toString()))
                        firstId.insert(c.value(QStringLiteral("id")).toString(), m.value(QStringLiteral("id")).toString());
                }
                std::printf("  %-12s %s | more=%s all=%lld\n", qPrintable(c.value(QStringLiteral("id")).toString()), qPrintable(vals.join(QStringLiteral(", "))),
                            qPrintable(c.value(QStringLiteral("more")).toString()), qlonglong(c.value(QStringLiteral("all")).toList().size()));
            }
            *cases << Case{QStringLiteral("Top 25 played (expect 25)"), {f("mostplayed", QStringLiteral("25"))}, {}}
                   << Case{QStringLiteral("96kHz (expect 35)"), {f("samplerate", QStringLiteral("96000"))}, {}}
                   << Case{QStringLiteral("24bit (expect 207)"), {f("bitdepth", QStringLiteral("24"))}, {}}
                   << Case{QStringLiteral("FLAC (expect 610)"), {f("format", QStringLiteral("1"))}, {}}
                   << Case{QStringLiteral("Single (expect 331)"), {f("types", QStringLiteral("1"))}, {}}
                   << Case{QStringLiteral("Main release (expect 252)"), {f("types", QStringLiteral("0"))}, {}}
                   << Case{QStringLiteral("Live (expect 10)"), {f("other", QStringLiteral("live"))}, {}}
                   << Case{QStringLiteral("not Live (expect 767)"), {f("other", QStringLiteral("live"), true)}, {}}
                   << Case{QStringLiteral("PONY CANYON (expect 107)"), {f("labels", QStringLiteral("PONY CANYON"))}, {}}
                   << Case{QStringLiteral("[no label] (expect 41)"), {f("labels", QString())}, {}}
                   << Case{QStringLiteral("Pop/Rock (expect 130)"), {f("genres", QStringLiteral("Pop/Rock"))}, {}}
                   << Case{QStringLiteral("Pop/Rock all Electronic"), {f("genres", QStringLiteral("Pop/Rock")), f("genres", QStringLiteral("Electronic"))}, {}}
                   << Case{QStringLiteral("Pop/Rock any Electronic"), {f("genres", QStringLiteral("Pop/Rock")), f("genres", QStringLiteral("Electronic"))},
                           {{QStringLiteral("genres"), QStringLiteral("any")}}}
                   << Case{QStringLiteral("2010s"), {f("decade", QStringLiteral("2010"))}, {}}
                   << Case{QStringLiteral("not 2010s"), {f("decade", QStringLiteral("2010"), true)}, {}}
                   << Case{QStringLiteral("played in the last year"), {f("played", QStringLiteral("365"))}, {}}
                   << Case{QStringLiteral("added in the last month"), {f("added", QStringLiteral("31"))}, {}}
                   << Case{QStringLiteral("1+ stars (expect 4)"), {f("rating", QStringLiteral("1"))}, {}}
                   << Case{QStringLiteral("first performer"), {f("performers", firstId.value(QStringLiteral("performers")))}, {}}
                   << Case{QStringLiteral("first composer"), {f("composers", firstId.value(QStringLiteral("composers")))}, {}}
                   << Case{QStringLiteral("first production"), {f("production", firstId.value(QStringLiteral("production")))}, {}}
                   << Case{QStringLiteral("first storage"), {f("storage", firstId.value(QStringLiteral("storage")))}, {}}
                   << Case{QStringLiteral("channels first"), {f("channels", firstId.value(QStringLiteral("channels")))}, {}}
                   << Case{QStringLiteral("Large Cover"), {f("inspector2", QStringLiteral("large"))}, {}}
                   << Case{QStringLiteral("Has back cover"), {f("inspector2", QStringLiteral("backcover"))}, {}}
                   << Case{QStringLiteral("Identified"), {f("inspector", QStringLiteral("identified"))}, {}}
                   << Case{QStringLiteral("Hidden"), {f("inspector", QStringLiteral("hidden"))}, {}};
            auto next = std::make_shared<std::function<void()>>();
            *next = [=, &app] {
                if (cases->isEmpty()) {
                    s->call(whole, QStringLiteral("AlbumQueryInfo"), QStringLiteral("GetPerformers"),
                            {QStringLiteral("string"), QStringLiteral("ResultCallback<IList<HistogramItem<PerformerLite>>>")},
                            Args().str(QString()).data(), [=, &app](const CallResult &r) {
                        std::printf("== GetPerformers(\"\"): %s, %lld bytes, head %s\n", r.success ? "ok" : qPrintable(r.status),
                                    qlonglong(r.payload.size()), r.payload.left(24).toHex(' ').constData());
                        QTimer::singleShot(2500, [=, &app] {
                            const QVariantList items = s->graph().decodeListReturn(r.payload);
                            bool c = true;
                            const QVariantList rows = focusMoreRows(s->graph(), QStringLiteral("performers"), items, name, &c);
                            std::printf("  %lld items, %lld rows, complete=%d; first: ", qlonglong(items.size()), qlonglong(rows.size()), c);
                            for (const QVariant &v : rows.mid(0, 8))
                                std::printf("%s (%d), ", qPrintable(v.toMap().value(QStringLiteral("text")).toString()), v.toMap().value(QStringLiteral("count")).toInt());
                            std::printf("\n");
                            app.exit(0);
                        });
                    }, 30000);
                    return;
                }
                const Case c = cases->takeFirst();
                info(focusCriteria(c.filters, c.modes), [=](quint64 oid) {
                    const RoonObject *o = s->graph().object(oid);
                    std::printf("== %-32s FilteredTotalCount=%s\n", qPrintable(c.label), o ? qPrintable(QString::number(o->field(QStringLiteral("FilteredTotalCount")).toInt())) : "?");
                    s->callNoReply(oid, QStringLiteral("AlbumQueryInfo"), QStringLiteral("Dispose"), {}, {});
                    s->release(oid);
                    (*next)();
                });
            };
            (*next)();
        });
    };
    QObject::connect(&sood, &Sood::coreFound, [&](const CoreInfo &c) {
        if (s) return;
        s = new Session(nullptr);
        // DUXROON_TYPES=<regex>: print the Core's DEFTYPEs whose name matches (wire names of generics).
        if (qEnvironmentVariableIsSet("DUXROON_TYPES"))
            QObject::connect(&s->graph(), &ObjectGraph::typeDefined, [](int id, const QString &name) {
                if (!name.contains(QRegularExpression(qEnvironmentVariable("DUXROON_TYPES"))))
                    return;
                std::printf("  DEFTYPE %d %s\n", id, qPrintable(name));
                if (const TypeDef *t = s->graph().type(id))
                    for (qsizetype i = 0; i < t->memberFullNames.size(); ++i)
                        std::printf("    %lld %s (%d)\n", qlonglong(i + 1), qPrintable(t->memberFullNames.at(i)), int(t->memberTypes.at(i)));
            });
        QObject::connect(s, &Session::ready, only == QStringList{QStringLiteral("Focus")} ? focus : run);
        QObject::connect(s, &Session::closed, [](const QString &w) { std::printf("closed: %s\n", qPrintable(w)); QCoreApplication::exit(2); });
        s->open(c.host.toString(), c.uniqueId);
    });
    sood.query();
    return app.exec();
}
