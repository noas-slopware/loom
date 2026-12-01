// LiveSource: the library browsers other than My Albums (Tracks, Artists, Composers, Compositions, History, Genres): the text
// filter, the heart (favourites) filter, the Focus values, and "play everything in view". One criteria builder per page
// (browserCriteria) feeds the query itself, Transport::Play<Kind>Query and Library::Get<Kind>QueryInfo, so a restart site
// never drops the view. See docs/ipc-protocol.md "Browser views".
#include "LiveSource.h"
#include "LiveRows.h"
#include "RoonController.h"

#include "intern/AlbumFocus.h"
#include "intern/Args.h"
#include "intern/BrowserFocus.h"
#include "intern/MoreCalls.h"
#include "intern/ProfileData.h"
#include "intern/Session.h"

#include <QDateTime>
#include <QLocale>
#include <QPointer>

namespace loom {

using namespace intern;

namespace {

// Per-column search boxes of the Tracks and Compositions tables (TrackFocus / WorkFocus.ToQueryCriteria).
const QList<std::pair<const char *, const char *>> kTrackColumnFilters = {
    {"title", "TrackTitleTextFilter"}, {"album", "AlbumTitleTextFilter"}, {"albumArtist", "AlbumPerformedByTextFilter"},
    {"artist", "TrackMainPerformerTextFilter"}, {"composer", "TrackComposerTextFilter"}, {"path", "PathTextFilter"}};
const QList<std::pair<const char *, const char *>> kWorkColumnFilters = {
    {"title", "WorkTitleTextFilter"}, {"composer", "WorkComposerTextFilter"}, {"period", "WorkPeriodTextFilter"},
    {"form", "WorkFormTextFilter"}, {"instrumentation", "WorkInstrumentationTextFilter"}};

QList<std::pair<QString, QVariant>> dedupe(const QList<std::pair<QString, QVariant>> &in)
{
    QList<std::pair<QString, QVariant>> out;
    QSet<QString> seen;
    for (const auto &m : in)
        if (!seen.contains(m.first)) {
            seen.insert(m.first);
            out.append(m);
        }
    return out;
}

// "Play" and "Get...QueryInfo" kind of a page.
QString kindOf(const QString &page)
{
    return page == QLatin1String("tracks") ? QStringLiteral("Track") : page == QLatin1String("artists") ? QStringLiteral("Performer")
         : page == QLatin1String("composers") ? QStringLiteral("Composer") : page == QLatin1String("works") ? QStringLiteral("Work")
         : page == QLatin1String("history") ? QStringLiteral("History") : QStringLiteral("Album");
}
} // namespace

QVariantMap liveTrackColumns(const ObjectGraph &g, const RoonObject &t, const QByteArray &profileId, bool showHidden)
{
    // Credits that haven't arrived yet leave the column short instead of marking the row incomplete: a page re-maps on every
    // flush while any row is incomplete, and a track may simply have no composer.
    QVariantList composers;
    QSet<quint64> seen;
    auto add = [&](const RoonObject *p) {
        if (!p || p->str(QStringLiteral("Name")).isEmpty() || seen.contains(p->oid))
            return;
        seen.insert(p->oid);
        const QVariantMap a = liveArtistRow(g, *p);
        composers << QVariantMap{{QStringLiteral("key"), a.value(QStringLiteral("key"))}, {QStringLiteral("oid"), a.value(QStringLiteral("oid"))},
                                 {QStringLiteral("name"), a.value(QStringLiteral("name"))}};
    };
    if (const RoonObject *perf = g.object(t.ref(QStringLiteral("Performance"))))
        if (const RoonObject *w = g.object(perf->ref(QStringLiteral("Work"))))
            for (const RoonObject *p : g.resolveItems(g.object(w->ref(QStringLiteral("Composers")))))
                add(p);
    if (const RoonObject *credits = g.object(t.ref(QStringLiteral("Credits"))))
        for (const QVariant &item : credits->items) {
            const QVariantMap c = item.toMap();
            if (c.value(QStringLiteral("Type")).toInt() == 1)   // CreditType.Composer
                add(g.object(c.value(QStringLiteral("Performer")).value<ObjRef>().oid));
        }
    QStringList names;
    for (const QVariant &c : composers)
        names << c.toMap().value(QStringLiteral("name")).toString();
    auto ms = [](const QVariant &v) -> qint64 {
        if (!v.isValid() || v.isNull())
            return 0;
        const qint64 ticks = qint64(v.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
        return ticks > 621355968000000000LL ? (ticks - 621355968000000000LL) / 10000 : 0;
    };
    auto dateText = [](qint64 msec) { return msec > 0 ? QLocale().toString(QDateTime::fromMSecsSinceEpoch(msec).date(), QLocale::ShortFormat) : QString(); };
    const qint64 added = ms(t.field(QStringLiteral("ImportDate")));
    const QByteArray play = t.field(showHidden ? QStringLiteral("PlayInfo") : QStringLiteral("PlayInfoAggregated")).toByteArray();
    const qint64 last = ms(QVariant::fromValue<qulonglong>(qulonglong(lastPlayedFor(play, profileId))));
    const QVariant dr = t.field(QStringLiteral("LoudnessRange"));
    return {{QStringLiteral("composer"), names.join(QStringLiteral(", "))}, {QStringLiteral("composers"), composers},
            {QStringLiteral("dateAdded"), dateText(added)}, {QStringLiteral("dateAddedMs"), added},
            {QStringLiteral("dynamicRange"), dr.isValid() && dr.toDouble() > 0 ? QString::number(qRound(dr.toDouble())) : QString()},
            {QStringLiteral("dynamicRangeValue"), dr.isValid() ? dr.toDouble() : 0.0},
            {QStringLiteral("plays"), playCountFor(play, profileId)},
            {QStringLiteral("lastPlayed"), dateText(last)}, {QStringLiteral("lastPlayedMs"), last},
            {QStringLiteral("path"), t.str(QStringLiteral("PathName"))}};
}

PagedQuery *LiveSource::browserQuery(const QString &page) const
{
    return page == QLatin1String("tracks") ? m_tracks : page == QLatin1String("artists") ? m_artists
         : page == QLatin1String("composers") ? m_composers : page == QLatin1String("works") ? m_works
         : page == QLatin1String("history") ? m_history : page == QLatin1String("albums") ? m_albums : nullptr;
}

// The criteria a page's query, its Play<Kind>Query and its QueryInfo share: the page's base members, the text filter, the
// heart, the Focus values with their match modes, the sort and the Settings prefs.
QList<std::pair<QString, QVariant>> LiveSource::browserCriteria(const QString &page) const
{
    if (page == QLatin1String("albums"))
        return albumsCriteria();
    const QVariantMap v = m_roon->browserView(page);
    const QString filter = v.value(QStringLiteral("filter")).toString().trimmed();
    const bool favorites = v.value(QStringLiteral("favorites")).toBool();
    const QVariantList focus = v.value(QStringLiteral("focus")).toList();
    const QVariantMap modes = v.value(QStringLiteral("modes")).toMap();
    const QVariantMap columns = v.value(QStringLiteral("columns")).toMap();
    QList<std::pair<QString, QVariant>> c;
    auto textFilter = [&] {
        if (!filter.isEmpty())
            c.append({QStringLiteral("TextFilter"), filter});
    };
    auto columnFilters = [&](const QList<std::pair<const char *, const char *>> &table) {
        for (const auto &[key, member] : table)
            if (const QString t = columns.value(QLatin1String(key)).toString().trimmed(); !t.isEmpty())
                c.append({QLatin1String(member), t});
    };
    auto heart = [&] {
        if (favorites)
            c.append({QStringLiteral("RequireIsFavorite"), true});
    };
    if (page == QLatin1String("history")) {
        // HistoryFocus.ToQueryCriteria: the text filter (the Core matches track, album and artist names).
        textFilter();
        return c;
    }
    if (page == QLatin1String("tracks")) {
        textFilter();
        columnFilters(kTrackColumnFilters);
        heart();
        c.append(trackFocusCriteria(focus, modes));
        return dedupe(withPrefs(QStringLiteral("Track"), c));
    }
    if (page == QLatin1String("artists")) {
        c.append({QStringLiteral("RequireIsMainPerformer"), true});
        textFilter();
        heart();
        c.append(performerFocusCriteria(false, focus, modes));
        return dedupe(withPrefs(QStringLiteral("Performer"), c));
    }
    if (page == QLatin1String("composers")) {
        c = composersCriteria();
        textFilter();
        heart();
        c.append(performerFocusCriteria(true, focus, modes));
        return dedupe(withPrefs(QStringLiteral("Composer"), c));
    }
    // works
    textFilter();
    columnFilters(kWorkColumnFilters);
    heart();
    c.append(workFocusCriteria(focus, modes));
    return dedupe(withPrefs(QStringLiteral("Work"), c));
}

void LiveSource::startBrowser(const QString &page)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    if (PagedQuery *q = browserQuery(page))
        q->start(m_session, browserCriteria(page));
}

bool LiveSource::handleViewCommand(const QString &command, const QVariantMap &args)
{
    if (command == QLatin1String("browserView")) {
        const QString page = args.value(QStringLiteral("page")).toString();
        const QVariantMap view = args.value(QStringLiteral("view")).toMap();
        if (!m_session || m_session->state() != Session::State::Ready)
            return true;   // restartLibrary() runs the query with the view once the link is up
        if (page == QLatin1String("genres")) {
            loadList(QStringLiteral("genres"), {});   // the filter is Roon's own client-side one (GenreBrowser._TransformList)
            return true;
        }
        if (!browserQuery(page) || page == QLatin1String("albums"))
            return true;
        // Hold what the applied values point at (performers, tags, storage locations) while they're in use.
        const QList<quint64> held = browserFocusFilterOids(view.value(QStringLiteral("focus")).toList());
        for (quint64 o : held)
            m_session->retain(o);
        for (quint64 o : m_viewHeld.take(page))
            m_session->release(o);
        m_viewHeld.insert(page, held);
        startBrowser(page);
        if (m_focusWatched && m_focusPage == page)
            queryFocus();
        return true;
    }
    if (command == QLatin1String("playBrowserView")) {
        if (m_session && m_session->state() == Session::State::Ready)
            playBrowserView(args.value(QStringLiteral("page")).toString(), args.value(QStringLiteral("how")).toString());
        return true;
    }
    return false;
}

// "Play now / Shuffle / Add next / Queue" on Tracks, Artists, Composers and Compositions: Transport::Play<Kind>Query with the
// view's criteria (RoonPlayActions: method_play_browser). "radio" is Start radio seeded with the view (inferred, see MoreCalls.h).
// History has no play call in the client (method_play_browser has no HistoryBrowser branch).
void LiveSource::playBrowserView(const QString &page, const QString &how)
{
    const QString kind = kindOf(page);
    static const QSet<QString> playable{QStringLiteral("tracks"), QStringLiteral("artists"), QStringLiteral("composers"), QStringLiteral("works")};
    if (!playable.contains(page)) {
        m_roon->notify(QStringLiteral("Roon can't play everything in that view."));
        return;
    }
    const RoonObject *zone = internalZone();
    const QString what = page == QLatin1String("tracks") ? QStringLiteral("your tracks") : page == QLatin1String("artists") ? QStringLiteral("your artists")
                       : page == QLatin1String("composers") ? QStringLiteral("your composers") : QStringLiteral("your compositions");
    if (!zone) {
        m_roon->notify(QStringLiteral("Couldn't play %1: pick a zone first.").arg(what));
        return;
    }
    QList<std::pair<QString, QVariant>> c = browserCriteria(page);
    c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
    const QString critType = (kind == QLatin1String("Composer") ? QStringLiteral("Performer") : kind) + QStringLiteral("QueryCriteria");
    const QByteArray crit = buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.") + critType, c);
    Call call;
    if (how == QLatin1String("radio")) {
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")));
        call = calls::playViewRadio(m_session->remoting(), kind, zone->oid, m_session->profileId(),
                                    broker ? broker->field(QStringLiteral("BrokerId")).toByteArray() : QByteArray(), crit, showHidden());
    } else {
        call = calls::playQuery(m_session->remoting(), kind, zone->oid, m_session->profileId(), how, crit);
    }
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Transport")), call.service, call.method, call.types, call.args,
                    [self, what](const CallResult &r) {
        if (self && !r.success)
            self->m_roon->notify(QStringLiteral("Roon couldn't play %1 (%2).").arg(what, r.status));
    }, 15000);
}

} // namespace loom
