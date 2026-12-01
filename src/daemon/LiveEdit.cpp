// LiveSource: library edits the way the official client sends them (Library::Edit, ReScan, SetProfileRating,
// DeleteHistory ...): hide, rescan / re-identify / re-analyze, album rating and pick, album versions, history
// delete / move, Listen Later bulk state, and the metadata editors (read side + title / version / date /
// genres). Every call is a builder from intern/GapCalls.h, byte-checked in tst_intern.
// See docs/ipc-protocol.md "Library edits".
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/GapCalls.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QTimer>

#include <memory>

namespace loom {

using namespace intern;

namespace {

QList<quint64> oidsOf(const QVariantMap &a, const char *list = "oids", const char *one = "oid")
{
    QList<quint64> out;
    for (const QVariant &v : a.value(QLatin1String(list)).toList())
        if (const quint64 o = v.toULongLong())
            out << o;
    if (out.isEmpty())
        if (const quint64 o = a.value(QLatin1String(one)).toULongLong())
            out << o;
    return out;
}

bool isAlbum(const RoonObject *o) { return o && (o->typeName.endsWith(QLatin1String(".AlbumLite")) || o->typeName.endsWith(QLatin1String(".Album"))); }
bool isTrack(const RoonObject *o) { return o && (o->typeName.endsWith(QLatin1String(".TrackLite")) || o->typeName.endsWith(QLatin1String(".Track"))); }

// NullDate blob: flexInt(year << 16 | month << 8 | day); "1999-12-31", "1999-12", "1999" or "".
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

// "1999-12-31" -> NullDate bytes; ok=false for text that is no date.
QByteArray dateBlob(const QString &text, bool *ok)
{
    static const QRegularExpression re(QStringLiteral("^\\s*(\\d{4})(?:-(\\d{1,2}))?(?:-(\\d{1,2}))?\\s*$"));
    *ok = true;
    if (text.trimmed().isEmpty())
        return {};
    const auto m = re.match(text);
    if (!m.hasMatch() || (m.captured(3).size() && !m.captured(2).size())) {
        *ok = false;
        return {};
    }
    const int mo = m.captured(2).toInt(), d = m.captured(3).toInt();
    if (mo > 12 || d > 31) {
        *ok = false;
        return {};
    }
    return calls::nullDateValue(m.captured(1).toInt(), mo, d);
}

QString prefOf(const QVariantMap &i, bool optional)
{
    const bool custom = i.value(QStringLiteral("EditValue")).isValid() || (optional && i.value(QStringLiteral("ClearBaseValue")).toBool());
    if (custom)
        return QStringLiteral("edit");
    const QVariant pl = i.value(QStringLiteral("PreferLocalValue"));
    const bool preferLocal = pl.isValid() ? pl.toBool() : i.value(QStringLiteral("BasePreferLocalValue")).toBool();
    return i.value(QStringLiteral("HasMetadataLayer")).toBool() && !preferLocal ? QStringLiteral("meta") : QStringLiteral("file");
}

// One Edit*Info unit (string, bool, int or date) as the editor shows it: the final value, each layer, the
// layer the value comes from ("edit" | "meta" | "file").
QVariantMap unitOf(const QVariantMap &i, bool optional, bool date = false)
{
    auto val = [&](const char *k) { return date ? QVariant(dateText(i.value(QLatin1String(k)))) : i.value(QLatin1String(k)); };
    return {
        {QStringLiteral("value"), val("Value")},
        {QStringLiteral("file"), val("LocalValue")},
        {QStringLiteral("meta"), val("MetadataValue")},
        {QStringLiteral("edit"), val("EditValue")},
        {QStringLiteral("preference"), prefOf(i, optional)},
        {QStringLiteral("hasFile"), i.value(QStringLiteral("HasLocalLayer")).toBool()},
        {QStringLiteral("hasMeta"), i.value(QStringLiteral("HasMetadataLayer")).toBool()},
        {QStringLiteral("hasEdit"), i.value(QStringLiteral("HasEditLayer")).toBool()},
    };
}

QStringList stringsIn(const ObjectGraph &g, const QVariant &blob)
{
    QStringList out;
    for (const QVariant &s : g.decodeInlineList(blob.toByteArray(), PropType::String))
        if (!s.toString().isEmpty())
            out << s.toString();
    return out;
}

QVariantMap listUnitOf(const ObjectGraph &g, const QVariantMap &i)
{
    return {
        {QStringLiteral("values"), stringsIn(g, i.value(QStringLiteral("Values")))},
        {QStringLiteral("file"), stringsIn(g, i.value(QStringLiteral("LocalValues")))},
        {QStringLiteral("meta"), stringsIn(g, i.value(QStringLiteral("MetadataValues")))},
        {QStringLiteral("adds"), stringsIn(g, i.value(QStringLiteral("AddValues")))},
        {QStringLiteral("removes"), stringsIn(g, i.value(QStringLiteral("RemoveValues")))},
        {QStringLiteral("hasFile"), i.value(QStringLiteral("HasLocalLayer")).toBool()},
        {QStringLiteral("hasMeta"), i.value(QStringLiteral("HasMetadataLayer")).toBool()},
        {QStringLiteral("hasEdit"), i.value(QStringLiteral("HasEditLayer")).toBool()},
    };
}

} // namespace

void LiveSource::sendLibraryCalls(const QList<Call> &list, const QString &failed, std::function<void()> after)
{
    const quint64 library = m_session->serviceOid(QStringLiteral("Library"));
    if (!library || list.isEmpty())
        return;
    QPointer<LiveSource> self(this);
    auto left = std::make_shared<int>(0);
    for (const Call &c : list)
        *left += c.reply ? 1 : 0;
    for (const Call &c : list) {
        if (!c.reply) {
            m_session->callNoReply(library, c.service, c.method, c.types, c.args);
            continue;
        }
        m_session->call(library, c.service, c.method, c.types, c.args, [self, failed, left, after](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(failed.arg(r.status));
            if (--*left == 0 && after)
                after();
        }, 30000);
    }
    if (*left == 0 && after)
        after();
}

bool LiveSource::handleEditCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{
        QStringLiteral("libHide"), QStringLiteral("libReScan"), QStringLiteral("libReIdentify"), QStringLiteral("libReAnalyze"),
        QStringLiteral("albumRating"), QStringLiteral("albumPick"), QStringLiteral("versionsMakePrimary"), QStringLiteral("versionsRemove"),
        QStringLiteral("versionsGroup"), QStringLiteral("historyDelete"), QStringLiteral("historyMove"),
        QStringLiteral("listenLaterMarkAllUnplayed"), QStringLiteral("listenLaterClearPlayed"), QStringLiteral("listenLaterSetState"),
        QStringLiteral("editLoad"), QStringLiteral("editSave"), QStringLiteral("editClear"),
    };
    if (!mine.contains(command))
        return false;
    if (command == QLatin1String("editClear")) {
        clearEditInfo();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const QString kind = args.value(QStringLiteral("kind")).toString();
    const bool tracks = kind == QLatin1String("track");
    const QString base = tracks ? QStringLiteral("TrackBase") : QStringLiteral("AlbumBase");
    QPointer<LiveSource> self(this);

    // Albums / tracks named by object id; anything that isn't one is dropped.
    auto items = [&](const QList<quint64> &oids) {
        QList<quint64> out;
        for (quint64 o : oids)
            if (tracks ? isTrack(g.object(o)) : isAlbum(g.object(o)))
                out << o;
        return out;
    };

    if (command == QLatin1String("libHide")) {
        // Library::Edit(LibraryEdit{Albums|Tracks: [..{IsUserHidden}]}): AlbumLite.AlbumId / TrackLite.TrackId.
        QList<quint64> ids;
        for (quint64 o : items(oidsOf(args)))
            if (const quint64 id = g.object(o)->field(tracks ? QStringLiteral("TrackId") : QStringLiteral("AlbumId")).toULongLong())
                ids << id;
        if (ids.isEmpty())
            return true;
        const bool hide = args.value(QStringLiteral("hide"), true).toBool();
        sendLibraryCalls(tracks ? calls::hideTracks(m_session->remoting(), ids, hide) : calls::hideAlbums(m_session->remoting(), ids, hide),
                         hide ? QStringLiteral("Roon couldn't hide that (%1).") : QStringLiteral("Roon couldn't unhide that (%1)."));
        return true;
    }
    if (command == QLatin1String("libReScan") || command == QLatin1String("libReIdentify") || command == QLatin1String("libReAnalyze")) {
        const QList<quint64> oids = items(oidsOf(args));
        if (oids.isEmpty())
            return true;
        const QString method = command == QLatin1String("libReScan") ? QStringLiteral("ReScan")
                             : command == QLatin1String("libReIdentify") ? QStringLiteral("ReIdentify") : QStringLiteral("ReAnalyze");
        sendLibraryCalls({calls::libraryRefsCall(method, base, oids)}, QStringLiteral("Roon couldn't do that (%1)."));
        return true;
    }
    if (command == QLatin1String("albumRating")) {
        // halfStars 1..10 (clamped, like the client); 0, a negative number or clear:true removes this profile's rating.
        const QList<quint64> oids = items(oidsOf(args));
        if (oids.isEmpty())
            return true;
        std::optional<int> stars;
        if (!args.value(QStringLiteral("clear")).toBool() && args.value(QStringLiteral("stars")).toInt() > 0)
            stars = qMin(10, args.value(QStringLiteral("stars")).toInt());
        sendLibraryCalls({calls::setProfileRating(m_session->profileId(), oids.first(), stars)},
                         QStringLiteral("Roon couldn't set the rating (%1)."));
        return true;
    }
    if (command == QLatin1String("albumPick")) {
        const RoonObject *al = g.object(args.value(QStringLiteral("oid")).toULongLong());
        const quint64 id = isAlbum(al) ? al->field(QStringLiteral("AlbumId")).toULongLong() : 0;
        if (!id)
            return true;
        std::optional<bool> on;   // null: back to what Roon's metadata says
        if (args.value(QStringLiteral("on")).isValid() && !args.value(QStringLiteral("on")).isNull())
            on = args.value(QStringLiteral("on")).toBool();
        sendLibraryCalls({calls::albumPick(m_session->remoting(), id, on)}, QStringLiteral("Roon couldn't change the pick (%1)."));
        return true;
    }
    if (command == QLatin1String("versionsMakePrimary") || command == QLatin1String("versionsRemove")) {
        auto ref = [&](quint64 oid) -> calls::VersionAlbum {
            const RoonObject *o = g.object(oid);
            return isAlbum(o) ? calls::VersionAlbum{o->field(QStringLiteral("AlbumId")).toULongLong(), oid} : calls::VersionAlbum{};
        };
        const calls::VersionAlbum primary = ref(args.value(QStringLiteral("oid")).toULongLong());
        if (!primary.albumId)
            return true;
        if (command == QLatin1String("versionsRemove")) {
            sendLibraryCalls({calls::versionsRemove(m_session->remoting(), primary.albumId)}, QStringLiteral("Roon couldn't remove it from the group (%1)."));
            return true;
        }
        QList<quint64> set = oidsOf(args, "set", "none");
        if (set.isEmpty())   // the open album's version group (Versions tab rows with grouped: true), never its other library versions
            for (const QVariant &v : m_roon->album().value(QStringLiteral("versions")).toList())
                if (v.toMap().value(QStringLiteral("grouped")).toBool())
                    set << v.toMap().value(QStringLiteral("oid")).toULongLong();
        QList<calls::VersionAlbum> all;
        for (quint64 o : set)
            if (const auto a = ref(o); a.albumId)
                all << a;
        sendLibraryCalls({calls::versionsMakePrimary(m_session->remoting(), primary, all)}, QStringLiteral("Roon couldn't make it the primary version (%1)."));
        return true;
    }
    if (command == QLatin1String("versionsGroup")) {
        // GetAlternateAlbumVersions(albums) -> the version set; its first album becomes primary, the others point at it.
        const QList<quint64> oids = items(oidsOf(args));
        if (oids.size() < 2) {
            m_roon->notify(QStringLiteral("Warning: Grouping duplicate albums failed."));
            return true;
        }
        const Call c = calls::getAlternateAlbumVersions(oids);
        m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self](const CallResult &r) {
            if (!self)
                return;
            if (!r.success) {
                self->m_roon->notify(QStringLiteral("Warning: Grouping duplicate albums failed."));
                return;
            }
            QList<quint64> albums;
            for (const QVariant &v : self->m_session->graph().decodeListReturn(r.payload)) {
                const QVariant a = v.toMap().value(QStringLiteral("Album"));
                if (a.metaType() == QMetaType::fromType<ObjRef>() && a.value<ObjRef>().oid)
                    albums << a.value<ObjRef>().oid;
            }
            for (quint64 o : std::as_const(albums))
                self->m_session->retain(o);
            self->untilComplete([self, albums] {
                const ObjectGraph &g = self->m_session->graph();
                QList<calls::VersionAlbum> all;
                for (quint64 o : albums) {
                    const RoonObject *al = g.object(o);
                    if (!al || !al->field(QStringLiteral("AlbumId")).toULongLong())
                        return false;
                    all << calls::VersionAlbum{al->field(QStringLiteral("AlbumId")).toULongLong(), o};
                }
                if (all.size() < 2) {
                    self->m_roon->notify(QStringLiteral("Warning: Grouping duplicate albums failed."));
                } else {
                    self->sendLibraryCalls({calls::versionsMakePrimary(self->m_session->remoting(), all.first(), all)},
                                           QStringLiteral("Warning: Grouping duplicate albums failed."));
                }
                for (quint64 o : albums)
                    self->m_session->release(o);
                return true;
            }, 10);
        }, 20000);
        return true;
    }
    if (command == QLatin1String("historyDelete") || command == QLatin1String("historyMove")) {
        // Only the IEnumerable<HistoryPlayBase> overloads: the Sooid / parameterless DeleteHistory wipe a whole profile.
        QList<quint64> plays;
        for (quint64 o : oidsOf(args, "plays", "play"))
            if (const RoonObject *p = g.object(o); p && p->typeName.endsWith(QLatin1String(".HistoryPlay")))
                plays << o;
        if (plays.isEmpty())
            return true;
        auto refresh = [self] {
            QTimer::singleShot(500, self.data(), [self] {
                if (self && self->m_session && self->m_session->state() == Session::State::Ready)
                    self->startBrowser(QStringLiteral("history"));
            });
        };
        const Call c = command == QLatin1String("historyDelete") ? calls::deleteHistory(plays)
                                                                  : calls::moveHistory(plays, args.value(QStringLiteral("profile")).toULongLong());
        if (command == QLatin1String("historyMove")) {
            const RoonObject *p = g.object(args.value(QStringLiteral("profile")).toULongLong());
            if (!p || !p->typeName.endsWith(QLatin1String(".Profile")))
                return true;
        }
        sendLibraryCalls({c}, QStringLiteral("Roon couldn't move those plays (%1)."), refresh);
        return true;
    }
    if (command == QLatin1String("listenLaterMarkAllUnplayed") || command == QLatin1String("listenLaterClearPlayed")
        || command == QLatin1String("listenLaterSetState")) {
        // The rows of the open Listen Later list: ListenLaterItem.State None 0, Pending 1, Played 2. The typed bulk
        // overloads take the Album / Track / Performer each item points at.
        const quint64 list = m_listRoots.value(QStringLiteral("listenlater"));
        const RoonObject *root = list ? g.object(list) : nullptr;
        if (!root) {
            m_roon->notify(QStringLiteral("Open Listen Later first."));
            return true;
        }
        int from = -1, to = 0;   // from: only items in this state (-1 any)
        QSet<quint64> only;
        if (command == QLatin1String("listenLaterMarkAllUnplayed")) {
            from = 2;
            to = 1;
        } else if (command == QLatin1String("listenLaterClearPlayed")) {
            from = 2;
            to = 0;
        } else {
            const QString st = args.value(QStringLiteral("state")).toString();
            to = st == QLatin1String("played") ? 2 : st == QLatin1String("unplayed") ? 1 : 0;
            for (quint64 o : oidsOf(args, "items", "item"))
                only.insert(o);
            if (only.isEmpty())
                return true;
        }
        QHash<QString, QList<quint64>> groups;
        for (const RoonObject *it : g.resolveItems(root)) {
            if ((from >= 0 && it->field(QStringLiteral("State")).toInt() != from) || (!only.isEmpty() && !only.contains(it->oid)))
                continue;
            for (const auto &[field, type] : {std::pair{"Album", "AlbumBase"}, std::pair{"Track", "TrackBase"}, std::pair{"Performer", "PerformerBase"}})
                if (const quint64 t = it->ref(QLatin1String(field))) {
                    groups[QLatin1String(type)] << t;
                    break;
                }
        }
        QList<Call> cs;
        for (auto it = groups.cbegin(); it != groups.cend(); ++it)
            cs << calls::setListenLaterBulk(m_session->profileId(), it.key(), it.value(), to);
        sendLibraryCalls(cs, QStringLiteral("Roon couldn't change Listen Later (%1)."),
                         [self] { if (self) self->loadList(QStringLiteral("listenlater"), {}); });
        return true;
    }
    if (command == QLatin1String("editLoad")) {
        loadEditInfo(kind, args.value(QStringLiteral("oid")).toULongLong());
        return true;
    }
    if (command == QLatin1String("editSave")) {
        saveEditInfo(args);
        return true;
    }
    return true;
}

// ---- metadata editors ------------------------------------------------------------------------------------

void LiveSource::clearEditInfo()
{
    for (quint64 o : std::exchange(m_editHeld, {}))
        if (m_session)
            m_session->release(o);
    m_editLayers.clear();
    m_editInfoRaw.clear();
    m_editOid = 0;
    m_editKind.clear();
    ++m_editSeq;
    m_roon->setEditInfo({});
}

// editInfo {kind, oid, albumId|trackId, loading, failed?, title, version?, originalReleaseDate?, releaseDate?, genres?,
//           performanceStartDate?, performanceEndDate?, hidden, pick, rating?, header{title, performedBy}}.
// Units: {value, file, meta, edit, preference: "edit"|"meta"|"file", hasFile, hasMeta, hasEdit}; genres: {values, file,
// meta, adds, removes, ...}.
void LiveSource::loadEditInfo(const QString &kind, quint64 oid)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const bool tracks = kind == QLatin1String("track");
    const RoonObject *target = g.object(oid);
    if (!(tracks ? isTrack(target) : isAlbum(target)))
        return;
    clearEditInfo();
    m_editKind = tracks ? QStringLiteral("track") : QStringLiteral("album");
    m_editOid = oid;
    const int seq = m_editSeq;
    m_roon->setEditInfo({{QStringLiteral("kind"), m_editKind}, {QStringLiteral("oid"), QString::number(oid)}, {QStringLiteral("loading"), true}});
    const Call c = tracks ? calls::getTrackEditInfo(oid) : calls::getAlbumEditInfo(oid);
    QPointer<LiveSource> self(this);
    m_session->call(m_session->serviceOid(QStringLiteral("Library")), c.service, c.method, c.types, c.args, [self, seq, tracks, oid](const CallResult &r) {
        if (!self || seq != self->m_editSeq)
            return;
        const ObjectGraph &g = self->m_session->graph();
        const QVariantMap info = r.success ? g.decodeReturnValue(r.payload).toMap() : QVariantMap();
        if (info.isEmpty()) {
            self->m_roon->setEditInfo({{QStringLiteral("kind"), self->m_editKind}, {QStringLiteral("oid"), QString::number(oid)}, {QStringLiteral("failed"), true}});
            self->m_roon->notify(QStringLiteral("Roon didn't send the editor (%1).").arg(r.status));
            return;
        }
        self->m_editInfoRaw = info;
        const QVariant subject = info.value(tracks ? QStringLiteral("Track") : QStringLiteral("Album"));
        if (subject.metaType() == QMetaType::fromType<ObjRef>() && subject.value<ObjRef>().oid) {
            self->m_session->retain(subject.value<ObjRef>().oid);
            self->m_editHeld << subject.value<ObjRef>().oid;
        }
        auto m = [&](const char *k) { return info.value(QLatin1String(k)).toMap(); };
        const RoonObject *self_o = g.object(oid);
        if (!self_o) {
            self->m_roon->setEditInfo({{QStringLiteral("kind"), self->m_editKind}, {QStringLiteral("oid"), QString::number(oid)}, {QStringLiteral("failed"), true}});
            return;
        }
        QVariantMap out{{QStringLiteral("kind"), self->m_editKind}, {QStringLiteral("oid"), QString::number(oid)}, {QStringLiteral("loading"), false}};
        QVariantMap layers;
        auto layer = [&](const char *key, const QVariantMap &u) {
            layers.insert(QLatin1String(key), QVariantMap{{QStringLiteral("file"), u.value(QStringLiteral("HasLocalLayer")).toBool()},
                                                         {QStringLiteral("meta"), u.value(QStringLiteral("HasMetadataLayer")).toBool()}});
        };
        out.insert(QStringLiteral("title"), unitOf(m("Title"), false));
        layer("title", m("Title"));
        auto bools = [&](const char *info, const char *key) {
            const QVariantMap u = m(info);
            QVariantMap b = unitOf(u, true);
            b.insert(QStringLiteral("value"), u.value(QStringLiteral("Value")).toBool());
            out.insert(QLatin1String(key), b);
            layer(key, u);
        };
        bools("IsUserHidden", "hidden");
        bools("IsPick", "pick");
        if (tracks) {
            out.insert(QStringLiteral("trackId"), self_o->field(QStringLiteral("TrackId")).toString());
            for (const char *k : {"PerformanceStartDate", "PerformanceEndDate"}) {
                const QString key = QString::fromLatin1(k).replace(0, 1, QString::fromLatin1(k).at(0).toLower());
                out.insert(key, unitOf(m(k), true, true));
                layer(qPrintable(key), m(k));
            }
        } else {
            out.insert(QStringLiteral("albumId"), self_o->field(QStringLiteral("AlbumId")).toString());
            out.insert(QStringLiteral("version"), unitOf(m("Version"), true));
            layer("version", m("Version"));
            for (const char *k : {"OriginalReleaseDate", "ReleaseDate"}) {
                const QString key = QString::fromLatin1(k).replace(0, 1, QString::fromLatin1(k).at(0).toLower());
                out.insert(key, unitOf(m(k), true, true));
                layer(qPrintable(key), m(k));
            }
            out.insert(QStringLiteral("genres"), listUnitOf(g, m("Genres")));
            layer("genres", m("Genres"));
            out.insert(QStringLiteral("rating"), unitOf(m("Rating"), true));
        }
        self->m_editLayers = layers;
        if (const RoonObject *t = g.object(subject.value<ObjRef>().oid)) {
            QVariantMap header{{QStringLiteral("title"), t->str(QStringLiteral("Title"))},
                               {QStringLiteral("performedBy"), t->str(QStringLiteral("PerformedBy"))}};
            out.insert(QStringLiteral("header"), header);
        }
        self->m_roon->setEditInfo(out);
    }, 20000);
}

// editSave {kind, oid, fields: {title:{pref, value}, version, originalReleaseDate, releaseDate (albums);
// performanceStartDate, performanceEndDate (tracks); genres:{values:[..]} (albums); hidden: bool; pick:{pref, value}}}.
// pref "edit" sets value, "meta" / "file" go back to that layer (EditRefUnit / EditValUnit / EditListUnit .Save).
void LiveSource::saveEditInfo(const QVariantMap &args)
{
    if (!m_session || m_session->state() != Session::State::Ready || m_editKind.isEmpty() || m_editOid != args.value(QStringLiteral("oid")).toULongLong())
        return;
    const ObjectGraph &g = m_session->graph();
    const bool tracks = m_editKind == QLatin1String("track");
    const RoonObject *o = g.object(m_editOid);
    const quint64 id = o ? o->field(tracks ? QStringLiteral("TrackId") : QStringLiteral("AlbumId")).toULongLong() : 0;
    if (!id)
        return;
    Remoting &rem = m_session->remoting();
    const QVariantMap fields = args.value(QStringLiteral("fields")).toMap();
    QList<calls::EditMember> members;
    bool bad = false;
    // EditValUnit.Save (bools, ints) sets PreferLocalValue only when the field has both a file and a metadata layer;
    // EditRefUnit.Save (strings, dates) sets it for every "file" / "meta" choice.
    auto preferLocalVal = [&](const QString &key, const QString &pref) {
        const QVariantMap l = m_editLayers.value(key).toMap();
        return l.value(QStringLiteral("file")).toBool() && l.value(QStringLiteral("meta")).toBool() && pref != QLatin1String("edit")
                   ? QVariant(pref == QLatin1String("file")) : QVariant();
    };
    auto preferLocalRef = [](const QString &pref) { return pref != QLatin1String("edit") ? QVariant(pref == QLatin1String("file")) : QVariant(); };
    auto unit = [&](const QString &, const QVariantMap &f, bool required, bool date) -> calls::EditUnit {
        const QString pref = f.value(QStringLiteral("pref")).toString();
        if (pref != QLatin1String("edit")) {
            calls::EditUnit u = calls::revertEdit();
            u.preferLocal = preferLocalRef(pref);
            return u;
        }
        QVariant v = f.value(QStringLiteral("value"));
        if (date) {
            bool ok = false;
            const QByteArray b = dateBlob(v.toString(), &ok);
            if (!ok) {
                m_roon->notify(QStringLiteral("Roon needs a date like 1999-12-31 (month and day are optional)."));
                bad = true;
            }
            return calls::customEdit(b.isEmpty() ? QVariant() : QVariant(b));
        }
        if (required && v.toString().trimmed().isEmpty()) {
            m_roon->notify(QStringLiteral("The title can't be empty."));
            bad = true;
        }
        return calls::customEdit(v.toString().isEmpty() ? QVariant() : v);
    };
    if (fields.contains(QStringLiteral("title")))
        members.append({QStringLiteral("Title"), calls::editRequiredRefUnit(rem, unit(QStringLiteral("title"), fields.value(QStringLiteral("title")).toMap(), true, false))});
    if (fields.contains(QStringLiteral("hidden")))
        members.append({QStringLiteral("IsUserHidden"), calls::editOptionalValUnit(rem, QStringLiteral("bool"),
                        fields.value(QStringLiteral("hidden")).toBool() ? calls::quickEdit(true) : calls::clearEdits())});
    if (fields.contains(QStringLiteral("pick"))) {
        const QVariantMap f = fields.value(QStringLiteral("pick")).toMap();
        calls::EditUnit u = f.value(QStringLiteral("pref")).toString() == QLatin1String("edit") ? calls::customEdit(f.value(QStringLiteral("value")).toBool())
                                                                                            : calls::revertEdit();
        if (u.kind == calls::EditUnit::Revert)
            u.preferLocal = preferLocalVal(QStringLiteral("pick"), f.value(QStringLiteral("pref")).toString());
        members.append({QStringLiteral("IsPick"), calls::editOptionalValUnit(rem, QStringLiteral("bool"), u)});
    }
    const QString dateType = QStringLiteral("Sooloos.NullDate");
    if (tracks) {
        for (const char *k : {"performanceStartDate", "performanceEndDate"})
            if (fields.contains(QLatin1String(k))) {
                QString member = QLatin1String(k);
                member[0] = member.at(0).toUpper();
                members.append({member, calls::editOptionalRefUnit(rem, dateType, unit(QLatin1String(k), fields.value(QLatin1String(k)).toMap(), false, true))});
            }
    } else {
        if (fields.contains(QStringLiteral("version")))
            members.append({QStringLiteral("Version"), calls::editOptionalRefUnit(rem, QStringLiteral("string"),
                            unit(QStringLiteral("version"), fields.value(QStringLiteral("version")).toMap(), false, false))});
        for (const char *k : {"originalReleaseDate", "releaseDate"})
            if (fields.contains(QLatin1String(k))) {
                QString member = QLatin1String(k);
                member[0] = member.at(0).toUpper();
                members.append({member, calls::editOptionalRefUnit(rem, dateType, unit(QLatin1String(k), fields.value(QLatin1String(k)).toMap(), false, true))});
            }
        if (fields.contains(QStringLiteral("genres"))) {
            // EditListUnit.Save (only add / remove): ClearEdits, AddValues = chosen ones the layers don't have,
            // RemoveValues = layer values that were unchosen.
            const QVariantMap genres = m_editInfoRaw.value(QStringLiteral("Genres")).toMap();
            QStringList layersHave = stringsIn(g, genres.value(QStringLiteral("MetadataValues")));
            for (const QString &s : stringsIn(g, genres.value(QStringLiteral("LocalValues"))))
                if (!layersHave.contains(s))
                    layersHave << s;
            const QStringList want = fields.value(QStringLiteral("genres")).toMap().value(QStringLiteral("values")).toStringList();
            QStringList add, remove;
            for (const QString &s : want)
                if (!layersHave.contains(s) && !add.contains(s))
                    add << s;
            for (const QString &s : std::as_const(layersHave))
                if (!want.contains(s))
                    remove << s;
            members.append({QStringLiteral("Genres"), calls::editStringListUnit(rem, add, remove)});
        }
    }
    if (bad || members.isEmpty())
        return;
    const QByteArray edit = tracks ? calls::trackEditStruct(rem, id, members) : calls::albumEditStruct(rem, id, members);
    const Call c = tracks ? calls::libraryEdit(rem, {}, {edit}) : calls::libraryEdit(rem, {edit}, {});
    QPointer<LiveSource> self(this);
    const QString kind = m_editKind;
    const quint64 oid = m_editOid;
    sendLibraryCalls({c}, QStringLiteral("Roon couldn't save the edits (%1)."), [self, kind, oid] {
        if (self && self->m_editOid == oid)
            self->loadEditInfo(kind, oid);   // what the editor shows now
    });
}

} // namespace loom
