// LiveSource: Roon's sorts (each page's <kind>QueryOrdering, or the order of a list we hold)
// and the My Albums Focus panel (Library::GetAlbumQueryInfo, AlbumQueryInfo::Get*, Create Smart
// Playlist). Everything here reads, except createSmartPlaylist, which only runs on the user's click.
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/AlbumFocus.h"
#include "intern/Args.h"
#include "intern/BrowserFocus.h"
#include "intern/MoreCalls.h"
#include "intern/Session.h"

#include <QPointer>

namespace loom {

using namespace intern;

namespace {
// Enum values from the client's Roon.Broker.Api (AlbumOrdering, PerformerOrdering, TrackOrdering,
// WorkOrdering); the same numbers as deep-roon's ALBUM_ORDER / ARTIST_ORDER / TRACK_ORDER / WORK_ORDER.
const QHash<QString, std::pair<QString, QHash<QString, int>>> &orderings()
{
    static const QHash<QString, std::pair<QString, QHash<QString, int>>> t = {
        {QStringLiteral("albums"), {QStringLiteral("AlbumQueryOrdering"),
                                    {{QStringLiteral("artist"), 0}, {QStringLiteral("added"), 1}, {QStringLiteral("date"), 2},
                                     {QStringLiteral("most_played"), 3}, {QStringLiteral("title"), 4}, {QStringLiteral("random"), 7}}}},
        {QStringLiteral("artists"), {QStringLiteral("PerformerQueryOrdering"),
                                     {{QStringLiteral("name"), 0}, {QStringLiteral("albums"), 2}, {QStringLiteral("most_played"), 4}}}},
        {QStringLiteral("composers"), {QStringLiteral("PerformerQueryOrdering"),
                                       {{QStringLiteral("name"), 0}, {QStringLiteral("works"), 3}, {QStringLiteral("most_played"), 5}}}},
        {QStringLiteral("tracks"), {QStringLiteral("TrackQueryOrdering"),
                                    {{QStringLiteral("title"), 0}, {QStringLiteral("date"), 1}, {QStringLiteral("album_artist"), 4},
                                     {QStringLiteral("album"), 5}, {QStringLiteral("length"), 6},
                                     {QStringLiteral("plays"), 2}, {QStringLiteral("last_played"), 3}, {QStringLiteral("added"), 7}, {QStringLiteral("path"), 8},
                                     {QStringLiteral("dynamic_range"), 9}, {QStringLiteral("artist"), 10}, {QStringLiteral("composer"), 11}}}},
        {QStringLiteral("works"), {QStringLiteral("WorkQueryOrdering"),
                                   {{QStringLiteral("title"), 0}, {QStringLiteral("composer"), 1}, {QStringLiteral("instrumentation"), 2},
                                    {QStringLiteral("date"), 3}, {QStringLiteral("period"), 4}, {QStringLiteral("form"), 8}}}},
    };
    return t;
}
} // namespace

QVariant LiveSource::ordering(const QString &page) const
{
    const auto t = orderings().value(page);
    const QVariantMap s = m_roon->sortFor(page);
    QList<std::pair<QString, QVariant>> o{{QStringLiteral("Ordering"), t.second.value(s.value(QStringLiteral("key")).toString(), 0)},
                                          // Always 1 or 2: "Default" would let the Core pick and the arrow lie.
                                          {QStringLiteral("Direction"), s.value(QStringLiteral("asc"), true).toBool() ? 1 : 2}};
    if (s.contains(QStringLiteral("seed")))
        o.append({QStringLiteral("RandomSeed"), s.value(QStringLiteral("seed")).toInt()});
    if (page == QLatin1String("albums"))
        o.append(albumOrderingFields(m_browse));
    else if (page == QLatin1String("artists"))
        o.append(performerOrderingFields(m_browse));
    else if (page == QLatin1String("composers"))
        o.append(composerListOrderingFields(m_browse));
    else if (page == QLatin1String("tracks"))
        o.append(trackOrderingFields(m_browse));
    else if (page == QLatin1String("works"))
        o.append(workOrderingFields(m_browse));
    return buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.") + t.first, o);
}

// Lists the Core hands over whole (genres, tags, playlists): Roon sorts them in the client.
QVariantList LiveSource::sortedRows(const QString &page, QVariantList rows) const
{
    const QVariantMap s = m_roon->sortFor(page);
    const QString key = s.value(QStringLiteral("key")).toString();
    const bool asc = s.value(QStringLiteral("asc"), true).toBool();
    const QString field = key == QLatin1String("albums") ? QStringLiteral("albums")
                        : key == QLatin1String("name") ? QStringLiteral("title") : key;
    std::stable_sort(rows.begin(), rows.end(), [&](const QVariant &a, const QVariant &b) {
        const QVariant x = a.toMap().value(field), y = b.toMap().value(field);
        int c;
        if (field == QLatin1String("title"))
            c = x.toString().localeAwareCompare(y.toString());
        else
            c = x.toLongLong() < y.toLongLong() ? -1 : x.toLongLong() > y.toLongLong() ? 1 : 0;
        if (c == 0)   // ties by name, always A to Z
            return a.toMap().value(QStringLiteral("title")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("title")).toString()) < 0;
        return asc ? c < 0 : c > 0;
    });
    return rows;
}

bool LiveSource::handleFocusCommand(const QString &command, const QVariantMap &args)
{
    if (command == QLatin1String("watchFocus")) {
        // Remembered while the link is down: restartLibrary() asks again once it's up. `page` picks the browser (My Albums
        // when it is missing); the panel of the page left behind is disposed with its own QueryInfo type.
        m_focusWatched = args.value(QStringLiteral("on")).toBool();
        const QString page = args.value(QStringLiteral("page"), QStringLiteral("albums")).toString();
        static const QHash<QString, QString> kinds = {{QStringLiteral("albums"), QStringLiteral("Album")}, {QStringLiteral("tracks"), QStringLiteral("Track")},
                                                      {QStringLiteral("artists"), QStringLiteral("Performer")}, {QStringLiteral("composers"), QStringLiteral("Performer")},
                                                      {QStringLiteral("works"), QStringLiteral("Work")}};
        if (m_focusWatched && !kinds.contains(page)) {
            m_roon->notify(QStringLiteral("Roon has no Focus panel on that page."));
            m_focusWatched = false;
            return true;
        }
        if (m_focusWatched && page != m_focusPage && m_session && m_focusInfo)
            releaseFocus();
        if (m_focusWatched) {
            if (page != m_focusPage)
                m_roon->setFocusColumns({});   // the old page's columns must not show under the new page's title
            m_focusPage = page;
            m_focusKind = kinds.value(page);
            m_roon->setFocusPage(page);
        }
        if (m_focusWatched && m_session && m_session->state() == Session::State::Ready)
            queryFocus();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return false;
    if (command == QLatin1String("albumsView")) {
        // Hold what the applied values point at (performers, storage locations) while they're in use.
        const QList<quint64> held = focusFilterOids(args.value(QStringLiteral("focus")).toList());
        for (quint64 o : held)
            m_session->retain(o);
        for (quint64 o : std::exchange(m_focusHeld, held))
            m_session->release(o);
        return false;   // the albums query itself reruns in handleCommand
    }
    if (command == QLatin1String("sort")) {
        const QString page = args.value(QStringLiteral("page")).toString();
        if (page == QLatin1String("albums"))
            m_albums->start(m_session, albumsCriteria());
        else if (page == QLatin1String("artists") || page == QLatin1String("composers") || page == QLatin1String("tracks") || page == QLatin1String("works"))
            startBrowser(page);
        else if (page == QLatin1String("playlists"))
            publishPlaylists();
        else if (page == QLatin1String("genres") || page == QLatin1String("tags"))
            loadList(page, {});
        return true;
    }
    if (command == QLatin1String("focusMore")) {
        loadFocusMore(args.value(QStringLiteral("column")).toString(), args.value(QStringLiteral("filter")).toString());
        return true;
    }
    if (command == QLatin1String("createSmartPlaylist")) {
        const RoonObject *playlists = m_session->graph().first(QStringLiteral("Playlists"));
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (!playlists || name.isEmpty())
            return true;
        // PlaylistParameters carries AlbumCriteria or TrackCriteria: the Tracks page makes a track smart playlist from its view.
        const bool tracks = args.value(QStringLiteral("page")).toString() == QLatin1String("tracks");
        QList<std::pair<QString, QVariant>> c = tracks ? browserCriteria(QStringLiteral("tracks")) : albumsCriteria();
        c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
        QPointer<LiveSource> self(this);
        m_session->call(playlists->oid, QStringLiteral("Playlists"), QStringLiteral("CreatePlaylistFromParameters"), smartPlaylistParamTypes(),
                        tracks ? trackSmartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, c)
                               : smartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, c), [self, name](const CallResult &r) {
            if (!self)
                return;
            self->m_roon->notify(r.success ? QStringLiteral("Created the smart playlist “%1”.").arg(name)
                                           : QStringLiteral("Roon didn't create the smart playlist (%1).").arg(r.status));
            if (r.success)
                self->publishPlaylists();
        }, 30000);
        return true;
    }
    return false;
}

// Another browser's panel is opening: give the old QueryInfo back to the Core (with its own type's Dispose) and forget it.
void LiveSource::releaseFocus()
{
    // m_focusHeld belongs to the Albums view's applied values, not to the panel: it stays. Only the panel's own info and its
    // View more list go.
    if (m_focusInfo && m_session && m_session->state() == Session::State::Ready) {
        const Call c = calls::disposeQueryInfo(m_focusInfoKind);
        m_session->callNoReply(m_focusInfo, c.service, c.method, c.types, c.args);
        m_session->release(m_focusInfo);
        for (quint64 o : std::exchange(m_focusMoreHeld, {}))
            m_session->release(o);
    }
    disconnect(m_focusConn);
    m_focusInfo = 0;
    m_focusMoreHeld.clear();
    ++m_focusSeq;   // an answer still in flight belongs to the page we left
}

// The session went away with its objects: just forget them.
void LiveSource::dropFocus()
{
    disconnect(m_focusConn);
    m_focusInfo = 0;
    m_focusHeld.clear();
    m_focusMoreHeld.clear();
}

void LiveSource::queryFocus()
{
    const int seq = ++m_focusSeq;
    const QString page = m_focusPage;
    const QString kind = m_focusKind;   // Album | Track | Performer | Work
    QList<std::pair<QString, QVariant>> c = browserCriteria(page);
    c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
    QPointer<LiveSource> self(this);
    QPointer<Session> session(m_session);
    const Call info = calls::getQueryInfo(kind, m_session->profileId(),
                                          buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.%1QueryCriteria").arg(kind), c));
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), info.service, info.method, info.types, info.args,
                    [self, session, seq, page, kind](const CallResult &r) {
        if (!self || !session || session != self->m_session)
            return;
        const QVariant v = r.success ? session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!oid) {
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't send the Focus panel (%1).").arg(r.status));
            return;
        }
        auto dispose = [session, kind](quint64 o) {
            session->callNoReply(o, kind + QStringLiteral("QueryInfo"), QStringLiteral("Dispose"), {}, {});
        };
        if (seq != self->m_focusSeq) {   // a newer view asked already
            dispose(oid);
            return;
        }
        session->retain(oid);
        if (const quint64 old = std::exchange(self->m_focusInfo, oid)) {
            session->callNoReply(old, self->m_focusInfoKind + QStringLiteral("QueryInfo"), QStringLiteral("Dispose"), {}, {});
            session->release(old);
        }
        self->m_focusInfoKind = kind;
        disconnect(self->m_focusConn);
        auto fill = [self, session, oid, page] {
            if (oid != self->m_focusInfo)
                return true;   // replaced by a newer view
            const RoonObject *info = session->graph().object(oid);
            if (!info || !info->loaded)
                return false;   // the object's push may follow the reply
            bool complete = true;
            const QVariantList applied = page == QLatin1String("albums") ? self->m_roon->albumsView().value(QStringLiteral("focus")).toList()
                                                                         : self->m_roon->browserView(page).value(QStringLiteral("focus")).toList();
            const ObjectGraph &g = session->graph();
            QVariantList cols;
            if (page == QLatin1String("tracks"))
                cols = trackFocusColumns(g, *info, applied, &LiveSource::displayName, &complete);
            else if (page == QLatin1String("artists") || page == QLatin1String("composers"))
                cols = performerFocusColumns(page == QLatin1String("composers"), g, *info, applied, &LiveSource::displayName, &complete);
            else if (page == QLatin1String("works"))
                cols = workFocusColumns(g, *info, applied, &LiveSource::displayName, &complete);
            else
                cols = focusColumns(g, *info, applied, &LiveSource::displayName, &complete);
            self->m_roon->setFocusPage(page);
            self->m_roon->setFocusColumns(cols);
            return complete;
        };
        if (!fill()) {
            auto tries = std::make_shared<int>(0);
            self->m_focusConn = connect(&session->graph(), &ObjectGraph::flushed, self.data(), [self, fill, tries] {
                if (fill() || ++*tries > 20)
                    disconnect(self->m_focusConn);
            });
        }
    }, 30000);
}

void LiveSource::loadFocusMore(const QString &column, const QString &filter)
{
    // The open panel's page picks the QueryInfo method (Track: the Album ones; Performer, Work: BrowserFocus.h).
    const FocusMore m = m_focusPage == QLatin1String("artists") || m_focusPage == QLatin1String("composers")
                            ? performerFocusMoreMethod(m_focusPage == QLatin1String("composers"), column)
                        : m_focusPage == QLatin1String("works") ? workFocusMoreMethod(column) : focusMoreMethod(column);
    if (!m_focusInfo || m.method.isEmpty())
        return;
    const int seq = ++m_focusMoreSeq;
    QPointer<LiveSource> self(this);
    QPointer<Session> session(m_session);
    m_roon->setFocusMore({{QStringLiteral("column"), column}, {QStringLiteral("loading"), true}, {QStringLiteral("rows"), QVariantList()}});
    m_session->call(m_focusInfo, m_focusInfoKind + QStringLiteral("QueryInfo"), m.method,
                    {QStringLiteral("string"), QStringLiteral("ResultCallback<IList<HistogramItem<%1>>>").arg(m.valueType)},
                    Args().str(filter).data(), [self, session, seq, column](const CallResult &r) {
        if (!self || !session || seq != self->m_focusMoreSeq)
            return;
        if (!r.success) {
            self->m_roon->setFocusMore({{QStringLiteral("column"), column}, {QStringLiteral("rows"), QVariantList()}});
            self->m_roon->notify(QStringLiteral("Roon didn't send the list (%1).").arg(r.status));
            return;
        }
        // IList<HistogramItem<T>>: flexInt(bodyLen) + flexInt(n) + inline items (seen on the wire, 2026-11-26).
        const QVariantList items = session->graph().decodeListReturn(r.payload);
        QList<quint64> held;
        for (const QVariant &it : items) {
            const QVariant val = it.toMap().value(QStringLiteral("Value"));
            if (val.metaType() == QMetaType::fromType<ObjRef>())
                held << val.value<ObjRef>().oid;
        }
        for (quint64 o : held)
            session->retain(o);
        for (quint64 o : std::exchange(self->m_focusMoreHeld, held))
            session->release(o);
        auto fill = [self, session, seq, column, items] {
            if (seq != self->m_focusMoreSeq)
                return true;
            bool complete = true;
            const QVariantList rows = focusMoreRows(session->graph(), column, items, &LiveSource::displayName, &complete);
            self->m_roon->setFocusMore({{QStringLiteral("column"), column}, {QStringLiteral("rows"), rows},
                                        {QStringLiteral("loading"), !complete}});
            return complete;
        };
        if (!fill()) {
            auto conn = std::make_shared<QMetaObject::Connection>();
            auto tries = std::make_shared<int>(0);
            *conn = connect(&session->graph(), &ObjectGraph::flushed, self.data(), [fill, conn, tries, self, column, seq] {
                if (fill() || ++*tries > 20) {
                    disconnect(*conn);
                    if (self && seq == self->m_focusMoreSeq) {   // stop the spinner even if some names never came
                        QVariantMap m = self->m_roon->focusMore();
                        m.insert(QStringLiteral("loading"), false);
                        self->m_roon->setFocusMore(m);
                    }
                }
            });
        }
    }, 30000);
}

} // namespace loom
