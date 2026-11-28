// loom-probe: headless, read-only checks against a real Roon Core.
// Nothing here changes anything on the Core: no play/seek/volume/edit calls.
#include "Sood.h"
#include "intern/Session.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QImageReader>
#include <QBuffer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTextStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace loom;
using namespace loom::intern;

namespace {

QTextStream out(stdout);

void say(const QString &s)
{
    out << s << Qt::endl;
}

QString describe(const QVariant &v)
{
    if (!v.isValid())
        return QStringLiteral("null");
    if (v.metaType() == QMetaType::fromType<ObjRef>())
        return QStringLiteral("@%1").arg(v.value<ObjRef>().oid);
    if (v.metaType() == QMetaType::fromType<QByteArray>())
        return QStringLiteral("0x%1").arg(QString::fromLatin1(v.toByteArray().toHex().left(48)));
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        const auto m = v.toMap();
        return QStringLiteral("{%1 (%2 fields)}").arg(m.value(QStringLiteral("$type")).toString()).arg(m.size() - 1);
    }
    QString s = v.toString();
    if (s.size() > 80)
        s = s.left(77) + QStringLiteral("...");
    return s;
}

void dumpObject(const RoonObject *o, const QString &indent = QStringLiteral("    "))
{
    if (!o) {
        say(indent + QStringLiteral("(missing)"));
        return;
    }
    say(indent + QStringLiteral("%1 @%2%3").arg(o->typeName).arg(o->oid).arg(o->isCollection ? QStringLiteral(" [%1 items, count %2]").arg(o->items.size()).arg(o->count) : QString()));
    QStringList keys = o->fields.keys();
    keys.sort();
    static const QRegularExpression privateField(QStringLiteral("Username|Email|Password|Token|Secret"), QRegularExpression::CaseInsensitiveOption);
    for (const QString &k : keys)
        say(indent + QStringLiteral("  %1 = %2").arg(k, privateField.match(k).hasMatch() ? QStringLiteral("(hidden)") : describe(o->fields.value(k))));
}

class Probe : public QObject {
public:
    QString wantCore, recordPath, searchTerm, hostOverride, coreIdOverride, dumpMockPath, dumpType, dumpNpPath;
    int soakSeconds = 0;
    bool verbose = false;
    bool tidalGenres = false;
    bool lyrics = false;

    void start()
    {
        if (!hostOverride.isEmpty() && !coreIdOverride.isEmpty()) {
            CoreInfo c;
            c.host = QHostAddress(hostOverride);
            c.uniqueId = coreIdOverride;
            c.name = hostOverride;
            m_core = c;
            openSession();
            return;
        }
        say(QStringLiteral("== SOOD"));
        connect(&m_sood, &Sood::coreFound, this, [](const CoreInfo &c) {
            say(QStringLiteral("  found %1 (%2) at %3, http_port %4, unique_id %5")
                    .arg(c.name, c.version, c.host.toString()).arg(c.httpPort).arg(c.uniqueId));
        });
        connect(&m_sood, &Sood::finished, this, [this] {
            const auto cores = m_sood.cores();
            for (const CoreInfo &c : cores) {
                if (wantCore.isEmpty() || c.name.compare(wantCore, Qt::CaseInsensitive) == 0) {
                    m_core = c;
                    pass(QStringLiteral("SOOD found the Core with unique_id and http_port"));
                    if (verbose)
                        for (auto it = c.props.cbegin(); it != c.props.cend(); ++it)
                            say(QStringLiteral("    %1 = %2").arg(it.key(), it.value().toString()));
                    openSession();
                    return;
                }
            }
            fail(QStringLiteral("SOOD found no matching Core"));
            finish();
        });
        m_sood.query();
    }

private:
    void pass(const QString &what) { say(QStringLiteral("  PASS  ") + what); ++m_pass; }
    void fail(const QString &what) { say(QStringLiteral("  FAIL  ") + what); ++m_fail; }

    void openSession()
    {
        say(QStringLiteral("== internal protocol, %1:9332").arg(m_core.host.toString()));
        if (!recordPath.isEmpty()) {
            if (m_session.startRecording(recordPath))
                say(QStringLiteral("  recording raw stream to %1").arg(recordPath));
            else
                say(QStringLiteral("  can't record to %1").arg(recordPath));
        }
        connect(&m_session, &Session::frameIn, this, [this](const Frame &f) {
            m_cmdCounts[f.cmd]++;
            if (f.cmd == SrvFlush)
                m_flushTimes.append(m_session.elapsedMs());
            if (m_traceFrames)
                say(QStringLiteral("    <- cmd %1 rid %2 len %3").arg(f.cmd).arg(f.rid ? QString::number(*f.rid) : QStringLiteral("-")).arg(f.body.size()));
        });
        connect(&m_session, &Session::stateChanged, this, [this](Session::State s) {
            if (s == Session::State::Loading)
                say(QStringLiteral("  handshake done after %1 ms").arg(m_session.elapsedMs()));
        });
        connect(&m_session, &Session::closed, this, [this](const QString &reason) {
            say(QStringLiteral("  session closed: %1").arg(reason));
            if (!m_finishing) {
                fail(QStringLiteral("session stayed up"));
                finish();
            }
        });
        connect(&m_session, &Session::ready, this, &Probe::onReady);
        m_session.open(m_core.host.toString(), m_core.uniqueId);
    }

    void onReady()
    {
        auto &g = m_session.graph();
        pass(QStringLiteral("handshake + GETSVC(root) + initial push ended by FLUSH after %1 ms (%2 types, %3 objects)")
                 .arg(m_session.elapsedMs()).arg(g.typeCount()).arg(g.objectCount()));
        reportHistogram();
        say(QStringLiteral("  %1 of %2 objects unreachable from the root service @%3").arg(m_session.unreachableCount()).arg(g.objectCount()).arg(m_session.rootOid()));
        if (verbose)
            dumpObject(g.object(m_session.rootOid()), QStringLiteral("    root: "));

        const QByteArray profile = m_session.profileId();
        if (profile.isEmpty())
            fail(QStringLiteral("profile Sooid in the graph"));
        else
            pass(QStringLiteral("profile Sooid %1 (%2 bytes)").arg(QString::fromLatin1(profile.toHex())).arg(profile.size()));

        say(QStringLiteral("== zones"));
        for (const RoonObject *z : g.byType(QStringLiteral("Zone"))) {
            if (verbose)
                dumpObject(z);
            QStringList names;
            for (const RoonObject *e : g.byType(QStringLiteral("Endpoint")))
                if (e->ref(QStringLiteral("Zone")) == z->oid)
                    names << e->str(QStringLiteral("Name"));
            const RoonObject *np = g.object(z->ref(QStringLiteral("NowPlaying")));
            QString playing;
            if (np) {
                for (const RoonObject *t : g.resolveItems(g.object(np->ref(QStringLiteral("Tracks"))))) {
                    playing = t->str(QStringLiteral("Title"));
                    break;
                }
                if (verbose)
                    dumpObject(np, QStringLiteral("      np: "));
            }
            say(QStringLiteral("  zone @%1 id %2 state %3 [%4] %5")
                    .arg(z->oid)
                    .arg(describe(z->field(QStringLiteral("ZoneId"))))
                    .arg(z->field(QStringLiteral("State")).toInt())
                    .arg(names.join(QStringLiteral(" + ")), playing.isEmpty() ? QString() : QStringLiteral("playing \"%1\"").arg(playing)));
        }
        const auto zones = g.byType(QStringLiteral("Zone"));
        if (zones.isEmpty())
            fail(QStringLiteral("zones in the graph"));
        else
            pass(QStringLiteral("%1 zones in the graph").arg(zones.size()));

        checkSearch();
    }

    void reportHistogram()
    {
        QStringList parts;
        for (auto it = m_cmdCounts.cbegin(); it != m_cmdCounts.cend(); ++it)
            parts << QStringLiteral("cmd%1=%2").arg(it.key()).arg(it.value());
        say(QStringLiteral("  frames so far: %1").arg(parts.join(QLatin1Char(' '))));
        QStringList ft;
        for (qint64 t : std::as_const(m_flushTimes).first(qMin<qsizetype>(m_flushTimes.size(), 8)))
            ft << QString::number(t);
        say(QStringLiteral("  FLUSH at ms: %1%2").arg(ft.join(QLatin1Char(' ')), m_flushTimes.size() > 8 ? QStringLiteral(" ...") : QString()));
    }

    // --- art over HTTP on the Core's http_port --------------------------------------
    void checkArt()
    {
        say(QStringLiteral("== art"));
        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
        QString key, url;
        // Use a search hit's cover: images in the initial graph can point at art the Core no longer has.
        for (quint64 oid : std::as_const(m_hitOids)) {
            const RoonObject *hit = m_session.graph().object(oid);
            const RoonObject *im = hit ? m_session.graph().object(hit->ref(QStringLiteral("Image"))) : nullptr;
            if (!im)
                continue;
            url = im->str(QStringLiteral("Url"));
            if (const auto m = keyRe.match(url); m.hasMatch()) {
                key = m.captured(1);
                break;
            }
        }
        if (key.isEmpty()) {
            fail(QStringLiteral("a search hit with a broker:///image/ cover"));
            checkPaging();
            return;
        }
        say(QStringLiteral("  image Url %1").arg(url));
        const QString base = QStringLiteral("http://%1:%2").arg(m_core.host.toString()).arg(m_core.httpPort);
        m_artPending = 2;
        fetchArt(QStringLiteral("%1/image/%2.jpg").arg(base, key), QStringLiteral("internal key, full size"));
        fetchArt(QStringLiteral("%1/image/%2.300.jpg").arg(base, key), QStringLiteral("internal key, scaled .300"));
    }

    void fetchArt(const QString &url, const QString &what)
    {
        QNetworkReply *reply = m_nam.get(QNetworkRequest(QUrl(url)));
        connect(reply, &QNetworkReply::finished, this, [this, reply, url, what] {
            reply->deleteLater();
            const QByteArray body = reply->readAll();
            QBuffer buf;
            buf.setData(body);
            QImageReader ir(&buf);
            const QSize size = ir.size();
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString desc = QStringLiteral("%1: HTTP %2, %3, %4 bytes, %5x%6")
                                     .arg(what).arg(code)
                                     .arg(reply->header(QNetworkRequest::ContentTypeHeader).toString())
                                     .arg(body.size()).arg(size.width()).arg(size.height());
            if (code == 200 && size.isValid())
                pass(desc);
            else
                fail(desc + QStringLiteral(" (") + url + QStringLiteral(")"));
            if (--m_artPending == 0)
                checkPaging();
        });
    }

    // --- Library::UnifiedSearch ------------------------------------------------------
    void checkSearch()
    {
        say(QStringLiteral("== UnifiedSearch \"%1\"").arg(searchTerm));
        Remoting &rem = m_session.remoting();
        const QByteArray params = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.SearchParameters"), {
            {QStringLiteral("ProfileId"), m_session.profileId()},
            {QStringLiteral("Terms"), searchTerm},
            {QStringLiteral("MaxCount"), 20},
            {QStringLiteral("MaxTopResultCount"), 10},
        });
        const qint64 t0 = m_session.elapsedMs();
        m_session.call(m_session.serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("UnifiedSearch"),
                       {QStringLiteral("SearchParameters"), QStringLiteral("ResultCallback<UnifiedSearchResults>")},
                       params, [this, t0](const CallResult &r) {
            if (!r.success) {
                fail(QStringLiteral("UnifiedSearch: %1").arg(r.status));
                checkArt();
                return;
            }
            const QVariant res = m_session.graph().decodeReturnValue(r.payload);
            if (res.metaType() != QMetaType::fromType<ObjRef>()) {
                fail(QStringLiteral("UnifiedSearch returned %1, not a reference").arg(describe(res)));
                checkArt();
                return;
            }
            m_searchRoot = res.value<ObjRef>().oid;
            say(QStringLiteral("  answered after %1 ms, result @%2").arg(m_session.elapsedMs() - t0).arg(m_searchRoot));
            // Results stream in as pushes; re-check whenever a batch lands.
            m_searchT0 = t0;
            m_searchConn = connect(&m_session.graph(), &ObjectGraph::flushed, this, [this] { evaluateSearch(false); });
            m_searchTimeout = new QTimer(this);
            m_searchTimeout->setSingleShot(true);
            connect(m_searchTimeout, &QTimer::timeout, this, [this] { evaluateSearch(true); });
            m_searchTimeout->start(10000);
            evaluateSearch(false);
        }, 30000);
    }

    void evaluateSearch(bool giveUp)
    {
        auto &g = m_session.graph();
        const RoonObject *root = g.object(m_searchRoot);
        if (!root && !giveUp)
            return;
        QList<const RoonObject *> hits;
        bool complete = root != nullptr;
        QSet<quint64> seen;
        static const QSet<QString> leaves = {
            QStringLiteral("AlbumLite"), QStringLiteral("TrackLite"), QStringLiteral("PerformerLite"), QStringLiteral("WorkLite"),
            QStringLiteral("Album"), QStringLiteral("Track"), QStringLiteral("Performer"), QStringLiteral("Work"),
        };
        std::function<void(const QVariant &)> visit = [&](const QVariant &v) {
            if (!v.isValid())
                return;
            QVariantHash fields;
            QString type;
            QVariantList items;
            bool isList = false;
            if (v.metaType() == QMetaType::fromType<ObjRef>()) {
                const quint64 oid = v.value<ObjRef>().oid;
                if (seen.contains(oid))
                    return;
                seen.insert(oid);
                const RoonObject *o = g.object(oid);
                if (!o || (!o->loaded && !o->isCollection)) {
                    complete = false;
                    return;
                }
                type = o->typeName;
                if (leaves.contains(type.section(QLatin1Char('.'), -1))) {
                    hits.append(o);
                    return;
                }
                fields = o->fields;
                isList = o->isCollection;
                items = o->items;
                if (isList && o->count != items.size()) {
                    complete = false;
                    return;
                }
            } else if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
                const QVariantMap m = v.toMap();
                type = m.value(QStringLiteral("$type")).toString();
                for (auto it = m.cbegin(); it != m.cend(); ++it)
                    fields.insert(it.key(), it.value());
            } else {
                return;
            }
            if (isList) {
                for (const QVariant &it : items)
                    visit(it);
            } else if (type.endsWith(QLatin1String(".AlbumLiteVersions"))) {
                visit(fields.value(QStringLiteral("Albums")));
            } else if (type.endsWith(QLatin1String(".TrackLiteVersions"))) {
                visit(fields.value(QStringLiteral("Tracks")));
            } else if (type.endsWith(QLatin1String(".TopSearchResult"))) {
                for (const char *n : {"Artist", "Album", "Track", "Work", "LibraryArtist", "LibraryAlbum", "LibraryTrack", "LibraryWork"})
                    visit(fields.value(QString::fromLatin1(n)));
            }
        };
        if (root) {
            for (const char *n : {"TopSearchResults", "TopAlbum", "TopLibraryAlbum", "Performers", "Composers", "Albums", "Tracks", "Works"})
                visit(root->fields.value(QString::fromLatin1(n)));
        }
        if (!complete && !giveUp)
            return;
        disconnect(m_searchConn);
        m_searchTimeout->stop();
        if (verbose && root)
            dumpObject(root);
        if (!dumpType.isEmpty()) {
            const auto objs = g.byType(dumpType);
            say(QStringLiteral("  %1 objects of type %2").arg(objs.size()).arg(dumpType));
            if (!objs.isEmpty()) {
                dumpObject(objs.first(), QStringLiteral("    %1: ").arg(dumpType));
                for (const QString &k : objs.first()->fields.keys())
                    if (const RoonObject *sub = g.object(objs.first()->ref(k)); sub && !sub->typeName.endsWith(QLatin1String(".Broker"))) {
                        dumpObject(sub, QStringLiteral("      %1: ").arg(k));
                        for (const QVariant &it : sub->items.mid(0, 2))
                            say(QStringLiteral("        item: %1").arg(describe(it)));
                        for (const RoonObject *io : g.resolveItems(sub).mid(0, 1))
                            dumpObject(io, QStringLiteral("        %1[0]: ").arg(k));
                    }
            }
        }
        int albums = 0, tracks = 0, artists = 0;
        for (const RoonObject *h : hits) {
            const QString t = h->typeName.section(QLatin1Char('.'), -1);
            if (t.startsWith(QLatin1String("Album"))) ++albums;
            else if (t.startsWith(QLatin1String("Track"))) ++tracks;
            else if (t.startsWith(QLatin1String("Performer"))) ++artists;
        }
        for (const RoonObject *h : hits.first(qMin<qsizetype>(hits.size(), 6)))
            say(QStringLiteral("    %1: %2").arg(h->typeName.section(QLatin1Char('.'), -1),
                                                h->str(QStringLiteral("Title")).isEmpty() ? h->str(QStringLiteral("Name")) : h->str(QStringLiteral("Title"))));
        const QString summary = QStringLiteral("UnifiedSearch results %1 after %2 ms: %3 albums, %4 tracks, %5 artists")
                                    .arg(complete ? QStringLiteral("complete") : QStringLiteral("INCOMPLETE"))
                                    .arg(m_session.elapsedMs() - m_searchT0).arg(albums).arg(tracks).arg(artists);
        if (complete && !hits.isEmpty())
            pass(summary);
        else
            fail(summary);
        // Prefer the track whose title is exactly the search term.
        for (int pass2 = 0; pass2 < 2 && !m_trackHit; ++pass2)
            for (const RoonObject *h : hits)
                if (!m_trackHit && h->typeName.endsWith(QLatin1String("TrackLite"))
                    && (pass2 == 1 || h->str(QStringLiteral("Title")) == searchTerm)) {
                    m_trackHit = h->oid;
                    m_session.retain(h->oid);
                }
        for (const RoonObject *h : hits)
            if (h->typeName.endsWith(QLatin1String("AlbumLite"))) {
                m_hitOids.append(h->oid);
                m_session.retain(h->oid);
            }
        checkArt();
    }

    // --- VirtualAlbumQuery + RetainPage(0) + ReleasePage -----------------------------
    void checkPaging()
    {
        say(QStringLiteral("== VirtualAlbumQuery + RetainPage(0)"));
        Remoting &rem = m_session.remoting();
        const QByteArray criteria = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), {
            {QStringLiteral("UiLanguage"), QStringLiteral("en")},
        });
        const QByteArray qparams = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.VirtualQueryParameters"), {
            {QStringLiteral("PageSize"), 40},
        });
        Args args;
        args.sooid(m_session.profileId()).raw(criteria).raw(qparams);
        const qint64 t0 = m_session.elapsedMs();
        m_session.call(m_session.serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("VirtualAlbumQuery"),
                       {QStringLiteral("Sooid"), QStringLiteral("AlbumQueryCriteria"), QStringLiteral("VirtualQueryParameters"),
                        QStringLiteral("ResultCallback<VirtualAlbumLiteQuery>")},
                       args.data(), [this, t0](const CallResult &r) {
            if (!r.success) {
                fail(QStringLiteral("VirtualAlbumQuery: %1").arg(r.status));
                startSoak();
                return;
            }
            BinaryReader rd(r.payload);
            m_queryOid = rd.flexLong();
            const RoonObject *q = m_session.graph().object(m_queryOid);
            say(QStringLiteral("  query @%1 after %2 ms").arg(m_queryOid).arg(m_session.elapsedMs() - t0));
            if (q && verbose)
                dumpObject(q);
            if (q)
                say(QStringLiteral("  album count %1").arg(describe(q->field(QStringLiteral("Count")))));
            m_traceFrames = verbose;
            m_pageNew.clear();
            m_session.retain(m_queryOid);
            m_eventConn = connect(&m_session.graph(), &ObjectGraph::eventReceived, this,
                                  [this](quint64 oid, const QString &name, const QByteArray &argsBytes) {
                if (oid != m_queryOid || !name.endsWith(QLatin1String("::Page")))
                    return;
                // Page(VirtualQuery sender, int pagen, IList<VirtualQueryElement<AlbumLite>> items);
                // the sender is the event's oid, so the args are pagen + collection.
                BinaryReader r(argsBytes);
                const qint32 pagen = r.integer();
                r.flexInt();   // collection body length
                const quint32 n = r.flexInt();
                m_pageElements.clear();
                for (quint32 i = 0; i < n && r.ok(); ++i)
                    m_pageElements.append(r.flexLong());
                say(QStringLiteral("  Page event: page %1, %2 elements%3").arg(pagen).arg(m_pageElements.size()).arg(r.ok() && r.atEnd() ? QString() : QStringLiteral(" (DECODE TROUBLE)")));
            });
            m_newConn = connect(&m_session.graph(), &ObjectGraph::objectChanged, this, [this](quint64 oid, const QString &, bool created) {
                if (created)
                    m_pageNew.append(oid);
            });
            const qint64 t1 = m_session.elapsedMs();
            m_session.call(m_queryOid, QStringLiteral("VirtualAlbumLiteQuery"), QStringLiteral("RetainPage"),
                           {QStringLiteral("int"), QStringLiteral("ResultCallback")}, Args().integer(0).data(),
                           [this, t1](const CallResult &rr) {
                m_traceFrames = false;
                say(QStringLiteral("  RetainPage(0) answered %1 after %2 ms").arg(rr.success ? QStringLiteral("Success") : rr.status).arg(m_session.elapsedMs() - t1));
                // Page rows should already be here: the Core pushes before it completes the callback.
                reportPage(QStringLiteral("at the RetainPage answer"));
                m_pageConn = connect(&m_session.graph(), &ObjectGraph::flushed, this, [this] {
                    disconnect(m_pageConn);
                    reportPage(QStringLiteral("after the next FLUSH"));
                    finishPaging();
                });
                QTimer::singleShot(3000, this, [this] {
                    if (m_pageConn) {
                        disconnect(m_pageConn);
                        say(QStringLiteral("  no FLUSH within 3 s after RetainPage"));
                        finishPaging();
                    }
                });
            }, 30000);
        }, 30000);
    }

    void reportPage(const QString &when)
    {
        auto &g = m_session.graph();
        int rows = 0;
        QStringList titles;
        QMap<QString, int> newTypes;
        const RoonObject *firstElement = nullptr;
        for (quint64 oid : std::as_const(m_pageNew)) {
            const RoonObject *o = g.object(oid);
            if (!o)
                continue;
            newTypes[o->typeName.section(QLatin1Char('.'), -1)]++;
            if (!o->typeName.contains(QLatin1String("VirtualQueryElement<")))
                continue;
            if (!firstElement)
                firstElement = o;
            const RoonObject *a = g.object(o->ref(QStringLiteral("Data")));
            if (a && !a->str(QStringLiteral("Title")).isEmpty()) {
                ++rows;
                if (titles.size() < 5)
                    titles << a->str(QStringLiteral("Title"));
            }
        }
        if (verbose) {
            QStringList t;
            for (auto it = newTypes.cbegin(); it != newTypes.cend(); ++it)
                t << QStringLiteral("%1x%2").arg(it.value()).arg(it.key());
            say(QStringLiteral("    new objects: %1").arg(t.join(QStringLiteral(", "))));
            if (firstElement) {
                dumpObject(firstElement, QStringLiteral("      element: "));
                const RoonObject *a = g.object(firstElement->ref(QStringLiteral("Data")));
                dumpObject(a, QStringLiteral("      album: "));
                if (a) {
                    for (const QString &k : a->fields.keys())
                        if (const RoonObject *sub = g.object(a->ref(k)))
                            dumpObject(sub, QStringLiteral("        %1: ").arg(k));
                }
            }
            if (const RoonObject *q = g.object(m_queryOid))
                dumpObject(q, QStringLiteral("      query: "));
        }
        if (!m_pageElements.isEmpty()) {
            rows = 0;
            titles.clear();
            for (quint64 e : std::as_const(m_pageElements)) {
                const RoonObject *el = g.object(e);
                const RoonObject *a = el ? g.object(el->ref(QStringLiteral("Data"))) : nullptr;
                if (a && !a->str(QStringLiteral("Title")).isEmpty()) {
                    ++rows;
                    if (titles.size() < 5)
                        titles << a->str(QStringLiteral("Title"));
                }
            }
        }
        say(QStringLiteral("  %1: %2 album rows%3").arg(when).arg(rows).arg(titles.isEmpty() ? QString() : QStringLiteral(" (") + titles.join(QStringLiteral(", ")) + QStringLiteral(")")));
        m_pageRows = qMax(m_pageRows, rows);
    }

    void dumpMock()
    {
        auto &g = m_session.graph();
        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
        QJsonArray albums;
        for (quint64 e : std::as_const(m_pageElements)) {
            const RoonObject *el = g.object(e);
            const RoonObject *a = el ? g.object(el->ref(QStringLiteral("Data"))) : nullptr;
            if (!a)
                continue;
            const RoonObject *fmt = g.object(a->ref(QStringLiteral("AlbumFormat")));
            const RoonObject *im = g.object(a->ref(QStringLiteral("Image")));
            const auto m = keyRe.match(im ? im->str(QStringLiteral("Url")) : QString());
            albums.append(QJsonObject{
                {QStringLiteral("key"), QString::number(a->field(QStringLiteral("AlbumId")).toULongLong())},
                {QStringLiteral("title"), a->str(QStringLiteral("Title"))},
                {QStringLiteral("artist"), a->str(QStringLiteral("PerformedBy"))},
                {QStringLiteral("format"), fmt ? fmt->str(QStringLiteral("FormatString")) : QString()},
                {QStringLiteral("image"), m.hasMatch() ? m.captured(1) : QString()},
            });
        }
        QFile f(dumpMockPath);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(QJsonDocument(QJsonObject{{QStringLiteral("albums"), albums},
                                              {QStringLiteral("total"), g.object(m_queryOid) ? g.object(m_queryOid)->field(QStringLiteral("Count")).toInt() : 0}})
                        .toJson(QJsonDocument::Indented));
            say(QStringLiteral("  wrote %1 albums to %2").arg(albums.size()).arg(dumpMockPath));
        }
    }

    // Library::GetLyrics for whatever a zone is playing (read-only).
    void fetchLyrics(quint64 trackOid, const QString &label)
    {
        m_session.call(m_session.serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetLyrics"),
                       {QStringLiteral("TrackBase"), QStringLiteral("ResultCallback<Lyrics>")}, Args().ref(trackOid).data(),
                       [this, label](const CallResult &r) {
            const QVariantMap m = m_session.graph().decodeReturnValue(r.payload).toMap();
            const QString lrc = m.value(QStringLiteral("LRC")).toString();
            const QString text = m.value(QStringLiteral("Text")).toString();
            say(QStringLiteral("  GetLyrics(%1): %2, LRC %3 chars, Text %4 chars").arg(label, r.success ? QStringLiteral("Success") : r.status)
                    .arg(lrc.size()).arg(text.size()));
            if (!lrc.isEmpty())
                say(QStringLiteral("    LRC head: %1").arg(lrc.left(160).replace(QLatin1Char('\n'), QStringLiteral(" / "))));
            if (r.success && (!lrc.isEmpty() || !text.isEmpty()))
                pass(QStringLiteral("GetLyrics returned lyrics for %1").arg(label));
            if (!dumpNpPath.isEmpty() && label.startsWith(QLatin1String("search hit")) && r.success)
                writeNp(lrc, text);
        });
    }

    // The searched track, with its lyrics, as a mock "now playing" (local file only).
    void writeNp(const QString &lrc, const QString &text)
    {
        auto &g = m_session.graph();
        const RoonObject *t = g.object(m_trackHit);
        const RoonObject *al = t ? g.object(t->ref(QStringLiteral("Album"))) : nullptr;
        static const QRegularExpression keyRe(QStringLiteral("^broker:///image/([^.]+)\\."));
        const RoonObject *im = al ? g.object(al->ref(QStringLiteral("Image"))) : nullptr;
        const auto m = keyRe.match(im ? im->str(QStringLiteral("Url")) : QString());
        QFile f(dumpNpPath);
        if (!t || !f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return;
        f.write(QJsonDocument(QJsonObject{
            {QStringLiteral("title"), t->str(QStringLiteral("Title"))},
            {QStringLiteral("artist"), al ? al->str(QStringLiteral("PerformedBy")).replace(QRegularExpression(QStringLiteral("\\[\\[\\d+\\|([^\\]]*)\\]\\]")), QStringLiteral("\\1")) : QString()},
            {QStringLiteral("album"), al ? al->str(QStringLiteral("Title")) : QString()},
            {QStringLiteral("image"), m.hasMatch() ? m.captured(1) : QString()},
            {QStringLiteral("length"), t->field(QStringLiteral("LengthSeconds")).toInt()},
            {QStringLiteral("position"), 40},
            {QStringLiteral("lrc"), lrc},
            {QStringLiteral("text"), text},
        }).toJson());
        say(QStringLiteral("  wrote now-playing mock to %1").arg(dumpNpPath));
    }

    void checkLyrics()
    {
        auto &g = m_session.graph();
        if (const RoonObject *t = g.object(m_trackHit))
            fetchLyrics(t->oid, QStringLiteral("search hit \"%1\"").arg(t->str(QStringLiteral("Title"))));
        for (const RoonObject *z : g.byType(QStringLiteral("Zone"))) {
            const RoonObject *np = g.object(z->ref(QStringLiteral("NowPlaying")));
            const RoonObject *tracks = np ? g.object(np->ref(QStringLiteral("Tracks"))) : nullptr;
            const auto tts = g.resolveItems(tracks);
            const RoonObject *tt = tts.isEmpty() ? nullptr : tts.first();
            const RoonObject *track = tt ? g.object(tt->ref(QStringLiteral("Track"))) : nullptr;
            if (!track) {
                say(QStringLiteral("  zone @%1: no track (%2)").arg(z->oid).arg(tt ? tt->typeName : QStringLiteral("no TransportTrack")));
                if (tt) dumpObject(tt, QStringLiteral("      tt: "));
                continue;
            }
            say(QStringLiteral("  zone @%1 plays \"%2\" (%3 @%4, HasLyrics %5)").arg(z->oid).arg(track->str(QStringLiteral("Title")), track->typeName)
                    .arg(track->oid).arg(describe(track->field(QStringLiteral("HasLyrics")))));
            m_session.call(m_session.serviceOid(QStringLiteral("Library")), QStringLiteral("Library"), QStringLiteral("GetLyrics"),
                           {QStringLiteral("TrackBase"), QStringLiteral("ResultCallback<Lyrics>")}, Args().ref(track->oid).data(),
                           [this](const CallResult &r) {
                const QVariantMap m = m_session.graph().decodeReturnValue(r.payload).toMap();
                const QString lrc = m.value(QStringLiteral("LRC")).toString();
                const QString text = m.value(QStringLiteral("Text")).toString();
                say(QStringLiteral("  GetLyrics: %1, LRC %2 chars, Text %3 chars, Author %4")
                        .arg(r.success ? QStringLiteral("Success") : r.status).arg(lrc.size()).arg(text.size())
                        .arg(m.value(QStringLiteral("Author")).toString().isEmpty() ? QStringLiteral("-") : QStringLiteral("set")));
                if (!lrc.isEmpty())
                    say(QStringLiteral("    LRC head: %1").arg(lrc.left(120).replace(QLatin1Char('\n'), QStringLiteral(" / "))));
            });
        }
    }

    void dumpCall(quint64 oid, const QString &service, const QString &method, const QStringList &params, const QByteArray &args)
    {
        m_session.call(oid, service, method, params, args, [this, method](const CallResult &r) {
            say(QStringLiteral("  %1: %2, %3 payload bytes: %4").arg(method, r.success ? QStringLiteral("Success") : r.status)
                    .arg(r.payload.size()).arg(QString::fromLatin1(r.payload.left(96).toHex(' '))));
            const QVariant v = m_session.graph().decodeReturnValue(r.payload);
            say(QStringLiteral("    as one Object value: %1").arg(describe(v)));
        });
    }

    void finishPaging()
    {
        if (lyrics)
            checkLyrics();
        if (tidalGenres) {
            dumpCall(m_session.serviceOid(QStringLiteral("Tidal")), QStringLiteral("Tidal"), QStringLiteral("GetGenres"),
                     {QStringLiteral("ResultCallback<IList<TidalGenre>>")}, {});
            dumpCall(m_session.serviceOid(QStringLiteral("Tidal")), QStringLiteral("Tidal"), QStringLiteral("GetNewAlbums"),
                     {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback<PartialList<AlbumLite>>")},
                     Args().integer(0).integer(3).data());
        }
        if (!dumpMockPath.isEmpty())
            dumpMock();
        disconnect(m_newConn);
        if (m_pageRows > 0)
            pass(QStringLiteral("RetainPage(0) delivered %1 album rows").arg(m_pageRows));
        else
            fail(QStringLiteral("RetainPage(0) delivered album rows"));
        // Roon's ReleasePage only answers NotFound; on success it never completes the
        // callback (VirtualQuery`4.ReleasePage in Roon.Broker.Core), so send it without a rid.
        disconnect(m_eventConn);
        m_session.callNoReply(m_queryOid, QStringLiteral("VirtualAlbumLiteQuery"), QStringLiteral("ReleasePage"),
                              {QStringLiteral("int"), QStringLiteral("ResultCallback")}, Args().integer(0).data());
        m_session.callNoReply(m_queryOid, QStringLiteral("VirtualAlbumLiteQuery"), QStringLiteral("Dispose"), {}, {});
        const qsizetype before = m_session.graph().objectCount();
        m_session.release(m_queryOid);
        for (quint64 oid : std::as_const(m_hitOids))
            m_session.release(oid);
        m_session.sweepNow();
        const QString s = QStringLiteral("GCOBJS released %1 objects (%2 -> %3), %4 still unreachable")
                              .arg(m_session.lastSweepReleased()).arg(before).arg(m_session.graph().objectCount())
                              .arg(m_session.unreachableCount());
        if (m_session.lastSweepReleased() > 0 && m_session.unreachableCount() == 0)
            pass(s);
        else
            fail(s);
        // A ping round trip proves the Core took the GCOBJS without dropping us.
        m_session.remoting().ping([this](const CallResult &r) {
            if (r.transportError)
                fail(QStringLiteral("ping after GCOBJS: %1").arg(r.status));
            else
                pass(QStringLiteral("Core answers after GCOBJS"));
            startSoak();
        });
    }

    // --- idle soak -------------------------------------------------------------------
    void startSoak()
    {
        reportHistogram();
        if (soakSeconds <= 0) {
            finish();
            return;
        }
        say(QStringLiteral("== soak %1 s (idle, read-only)").arg(soakSeconds));
        m_soakStartObjects = m_session.graph().objectCount();
        auto *tick = new QTimer(this);
        tick->setInterval(60000);
        connect(tick, &QTimer::timeout, this, [this] {
            say(QStringLiteral("  t+%1 s: %2 objects (%6 unreachable, %7 released so far), pings in %3 / out %4, pending %5")
                    .arg(m_session.elapsedMs() / 1000).arg(m_session.graph().objectCount())
                    .arg(m_session.pingsReceived()).arg(m_session.pingsSent()).arg(m_session.remoting().pendingCount())
                    .arg(m_session.unreachableCount()).arg(m_session.totalReleased()));
        });
        tick->start();
        QTimer::singleShot(soakSeconds * 1000, this, [this, tick] {
            tick->stop();
            const qsizetype now = m_session.graph().objectCount();
            const QString s = QStringLiteral("link stayed up %1 s; objects %2 -> %3; pings in %4 / out %5")
                                  .arg(soakSeconds).arg(m_soakStartObjects).arg(now)
                                  .arg(m_session.pingsReceived()).arg(m_session.pingsSent());
            if (m_session.state() == Session::State::Ready && now <= m_soakStartObjects + 60 && m_session.unreachableCount() < 60)
                pass(s);
            else
                fail(s);
            finish();
        });
    }

    void finish()
    {
        m_finishing = true;
        say(QStringLiteral("== %1 passed, %2 failed").arg(m_pass).arg(m_fail));
        m_session.close();
        QCoreApplication::exit(m_fail == 0 ? 0 : 1);
    }

    Sood m_sood;
    CoreInfo m_core;
    Session m_session;
    QNetworkAccessManager m_nam;
    QMap<int, int> m_cmdCounts;
    QList<qint64> m_flushTimes;
    QList<quint64> m_hitOids, m_pageNew;
    QMetaObject::Connection m_newConn, m_eventConn;
    QList<quint64> m_pageElements;
    int m_pass = 0, m_fail = 0, m_artPending = 0, m_pageRows = 0;
    quint64 m_searchRoot = 0, m_queryOid = 0, m_trackHit = 0;
    qint64 m_searchT0 = 0;
    qsizetype m_soakStartObjects = 0;
    QMetaObject::Connection m_searchConn, m_pageConn;
    QTimer *m_searchTimeout = nullptr;
    bool m_traceFrames = false, m_finishing = false;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("loom-probe"));

    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Read-only checks of Roon's internal protocol against a real Core."));
    p.addHelpOption();
    p.addOption({QStringLiteral("core"), QStringLiteral("Core name to pick from SOOD replies."), QStringLiteral("name")});
    p.addOption({QStringLiteral("host"), QStringLiteral("Skip SOOD: Core address (needs --core-id)."), QStringLiteral("host")});
    p.addOption({QStringLiteral("core-id"), QStringLiteral("Skip SOOD: Core unique_id."), QStringLiteral("id")});
    p.addOption({QStringLiteral("record"), QStringLiteral("Write the raw 9332 stream to this file."), QStringLiteral("path")});
    p.addOption({QStringLiteral("search"), QStringLiteral("UnifiedSearch term."), QStringLiteral("term"), QStringLiteral("可愛くてごめん")});
    p.addOption({QStringLiteral("soak"), QStringLiteral("Stay connected this many seconds."), QStringLiteral("seconds"), QStringLiteral("0")});
    p.addOption({QStringLiteral("dump-np"), QStringLiteral("With --lyrics: write the searched track + lyrics as mock now playing."), QStringLiteral("path")});
    p.addOption({QStringLiteral("lyrics"), QStringLiteral("Fetch lyrics of what each zone plays.")});
    p.addOption({QStringLiteral("tidal-calls"), QStringLiteral("Dump raw answers of Tidal::GetGenres and GetNewAlbums.")});
    p.addOption({QStringLiteral("dump-type"), QStringLiteral("After search, dump the first object of this type."), QStringLiteral("type")});
    p.addOption({QStringLiteral("dump-mock"), QStringLiteral("Write the first album page as mock JSON."), QStringLiteral("path")});
    p.addOption({{QStringLiteral("v"), QStringLiteral("verbose")}, QStringLiteral("Dump objects and frame traces.")});
    p.process(app);

    Probe probe;
    probe.wantCore = p.value(QStringLiteral("core"));
    probe.hostOverride = p.value(QStringLiteral("host"));
    probe.coreIdOverride = p.value(QStringLiteral("core-id"));
    probe.recordPath = p.value(QStringLiteral("record"));
    probe.searchTerm = p.value(QStringLiteral("search"));
    probe.soakSeconds = p.value(QStringLiteral("soak")).toInt();
    probe.verbose = p.isSet(QStringLiteral("verbose"));
    probe.dumpMockPath = p.value(QStringLiteral("dump-mock"));
    probe.dumpType = p.value(QStringLiteral("dump-type"));
    probe.tidalGenres = p.isSet(QStringLiteral("tidal-calls"));
    probe.lyrics = p.isSet(QStringLiteral("lyrics"));
    probe.dumpNpPath = p.value(QStringLiteral("dump-np"));
    QTimer::singleShot(0, &probe, &Probe::start);
    return app.exec();
}
