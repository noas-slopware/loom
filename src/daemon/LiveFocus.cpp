// LiveSource: Roon's sorts (each page's <kind>QueryOrdering, or the order of a list we hold)
// and the My Albums Focus panel (Library::GetAlbumQueryInfo, AlbumQueryInfo::Get*, Create Smart
// Playlist). Everything here reads, except createSmartPlaylist, which only runs on the user's click.
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/AlbumFocus.h"
#include "intern/Args.h"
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
                                     {QStringLiteral("album"), 5}, {QStringLiteral("length"), 6}}}},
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
        // Remembered while the link is down: restartLibrary() asks again once it's up.
        m_focusWatched = args.value(QStringLiteral("on")).toBool();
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
        else if (page == QLatin1String("artists"))
            m_artists->start(m_session, withPrefs(QStringLiteral("Performer"), {{QStringLiteral("RequireIsMainPerformer"), true}}));
        else if (page == QLatin1String("composers"))
            m_composers->start(m_session, withPrefs(QStringLiteral("Composer"), composersCriteria()));
        else if (page == QLatin1String("tracks"))
            m_tracks->start(m_session, withPrefs(QStringLiteral("Track"), {}));
        else if (page == QLatin1String("works"))
            m_works->start(m_session, withPrefs(QStringLiteral("Work"), {}));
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
        QList<std::pair<QString, QVariant>> c = albumsCriteria();
        c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
        QPointer<LiveSource> self(this);
        m_session->call(playlists->oid, QStringLiteral("Playlists"), QStringLiteral("CreatePlaylistFromParameters"), smartPlaylistParamTypes(),
                        smartPlaylistArgs(m_session->remoting(), profileObjectOid(), name, c), [self, name](const CallResult &r) {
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
    QList<std::pair<QString, QVariant>> c = albumsCriteria();
    c.prepend({QStringLiteral("UiLanguage"), QStringLiteral("en")});
    QPointer<LiveSource> self(this);
    QPointer<Session> session(m_session);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetAlbumQueryInfo"),
                    {QStringLiteral("Sooid"), QStringLiteral("AlbumQueryCriteria"), QStringLiteral("ResultCallback<AlbumQueryInfo>")},
                    Args().sooid(m_session->profileId()).data()
                        + buildStruct(m_session->remoting(), QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), c),
                    [self, session, seq](const CallResult &r) {
        if (!self || !session || session != self->m_session)
            return;
        const QVariant v = r.success ? session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!oid) {
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon didn't send the Focus panel (%1).").arg(r.status));
            return;
        }
        auto dispose = [session](quint64 o) {
            session->callNoReply(o, QStringLiteral("AlbumQueryInfo"), QStringLiteral("Dispose"), {}, {});
        };
        if (seq != self->m_focusSeq) {   // a newer view asked already
            dispose(oid);
            return;
        }
        session->retain(oid);
        if (const quint64 old = std::exchange(self->m_focusInfo, oid)) {
            dispose(old);
            session->release(old);
        }
        disconnect(self->m_focusConn);
        auto fill = [self, session, oid] {
            if (oid != self->m_focusInfo)
                return true;   // replaced by a newer view
            const RoonObject *info = session->graph().object(oid);
            if (!info || !info->loaded)
                return false;   // the object's push may follow the reply
            bool complete = true;
            self->m_roon->setFocusColumns(focusColumns(session->graph(), *info, self->m_roon->albumsView().value(QStringLiteral("focus")).toList(),
                                                       &LiveSource::displayName, &complete));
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
    const FocusMore m = focusMoreMethod(column);
    if (!m_focusInfo || m.method.isEmpty())
        return;
    const int seq = ++m_focusMoreSeq;
    QPointer<LiveSource> self(this);
    QPointer<Session> session(m_session);
    m_roon->setFocusMore({{QStringLiteral("column"), column}, {QStringLiteral("loading"), true}, {QStringLiteral("rows"), QVariantList()}});
    m_session->call(m_focusInfo, QStringLiteral("AlbumQueryInfo"), m.method,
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
