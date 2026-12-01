// LiveSource: displays (Roon's three modes and rename), queue "Export" and "Add to tag", the top bar alerts, the Discover page
// and the Home statistics modals, share links, Essentials settings and saved daily mixes. See docs/ipc-protocol.md
// "Displays", "Queue tags and export", "Alerts", "Discover", "Home statistics lists", "Share link", "Round 3 additions".
#include "LiveSource.h"

#include <QDate>
#include "LiveRows.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/Calls.h"
#include "intern/MoreCalls.h"
#include "intern/ProfileData.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QDateTime>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>

namespace loom {

using namespace intern;

namespace {

qint64 dotnetMs(const QVariant &v)
{
    if (!v.isValid() || v.isNull())
        return 0;
    const qint64 ticks = qint64(v.toULongLong() & 0x3FFFFFFFFFFFFFFFull);
    const qint64 epoch = 621355968000000000LL;
    return ticks > epoch ? (ticks - epoch) / 10000 : 0;
}

quint64 oidOf(const QVariant &v)
{
    return v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
}

QString csvCell(const QString &s)
{
    if (!s.contains(QLatin1Char(',')) && !s.contains(QLatin1Char('"')) && !s.contains(QLatin1Char('\n')))
        return s;
    QString t = s;
    t.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + t + QLatin1Char('"');
}

// An IDictionary<string, string> LengthPrefixed blob (Alert.TextParameters, Nag.AlertText): flexInt(n), then n key / value strings
// (inferred from the other length-prefixed lists on this wire; an unreadable blob gives an empty map).
QVariantMap stringDictionary(const QVariant &blob)
{
    QVariantMap out;
    const QByteArray b = blob.toByteArray();
    if (b.isEmpty())
        return out;
    BinaryReader r(b);
    const quint32 n = r.flexInt();
    for (quint32 i = 0; i < n && r.ok(); ++i) {
        const auto k = r.string();
        const auto v = r.string();
        if (!k || !v)
            break;
        out.insert(*k, *v);
    }
    return out;
}

} // namespace

bool LiveSource::handleMoreCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{
        QStringLiteral("setDisplayMode"), QStringLiteral("renameDisplay"), QStringLiteral("setDisplayEnabled"), QStringLiteral("setDisplayLyrics"),
        QStringLiteral("queueExport"), QStringLiteral("queueExportClear"), QStringLiteral("alertsSnooze"), QStringLiteral("discoverLoad"),
        QStringLiteral("discoverClear"), QStringLiteral("homeStatsMore"), QStringLiteral("homeStatsMoreClear"), QStringLiteral("shareLink"),
        QStringLiteral("essentialsShowAll"), QStringLiteral("essentialsHiddenCount"), QStringLiteral("saveDailyMix"),
    };
    if (!mine.contains(command))
        return false;
    if (command == QLatin1String("queueExportClear")) {
        ++m_exportSeq;
        for (quint64 o : std::exchange(m_exportHeld, {}))
            if (m_session)
                m_session->release(o);
        m_roon->setExportInfo({});
        return true;
    }
    if (command == QLatin1String("discoverClear")) {
        ++m_discoverSeq;
        if (m_discoverOid && m_session && m_session->state() == Session::State::Ready) {
            const Call c = calls::discoverResultDispose();
            m_session->callNoReply(m_discoverOid, c.service, c.method, c.types, c.args);
            m_session->release(m_discoverOid);
        }
        m_discoverOid = 0;
        m_roon->setDiscover({});
        return true;
    }
    if (command == QLatin1String("homeStatsMoreClear")) {
        ++m_statsMoreSeq;
        if (m_statsMoreOid && m_session && m_session->state() == Session::State::Ready) {
            const Call c = calls::profileStatsDiscard();
            m_session->callNoReply(m_statsMoreOid, c.service, c.method, c.types, c.args);
            m_session->release(m_statsMoreOid);
        }
        m_statsMoreOid = 0;
        m_roon->setHomeStatsMore({});
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    QPointer<LiveSource> self(this);

    if (command == QLatin1String("setDisplayMode") || command == QLatin1String("renameDisplay") || command == QLatin1String("setDisplayEnabled")
        || command == QLatin1String("setDisplayLyrics")) {
        const quint64 oid = args.value(QStringLiteral("oid")).toString().toULongLong();
        if (!oid || !m_session->graph().object(oid))
            return true;
        Call c;
        if (command == QLatin1String("renameDisplay")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty())
                return true;
            c = calls::zoneDisplaySetName(name);
        } else if (command == QLatin1String("setDisplayEnabled")) {
            c = calls::zoneDisplaySetIsEnabled(args.value(QStringLiteral("enabled")).toBool());
        } else if (command == QLatin1String("setDisplayLyrics")) {
            c = calls::zoneDisplaySetEnableLyrics(args.value(QStringLiteral("enabled")).toBool());
        } else {
            const QString mode = args.value(QStringLiteral("mode")).toString();
            const RoonObject *zone = internalZone();
            if (mode == QLatin1String("stop")) {
                c = calls::zoneDisplayDeactivate();
            } else if (zone && mode == QLatin1String("now")) {
                c = calls::zoneDisplayActivate(zone->oid);
            } else if (zone && mode == QLatin1String("start")) {
                c = calls::zoneDisplayAddAutomaticZone(zone->oid);
            } else if (zone && mode == QLatin1String("manual")) {
                c = calls::zoneDisplayRemoveAutomaticZone(zone->oid);
            } else {
                m_roon->notify(zone ? QStringLiteral("Unknown display mode.") : QStringLiteral("Pick a zone first."));
                return true;
            }
        }
        m_session->call(oid, c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't change the display (%1).").arg(r.status));
            self->publishDisplays();
        }, 10000);
        return true;
    }

    if (command == QLatin1String("alertsSnooze")) {
        // BackgroundWork::SnoozeAlert() (no callback): "Remind Me Later" on the stale background work notice.
        const RoonObject *broker = m_session->graph().object(m_session->serviceOid(QStringLiteral("Broker")));
        if (const quint64 bw = broker ? broker->ref(QStringLiteral("BackgroundWork")) : 0)
            m_session->callNoReply(bw, QStringLiteral("BackgroundWork"), QStringLiteral("SnoozeAlert"), {}, {});
        return true;
    }

    if (command == QLatin1String("queueExport")) {
        exportQueue(args.value(QStringLiteral("scope"), QStringLiteral("all")).toString());
    } else if (command == QLatin1String("discoverLoad")) {
        loadDiscover(args.value(QStringLiteral("birthYear")).toInt(), args.value(QStringLiteral("maxCount")).toInt());
    } else if (command == QLatin1String("homeStatsMore")) {
        loadHomeStatsMore(args.value(QStringLiteral("kind")).toString(), args.value(QStringLiteral("period")).toString());
    } else if (command == QLatin1String("shareLink")) {
        // Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase, ResultCallback<string>).
        const QString kind = args.value(QStringLiteral("kind")).toString();
        const quint64 oid = menuTarget(kind, args.value(QStringLiteral("oid")).toString().toULongLong());
        const QString base = kind == QLatin1String("album") ? QStringLiteral("AlbumBase") : kind == QLatin1String("artist") ? QStringLiteral("PerformerBase")
                           : kind == QLatin1String("track") ? QStringLiteral("TrackBase") : QString();
        const quint64 sharing = m_session->serviceOid(QStringLiteral("Sharing"));
        if (base.isEmpty() || !oid || !sharing) {
            m_roon->setShareLink({{QStringLiteral("kind"), kind}, {QStringLiteral("failed"), true}});
            return true;
        }
        const QString oidText = QString::number(oid);
        m_roon->setShareLink({{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oidText}, {QStringLiteral("loading"), true}});
        const Call c = calls::getShareLink(m_session->profileId(), base, oid);
        m_session->call(sharing, c.service, c.method, c.types, c.args, [self, kind, oidText](const CallResult &r) {
            if (!self)
                return;
            QString url;
            if (r.success) {
                BinaryReader rd(r.payload);
                url = rd.string().value_or(QString());
            }
            self->m_roon->setShareLink({{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oidText}, {QStringLiteral("url"), url},
                                        {QStringLiteral("failed"), url.isEmpty()}, {QStringLiteral("status"), r.status}});
        }, 15000);
    } else if (command == QLatin1String("essentialsShowAll") || command == QLatin1String("essentialsHiddenCount")) {
        // Settings: "Show Essentials for all artists" (ShowDiscoveryStripForAllPerformers) and GetHiddenDiscoveryStripCount.
        const bool showAll = command == QLatin1String("essentialsShowAll");
        const Call c = showAll ? calls::showDiscoveryStripForAll(m_session->profileId()) : calls::getHiddenDiscoveryStripCount(m_session->profileId());
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, showAll](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Roon couldn't change Essentials (%1).").arg(r.status));
                return;
            }
            int count = 0;
            if (!showAll) {
                BinaryReader rd(r.payload);
                count = rd.integer();
            }
            self->m_extras.insert(QStringLiteral("essentialsHiddenCount"), count);
            self->m_roon->setArtistExtras(self->m_extras);
            if (showAll)
                self->m_roon->notify(QStringLiteral("Essentials show for all artists again."));
        }, 15000);
    } else if (command == QLatin1String("saveDailyMix")) {
        // Mix::GetItems -> every MixItem's tracks -> Playlists::CreatePlaylistFromMediaIds named "Daily Mix: <genre>" (the client's
        // mix_name_for_playlist string; a performer mix uses the performer's name the same way: inferred).
        const quint64 mix = args.value(QStringLiteral("oid")).toString().toULongLong();
        const RoonObject *mo = m_session->graph().object(mix);
        if (!mo)
            return true;
        const QVariantMap genre = mo->field(QStringLiteral("GenreMixDescription")).toMap();
        const QVariantMap person = mo->field(QStringLiteral("PerformerMixDescription")).toMap();
        QString subject = !genre.isEmpty() ? genre.value(QStringLiteral("GenreName")).toString() : person.value(QStringLiteral("PerformerName")).toString();
        QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (name.isEmpty())
            name = QStringLiteral("Daily Mix: ") + subject;
        const Call c = calls::mixGetItems();
        m_session->call(mix, c.service, c.method, c.types, c.args, [self, name](const CallResult &r) {
            if (!self)
                return;
            const quint64 list = r.success ? oidOf(self->m_session->graph().decodeReturnValue(r.payload)) : 0;
            if (!list) {
                self->m_roon->notify(QStringLiteral("Roon didn't send the mix (%1).").arg(r.status));
                return;
            }
            self->m_session->retain(list);
            self->untilComplete([self, list, name] {
                const ObjectGraph &g = self->m_session->graph();
                const RoonObject *l = g.object(list);
                if (!l || !l->loaded)
                    return false;
                QList<quint64> ids;
                bool complete = true;
                for (const RoonObject *item : g.resolveItems(l)) {
                    const RoonObject *tl = g.object(item->ref(QStringLiteral("Tracks")));
                    if (!tl || !tl->loaded) {
                        complete = false;
                        continue;
                    }
                    for (const RoonObject *t : g.resolveItems(tl))
                        if (t->field(QStringLiteral("TrackId")).isValid())
                            ids.append(t->field(QStringLiteral("TrackId")).toULongLong());
                }
                if (!complete)
                    return false;
                self->m_session->release(list);
                if (ids.isEmpty()) {
                    self->m_roon->notify(QStringLiteral("That mix has no tracks."));
                    return true;
                }
                const Call create = calls::playlistCreate(self->profileObjectOid(), name, ids);
                self->sendCall(self->m_session->serviceOid(QStringLiteral("Playlists")), create,
                               QStringLiteral("Saved %1.").arg(name), QStringLiteral("Roon didn't save the mix (%1)."));
                return true;
            }, 20);
        }, 15000);
    }
    return true;
}

// ---- queue export ------------------------------------------------------------------------------------------------------------

// exportInfo {scope, loading, failed, count, tracks:[{trackId, oid, title, artist, album, albumArtist, trackNumber, mediaNumber, format,
// source, remote, filePath, httpPath, outputPath, tags:[{key, value}], duplicates}], manifestCsv}. Roon's Export copies the audio files
// (a local Core: FilePath, a remote one: HttpPath over HTTP) into a folder the user picks, re-tags them with FileTags, and names them
// `outputPath`; none of that happens here, loomd only asks the Core for the same TrackExportInfo and the same naming.
void LiveSource::exportQueue(const QString &scope)
{
    const int seq = ++m_exportSeq;
    const QList<quint64> tracks = queueTrackObjects(scope);
    for (quint64 o : std::exchange(m_exportHeld, {}))
        m_session->release(o);
    if (tracks.isEmpty()) {
        m_roon->setExportInfo({{QStringLiteral("scope"), scope}, {QStringLiteral("count"), 0}, {QStringLiteral("tracks"), QVariantList{}}});
        m_roon->notify(QStringLiteral("Nothing to export."));
        return;
    }
    m_roon->setExportInfo({{QStringLiteral("scope"), scope}, {QStringLiteral("loading"), true}, {QStringLiteral("count"), int(tracks.size())}});
    const Call c = calls::getTrackExportInfoForTracks(tracks);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, seq, scope](const CallResult &r) {
        if (!self || seq != self->m_exportSeq)
            return;
        if (!r.success) {
            self->m_roon->setExportInfo({{QStringLiteral("scope"), scope}, {QStringLiteral("failed"), true}, {QStringLiteral("status"), r.status}});
            self->m_roon->notify(QStringLiteral("Roon couldn't prepare the export (%1).").arg(r.status));
            return;
        }
        const QVariantList infos = self->m_session->graph().decodeListReturn(r.payload);
        QList<quint64> held;
        for (const QVariant &v : infos)
            if (const quint64 t = oidOf(v.toMap().value(QStringLiteral("Track"))))
                held << t;
        for (quint64 o : held)
            self->m_session->retain(o);
        self->m_exportHeld = held;
        self->untilComplete([self, seq, scope, infos] {
            if (seq != self->m_exportSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            bool complete = true;
            QVariantList rows;
            QStringList csv{QStringLiteral("Output path,Source file,Download path,Format")};
            for (const QVariant &v : infos) {
                const QVariantMap x = v.toMap();
                const RoonObject *t = g.object(oidOf(x.value(QStringLiteral("Track"))));
                if (!t || !t->loaded || t->str(QStringLiteral("Title")).isEmpty()) {
                    complete = false;
                    continue;
                }
                const RoonObject *album = g.object(t->ref(QStringLiteral("Album")));
                // FileTags: IList<Tuple<string, string>> (ExportTrack builds MusicTags from them); the tag names are the file's own.
                QVariantList tags;
                QHash<QString, QString> byKey;
                for (const QVariant &tv : g.decodeInlineList(x.value(QStringLiteral("FileTags")).toByteArray())) {
                    const QVariantMap tm = tv.toMap();
                    const QString k = tm.value(QStringLiteral("Item1")).toString(), val = tm.value(QStringLiteral("Item2")).toString();
                    if (k.isEmpty())
                        continue;
                    tags << QVariantMap{{QStringLiteral("key"), k}, {QStringLiteral("value"), val}};
                    byKey.insert(k.toLower(), val);
                }
                // The file's own tags first (what ExportTrack names the file by); else Roon's plain album artist (no [[id|Name]] link markup),
                // then the track's artist, then nothing: exportOutputPath says "Unknown Artist" / "Unknown Album" / "Unknown Title" for a null text.
                auto orNull = [](const QString &x) { return x.isEmpty() ? QString() : x; };
                QString albumArtist = byKey.value(QStringLiteral("albumartist"));
                if (albumArtist.isEmpty() && album)
                    albumArtist = liveAlbumRow(g, *album).value(QStringLiteral("artist")).toString();
                if (albumArtist.isEmpty())
                    albumArtist = byKey.value(QStringLiteral("artist"));
                albumArtist = orNull(albumArtist);
                const QString albumTitle = orNull(byKey.value(QStringLiteral("album"), album ? liveAlbumRow(g, *album).value(QStringLiteral("title")).toString() : QString()));
                const QString title = orNull(byKey.value(QStringLiteral("title"), t->str(QStringLiteral("Title"))));
                const QString filePath = x.value(QStringLiteral("FilePath")).toString(), httpPath = x.value(QStringLiteral("HttpPath")).toString();
                const bool remote = filePath.isEmpty() && !httpPath.isEmpty();
                const int number = byKey.contains(QStringLiteral("tracknumber")) ? byKey.value(QStringLiteral("tracknumber")).toInt() : t->field(QStringLiteral("TrackNumber")).toInt();
                const int media = byKey.contains(QStringLiteral("discnumber")) ? byKey.value(QStringLiteral("discnumber")).toInt() : t->field(QStringLiteral("MediaNumber")).toInt();
                const QString output = calls::exportOutputPath(albumArtist, albumTitle, album ? album->str(QStringLiteral("Version")) : QString(), title,
                                                               number, media, x.value(QStringLiteral("MQAOriginalSampleRate")).isValid(),
                                                               remote ? httpPath : filePath);
                rows << QVariantMap{{QStringLiteral("trackId"), QString::number(t->field(QStringLiteral("TrackId")).toULongLong())},
                                    {QStringLiteral("oid"), QString::number(t->oid)}, {QStringLiteral("title"), title},
                                    {QStringLiteral("artist"), byKey.value(QStringLiteral("artist"))}, {QStringLiteral("album"), albumTitle},
                                    {QStringLiteral("albumArtist"), albumArtist}, {QStringLiteral("trackNumber"), number}, {QStringLiteral("mediaNumber"), media},
                                    {QStringLiteral("format"), x.value(QStringLiteral("Format"))}, {QStringLiteral("remote"), remote},
                                    {QStringLiteral("filePath"), filePath}, {QStringLiteral("httpPath"), httpPath}, {QStringLiteral("outputPath"), output},
                                    {QStringLiteral("tags"), tags}};
                csv << QStringList{csvCell(output), csvCell(filePath), csvCell(httpPath), x.value(QStringLiteral("Format")).toString()}.join(QLatin1Char(','));
            }
            self->m_roon->setExportInfo({{QStringLiteral("scope"), scope}, {QStringLiteral("loading"), !complete}, {QStringLiteral("count"), int(rows.size())},
                                         {QStringLiteral("tracks"), rows}, {QStringLiteral("manifestCsv"), csv.join(QLatin1Char('\n'))}});
            return complete;
        }, 20);
    }, 30000);
}

// ---- Home statistics lists ---------------------------------------------------------------------------------------------------------

// homeStatsMore {kind: artists | albums | genres, period, periods, loading, max, rows}: its own GetProfileStats call, so the Home card's
// period isn't touched. The Core caps TopPerformers and TopAlbums at 50 each, Genres is uncapped (all ordered by play time); counts are minutes.
void LiveSource::loadHomeStatsMore(const QString &kind, const QString &periodArg)
{
    const QString period = periodArg.isEmpty() ? m_roon->homeStatsPeriod() : periodArg;
    static const QHash<QString, QString> fields = {{QStringLiteral("artists"), QStringLiteral("TopPerformers")}, {QStringLiteral("albums"), QStringLiteral("TopAlbums")},
                                                   {QStringLiteral("genres"), QStringLiteral("Genres")}};
    if (!fields.contains(kind))
        return;
    const int seq = ++m_statsMoreSeq;
    m_statsMoreKind = kind;
    m_roon->setHomeStatsMore({{QStringLiteral("kind"), kind}, {QStringLiteral("period"), period}, {QStringLiteral("loading"), true}});
    const Call c = calls::getProfileStats(profileObjectOid(), period);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, seq, kind, period](const CallResult &r) {
        if (!self)
            return;
        const quint64 stats = r.success ? oidOf(self->m_session->graph().decodeReturnValue(r.payload)) : 0;
        if (seq != self->m_statsMoreSeq) {
            if (stats) {
                const Call d = calls::profileStatsDiscard();
                self->m_session->callNoReply(stats, d.service, d.method, d.types, d.args);
            }
            return;
        }
        if (!stats) {
            self->m_roon->setHomeStatsMore({{QStringLiteral("kind"), kind}, {QStringLiteral("period"), period}, {QStringLiteral("failed"), true}});
            self->m_roon->notify(QStringLiteral("Roon couldn't load your listening stats (%1).").arg(r.status));
            return;
        }
        self->m_session->retain(stats);
        if (const quint64 old = std::exchange(self->m_statsMoreOid, stats)) {
            const Call d = calls::profileStatsDiscard();
            self->m_session->callNoReply(old, d.service, d.method, d.types, d.args);
            self->m_session->release(old);
        }
        self->untilComplete([self, seq, stats, kind] {
            if (seq != self->m_statsMoreSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *st = g.object(stats);
            if (!st || !st->loaded)
                return false;
            const QString field = kind == QLatin1String("artists") ? QStringLiteral("TopPerformers") : kind == QLatin1String("albums") ? QStringLiteral("TopAlbums")
                                                                                                                                  : QStringLiteral("Genres");
            bool complete = true;
            QVariantList rows;
            const RoonObject *l = g.object(st->ref(field));
            if (!l)
                complete = false;
            for (const QVariant &v : l ? l->items : QVariantList{}) {
                const QVariantMap hi = v.toMap();
                const RoonObject *o = g.object(oidOf(hi.value(QStringLiteral("Value"))));
                if (!o || !liveHasName(*o)) {
                    complete = false;
                    continue;
                }
                QVariantMap row = kind == QLatin1String("artists") ? liveArtistRow(g, *o) : kind == QLatin1String("albums") ? liveAlbumRow(g, *o)
                    : QVariantMap{{QStringLiteral("key"), o->str(QStringLiteral("Name"))}, {QStringLiteral("oid"), QString::number(o->oid)},
                                  {QStringLiteral("title"), o->str(QStringLiteral("Name"))}, {QStringLiteral("image"), liveImageKey(g, *o)}};
                row.insert(QStringLiteral("minutes"), hi.value(QStringLiteral("Count")).toInt());
                rows.append(row);
            }
            QStringList periods;
            if (const RoonObject *vp = g.object(st->ref(QStringLiteral("ValidPeriods"))))
                for (const QVariant &p : vp->items)
                    periods << p.toString();
            self->m_roon->setHomeStatsMore({{QStringLiteral("kind"), kind}, {QStringLiteral("period"), st->str(QStringLiteral("Period"))},
                                            {QStringLiteral("periods"), periods}, {QStringLiteral("loading"), !complete}, {QStringLiteral("rows"), rows},
                                            {QStringLiteral("max"), st->field(kind == QLatin1String("artists") ? QStringLiteral("MaxPerformerPlayTimeMinutes")
                                                                              : QStringLiteral("MaxAlbumPlayTimeMinutes")).toInt()}});
            return complete;
        }, 20);
    }, 20000);
}

// ---- Discover ---------------------------------------------------------------------------------------------------------------------------

// discover {loading, failed, birthYear, shelves: {works, mainPerformers, releasedInThePast, recentlyImported, recentlyReleased, blastFromPast,
// fromMuchPlayedStyle, trackCollaborations, collaborators, labels, styleDecades, labelDecades, styles, decades, hotTracks}}. Rows are the usual
// row maps (album / artist / work / track) plus the shelf's own members: review, biography, period, style, label, decade, genre, genreImage,
// people. Roon's texts: "Discover", "Blast from your past", "Born today in <year>", "Hot Track" (docs). BirthYear (the profile's
// BirthDate year, 0 when it has none) and MaxCount (default 12) come from the client script, which isn't readable: both are inferred.
void LiveSource::loadDiscover(int birthYearArg, int maxCountArg)
{
    const int seq = ++m_discoverSeq;
    int birthYear = birthYearArg;
    if (birthYear <= 0)
        if (const RoonObject *p = m_session->graph().object(profileObjectOid()))
            birthYear = p->str(QStringLiteral("BirthDate")).left(4).toInt();
    // Roon's Discover page: the profile's birth year only when it is at least 25 years ago, else 0;
    // ten items per shelf.
    if (birthYear > 0 && QDate::currentDate().year() - birthYear < 25)
        birthYear = 0;
    const int maxCount = maxCountArg > 0 ? maxCountArg : 10;
    m_roon->setDiscover({{QStringLiteral("loading"), true}, {QStringLiteral("birthYear"), birthYear}});
    const Call c = calls::getDiscoverData(m_session->remoting(), m_session->profileId(), birthYear, maxCount);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, seq, birthYear](const CallResult &r) {
        if (!self)
            return;
        const quint64 res = r.success ? oidOf(self->m_session->graph().decodeReturnValue(r.payload)) : 0;
        if (seq != self->m_discoverSeq) {
            if (res) {
                const Call d = calls::discoverResultDispose();
                self->m_session->callNoReply(res, d.service, d.method, d.types, d.args);
            }
            return;
        }
        if (!res) {
            self->m_roon->setDiscover({{QStringLiteral("failed"), true}, {QStringLiteral("status"), r.status}, {QStringLiteral("birthYear"), birthYear}});
            self->m_roon->notify(QStringLiteral("Roon couldn't load Discover (%1).").arg(r.status));
            return;
        }
        self->m_session->retain(res);
        if (const quint64 old = std::exchange(self->m_discoverOid, res)) {
            const Call d = calls::discoverResultDispose();
            self->m_session->callNoReply(old, d.service, d.method, d.types, d.args);
            self->m_session->release(old);
        }
        self->untilComplete([self, seq, res, birthYear] {
            if (seq != self->m_discoverSeq)
                return true;
            const ObjectGraph &g = self->m_session->graph();
            const RoonObject *dr = g.object(res);
            if (!dr || !dr->loaded)
                return false;
            bool complete = true;
            auto obj = [&](const QVariant &v) { return g.object(oidOf(v)); };
            auto albumOf = [&](const QVariant &featured) {
                const QVariantMap f = featured.toMap();
                const RoonObject *a = obj(f.value(QStringLiteral("Album")));
                if (!a || !liveHasName(*a)) {
                    complete = false;
                    return QVariantMap();
                }
                QVariantMap row = liveAlbumRow(g, *a);
                const QString review = f.value(QStringLiteral("Review")).toString();
                if (!review.isEmpty())
                    row.insert(QStringLiteral("review"), review);
                return row;
            };
            auto shelf = [&](const char *field, const std::function<QVariantMap(const QVariantMap &)> &row) {
                QVariantList out;
                const RoonObject *l = g.object(dr->ref(QLatin1String(field)));
                if (!l || !l->loaded) {
                    complete = false;
                    return out;
                }
                for (const QVariant &item : l->items) {
                    const QVariantMap m = row(item.toMap());
                    if (!m.isEmpty())
                        out.append(m);
                }
                return out;
            };
            auto withAlbum = [&](const QVariantMap &m, const QVariantMap &extra) {
                QVariantMap row = albumOf(m.value(QStringLiteral("FeaturedAlbum")));
                if (row.isEmpty())
                    return row;
                for (auto it = extra.cbegin(); it != extra.cend(); ++it)
                    row.insert(it.key(), it.value());
                return row;
            };
            auto genreOf = [&](const QVariantMap &m, QVariantMap *extra) {
                const QVariantMap fg = m.value(QStringLiteral("FeaturedGenre")).toMap();
                if (const RoonObject *gen = obj(fg.value(QStringLiteral("Genre"))))
                    extra->insert(QStringLiteral("genre"), gen->str(QStringLiteral("Name")));
                if (const RoonObject *im = obj(fg.value(QStringLiteral("Image")))) {
                    static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
                    if (const auto km = keyRe.match(im->str(QStringLiteral("Url"))); km.hasMatch())
                        extra->insert(QStringLiteral("genreImage"), km.captured(1));
                }
            };
            QVariantMap shelves;
            shelves.insert(QStringLiteral("works"), shelf("Works", [&](const QVariantMap &m) {
                const RoonObject *w = obj(m.value(QStringLiteral("Work")));
                if (!w || !liveHasName(*w)) { complete = false; return QVariantMap(); }
                return liveWorkRow(g, *w);
            }));
            auto performer = [&](const QVariantMap &m) {
                const RoonObject *p = obj(m.value(QStringLiteral("Performer")));
                if (!p || !liveHasName(*p)) { complete = false; return QVariantMap(); }
                QVariantMap row = liveArtistRow(g, *p);
                row.insert(QStringLiteral("biography"), m.value(QStringLiteral("Biography")).toString());
                row.insert(QStringLiteral("classicalBiography"), m.value(QStringLiteral("ClassicalBiography")).toString());
                return row;
            };
            shelves.insert(QStringLiteral("mainPerformers"), shelf("MainPerformers", performer));
            shelves.insert(QStringLiteral("collaborators"), shelf("Collaborators", performer));
            shelves.insert(QStringLiteral("releasedInThePast"), shelf("AlbumsReleasedInThePast", [&](const QVariantMap &m) {
                const int period = m.value(QStringLiteral("Period")).toInt();   // AlbumReleaseInThePastPeriod: Week 0, Month 1
                QVariantMap row = albumOf(m.value(QStringLiteral("FeaturedAlbum")));
                if (!row.isEmpty())
                    row.insert(QStringLiteral("period"), period == 1 ? QStringLiteral("month") : QStringLiteral("week"));
                return row;
            }));
            for (const auto &[key, field] : {std::pair{"recentlyImported", "RecentlyImportedAlbums"}, std::pair{"recentlyReleased", "RecentlyReleasedAlbums"},
                                              std::pair{"blastFromPast", "BlastFromPastAlbums"}})
                shelves.insert(QLatin1String(key), shelf(field, [&](const QVariantMap &m) { return albumOf(m); }));
            shelves.insert(QStringLiteral("fromMuchPlayedStyle"), shelf("AlbumsFromMuchPlayedStyle", [&](const QVariantMap &m) {
                return withAlbum(m, {{QStringLiteral("style"), m.value(QStringLiteral("Style")).toString()}});
            }));
            shelves.insert(QStringLiteral("labels"), shelf("Labels", [&](const QVariantMap &m) {
                return withAlbum(m, {{QStringLiteral("label"), m.value(QStringLiteral("Label")).toString()}});
            }));
            shelves.insert(QStringLiteral("styleDecades"), shelf("StyleDecades", [&](const QVariantMap &m) {
                QVariantMap extra{{QStringLiteral("decade"), m.value(QStringLiteral("Decade")).toInt()}};
                genreOf(m, &extra);
                return withAlbum(m, extra);
            }));
            shelves.insert(QStringLiteral("labelDecades"), shelf("LabelDecades", [&](const QVariantMap &m) {
                return withAlbum(m, {{QStringLiteral("label"), m.value(QStringLiteral("Label")).toString()}, {QStringLiteral("decade"), m.value(QStringLiteral("Decade")).toInt()}});
            }));
            shelves.insert(QStringLiteral("styles"), shelf("Styles", [&](const QVariantMap &m) {
                QVariantMap extra;
                genreOf(m, &extra);
                return withAlbum(m, extra);
            }));
            shelves.insert(QStringLiteral("decades"), shelf("Decades", [&](const QVariantMap &m) {
                return withAlbum(m, {{QStringLiteral("decade"), m.value(QStringLiteral("Decade")).toInt()}});
            }));
            auto trackOf = [&](const QVariant &featured) {
                const RoonObject *t = obj(featured.toMap().value(QStringLiteral("Track")));
                if (!t || t->str(QStringLiteral("Title")).isEmpty()) { complete = false; return QVariantMap(); }
                return liveTrackRow(g, *t);
            };
            shelves.insert(QStringLiteral("hotTracks"), shelf("HotTracks", [&](const QVariantMap &m) { return trackOf(m); }));
            shelves.insert(QStringLiteral("trackCollaborations"), shelf("TrackCollaborations", [&](const QVariantMap &m) {
                QVariantMap row = trackOf(m.value(QStringLiteral("FeaturedTrack")));
                if (row.isEmpty())
                    return row;
                QVariantList people;
                for (const RoonObject *p : g.resolveItems(obj(m.value(QStringLiteral("Performers")))))
                    if (liveHasName(*p))
                        people << liveArtistRow(g, *p);
                row.insert(QStringLiteral("people"), people);
                return row;
            }));
            self->m_roon->setDiscover({{QStringLiteral("loading"), !complete}, {QStringLiteral("birthYear"), birthYear}, {QStringLiteral("shelves"), shelves}});
            return complete;
        }, 20);
    }, 30000);
}

// ---- alerts ---------------------------------------------------------------------------------------------------------------------------------

// The warning triangle's list. There is no list call: Roon's script builds it from the Core's BackgroundWork status objects
// (topbar.background_work -> dialog_bgwork), the automatic backups' status and Account.Nag; Broker::AlertIssued events are the toasts.
// Which row shows when is the script's logic, which isn't readable: the conditions below are inferred (docs: Alerts).
void LiveSource::publishAlerts()
{
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setAlerts({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid(QStringLiteral("Broker")));
    const RoonObject *bw = broker ? g.object(broker->ref(QStringLiteral("BackgroundWork"))) : nullptr;
    QVariantList items;
    auto add = [&items](const QString &id, const QString &kind, const QString &severity, const QString &title, const QString &text,
                        const QString &detail = {}, const QVariantMap &progress = {}, const QVariantMap &action = {}, bool complete = false) {
        QVariantMap m{{QStringLiteral("id"), id}, {QStringLiteral("kind"), kind}, {QStringLiteral("severity"), severity}, {QStringLiteral("title"), title},
                      {QStringLiteral("text"), text}, {QStringLiteral("complete"), complete}};
        if (!detail.isEmpty())
            m.insert(QStringLiteral("detail"), detail);
        if (!progress.isEmpty())
            m.insert(QStringLiteral("progress"), progress);
        if (!action.isEmpty())
            m.insert(QStringLiteral("action"), action);
        items.append(m);
    };
    auto progressOf = [](const RoonObject *status, const char *done) {
        return QVariantMap{{QStringLiteral("done"), status ? status->field(QLatin1String(done)).toInt() : 0},
                           {QStringLiteral("total"), status ? status->field(QStringLiteral("TotalItems")).toInt() : 0}};
    };
    auto working = [](const RoonObject *s) { return s && (s->field(QStringLiteral("IsWorking")).toBool() || s->field(QStringLiteral("IsInitializing")).toBool()); };
    if (bw) {
        const RoonObject *imp = g.object(bw->ref(QStringLiteral("Import")));
        if (imp && (working(imp) || imp->field(QStringLiteral("TotalItems")).toInt() > 0)) {
            const int total = imp->field(QStringLiteral("TotalItems")).toInt(), added = imp->field(QStringLiteral("ImportedItems")).toInt();
            const int identified = imp->field(QStringLiteral("IdentifiedItems")).toInt();
            const bool busy = working(imp);
            add(QStringLiteral("import"), QStringLiteral("import"), busy ? QStringLiteral("progress") : QStringLiteral("info"), QStringLiteral("Adding music to library"),
                busy ? QStringLiteral("Of %1 tracks, %2 added, %3 identified").arg(total).arg(added).arg(identified) : QStringLiteral("Complete"),
                QStringLiteral("Adding music to your library involves locating your music files and organizing them into albums. It then identifies the metadata "
                               "for your albums, and retrieves reviews, biographies, lyrics, credits, covers, photos, and other metadata."),
                busy ? QVariantMap{{QStringLiteral("done"), added}, {QStringLiteral("total"), total}} : QVariantMap{}, {}, !busy);
        }
        struct Op { const char *field; const char *id; const char *title; const char *text; const char *done; };
        for (const Op &op : {Op{"ReTagExtract", "rescan", "Rescanning files", "Your files and folders are being re-scanned to extract metadata and locate artwork.", "CompletedItems"},
                             Op{"ReIdentify", "reidentify", "Re-identifying", "Matching your files to Roon's database again.", "CompletedItems"},
                             Op{"MetadataUpdate", "metadataUpdate", "Updating metadata", "Roon is updating the metadata of your library.", "CompletedItems"},
                             Op{"AudioAnalysis", "analysis", "Analyzing audio", "Your files are being analyzed for volume leveling, crossfade and waveform displays.", "CompletedItems"},
                             Op{"AdditionalImageRetrieval", "images", "Retrieving images", "Roon is fetching additional images for your library.", "CompletedItems"}}) {
            const RoonObject *st = g.object(bw->ref(QLatin1String(op.field)));
            if (working(st))
                add(QLatin1String(op.id), QLatin1String(op.id), QStringLiteral("progress"), QLatin1String(op.title), QLatin1String(op.text), {},
                    st->field(QStringLiteral("TotalItems")).toInt() > 0 ? progressOf(st, op.done) : QVariantMap{});
        }
        if (const RoonObject *mi = g.object(bw->ref(QStringLiteral("MetadataImprovement")))) {
            if (mi->field(QStringLiteral("IsStalledOnNetwork")).toBool())
                add(QStringLiteral("improver"), QStringLiteral("improver"), QStringLiteral("warning"), QStringLiteral("Metadata improver"),
                    QStringLiteral("Roon is having trouble verifying your connection with our servers, so metadata improvement has been paused. Check your internet "
                                   "connection and make sure that you're running the latest version of Roon."));
            else if (working(mi))
                add(QStringLiteral("improver"), QStringLiteral("improver"), QStringLiteral("progress"), QStringLiteral("Metadata improver"), QStringLiteral("Working"), {},
                    mi->field(QStringLiteral("TotalItems")).toInt() > 0 ? progressOf(mi, "CompletedItems") : QVariantMap{});
        }
        for (const auto &[field, service] : {std::pair{"TidalLibrarySync", "TIDAL"}, std::pair{"QobuzLibrarySync", "Qobuz"}, std::pair{"KKBoxLibrarySync", "KKBOX"}}) {
            const RoonObject *st = g.object(bw->ref(QLatin1String(field)));
            if (working(st))
                add(QLatin1String("sync-") + QLatin1String(field), QStringLiteral("sync"), QStringLiteral("progress"),
                    QStringLiteral("Matching tracks to your %1 playlists").arg(QLatin1String(service)), QStringLiteral("Syncing"));
        }
        // "Time for background work: Scheduled metadata updates haven't run in 7+ days." (label__bgwork_halted / bgwork stale dialog).
        const qint64 lastRun = dotnetMs(bw->field(QStringLiteral("LastSuccessfulMaintenanceRun")));
        if (bw->field(QStringLiteral("BackgroundWorkSchedulingEnabled")).toBool() && !bw->field(QStringLiteral("IsAlertSnoozed")).toBool() && lastRun > 0
            && QDateTime::currentMSecsSinceEpoch() - lastRun > qint64(7) * 24 * 3600 * 1000)
            add(QStringLiteral("bgwork-stale"), QStringLiteral("bgworkStale"), QStringLiteral("warning"), QStringLiteral("Time for background work"),
                QStringLiteral("Scheduled metadata updates haven't run in 7+ days."), {}, {},
                {{QStringLiteral("label"), QStringLiteral("View Details")}, {QStringLiteral("target"), QStringLiteral("settings/library")}});
    }
    // Automatic backups: the last attempt failed after the last success.
    if (const RoonObject *bk = broker ? g.object(broker->ref(QStringLiteral("Backups"))) : nullptr) {
        for (const RoonObject *d : g.resolveItems(g.object(bk->ref(QStringLiteral("AutomaticBackups"))))) {
            const RoonObject *st = g.object(d->ref(QStringLiteral("Status")));
            if (!st)
                continue;
            const qint64 failed = dotnetMs(st->field(QStringLiteral("LastFailedBackupTimeUtc")));
            const qint64 ok = qMax(dotnetMs(st->field(QStringLiteral("LastSuccessfulAutoBackupTimeUtc"))), dotnetMs(st->field(QStringLiteral("LastSuccessfulBackupTimeUtc"))));
            if (failed > 0 && failed > ok) {
                add(QStringLiteral("backup-%1").arg(d->oid), QStringLiteral("backup"), QStringLiteral("error"), QStringLiteral("Automatic backups"),
                    QStringLiteral("Scheduled backup failed"),
                    QStringLiteral("An automatic backup task you've previously scheduled was attempted, but failed to complete successfully. View your Automatic backups to Learn more."),
                    {}, {{QStringLiteral("label"), QStringLiteral("View automatic backups")}, {QStringLiteral("target"), QStringLiteral("settings/backups")}});
                break;
            }
        }
    }
    // Storage locations that are enabled but offline (library.storage_offline).
    if (const RoonObject *locs = broker ? g.object(broker->ref(QStringLiteral("Locations"))) : nullptr) {
        for (const RoonObject *l : g.resolveItems(g.object(locs->ref(QStringLiteral("Locations"))))) {
            if (l->field(QStringLiteral("Category")).toInt() == 100 && l->field(QStringLiteral("IsEnabled")).toBool() && l->field(QStringLiteral("IsOnline")).isValid()
                && !l->field(QStringLiteral("IsOnline")).toBool()) {
                add(QStringLiteral("storage-offline"), QStringLiteral("storage"), QStringLiteral("warning"), QStringLiteral("Storage"),
                    QStringLiteral("It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected."), {}, {},
                    {{QStringLiteral("label"), QStringLiteral("Storage settings")}, {QStringLiteral("target"), QStringLiteral("settings/storage")}});
                break;
            }
        }
    }
    // Account.Nag (topbar_nag_alert): Severity, AlertText per language, Url.
    const RoonObject *accounts = broker ? g.object(broker->ref(QStringLiteral("Accounts"))) : nullptr;
    const RoonObject *account = accounts ? g.object(accounts->ref(QStringLiteral("Account"))) : nullptr;
    const QVariantMap nag = account ? account->field(QStringLiteral("Nag")).toMap() : QVariantMap();
    if (!nag.isEmpty() && !nag.value(QStringLiteral("Severity")).toString().isEmpty()) {
        const QVariantMap text = stringDictionary(nag.value(QStringLiteral("AlertText")));
        const QString t = text.value(QStringLiteral("en"), text.isEmpty() ? QVariant(QString()) : text.constBegin().value()).toString();
        add(QStringLiteral("nag"), QStringLiteral("nag"), nag.value(QStringLiteral("Severity")).toString(), QStringLiteral("Account"), t, {}, {},
            nag.value(QStringLiteral("Url")).toString().isEmpty() ? QVariantMap{} : QVariantMap{{QStringLiteral("label"), QStringLiteral("Learn more")}, {QStringLiteral("url"), nag.value(QStringLiteral("Url")).toString()}});
    }
    QVariantList toasts;
    for (const QVariantMap &t : m_alertToasts)
        toasts.append(t);
    // count: the rows that need attention (warning, error); total: every row, including finished and in-progress work.
    int attention = 0;
    for (const QVariant &it : items) {
        const QString sev = it.toMap().value(QStringLiteral("severity")).toString();
        attention += sev == QLatin1String("warning") || sev == QLatin1String("error");
    }
    m_roon->setAlerts({{QStringLiteral("items"), items}, {QStringLiteral("toasts"), toasts}, {QStringLiteral("count"), attention},
                       {QStringLiteral("total"), int(items.size())}});
}

// Broker::AlertIssued(Alert): Roon's toasts (the alert bar). Kept as a short history in alerts.toasts: {id, type: info|error, sender, name,
// textKey, parameters, atMs}. The event argument is the Alert value struct; its decoding is inferred (the same inline struct form as a call argument).
void LiveSource::watchAlertEvents()
{
    if (!m_session)
        return;
    connect(&m_session->graph(), &ObjectGraph::eventReceived, this, [this](quint64, const QString &name, const QByteArray &argBytes) {
        if (!name.endsWith(QLatin1String("::AlertIssued")) || !m_session)
            return;
        const QVariantMap a = m_session->graph().decodeReturnValue(argBytes).toMap();
        if (a.isEmpty() || a.value(QStringLiteral("TextKey")).toString().isEmpty())
            return;
        m_alertToasts.append({{QStringLiteral("id"), QString::fromLatin1(a.value(QStringLiteral("AlertId")).toByteArray().toHex())},
                              {QStringLiteral("type"), a.value(QStringLiteral("Type")).toInt() == 1 ? QStringLiteral("error") : QStringLiteral("info")},
                              {QStringLiteral("sender"), a.value(QStringLiteral("Sender")).toString()}, {QStringLiteral("name"), a.value(QStringLiteral("Name")).toString()},
                              {QStringLiteral("textKey"), a.value(QStringLiteral("TextKey")).toString()},
                              {QStringLiteral("parameters"), stringDictionary(a.value(QStringLiteral("TextParameters")))},
                              {QStringLiteral("atMs"), QDateTime::currentMSecsSinceEpoch()}});
        while (m_alertToasts.size() > 20)
            m_alertToasts.removeFirst();
        publishAlerts();
    });
}

} // namespace loom
