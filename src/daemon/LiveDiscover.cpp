// LiveSource: discovery features: search autocomplete (Library::UnifiedAutocomplete), the seek bar waveform
// (Zone.WaveformData), Essentials and upcoming concerts on artist pages, Roon Radio feedback, and Live Radio
// (local stations, recently played, edit station). See docs/ipc-protocol.md "Search autocomplete", "Waveform",
// "Artist extras", "Roon Radio feedback" and "Live Radio". Qobuz / KKBOX / nugs shelves live in loadShelf.
#include "LiveSource.h"
#include "LiveRows.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/ProfileData.h"
#include "intern/GapCalls.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QPointer>
#include <QUuid>

namespace loom {

using namespace intern;

namespace {

QStringList stringsIn(const ObjectGraph &g, const QVariant &blob)
{
    QStringList out;
    for (const QVariant &s : g.decodeInlineList(blob.toByteArray(), PropType::String))
        if (!s.toString().isEmpty())
            out << s.toString();
    return out;
}

// NullDate blob -> "YYYY-MM-DD" (month and day optional).
QString dateText(const QVariant &v)
{
    const QByteArray b = v.toByteArray();
    if (b.isEmpty())
        return {};
    BinaryReader r(b);
    const quint32 n = r.flexInt();
    const int y = int(n >> 16), m = int((n >> 8) & 0xff), d = int(n & 0xff);
    if (!r.ok() || y <= 0)
        return {};
    QString s = QString::number(y).rightJustified(4, QLatin1Char('0'));
    if (m)
        s += QStringLiteral("-%1").arg(m, 2, 10, QLatin1Char('0'));
    if (m && d)
        s += QStringLiteral("-%1").arg(d, 2, 10, QLatin1Char('0'));
    return s;
}

QVariantList concerts(const ObjectGraph &g, const QVariant &blob)
{
    QVariantList out;
    for (const QVariant &v : g.decodeInlineList(blob.toByteArray())) {
        const QVariantMap e = v.toMap();
        out << QVariantMap{{QStringLiteral("id"), e.value(QStringLiteral("Id")).toInt()}, {QStringLiteral("name"), e.value(QStringLiteral("Name")).toString()},
                           {QStringLiteral("artists"), stringsIn(g, e.value(QStringLiteral("Artists")))}, {QStringLiteral("type"), e.value(QStringLiteral("Type")).toString()},
                           {QStringLiteral("url"), e.value(QStringLiteral("Url")).toString()}, {QStringLiteral("date"), dateText(e.value(QStringLiteral("Date")))},
                           {QStringLiteral("endDate"), dateText(e.value(QStringLiteral("EndDate")))}, {QStringLiteral("venue"), e.value(QStringLiteral("Venue")).toString()},
                           {QStringLiteral("location"), e.value(QStringLiteral("Location")).toString()}, {QStringLiteral("distance"), e.value(QStringLiteral("Distance")).toDouble()},
                           {QStringLiteral("canceled"), e.value(QStringLiteral("Canceled")).toBool()}};
    }
    return out;
}

} // namespace

bool LiveSource::handleDiscoverCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{
        QStringLiteral("searchSuggest"), QStringLiteral("searchSuggestClear"), QStringLiteral("artistExtrasLoad"), QStringLiteral("essentialsHide"),
        QStringLiteral("radioFeedback"), QStringLiteral("radioThumbDown"), QStringLiteral("liveRadioLanguages"), QStringLiteral("liveRadioStationEdit"),
        QStringLiteral("liveRadioStationSave"), QStringLiteral("liveRadioStationClose"),
    };
    if (!mine.contains(command))
        return false;
    if (command == QLatin1String("searchSuggestClear")) {
        ++m_suggestSeq;
        for (quint64 o : std::exchange(m_suggestHeld, {}))
            if (m_session)
                m_session->release(o);
        m_roon->setSearchSuggest({});
        return true;
    }
    if (command == QLatin1String("liveRadioStationClose")) {
        for (quint64 o : std::exchange(m_stationHeld, {}))
            if (m_session)
                m_session->release(o);
        m_stationReceived.clear();
        m_liveRadio.remove(QStringLiteral("stationEdit"));
        m_roon->setLiveRadio(m_liveRadio);
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    QPointer<LiveSource> self(this);

    if (command == QLatin1String("searchSuggest")) {
        suggest(args.value(QStringLiteral("terms")).toString());
    } else if (command == QLatin1String("artistExtrasLoad")) {
        loadArtistExtras(args.value(QStringLiteral("key")).toString());
    } else if (command == QLatin1String("essentialsHide")) {
        // Roon's "Hide Essentials for this artist" / "Show Essentials for this artist": the artist page's own performer.
        const quint64 performer = m_artistOid;
        if (!performer)
            return true;
        const Call c = calls::setDiscoveryStripHidden(m_session->profileId(), performer, args.value(QStringLiteral("hidden"), true).toBool());
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (self && !r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't change Essentials for this artist (%1).").arg(r.status));
        }, 15000);
    } else if (command == QLatin1String("radioFeedback") || command == QLatin1String("radioThumbDown")) {
        // The current radio item (a queue row): Swim::Feedback(item, key) / Swim::ThumbsDown(item), no callback.
        const RoonObject *zone = internalZone();
        const quint64 swim = zone ? zone->ref(QStringLiteral("Swim")) : 0;
        const quint64 item = args.value(QStringLiteral("id")).toULongLong();
        if (!swim || !item || !g.object(item))
            return true;
        static const QSet<QString> keys{QStringLiteral("dislike"), QStringLiteral("not_right_now"), QStringLiteral("bad_for_seed"),
                                        QStringLiteral("bad_for_radio"), QStringLiteral("holiday")};
        const QString key = args.value(QStringLiteral("key")).toString();
        if (command == QLatin1String("radioFeedback") && !keys.contains(key))
            return true;
        const Call c = command == QLatin1String("radioFeedback") ? calls::swimFeedback(item, key) : calls::swimThumbsDown(item);
        m_session->callNoReply(swim, c.service, c.method, c.types, c.args);
        m_roon->notify(QStringLiteral("Got it! your feedback helps improve Roon"));
    } else if (command == QLatin1String("liveRadioLanguages")) {
        const bool popular = args.value(QStringLiteral("ordering")).toString() == QLatin1String("popular");
        std::optional<int> radius;
        if (!popular)
            radius = args.value(QStringLiteral("radius"), 100).toInt();
        const Call c = calls::radioBrowseLanguages(m_session->remoting(), m_session->profileId(), popular ? 0 : 1, radius);
        m_session->call(m_session->serviceOid(QStringLiteral("Radio")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self || !r.success)
                return;
            const QVariant v = self->m_session->graph().decodeReturnValue(r.payload);
            const quint64 list = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
            if (!list)
                return;
            self->m_session->retain(list);
            self->untilComplete([self, list] {
                const RoonObject *l = self->m_session->graph().object(list);
                if (!l || !l->loaded)
                    return false;
                QStringList langs;
                for (const QVariant &s : l->items)
                    if (!s.toString().isEmpty())
                        langs << s.toString();
                self->m_liveRadio.insert(QStringLiteral("languages"), langs);
                self->m_roon->setLiveRadio(self->m_liveRadio);
                self->m_session->release(list);
                return true;
            }, 10);
        }, 15000);
    } else if (command == QLatin1String("liveRadioStationEdit")) {
        const QByteArray id = QByteArray::fromHex(args.value(QStringLiteral("key")).toString().toLatin1());
        if (id.isEmpty())
            return true;
        const Call c = calls::radioGetChannelData(id);
        m_session->call(m_session->serviceOid(QStringLiteral("Radio")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            QVariantMap m = r.success ? self->m_session->graph().decodeReturnValue(r.payload).toMap() : QVariantMap();
            if (m.isEmpty()) {
                self->m_roon->notify(QStringLiteral("Roon didn't send the station (%1).").arg(r.status));
                return;
            }
            m.remove(QStringLiteral("$type"));
            for (quint64 o : std::exchange(self->m_stationHeld, {}))
                self->m_session->release(o);
            const QVariant img = m.value(QStringLiteral("Image"));
            if (img.metaType() == QMetaType::fromType<ObjRef>() && img.value<ObjRef>().oid) {
                self->m_session->retain(img.value<ObjRef>().oid);
                self->m_stationHeld << img.value<ObjRef>().oid;
            }
            self->m_stationReceived = m;
            const ObjectGraph &g = self->m_session->graph();
            self->m_liveRadio.insert(QStringLiteral("stationEdit"), QVariantMap{
                {QStringLiteral("key"), QString::fromLatin1(m.value(QStringLiteral("ChannelId")).toByteArray().toHex())},
                {QStringLiteral("name"), m.value(QStringLiteral("Name")).toString()}, {QStringLiteral("description"), m.value(QStringLiteral("Description")).toString()},
                {QStringLiteral("website"), m.value(QStringLiteral("Website")).toString()}, {QStringLiteral("location"), m.value(QStringLiteral("Location")).toString()},
                {QStringLiteral("frequency"), m.value(QStringLiteral("Frequency")).toString()}, {QStringLiteral("band"), m.value(QStringLiteral("Band")).toString()},
                {QStringLiteral("languages"), stringsIn(g, m.value(QStringLiteral("Languages")))}, {QStringLiteral("urls"), stringsIn(g, m.value(QStringLiteral("MediaUrls")))}});
            self->m_roon->setLiveRadio(self->m_liveRadio);
        }, 15000);
    } else if (command == QLatin1String("liveRadioStationSave")) {
        // The received ChannelData with name / description / website / urls replaced (the client's CreateOrEdit).
        if (m_stationReceived.isEmpty() || QString::fromLatin1(m_stationReceived.value(QStringLiteral("ChannelId")).toByteArray().toHex()) != args.value(QStringLiteral("key")).toString())
            return true;
        QVariantMap changes;
        for (const auto &[arg, member] : {std::pair{"name", "Name"}, std::pair{"description", "Description"}, std::pair{"website", "Website"}})
            if (args.contains(QLatin1String(arg)))
                changes.insert(QLatin1String(member), args.value(QLatin1String(arg)).toString().trimmed());
        if (args.contains(QStringLiteral("urls"))) {
            const QStringList urls = args.value(QStringLiteral("urls")).toStringList();
            for (const QString &u : urls)
                if (!u.startsWith(QLatin1String("http://")) && !u.startsWith(QLatin1String("https://"))) {
                    m_roon->notify(QStringLiteral("Please enter a valid HTTP or HTTPS URL"));
                    return true;
                }
            changes.insert(QStringLiteral("MediaUrls"), urls);
        }
        if (changes.value(QStringLiteral("Name"), QStringLiteral("x")).toString().isEmpty())
            return true;
        const Call c = calls::radioEditStation(m_session->remoting(), m_stationReceived, changes);
        const QString key = args.value(QStringLiteral("key")).toString();
        m_session->call(m_session->serviceOid(QStringLiteral("Radio")), c.service, c.method, c.types, c.args, [self, key](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon couldn't save the station (%1).").arg(r.status));
                return;
            }
            self->m_roon->notify(QStringLiteral("Saved."));
            self->loadList(QStringLiteral("myliveradio"), {});
        }, 20000);
    }
    return true;
}

// ---- search autocomplete -------------------------------------------------------------------------------------

// searchSuggest {terms, state: "Complete"|"Timeout"|"Error"|"Cancelled", notice, loading, rows: [{kind: text|artist|album|track|work|tag|
// playlist|genre, title, subtitle, image, key, oid, local, ...}]}. The Core drops a request that has the same CancelKey
// as a newer one, so every call of this run shares one.
void LiveSource::suggest(const QString &terms)
{
    const QString t = terms.trimmed();
    const int seq = ++m_suggestSeq;
    for (quint64 o : std::exchange(m_suggestHeld, {}))
        m_session->release(o);
    if (t.isEmpty()) {
        m_roon->setSearchSuggest({});
        return;
    }
    if (m_cancelKey.isEmpty())
        m_cancelKey = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_roon->setSearchSuggest({{QStringLiteral("terms"), t}, {QStringLiteral("loading"), true}, {QStringLiteral("rows"), m_roon->searchSuggest().value(QStringLiteral("rows"))}});
    const Call c = calls::unifiedAutocomplete(m_session->remoting(), m_session->profileId(), t, 8, showHidden(), m_cancelKey, 8000);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, seq, t](const CallResult &r) {
        if (!self || seq != self->m_suggestSeq)
            return;
        const ObjectGraph &g = self->m_session->graph();
        const QVariantMap res = r.success ? g.decodeReturnValue(r.payload).toMap() : QVariantMap();
        if (res.isEmpty()) {
            self->m_roon->setSearchSuggest({{QStringLiteral("terms"), t}, {QStringLiteral("state"), QStringLiteral("Error")},
                                            {QStringLiteral("notice"), QStringLiteral("Can't connect to Roon Search.")}, {QStringLiteral("rows"), QVariantList{}}});
            return;
        }
        const int st = res.value(QStringLiteral("SearchResultState")).toInt();   // Complete 0, Timeout 1, Error 2, Cancelled 3
        const QString state = st == 1 ? QStringLiteral("Timeout") : st == 2 ? QStringLiteral("Error") : st == 3 ? QStringLiteral("Cancelled") : QStringLiteral("Complete");
        const QString notice = st == 1 ? QStringLiteral("Can't connect to Roon Search. Library results only.")
                             : st == 2 ? QStringLiteral("Can't connect to Roon Search.") : QString();
        const quint64 list = res.value(QStringLiteral("AutocompleteResults")).value<ObjRef>().oid;
        if (list) {
            self->m_session->retain(list);
            self->m_suggestHeld << list;
        }
        self->untilComplete([self, seq, t, list, state, notice] {
            if (!self || seq != self->m_suggestSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *l = list ? g.object(list) : nullptr;
            bool complete = !list || (l && l->loaded);
            QVariantList rows;
            auto objectOf = [&](const QVariant &v) { return v.metaType() == QMetaType::fromType<ObjRef>() ? g.object(v.value<ObjRef>().oid) : nullptr; };
            for (const QVariant &item : l ? l->items : QVariantList{}) {
                const QVariantMap a = item.toMap();
                const bool local = a.value(QStringLiteral("IsLocal")).toBool();
                auto add = [&](QVariantMap row, const RoonObject *o, const char *kind) {
                    if (!o || !o->loaded || !liveHasName(*o)) {
                        complete = false;
                        return;
                    }
                    row.insert(QStringLiteral("suggestKind"), QLatin1String(kind));
                    row.insert(QStringLiteral("local"), local);
                    row.insert(QStringLiteral("score"), a.value(QStringLiteral("Score")).toDouble());
                    rows << row;
                };
                for (const QString &q : stringsIn(g, a.value(QStringLiteral("Queries"))))
                    rows << QVariantMap{{QStringLiteral("suggestKind"), QStringLiteral("text")}, {QStringLiteral("kind"), QStringLiteral("text")},
                                        {QStringLiteral("title"), q}, {QStringLiteral("local"), local}};
                if (const RoonObject *o = objectOf(a.value(QStringLiteral("Performer"))))
                    add(liveArtistRow(g, *o), o, "artist");
                else if (const RoonObject *o2 = objectOf(a.value(QStringLiteral("Album"))))
                    add(liveAlbumRow(g, *o2), o2, "album");
                else if (const RoonObject *o3 = objectOf(a.value(QStringLiteral("Track"))))
                    add(liveTrackRow(g, *o3), o3, "track");
                else if (const RoonObject *o4 = objectOf(a.value(QStringLiteral("Work"))))
                    add(liveWorkRow(g, *o4), o4, "work");
                else if (const RoonObject *o5 = objectOf(a.value(QStringLiteral("Tag"))))
                    add({{QStringLiteral("kind"), QStringLiteral("tag")}, {QStringLiteral("key"), QString::fromLatin1(o5->field(QStringLiteral("TagId")).toByteArray().toHex())},
                         {QStringLiteral("oid"), QString::number(o5->oid)}, {QStringLiteral("title"), o5->str(QStringLiteral("Name"))}}, o5, "tag");
                else if (const RoonObject *o6 = objectOf(a.value(QStringLiteral("Playlist"))))
                    add({{QStringLiteral("kind"), QStringLiteral("playlist")}, {QStringLiteral("oid"), QString::number(o6->oid)},
                         {QStringLiteral("key"), QString::fromLatin1(o6->field(QStringLiteral("PlaylistId")).toByteArray().toHex())},
                         {QStringLiteral("title"), o6->str(QStringLiteral("Name"))}}, o6, "playlist");
                else if (const RoonObject *o7 = objectOf(a.value(QStringLiteral("Genre"))))
                    add({{QStringLiteral("kind"), QStringLiteral("genre")}, {QStringLiteral("key"), o7->str(QStringLiteral("Name"))},
                         {QStringLiteral("oid"), QString::number(o7->oid)}, {QStringLiteral("title"), o7->str(QStringLiteral("Name"))}}, o7, "genre");
            }
            self->m_roon->setSearchSuggest({{QStringLiteral("terms"), t}, {QStringLiteral("state"), state}, {QStringLiteral("notice"), notice},
                                            {QStringLiteral("loading"), !complete}, {QStringLiteral("rows"), rows}});
            return complete;
        }, 10);
    }, 12000);
}

// ---- waveform --------------------------------------------------------------------------------------------------

// waveform {available, points: [0..255 x 2000]}: Zone.WaveformData (DataList<int>) of the selected zone's playing track.
// It arrives and is replaced by object updates; the zone's own once-a-second position updates don't republish it.
void LiveSource::publishWaveform()
{
    const RoonObject *zone = internalZone();
    const ObjectGraph *g = m_session ? &m_session->graph() : nullptr;
    const quint64 list = zone ? zone->ref(QStringLiteral("WaveformData")) : 0;
    const RoonObject *l = g && list ? g->object(list) : nullptr;
    const int count = l && l->loaded ? int(l->items.size()) : 0;
    if (list == m_waveList && count == m_waveCount)
        return;
    m_waveList = list;
    m_waveCount = count;
    QVariantList points;
    if (count > 0)
        for (const QVariant &v : l->items)
            if (v.metaType() != QMetaType::fromType<ObjRef>())
                points.append(qBound(0, v.toInt(), 255));
    m_roon->setWaveform({{QStringLiteral("available"), !points.isEmpty()}, {QStringLiteral("points"), points}});
}

// ---- artist page extras ----------------------------------------------------------------------------------------

// artistExtras {key, essentials:{supported, loading, failed, expiresMs, items:[{image, track, album, year, clipUrl, clipLengthMs,
// sharer, collection, roonTrackId, dropId, dropTrackId}], forYou:{count, headline, tracks:[...]}}, concerts:{loading, featured, all}}.
void LiveSource::loadArtistExtras(const QString &key)
{
    const quint64 id = key.toULongLong();
    if (!id || !m_session || m_session->state() != Session::State::Ready)
        return;
    m_extrasKey = key;
    m_extras = {{QStringLiteral("key"), key},
                {QStringLiteral("essentialsHidden"), [&] {
                     const RoonObject *p = m_artistOid ? m_session->graph().object(m_artistOid) : nullptr;
                     return p && p->field(QStringLiteral("PerformerId")).toULongLong() == id
                         && profileFlag(p->field(QStringLiteral("IsDiscoveryStripHidden")), m_session->profileId());
                 }()},
                {QStringLiteral("essentials"), QVariantMap{{QStringLiteral("loading"), true}}},
                {QStringLiteral("concerts"), QVariantMap{{QStringLiteral("loading"), true}}}};
    m_roon->setArtistExtras(m_extras);
    const ObjectGraph &g = m_session->graph();
    QPointer<LiveSource> self(this);
    auto merge = [self, key](const QString &part, const QVariantMap &value) {
        if (!self || self->m_extrasKey != key)
            return;
        self->m_extras.insert(part, value);
        self->m_roon->setArtistExtras(self->m_extras);
    };
    const RoonObject *lib = g.object(m_session->serviceOid(QStringLiteral("Library")));
    if (lib && lib->field(QStringLiteral("SupportsArtistDrops")).toBool()) {
        const Call c = calls::getArtistDrops(id, m_session->profileId());
        m_session->call(lib->oid, c.service, c.method, c.types, c.args, [self, merge](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                merge(QStringLiteral("essentials"), {{QStringLiteral("supported"), true}, {QStringLiteral("loading"), false}, {QStringLiteral("failed"), true}, {QStringLiteral("items"), QVariantList{}}});
                return;
            }
            const ObjectGraph &g = self->m_session->graph();
            const QVariantMap d = g.decodeReturnValue(r.payload).toMap();
            QVariantList items;
            for (const QVariant &v : g.decodeInlineList(d.value(QStringLiteral("Essentials")).toByteArray())) {
                const QVariantMap e = v.toMap();
                const QVariantMap sh = e.value(QStringLiteral("Sharer")).toMap();
                items << QVariantMap{{QStringLiteral("image"), e.value(QStringLiteral("ImageUrl")).toString()}, {QStringLiteral("track"), e.value(QStringLiteral("TrackTitle")).toString()},
                                     {QStringLiteral("album"), e.value(QStringLiteral("AlbumTitle")).toString()}, {QStringLiteral("year"), e.value(QStringLiteral("ReleaseYear"))},
                                     {QStringLiteral("clipUrl"), e.value(QStringLiteral("ClipM4aUrl")).toString()}, {QStringLiteral("clipLengthMs"), e.value(QStringLiteral("ClipLengthMs"))},
                                     {QStringLiteral("sharer"), QVariantMap{{QStringLiteral("name"), sh.value(QStringLiteral("Username")).toString()}, {QStringLiteral("avatar"), sh.value(QStringLiteral("AvatarUrl")).toString()}}},
                                     {QStringLiteral("collection"), e.value(QStringLiteral("Collection")).toString()}, {QStringLiteral("roonTrackId"), e.value(QStringLiteral("RoonTrackId")).toString()},
                                     {QStringLiteral("dropId"), e.value(QStringLiteral("DropId")).toString()}, {QStringLiteral("dropTrackId"), e.value(QStringLiteral("DropTrackId")).toString()}};
            }
            const QVariantMap fy = d.value(QStringLiteral("ForYou")).toMap();
            QVariantList gap;
            for (const QVariant &v : g.decodeInlineList(fy.value(QStringLiteral("Tracks")).toByteArray())) {
                const QVariantMap t = v.toMap();
                gap << QVariantMap{{QStringLiteral("title"), t.value(QStringLiteral("Title")).toString()}, {QStringLiteral("album"), t.value(QStringLiteral("AlbumTitle")).toString()},
                                   {QStringLiteral("image"), t.value(QStringLiteral("ImageUrl")).toString()}, {QStringLiteral("year"), t.value(QStringLiteral("Year"))},
                                   {QStringLiteral("roonTrackId"), t.value(QStringLiteral("RoonTrackId")).toString()}};
            }
            const quint64 ticks = d.value(QStringLiteral("UrlsExpire")).toULongLong() & 0x3FFFFFFFFFFFFFFFull;
            const qint64 epoch = 621355968000000000LL;
            merge(QStringLiteral("essentials"), {{QStringLiteral("supported"), true}, {QStringLiteral("loading"), false}, {QStringLiteral("failed"), d.value(QStringLiteral("EssentialsFailed")).toBool()},
                                                 {QStringLiteral("expiresMs"), qint64(ticks) > epoch ? (qint64(ticks) - epoch) / 10000 : 0}, {QStringLiteral("items"), items},
                                                 {QStringLiteral("forYou"), QVariantMap{{QStringLiteral("count"), fy.value(QStringLiteral("Count")).toInt()}, {QStringLiteral("headline"), fy.value(QStringLiteral("Headline")).toString()},
                                                                                        {QStringLiteral("clumpLabel"), fy.value(QStringLiteral("ClumpLabel")).toString()}, {QStringLiteral("tracks"), gap}}}});
        }, 30000);
    } else {
        merge(QStringLiteral("essentials"), {{QStringLiteral("supported"), false}, {QStringLiteral("loading"), false}, {QStringLiteral("items"), QVariantList{}}});
    }
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    if (const quint64 songkick = broker ? broker->ref(QStringLiteral("Songkick")) : 0) {
        const Call c = calls::songkickArtistEvents(id);
        m_session->call(songkick, c.service, c.method, c.types, c.args, [self, merge](const CallResult &r) {
            if (!self)
                return;
            const ObjectGraph &g = self->m_session->graph();
            const QVariantMap d = r.success ? g.decodeReturnValue(r.payload).toMap() : QVariantMap();
            merge(QStringLiteral("concerts"), {{QStringLiteral("loading"), false}, {QStringLiteral("failed"), !r.success},
                                               {QStringLiteral("featured"), concerts(g, d.value(QStringLiteral("FeaturedEvents")))},
                                               {QStringLiteral("all"), concerts(g, d.value(QStringLiteral("AllEvents")))}});
        }, 30000);
    } else {
        merge(QStringLiteral("concerts"), {{QStringLiteral("loading"), false}, {QStringLiteral("featured"), QVariantList{}}, {QStringLiteral("all"), QVariantList{}}});
    }
}

// ---- Live Radio lists ----------------------------------------------------------------------------------------------

// loadList names "localradio" ({radius: 25|50|100|250|500, languages: [..], ordering: "location"|"popular"}) and
// "recentradio": Radio::BrowseChannels / ChannelQuery into list:<name> as station rows (like myliveradio).
bool LiveSource::loadDiscoverList(const QString &name, const QVariantMap &args)
{
    if (name != QLatin1String("localradio") && name != QLatin1String("recentradio"))
        return false;
    const quint64 radio = m_session->serviceOid(QStringLiteral("Radio"));
    QPointer<LiveSource> self(this);
    Call c;
    if (name == QLatin1String("recentradio")) {
        c = calls::radioRecentlyPlayed(m_session->remoting(), m_session->profileId());
    } else {
        const bool popular = args.value(QStringLiteral("ordering")).toString() == QLatin1String("popular");
        std::optional<int> radius;
        if (!popular)
            radius = args.value(QStringLiteral("radius"), 100).toInt();
        c = calls::radioBrowseChannels(m_session->remoting(), m_session->profileId(), popular ? 0 : 1, radius, args.value(QStringLiteral("languages")).toStringList(), 200);
    }
    m_session->call(radio, c.service, c.method, c.types, c.args, [self, name](const CallResult &r) {
        if (!self)
            return;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 list = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (!list) {
            self->m_roon->listModel(name)->setRows({});
            return;
        }
        self->fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
            QVariantList out;
            for (const RoonObject *ch : g.resolveItems(g.object(list))) {
                if (ch->str(QStringLiteral("Name")).isEmpty()) {
                    *complete = false;
                    continue;
                }
                out.append(liveStationRow(g, *ch));
            }
            return out;
        });
    }, 20000);
    return true;
}

} // namespace loom
