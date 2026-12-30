// Unit tests for the internal-protocol layer. Vectors marked "ref" come from
// roon-internal-api/src/proto/objects.test.ts and catalog/fixtures (MIT).
#include "Sood.h"
#include "moo/MooClient.h"
#include "intern/Args.h"
#include "intern/Calls.h"
#include "intern/Connection.h"
#include "intern/Frame.h"
#include "intern/FolderCalls.h"
#include "intern/GapCalls.h"
#include "intern/LibraryPrefs.h"
#include "intern/Localization.h"
#include "intern/MoreCalls.h"
#include "intern/PlaylistCalls.h"
#include "intern/Remoting.h"
#include "intern/ProfileData.h"
#include "intern/Remoting.h"
#include "intern/Session.h"
#include "intern/ObjectGraph.h"
#include "intern/Wire.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTest>

using namespace loom;
using namespace loom::intern;

namespace {

QByteArray defType(int typeId, const QString &name, const QList<std::pair<QString, PropType>> &members)
{
    BinaryWriter w;
    w.flexInt(typeId).string(name).flexInt(members.size());
    for (const auto &[mn, pt] : members)
        w.string(mn).flexInt(int(pt));
    return encodeRequest(SrvDefType, w.data(), std::nullopt);
}

void feed(ObjectGraph &g, const QByteArray &bytes)
{
    FrameParser p;
    for (const Frame &f : p.push(bytes))
        g.ingest(f);
}

quint64 refOf(const QVariant &v)
{
    return v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
}

} // namespace

class TestIntern : public QObject {
    Q_OBJECT
private slots:
    void flexInt_data()
    {
        QTest::addColumn<qint64>("value");
        QTest::addColumn<QByteArray>("hex");
        QTest::newRow("0") << qint64(0) << QByteArray("00");
        QTest::newRow("127") << qint64(127) << QByteArray("7f");
        QTest::newRow("143") << qint64(143) << QByteArray("810f");   // ref: (1<<7)|15
        QTest::newRow("16384") << qint64(16384) << QByteArray("818000");
        QTest::newRow("-1") << qint64(-1) << QByteArray("8fffffff7f");
    }
    void flexInt()
    {
        QFETCH(qint64, value);
        QFETCH(QByteArray, hex);
        QByteArray out;
        appendFlexInt(out, value);
        QCOMPARE(out.toHex(), hex);
        BinaryReader r(out);
        QCOMPARE(qint64(r.integer()), value);
        QVERIFY(r.ok());
        QVERIFY(r.atEnd());
    }

    void flexLongRoundTrip()
    {
        for (quint64 v : {0ull, 1ull, 127ull, 128ull, 901ull, 0x7fffffffffffull, ~0ull}) {
            QByteArray out;
            appendFlexLong(out, v);
            BinaryReader r(out);
            QCOMPARE(r.flexLong(), v);
            QVERIFY(r.ok());
        }
        QByteArray out;
        appendFlexLong(out, 901);
        QCOMPARE(out.toHex(), QByteArray("8705"));   // ref: oid 901 in DataList vectors
    }

    void readerUnderrunFails()
    {
        BinaryReader r(QByteArray::fromHex("87"));
        r.flexLong();
        QVERIFY(!r.ok());
        BinaryReader s(QByteArray::fromHex("05414243"));   // string len 5, 3 bytes
        QVERIFY(!s.string().has_value());
        QVERIFY(!s.ok());
    }

    void framesSplitAndCoalesced()
    {
        const QByteArray a = encodeRequest(CmdCall, QByteArray("hello"), 300u);
        const QByteArray b = encodeResponse(7, QByteArray("x"), true);
        const QByteArray c = encodeRequest(SrvPushObj, QByteArray(200, 'z'), std::nullopt);
        const QByteArray all = a + b + c;
        FrameParser p;
        QList<Frame> frames;
        for (qsizetype i = 0; i < all.size(); i += 3)
            frames += p.push(all.mid(i, 3));
        QCOMPARE(frames.size(), 3);
        QCOMPARE(frames[0].cmd, quint8(CmdCall));
        QCOMPARE(*frames[0].rid, 300u);
        QCOMPARE(frames[0].body, QByteArray("hello"));
        QVERIFY(frames[1].isResponse && frames[1].isFinal);
        QCOMPARE(*frames[1].rid, 7u);
        QVERIFY(!frames[2].rid);
        QCOMPARE(frames[2].body.size(), 200);
    }

    void brokerIdReordersGuidGroups()
    {
        // ref: site/src/content/docs/contributing.md
        QCOMPARE(Connection::brokerIdFromCoreId(QStringLiteral("01234567-89ab-cdef-0123-456789abcdef")).toHex(),
                 QByteArray("67452301ab89efcd0123456789abcdef"));
        QVERIFY(Connection::brokerIdFromCoreId(QStringLiteral("nope")).isEmpty());
    }

    void objectWithMixedFields()   // ref: "decodes a type + object with mixed field types"
    {
        ObjectGraph g;
        feed(g, defType(10, QStringLiteral("Sooloos.Broker.Api.TrackLite"), {
            {QStringLiteral("Sooloos.Broker.Api.TrackLite::RoonId"), PropType::NullableLong},
            {QStringLiteral("Sooloos.Broker.Api.TrackLite::Title"), PropType::String},
            {QStringLiteral("Sooloos.Broker.Api.TrackLite::Album"), PropType::Object},
            {QStringLiteral("Sooloos.Broker.Api.TrackLite::IsFavorite"), PropType::Bool},
        }));
        BinaryWriter w;
        w.flexLong(99).flexInt(10);
        w.flexInt(1).boolean(true).flexLong(12345);
        w.flexInt(2).string(QStringLiteral("Hello"));
        w.flexInt(3).flexLong(7);
        w.flexInt(4).boolean(true);
        w.flexInt(0);
        feed(g, encodeRequest(SrvPushObj, w.data(), std::nullopt));
        const RoonObject *o = g.object(99);
        QVERIFY(o);
        QCOMPARE(o->typeName, QStringLiteral("Sooloos.Broker.Api.TrackLite"));
        QCOMPARE(o->field(QStringLiteral("RoonId")).toULongLong(), 12345ull);
        QCOMPARE(o->str(QStringLiteral("Title")), QStringLiteral("Hello"));
        QCOMPARE(o->ref(QStringLiteral("Album")), 7ull);
        QCOMPARE(o->field(QStringLiteral("IsFavorite")).toBool(), true);
        QCOMPARE(g.byType(QStringLiteral("TrackLite")).size(), 1);
        QCOMPARE(g.byType(QStringLiteral("Lite")).size(), 0);
    }

    void nullRef()   // ref
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("T"), {{QStringLiteral("x"), PropType::Object}}));
        feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(1).flexInt(20).flexInt(1).flexLong(0).flexInt(0).data(), std::nullopt));
        QVERIFY(!g.object(1)->field(QStringLiteral("x")).isValid());
    }

    void updateReplacesFields()   // official Populate(initial: false) calls Reset() first
    {
        ObjectGraph g;
        feed(g, defType(21, QStringLiteral("Cfg"), {{QStringLiteral("Cfg::AutoApply"), PropType::Bool},
                                                    {QStringLiteral("Cfg::Name"), PropType::String}}));
        feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(7).flexInt(21).flexInt(1).boolean(true)
                                              .flexInt(2).string(QStringLiteral("a")).flexInt(0).data(), std::nullopt));
        QCOMPARE(g.object(7)->field(QStringLiteral("AutoApply")).toBool(), true);
        // The Core turns AutoApply off: the update carries only the non-default Name.
        feed(g, encodeRequest(SrvUpdateObj, BinaryWriter().flexLong(7).flexInt(21).flexInt(2).string(QStringLiteral("b")).flexInt(0).data(), std::nullopt));
        QVERIFY(!g.object(7)->field(QStringLiteral("AutoApply")).isValid());
        QCOMPARE(g.object(7)->str(QStringLiteral("Name")), QStringLiteral("b"));
    }

    void inlineList()   // ParametricEqualizerSpec.Bands: flexInt(count) + inline structs
    {
        ObjectGraph g;
        feed(g, defType(57, QStringLiteral("Band"), {{QStringLiteral("Band::Type"), PropType::String},
                                                     {QStringLiteral("Band::Q"), PropType::NullableDouble}}));
        BinaryWriter body;
        body.flexInt(2);
        for (const char *t : {"low_shelf", "high_pass"}) {
            BinaryWriter f;
            f.flexInt(1).string(QLatin1String(t)).flexInt(2).boolean(true).f64(1.0).flexInt(0);
            body.flexLong(1).flexInt(57).flexInt(f.size()).raw(f.data());
        }
        const QVariantList l = g.decodeInlineList(body.data());
        QCOMPARE(l.size(), 2);
        QCOMPARE(l.at(1).toMap().value(QStringLiteral("Type")).toString(), QStringLiteral("high_pass"));
        QCOMPARE(l.at(0).toMap().value(QStringLiteral("Q")).toDouble(), 1.0);
    }

    void nestedReturnValue()   // ref: Get*EditInfo pattern
    {
        ObjectGraph g;
        feed(g, defType(30, QStringLiteral("Wrapper"), {{QStringLiteral("Wrapper::Value"), PropType::String},
                                                        {QStringLiteral("Wrapper::HasEditLayer"), PropType::Bool}}));
        feed(g, defType(31, QStringLiteral("Info"), {{QStringLiteral("Info::Title"), PropType::Object}}));
        BinaryWriter wb;
        wb.flexInt(1).string(QStringLiteral("Hello")).flexInt(2).boolean(true).flexInt(0);
        BinaryWriter wrapper;
        wrapper.flexLong(1).flexInt(30).flexInt(wb.size()).raw(wb.data());
        BinaryWriter ib;
        ib.flexInt(1).raw(wrapper.data()).flexInt(0);
        BinaryWriter info;
        info.flexLong(1).flexInt(31).flexInt(ib.size()).raw(ib.data());
        const QVariantMap d = g.decodeReturnValue(info.data()).toMap();
        QCOMPARE(d.value(QStringLiteral("$type")).toString(), QStringLiteral("Info"));
        const QVariantMap t = d.value(QStringLiteral("Title")).toMap();
        QCOMPARE(t.value(QStringLiteral("$type")).toString(), QStringLiteral("Wrapper"));
        QCOMPARE(t.value(QStringLiteral("Value")).toString(), QStringLiteral("Hello"));
        QCOMPARE(t.value(QStringLiteral("HasEditLayer")).toBool(), true);
    }

    void dataListEncoding()   // ref: "count is the first value"
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("63140287058706"), std::nullopt));
        const RoonObject *o = g.object(99);
        QCOMPARE(o->count, 2);
        QCOMPARE(o->items.size(), 2);
        QCOMPARE(refOf(o->items[0]), 901ull);
        QCOMPARE(refOf(o->items[1]), 902ull);
        feed(g, encodeRequest(SrvUpdateObj, QByteArray::fromHex("6314018706"), std::nullopt));
        QCOMPARE(o->count, 1);
        QCOMPARE(refOf(o->items[0]), 902ull);
        feed(g, encodeRequest(SrvUpdateObj, QByteArray::fromHex("631400"), std::nullopt));
        QCOMPARE(o->count, 0);
        QCOMPARE(o->items.size(), 0);
    }

    void dataListTruncated()   // ref
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("631402870587"), std::nullopt));
        QCOMPARE(g.object(99)->count, 2);
        QCOMPARE(g.object(99)->items.size(), 1);
        ObjectGraph h;
        feed(h, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>"), {}));
        feed(h, encodeRequest(SrvPushObj, QByteArray::fromHex("6314"), std::nullopt));
        QCOMPARE(h.object(99)->count, -1);
    }

    void dataListPrimitives()   // ref
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<string>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("63140201410142"), std::nullopt));
        QCOMPARE(g.object(99)->items, (QVariantList{QStringLiteral("A"), QStringLiteral("B")}));
        feed(g, defType(21, QStringLiteral("Sooloos.Broker.Api.DataList<int>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("6415020102"), std::nullopt));
        QCOMPARE(g.object(100)->items, (QVariantList{1, 2}));
    }

    void dataListInlineValues()   // ref: DataList<TopSearchResult>
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.TopSearchResult>"), {}));
        feed(g, defType(21, QStringLiteral("Sooloos.Broker.Api.TopSearchResult"), {{QStringLiteral("TopSearchResult::Album"), PropType::Object}}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("63140101150401870500"), std::nullopt));
        const RoonObject *o = g.object(99);
        QCOMPARE(o->count, 1);
        const QVariantMap m = o->items[0].toMap();
        QCOMPARE(m.value(QStringLiteral("$type")).toString(), QStringLiteral("Sooloos.Broker.Api.TopSearchResult"));
        QCOMPARE(refOf(m.value(QStringLiteral("Album"))), 901ull);
    }

    void stubKeepsPopulatedObject()   // ref
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("6314018705"), std::nullopt));
        feed(g, encodeRequest(SrvPushStub, QByteArray::fromHex("6314"), std::nullopt));
        QCOMPARE(g.object(99)->count, 1);
        QCOMPARE(refOf(g.object(99)->items[0]), 901ull);
    }

    void queryHeader()   // ref
    {
        ObjectGraph g;
        feed(g, defType(20, QStringLiteral("Sooloos.Broker.Api.Query<Sooloos.Broker.Api.AlbumLite>"), {}));
        feed(g, encodeRequest(SrvPushObj, QByteArray::fromHex("631401020087058706"), std::nullopt));
        QCOMPARE(g.object(99)->count, 2);
        QCOMPARE(refOf(g.object(99)->items[1]), 902ull);
    }

    void signaturesMatchCaptures()
    {
        QFile f(QStringLiteral(LOOM_TEST_DATA "/captured_signatures.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QSet<QString> captured;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array())
            captured.insert(v.toString());
        QCOMPARE(captured.size(), 67);
        const QString vaq = methodSignature(QStringLiteral("Library"), QStringLiteral("VirtualAlbumQuery"),
            {QStringLiteral("Sooid"), QStringLiteral("AlbumQueryCriteria"), QStringLiteral("VirtualQueryParameters"),
             QStringLiteral("ResultCallback<VirtualAlbumLiteQuery>")});
        QVERIFY2(captured.contains(vaq), qPrintable(vaq));
        const QString rp = methodSignature(QStringLiteral("VirtualAlbumLiteQuery"), QStringLiteral("RetainPage"),
                                           {QStringLiteral("int"), QStringLiteral("ResultCallback")});
        QVERIFY2(captured.contains(rp), qPrintable(rp));
        // Playback (DuxRoon's play actions): PlayTracks as captured from the official client.
        QCOMPARE(methodSignature(QStringLiteral("Transport"), QStringLiteral("PlayTracks"),
                                 {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("PlayParameters"),
                                  QStringLiteral("IEnumerable<TrackBase>"), QStringLiteral("ResultCallback<PlayFeedback>")}),
                 QStringLiteral("Sooloos.Broker.Api.Transport::PlayTracks(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
        QCOMPARE(methodSignature(QStringLiteral("Queue"), QStringLiteral("GetItems"), {QStringLiteral("ResultCallback<IList<TransportItem>>")}),
                 QStringLiteral("Sooloos.Broker.Api.Queue::GetItems(Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.TransportItem>>)"));
        QCOMPARE(formatType(QStringLiteral("byte[]")), QStringLiteral("System.Byte[]"));
        QCOMPARE(formatType(QStringLiteral("int?")), QStringLiteral("int?"));
    }

    // My Library > Folders: every call DuxRoon makes, against Roon.Broker.Api as the catalog
    // lists it (strings copied from catalog.json), and the argument blocks it sends.
    // PlayFolderItemQuery and FavoriteOrBan change things on the Core: tested here only.
    void folderCallsMatchCatalog()
    {
        namespace f = folders;
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetFolderBrowserToplevel"), f::kToplevelTypes),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetFolderBrowserToplevel(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.FolderBrowserToplevel>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetFolder"), f::kGetFolderTypes),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetFolder(System.Guid, string, Base.ResultCallback<Sooloos.Broker.Api.Folder>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("VirtualFolderItemQuery"), f::kQueryTypes),
                 QStringLiteral("Sooloos.Broker.Api.Library::VirtualFolderItemQuery(System.Sooid, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FolderItemQueryCriteria, Sooloos.Broker.Api.VirtualQueryParameters, Base.ResultCallback<Sooloos.Broker.Api.VirtualFolderItemQuery>)"));
        QCOMPARE(methodSignature(QStringLiteral("VirtualFolderItemQuery"), QStringLiteral("RetainPage"), {QStringLiteral("int"), QStringLiteral("ResultCallback")}),
                 QStringLiteral("Sooloos.Broker.Api.VirtualFolderItemQuery::RetainPage(int, Base.ResultCallback)"));
        QStringList play{QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("PlayParameters")};
        play << f::kPlayExtraTypes << QStringLiteral("ResultCallback<PlayFeedback>");
        QCOMPARE(methodSignature(QStringLiteral("Transport"), QStringLiteral("PlayFolderItemQuery"), play),
                 QStringLiteral("Sooloos.Broker.Api.Transport::PlayFolderItemQuery(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FolderItemQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("FavoriteOrBan"), f::kFavoriteTypes),
                 QStringLiteral("Sooloos.Broker.Api.Library::FavoriteOrBan(System.Sooid, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FavoriteBanState, Base.ResultCallback)"));

        // GetFolder(Guid, string): the Guid's 16 bytes as the Core sent them in ContentLocation, then the path.
        const QByteArray loc = QByteArray::fromHex("a33e10ca2ecc714facca3755f849709d");
        QCOMPARE(f::getFolderArgs(loc, QStringLiteral("40mP")).toHex(), QByteArray("a33e10ca2ecc714facca3755f849709d") + "04" + QByteArray("40mP").toHex());
        // FavoriteOrBan(Sooid profile, Folder ref, FavoriteBanState Favorite 1 / None 0).
        const QByteArray profile = QByteArray::fromHex("00112233445566778899aabbccddeeff");
        const QByteArray sooid = BinaryWriter().integer(16).raw(profile).data();
        QCOMPARE(f::favoriteArgs(profile, 901, true).toHex(), (sooid + QByteArray::fromHex("8705") + QByteArray::fromHex("01")).toHex());
        QCOMPARE(f::favoriteArgs(profile, 901, false).toHex(), (sooid + QByteArray::fromHex("8705") + QByteArray::fromHex("00")).toHex());

        // FolderItemQueryCriteria: an inline struct (flexLong 1 + type id + length + fields) holding
        // the Ordering struct, UiLanguage and LanguagePreferences (FolderItemFocus.ToQueryCriteria);
        // the filter only when there is one.
        Connection idle;   // never opened: DEFTYPEs go nowhere
        Remoting rem(&idle);
        f::FolderQuery q;
        q.languages = {QStringLiteral("en"), QStringLiteral("ko"), QStringLiteral("ja"), QStringLiteral(">en")};
        const QByteArray crit = f::criteria(rem, q);
        QCOMPARE(crit.at(0), char(1));
        // Ordering members 1..6: Name 1, Ascending 1, artists by first name, composers by last
        // name, compilations by album title, OriginalReleaseDate 0; VariousArtistsSortKey left out.
        QVERIFY(crit.toHex().contains("010102010300040105010600" "00"));
        QVERIFY(crit.toHex().contains("04" "02656e"));                                     // UiLanguage "en"
        QVERIFY(crit.toHex().contains("05" + f::stringListMember(q.languages).toHex()));   // LanguagePreferences
        QVERIFY(f::stringListMember(q.languages).toHex().endsWith("04" "02656e" "026b6f" "026a61" "033e656e"));
        QVERIFY(!crit.toHex().contains(QByteArray("Bonobo").toHex()));
        f::FolderQuery byLength;
        byLength.ordering = 2;      // TrackLength
        byLength.direction = 2;     // Descending
        byLength.artistsByLastName = true;
        byLength.albumDate = 1;     // ReleaseDate
        QVERIFY(f::criteria(rem, byLength).toHex().contains("010202020301040105010601" "00"));
        f::FolderQuery filter;
        filter.textFilter = QStringLiteral(" Bonobo ");
        const QByteArray filtered = f::criteria(rem, filter);
        QVERIFY(filtered.toHex().contains("02" "06" + QByteArray("Bonobo").toHex()));   // member 2, trimmed TextFilter
        // PlayFolderItemQuery's arguments after PlayParameters: the Folder ref, then those criteria.
        QCOMPARE(f::playExtraArgs(901, crit).toHex(), QByteArray("8705") + crit.toHex());
    }

    // Search recents (Library::GetRecents "searches" / AddRecentSearch / RemoveRecent): mutating
    // calls, so they are checked here by encoding only. Expected strings are copied from the
    // catalog (Roon.Broker.Api.dll via MetadataLoadContext).
    void recentSearchSignatures()
    {
        const QString lib = QStringLiteral("Library");
        QCOMPARE(methodSignature(lib, QStringLiteral("GetRecents"), {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("ResultCallback<DataList<RecentItem>>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetRecents(Sooloos.Broker.Api.Profile, string, Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.RecentItem>>)"));
        QCOMPARE(methodSignature(lib, QStringLiteral("AddRecentSearch"), {QStringLiteral("Profile"), QStringLiteral("string")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::AddRecentSearch(Sooloos.Broker.Api.Profile, string)"));
        for (const char *t : {"AlbumBase", "TrackBase", "PerformerBase", "WorkBase", "TagBase", "PlaylistBase", "Channel", "BrowserGenre"})
            QCOMPARE(methodSignature(lib, QStringLiteral("AddRecentSearch"), {QStringLiteral("Profile"), QLatin1String(t)}),
                     QStringLiteral("Sooloos.Broker.Api.Library::AddRecentSearch(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.%1)").arg(QLatin1String(t)));
        QCOMPARE(methodSignature(lib, QStringLiteral("RemoveRecent"), {QStringLiteral("RecentItem")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::RemoveRecent(Sooloos.Broker.Api.RecentItem)"));
        QCOMPARE(methodSignature(lib, QStringLiteral("UnifiedSearch"), {QStringLiteral("SearchParameters"), QStringLiteral("ResultCallback<UnifiedSearchResults>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::UnifiedSearch(Sooloos.Broker.Api.SearchParameters, Base.ResultCallback<Sooloos.Broker.Api.UnifiedSearchResults>)"));
        // AddRecentSearch(Profile, string): ref + string.
        BinaryWriter w;
        w.flexLong(41).string(QStringLiteral("kessoku band"));
        QCOMPARE(Args().ref(41).str(QStringLiteral("kessoku band")).data(), w.data());
    }

    void recentItemReencoding()
    {
        // Catalog member order (RecentItem): the 1-based wire index of each member.
        const QStringList order{QStringLiteral("ProfileId"), QStringLiteral("RecentId"), QStringLiteral("DataType"), QStringLiteral("Type"),
                                QStringLiteral("Time"), QStringLiteral("Count"), QStringLiteral("Album"), QStringLiteral("Track"),
                                QStringLiteral("Performer"), QStringLiteral("Work"), QStringLiteral("Channel"), QStringLiteral("Tag"),
                                QStringLiteral("Playlist"), QStringLiteral("Genre"), QStringLiteral("Text"), QStringLiteral("RoonMobileRecentId")};
        const auto *schema = structSchema(QStringLiteral("Sooloos.Broker.Api.RecentItem"));
        QVERIFY(schema);
        QStringList names;
        for (const StructMember &m : *schema)
            names << m.shortName;
        QCOMPARE(names, order);

        Connection conn;   // never connected: DEFTYPE goes nowhere
        Remoting rem(&conn);
        const QByteArray profile = QByteArray::fromHex("0104f8f025da53d0498315a4c56ec489e8");
        // A text recent, as GetRecents decoded it on her Core (RecentId above 2^63).
        const QVariantMap text{{QStringLiteral("$type"), QStringLiteral("Sooloos.Broker.Api.RecentItem")},
                               {QStringLiteral("ProfileId"), profile}, {QStringLiteral("RecentId"), QVariant::fromValue(quint64(11331145572057096311ULL))},
                               {QStringLiteral("DataType"), QStringLiteral("string")}, {QStringLiteral("Type"), QStringLiteral("search")},
                               {QStringLiteral("Time"), QVariant::fromValue(qint64(5250998287652077412LL))}, {QStringLiteral("Text"), QStringLiteral("Mitsukiyo")}};
        BinaryWriter f;
        f.flexInt(1).sooid(profile).flexInt(2).flexLong(11331145572057096311ULL).flexInt(3).string(QStringLiteral("string"))
            .flexInt(4).string(QStringLiteral("search")).flexInt(5).flexLong(5250998287652077412ULL).flexInt(15).string(QStringLiteral("Mitsukiyo")).flexInt(0);
        BinaryWriter e;
        e.flexLong(1).flexInt(1).flexInt(f.size()).raw(f.data());
        QCOMPARE(rebuildStruct(rem, QStringLiteral("Sooloos.Broker.Api.RecentItem"), text).toHex(), e.data().toHex());

        // An album recent: the AlbumLite goes back as its oid (propType 23, a ref).
        QVariantMap album = text;
        album.remove(QStringLiteral("Text"));
        album.insert(QStringLiteral("DataType"), QStringLiteral("album"));
        album.insert(QStringLiteral("Album"), QVariant::fromValue(ObjRef{12095}));
        BinaryWriter fa;
        fa.flexInt(1).sooid(profile).flexInt(2).flexLong(11331145572057096311ULL).flexInt(3).string(QStringLiteral("album"))
            .flexInt(4).string(QStringLiteral("search")).flexInt(5).flexLong(5250998287652077412ULL).flexInt(7).flexLong(12095).flexInt(0);
        BinaryWriter ea;
        ea.flexLong(1).flexInt(1).flexInt(fa.size()).raw(fa.data());   // same type id: DEFTYPE'd once
        QCOMPARE(rebuildStruct(rem, QStringLiteral("Sooloos.Broker.Api.RecentItem"), album).toHex(), ea.data().toHex());
    }

    // Composition pages (Library work browsers, work/composer OneBoxes, PlayWork): the signatures
    // DuxRoon builds, against the reference catalog's exact strings. PlayWork is mutating and is
    // verified by encoding only (never sent to her Core from a test).
    void workSignaturesMatchCatalog()
    {
        const QString api = QStringLiteral("Sooloos.Broker.Api.");
        QCOMPARE(methodSignature(QStringLiteral("Transport"), QStringLiteral("PlayWork"),
                                 {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("PlayParameters"), QStringLiteral("WorkBase"),
                                  QStringLiteral("bool"), QStringLiteral("bool"), QStringLiteral("ResultCallback<PlayFeedback>")}),
                 QStringLiteral("Sooloos.Broker.Api.Transport::PlayWork(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, Sooloos.Broker.Api.WorkBase, bool, bool, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
        // WorkBase ref + includehidden=false + includeallperformances=false.
        QCOMPARE(Args().ref(5).boolean(false).boolean(false).data().toHex(), QByteArray("050000"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetWorkLite"), {QStringLiteral("long"), QStringLiteral("ResultCallback<WorkLite>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetWorkLite(long, Base.ResultCallback<Sooloos.Broker.Api.WorkLite>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetWork"), {QStringLiteral("WorkBase"), QStringLiteral("ResultCallback<Work>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetWork(Sooloos.Broker.Api.WorkBase, Base.ResultCallback<Sooloos.Broker.Api.Work>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("BrowseWorkTracks"),
                                 {QStringLiteral("Profile"), QStringLiteral("WorkLite"), QStringLiteral("TrackBrowserSpec"), QStringLiteral("ResultCallback<WorkTracksBrowser>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::BrowseWorkTracks(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.WorkLite, Sooloos.Broker.Api.TrackBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.WorkTracksBrowser>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("BrowseWorkAlbums"),
                                 {QStringLiteral("Profile"), QStringLiteral("WorkLite"), QStringLiteral("AlbumBrowserSpec"), QStringLiteral("ResultCallback<WorkAlbumsBrowser>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::BrowseWorkAlbums(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.WorkLite, Sooloos.Broker.Api.AlbumBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.WorkAlbumsBrowser>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("BrowsePerformerWorks"),
                                 {QStringLiteral("Profile"), QStringLiteral("PerformerLite"), QStringLiteral("WorkBrowserSpec"), QStringLiteral("ResultCallback<PerformerWorksBrowser>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::BrowsePerformerWorks(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.PerformerLite, Sooloos.Broker.Api.WorkBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.PerformerWorksBrowser>)"));
        for (const char *grp : {"WorkTracksGroup", "WorkAlbumsBrowser", "PerformerWorksBrowser"})
            QCOMPARE(methodSignature(QLatin1String(grp), QStringLiteral("Load"), {QStringLiteral("int"), QStringLiteral("int"), QStringLiteral("ResultCallback")}),
                     api + QLatin1String(grp) + QStringLiteral("::Load(int, int, Base.ResultCallback)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetOneBoxWorkMoreForm"),
                                 {QStringLiteral("WorkLite"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<OneBox_WorksByForm>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetOneBoxWorkMoreForm(Sooloos.Broker.Api.WorkLite, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.OneBox_WorksByForm>)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetOneBoxComposerWorksByForm"),
                                 {QStringLiteral("PerformerLite"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<DataList<OneBox_WorksByForm>>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetOneBoxComposerWorksByForm(Sooloos.Broker.Api.PerformerLite, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.OneBox_WorksByForm>>)"));
        QVERIFY(structSchema(QStringLiteral("Sooloos.Broker.Api.WorkBrowserSpec")));
        QVERIFY(structSchema(QStringLiteral("Sooloos.Broker.Api.TrackBrowserFilter")));
    }

    // Mutating calls the shell sends (never run against a live Core): wire signature equal to
    // ref-repo/catalog.json, argument bytes equal to deep-roon's buildArgs for the same values.
    void shellMutations()
    {
        QCOMPARE(methodSignature(QStringLiteral("Queue"), QStringLiteral("MoveItems"),
                                 {QStringLiteral("IEnumerable<TransportItem>"), QStringLiteral("InsertionPoint"),
                                  QStringLiteral("TransportItem"), QStringLiteral("ResultCallback")}),
                 QStringLiteral("Sooloos.Broker.Api.Queue::MoveItems(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TransportItem>, Sooloos.Broker.Api.InsertionPoint, Sooloos.Broker.Api.TransportItem, Base.ResultCallback)"));
        // collection: flexInt(bodyLen 3) + [flexInt(count 1) + flexLong(901) 87 05], enum Before 3, ref 905 (87 09)
        QCOMPARE(queueMoveArgs(901, 905, true).toHex(), QByteArray("03018705038709"));
        QCOMPARE(queueMoveArgs(901, 905, false).toHex(), QByteArray("03018705028709"));   // After 2
        QCOMPARE(methodSignature(QStringLiteral("Playlists"), QStringLiteral("CreatePlaylist"),
                                 {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("string"),
                                  QStringLiteral("bool"), QStringLiteral("ResultCallback<Playlist>")}),
                 QStringLiteral("Sooloos.Broker.Api.Playlists::CreatePlaylist(Sooloos.Broker.Api.Profile, string, string, bool, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)"));
        // ref 3, string "Mix" (03 4d 69 78), string "" (00), bool false (00)
        QCOMPARE(createPlaylistArgs(3, QStringLiteral("Mix")).toHex(), QByteArray("03034d69780000"));
    }

    void structSchemasLoad()
    {
        const auto *sp = structSchema(QStringLiteral("Sooloos.Broker.Api.SearchParameters"));
        QVERIFY(sp);
        QCOMPARE(sp->at(0).shortName, QStringLiteral("ProfileId"));
        QCOMPARE(sp->at(0).propType, 4);
        QCOMPARE(structSchema(QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"))->size(), 118);
    }

    void nullableSerialization()
    {
        QCOMPARE(serializeValue(12, QVariant()).toHex(), QByteArray("02"));
        QCOMPARE(serializeValue(12, true).toHex(), QByteArray("01"));
        QCOMPARE(serializeValue(10, QVariant()).toHex(), QByteArray("00"));
        QCOMPARE(serializeValue(10, 5).toHex(), QByteArray("0105"));
        QCOMPARE(serializeValue(14, QVariant()).toHex(), QByteArray("8fffffff7f"));
        QCOMPARE(serializeValue(20, QStringLiteral("en")).toHex(), QByteArray("02656e"));
    }

    void swimParametersForGenre()
    {
        // Roon's play_genres: PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with
        // SwimParameters {BrokerId, Priority Now, Genres, LimitToSeed, LimitToLibrary, PreplayTrackFromSeed,
        // IncludeHidden}. Encoded only, never sent.
        QCOMPARE(methodSignature(QStringLiteral("Transport"), QStringLiteral("PlaySwim"),
                                 {QStringLiteral("Zone"), QStringLiteral("Sooid"), QStringLiteral("SwimParameters"), QStringLiteral("ResultCallback<PlayFeedback>")}),
                 QStringLiteral("Sooloos.Broker.Api.Transport::PlaySwim(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.SwimParameters, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)"));
        Connection conn;
        Remoting rem(&conn);
        BinaryWriter inner;
        inner.flexInt(1).string(QStringLiteral("Pop/Rock"));
        const QByteArray seed = BinaryWriter().integer(inner.data().size()).raw(inner.data()).data();
        const QByteArray broker = QByteArray::fromHex("00112233445566778899aabbccddeeff");
        auto expect = [&](bool seedOnly, bool library, bool withBroker, bool hidden) {
            BinaryWriter f;
            if (withBroker)
                f.flexInt(1).raw(broker);                    // BrokerId (Guid, member 1)
            f.flexInt(2).flexInt(0);                         // Priority = SwimPriority.Now
            f.flexInt(7).raw(seed);                          // Genres
            f.flexInt(15).boolean(seedOnly);                 // LimitToSeed
            f.flexInt(16).boolean(library);                  // LimitToLibrary
            f.flexInt(17).boolean(true);                     // PreplayTrackFromSeed
            f.flexInt(25).optionalBoolean(hidden);           // IncludeHidden (bool?)
            f.flexInt(0);
            const int typeId = rem.defineType(QStringLiteral("Sooloos.Broker.Api.SwimParameters"), [] {
                QList<TypeMemberDecl> d;
                for (const auto &m : *structSchema(QStringLiteral("Sooloos.Broker.Api.SwimParameters")))
                    d.append({m.fullName, m.propType});
                return d;
            }());
            return BinaryWriter().flexLong(1).flexInt(typeId).flexInt(f.data().size()).raw(f.data()).data().toHex();
        };
        QCOMPARE(swimParameters(rem, QStringLiteral("Genres"), seed, broker, QStringLiteral("now"), false).toHex(), expect(true, false, true, false));
        QCOMPARE(swimParameters(rem, QStringLiteral("Genres"), seed, broker, QStringLiteral("shuffle"), false).toHex(), expect(true, true, true, false));
        QCOMPARE(swimParameters(rem, QStringLiteral("Genres"), seed, broker, QStringLiteral("radio"), false).toHex(), expect(false, false, true, false));
        // A broker id that isn't 16 bytes is left out instead of writing a malformed Guid.
        QCOMPARE(swimParameters(rem, QStringLiteral("Genres"), seed, QByteArray("x"), QStringLiteral("now"), false).toHex(), expect(true, false, false, false));
        // Show hidden on: IncludeHidden true (RootBase.ShowHidden).
        QCOMPARE(swimParameters(rem, QStringLiteral("Genres"), seed, broker, QStringLiteral("now"), true).toHex(), expect(true, false, true, true));
    }

    void closedGenericSchema()
    {
        // The Core's own DEFTYPE for EditOptionalRefInfo<string> / <GenreLite> (probed 2026-11-26) names
        // the closed type in every member; the open catalog type EditOptionalRef`1 is instantiated the same way.
        const auto *s = structSchema(QStringLiteral("Sooloos.Broker.Api.EditOptionalRefInfo<string>"));
        QVERIFY(s);
        QCOMPARE(s->size(), 11);
        QCOMPARE(s->at(0).fullName, QStringLiteral("string Sooloos.Broker.Api.EditOptionalRefInfo<string>::LocalValue"));
        QCOMPARE(s->at(0).propType, 20);
        QCOMPARE(s->at(5).fullName, QStringLiteral("bool? Sooloos.Broker.Api.EditOptionalRefInfo<string>::PreferLocalValue"));
        QCOMPARE(s->at(5).propType, 12);
        const auto *g = structSchema(QStringLiteral("Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>"));
        QVERIFY(g);
        QCOMPARE(g->at(6).fullName, QStringLiteral("Sooloos.Broker.Api.GenreLite Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>::EditValue"));
        QCOMPARE(g->at(6).propType, 23);
        const auto *r = structSchema(QStringLiteral("Sooloos.Broker.Api.EditOptionalRef<string>"));
        QVERIFY(r);
        QCOMPARE(r->size(), 5);
        QCOMPARE(r->at(4).fullName, QStringLiteral("string Sooloos.Broker.Api.EditOptionalRef<string>::EditValue"));
        QVERIFY(!structSchema(QStringLiteral("Sooloos.Broker.Api.NoSuchType<string>")));
    }

    void genreEditEncoding()
    {
        // Roon's Genres editor save: Library::Edit(LibraryEdit, ResultCallback). Encoded only, never sent.
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("Edit"), {QStringLiteral("LibraryEdit"), QStringLiteral("ResultCallback")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
        QCOMPARE(methodSignature(QStringLiteral("Library"), QStringLiteral("GetGenreEditInfo"), {QStringLiteral("string"), QStringLiteral("ResultCallback<GenreEditInfo>")}),
                 QStringLiteral("Sooloos.Broker.Api.Library::GetGenreEditInfo(string, Base.ResultCallback<Sooloos.Broker.Api.GenreEditInfo>)"));
        Connection conn;
        Remoting rem(&conn);
        auto typeId = [&](const QString &name) {
            QList<TypeMemberDecl> d;
            for (const auto &m : *structSchema(name))
                d.append({m.fullName, m.propType});
            return rem.defineType(name, d);
        };
        auto wrap = [](int tid, const BinaryWriter &f) { return BinaryWriter().flexLong(1).flexInt(tid).flexInt(f.data().size()).raw(f.data()).data(); };
        // Parent: custom, set to GenreLite @459. Description: back to metadata.
        OptionalRefSave parent{true, true, QVariant(quint64(459))};
        OptionalRefSave desc{true, false, QVariant()};
        const QByteArray got = libraryGenreEdit(rem, QStringLiteral("House"), parent, desc);

        BinaryWriter pf;   // EditOptionalRef<GenreLite>: 1 ClearBaseValue bool?, 2 ClearEdits, 3 PreferLocalValue bool?, 5 EditValue
        pf.flexInt(2).boolean(true).flexInt(5).flexLong(459).flexInt(1).optionalBoolean(true).flexInt(0);
        BinaryWriter df;
        df.flexInt(3).optionalBoolean(false).flexInt(2).boolean(true).flexInt(0);
        BinaryWriter ge;   // GenreEdit: 1 Genre, 2 Parent, 3 Description
        ge.flexInt(1).string(QStringLiteral("House"))
          .flexInt(2).raw(wrap(typeId(QStringLiteral("Sooloos.Broker.Api.EditOptionalRef<Sooloos.Broker.Api.GenreLite>")), pf))
          .flexInt(3).raw(wrap(typeId(QStringLiteral("Sooloos.Broker.Api.EditOptionalRef<string>")), df)).flexInt(0);
        BinaryWriter inner;
        inner.flexInt(1).raw(wrap(typeId(QStringLiteral("Sooloos.Broker.Api.GenreEdit")), ge));
        BinaryWriter le;   // LibraryEdit: 6 Genres
        le.flexInt(6).integer(inner.data().size()).raw(inner.data()).flexInt(0);
        QCOMPARE(got.toHex(), wrap(typeId(QStringLiteral("Sooloos.Broker.Api.LibraryEdit")), le).toHex());

        // An unchanged unit is an empty struct (nothing for the Core to apply).
        const QByteArray same = editOptionalRef(rem, QStringLiteral("string"), OptionalRefSave{});
        QCOMPARE(same.toHex(), wrap(typeId(QStringLiteral("Sooloos.Broker.Api.EditOptionalRef<string>")), BinaryWriter().flexInt(0)).toHex());
    }

    void dryRunReadList()
    {
        // --dry-run lets reads through and stops everything else, unknown names included.
        for (const char *m : {"GetGenre", "GetGenreEditInfo", "GetAllTagLites", "GetToplevelGenres", "GetOneBoxGenreNewReleases",
                              "BrowsePerformerAlbums", "VirtualAlbumQuery", "UnifiedSearch", "UnifiedAutocomplete", "GetAlbumEditInfo", "GetArtistDrops", "BrowseChannels", "RetainPage", "ReleasePage", "Dispose", "Load"})
            QVERIFY2(Session::isReadOnlyMethod(QLatin1String(m)), m);
        for (const char *m : {"PlaySwim", "PlayAlbum", "PlayAlbumQuery", "EditTag", "CreateTag", "Edit", "FavoriteOrBan", "SetListenLaterState",
                              "DeleteHistory", "MoveHistory", "ReScan", "ReIdentify", "ReAnalyze", "SetProfileRating", "Commit", "Abort", "PerformMaintenance", "EditSettings", "CreateOrEdit", "Feedback", "StartImmediateBackupNow",
                              "PlayFromHere", "RemoveAll", "SetSleepTimer", "Transfer", "Get", "Getaway", "LoadAll", "Something"})
            QVERIFY2(!Session::isReadOnlyMethod(QLatin1String(m)), m);
    }

    // Every ⋯-menu / queue mutation DuxRoon sends: signature exactly as Roon.Broker.Api's catalog
    // has it, argument bytes as deep-roon's working calls (or the official client's call site) build them.
    void menuCallsMatchCatalog()
    {
        QFile f(QStringLiteral(LOOM_TEST_DATA "/catalog_menu_signatures.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QSet<QString> catalog;
        for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("signatures")).toArray())
            catalog.insert(v.toString());
        QVERIFY(catalog.size() > 40);
        using namespace calls;
        const QByteArray prof = QByteArray::fromHex("00112233445566778899aabbccddeeff");
        const QByteArray link = QByteArray::fromHex("0105");   // stand-in for an inline *Link struct
        const QList<Call> all{
            queueMove({901}, Insertion::Before, 902), queuePlay(901),
            favoriteOrBan(prof, QStringLiteral("TrackBase"), {link}, FavBan::Ban),
            favoriteOrBan(prof, QStringLiteral("AlbumBase"), {link}, FavBan::Ban),
            favoriteOrBan(prof, QStringLiteral("PerformerBase"), {link}, FavBan::Ban),
            addToLibrary(7, QStringLiteral("TrackBase"), 901), addToLibrary(7, QStringLiteral("AlbumBase"), 901),
            setListenLater(prof, QStringLiteral("PerformerBase"), 901, 1),
            playlistAddMedia(50, {1523250}), playlistAddAlbums(50, {901}), playlistAddPerformers(50, {901}),
            playlistAddPlaylists(7, 50, {51}), playlistCreate(7, QStringLiteral("x"), {1523250}),
            playlistRemoveItems(50, {901}), playlistRename(50, QStringLiteral("x")), playlistDelete(50),
            playlistCopy(7, QStringLiteral("x"), 50), extendedTrackInfo({901})};
        for (const Call &c : all)
            QVERIFY2(catalog.contains(c.signature()), qPrintable(c.signature()));
        // No-callback methods go out without a reply id.
        QVERIFY(!queuePlay(1).reply && !addToLibrary(1, QStringLiteral("TrackBase"), 2).reply && !playlistRemoveItems(1, {2}).reply);
        QVERIFY(queueMove({1}, Insertion::End, 0).reply && playlistAddMedia(1, {2}).reply);

        // deep-roon queueMove: collection([ref(oid)]) + enum(point) + ref(rel). 901 = 0x8705.
        QCOMPARE(queueMove({901}, Insertion::Before, 902).args.toHex(), QByteArray("03018705" "03" "8706"));
        QCOMPARE(queueMove({901}, Insertion::End, 0).args.toHex(), QByteArray("03018705" "01" "00"));
        // deep-roon playlist add: ref(playlist) + collection(long ids) + enum(End=1) + ref(null).
        // 1523250 as flexLong = 0xdcfc32 (7-bit groups, high first).
        QByteArray id;
        appendFlexLong(id, 1523250);
        QCOMPARE(playlistAddMedia(50, {1523250}).args.toHex(),
                 (QByteArray("32") + QByteArray::number(1 + id.size(), 16).rightJustified(2, '0') + "01" + id.toHex() + "01" "00"));
        // deep-roon playlistCreate: ref(profile) + str(name) + str("") + bool(false) + collection(long ids).
        QCOMPARE(playlistCreate(7, QStringLiteral("x"), {5}).args.toHex(), QByteArray("07" "0178" "00" "00" "0201" "05"));
        // deep-roon playlist rename: ref + str + bool(false).
        QCOMPARE(playlistRename(50, QStringLiteral("x")).args.toHex(), QByteArray("32" "0178" "00"));
        // deep-roon playlist remove: ref(playlist) + collection([ref(item)]).
        QCOMPARE(playlistRemoveItems(50, {901}).args.toHex(), QByteArray("32" "03018705"));
        // deep-roon favorite: sooid + collection([link struct]) + enum(state); Ban = 2.
        QCOMPARE(favoriteOrBan(prof, QStringLiteral("TrackBase"), {link}, FavBan::Ban).args,
                 Args().sooid(prof).data() + QByteArray::fromHex("03010105" "02"));
        // deep-roon listenLaterSet: sooid + ref + enum.
        QCOMPARE(setListenLater(prof, QStringLiteral("PerformerBase"), 901, 1).args, Args().sooid(prof).data() + QByteArray::fromHex("8705" "01"));
        // Official client (RootBase.method_add_to_library): AddToLibrary(current Profile, TrackBase).
        QCOMPARE(addToLibrary(7, QStringLiteral("TrackBase"), 901).args.toHex(), QByteArray("07" "8705"));
        // Official client Playlists.cs Copy: (profile, name, null description, overwrite, playlist).
        QCOMPARE(playlistCopy(7, QStringLiteral("x"), 50).args, Args().ref(7).str(QStringLiteral("x")).nullStr().boolean(false).ref(50).data());
    }

    // Roon's QueueMovePlanner.ToDrop for a single dragged row.
    void queueDropPlan()
    {
        // 6 items, item 2 playing.
        QVERIFY(!planQueueDrop(6, 2, 2, 5));                 // the playing item can't move
        QVERIFY(!planQueueDrop(6, 2, 4, 4));                 // dropped on itself
        QVERIFY(!planQueueDrop(6, 2, 4, 5));                 // right before the next one: already there
        auto p = planQueueDrop(6, 2, 5, 3);                  // last item up, before item 3
        QVERIFY(p && p->where == Insertion::Before && p->anchorIndex == 3);
        p = planQueueDrop(6, 2, 3, 6);                       // to the end
        QVERIFY(p && p->where == Insertion::End && p->anchorIndex == -1);
        QVERIFY(!planQueueDrop(6, 2, 5, 6));                 // last stays last
        p = planQueueDrop(6, 2, 3, 5);                       // down one: before item 5
        QVERIFY(p && p->where == Insertion::Before && p->anchorIndex == 5);
        p = planQueueDrop(6, 2, 4, 0);                       // into the played part (Roon allows it)
        QVERIFY(p && p->where == Insertion::Before && p->anchorIndex == 0);
    }

    // Playlist edits: never sent to her Core while testing, so they are checked here, byte
    // for byte. Signatures are the catalog's (scratchpad ref-repo/catalog.json) verbatim;
    // argument bytes were computed by hand (scratchpad: independent python encoder).
    void playlistEditEncoding()
    {
        const auto sig = [](const PlaylistCall &c) { return methodSignature(QStringLiteral("Playlists"), c.method, c.paramTypes); };
        Connection conn;               // never opened: Remoting's DEFTYPE goes nowhere
        Remoting remoting(&conn);
        const QByteArray folder = QByteArray::fromHex("0a01db43bd2f2833144591b53303e447c95c");
        const PlaylistCall create = createPlaylistCall(remoting, 98, QStringLiteral("Songs for 夜"), folder);
        QCOMPARE(sig(create), QStringLiteral("Sooloos.Broker.Api.Playlists::CreatePlaylistFromParameters(Sooloos.Broker.Api.PlaylistParameters, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)"));
        // flexLong(1) inline struct, type id 1 (first DEFTYPE), body 0x26 bytes:
        // field 2 Profile = ref 98, field 3 Name, field 5 PlaylistFolderId = sooid, end 0.
        QCOMPARE(create.args.toHex(), QByteArray("0101260262030d536f6e677320666f7220e5a49c05120a01db43bd2f2833144591b53303e447c95c00"));
        const auto *pp = structSchema(QStringLiteral("Sooloos.Broker.Api.PlaylistParameters"));
        QVERIFY(pp);
        // catalog: PlaylistId, Profile, Name, Description, PlaylistFolderId, AlbumCriteria, TrackCriteria; struct-schemas-extra.json adds
        // CoverImageId and ClearCoverImage (TypeDirectory.cs:8127-8128, loomd2's playlist cover).
        QCOMPARE(pp->size(), 9);
        QCOMPARE(pp->at(1).shortName, QStringLiteral("Profile"));
        QCOMPARE(pp->at(1).propType, 23);
        QCOMPARE(pp->at(2).shortName, QStringLiteral("Name"));
        QCOMPARE(pp->at(4).shortName, QStringLiteral("PlaylistFolderId"));
        QCOMPARE(pp->at(4).propType, 14);

        const PlaylistCall rename = renamePlaylistCall(25924, QStringLiteral("ドライブ用"));
        QCOMPARE(sig(rename), QStringLiteral("Sooloos.Broker.Api.Playlists::Rename(Sooloos.Broker.Api.Playlist, string, Base.ResultCallback)"));
        QCOMPARE(rename.args.toHex(), QByteArray("81ca440fe38389e383a9e382a4e38396e794a8"));

        const PlaylistCall del = deletePlaylistCall(25924);
        QCOMPARE(sig(del), QStringLiteral("Sooloos.Broker.Api.Playlists::Delete(Sooloos.Broker.Api.Playlist, Base.ResultCallback)"));
        QCOMPARE(del.args.toHex(), QByteArray("81ca44"));
    }

    void refCollectionFraming()
    {
        // flexInt(bodyLen) + flexInt(count) + flexLong elements
        QCOMPARE(Args().refCollection({901, 2}).data().toHex(), QByteArray("0402870502"));
    }

    void mooRoundTrip()
    {
        const QJsonObject body{{QStringLiteral("zone_or_output_id"), QStringLiteral("z1")}, {QStringLiteral("control"), QStringLiteral("next")}};
        const QByteArray req = moo::encode(QStringLiteral("REQUEST"), QStringLiteral("com.roonlabs.transport:2/control"), 7, &body);
        QVERIFY(req.startsWith("MOO/1 REQUEST com.roonlabs.transport:2/control\nRequest-Id: 7\nContent-Length: "));
        const auto m = moo::decode(req);
        QVERIFY(m);
        QCOMPARE(m->verb, QStringLiteral("REQUEST"));
        QCOMPARE(m->name, QStringLiteral("com.roonlabs.transport:2/control"));
        QCOMPARE(m->requestId, 7);
        QCOMPARE(m->body.value(QStringLiteral("control")).toString(), QStringLiteral("next"));
        // A body-less COMPLETE, as the Core answers pings.
        const auto c = moo::decode(QByteArray("MOO/1 COMPLETE Success\nRequest-Id: 3\n\n"));
        QVERIFY(c);
        QCOMPARE(c->verb, QStringLiteral("COMPLETE"));
        QCOMPARE(c->name, QStringLiteral("Success"));
        QCOMPARE(c->requestId, 3);
        QVERIFY(c->body.isEmpty());
        QVERIFY(!moo::decode(QByteArray("HTTP/1.1 200 OK\n\n")));
    }

    void soodRoundTrip()
    {
        const QByteArray q = Sood::buildQuery(QStringLiteral("t1"));
        QVERIFY(q.startsWith("SOOD\x02Q"));
        QByteArray reply("SOOD\x02R");
        auto prop = [&](const QByteArray &n, const QByteArray &v) {
            reply.append(char(n.size())).append(n).append(char(v.size() >> 8)).append(char(v.size() & 0xff)).append(v);
        };
        prop("service_id", "00720724-5143-4a9b-abac-0e50cba674bb");
        prop("http_port", "9330");
        reply.append(char(4)).append("null").append(char(0xff)).append(char(0xff));
        const auto props = Sood::parseReply(reply);
        QVERIFY(props);
        QCOMPARE(props->value(QStringLiteral("http_port")).toString(), QStringLiteral("9330"));
        QVERIFY(props->contains(QStringLiteral("null")));
        QVERIFY(!Sood::parseReply(QByteArray("SOOD\x02R\x05" "ab")));
    }

    // ProfileData<bool> / ProfileData<PlayInfo> in the client's layout (ProfileData_*_CustomValue).
    void profileData()
    {
        const QByteArray me = QByteArray::fromHex("8c3f0104f8f025da53d0498315a4c56ec489e8");
        const QByteArray other = QByteArray::fromHex("0102030405060708090a0b0c0d0e0f1011");
        QCOMPARE(profileFlag(QVariant(QByteArray(1, '\0')), me), false);          // n = 0: the "0x00" blob
        BinaryWriter fav; fav.integer(2).sooid(other).boolean(false).sooid(me).boolean(true);
        QCOMPARE(profileFlag(QVariant(fav.data()), me), true);
        QCOMPARE(profileFlag(QVariant(fav.data()), QByteArray("nobody")), false);
        BinaryWriter notFav; notFav.integer(1).sooid(me).boolean(false);
        QCOMPARE(profileFlag(QVariant(notFav.data()), me), false);
        BinaryWriter plays; plays.integer(1).sooid(me).flexLong(5250825957023909966ULL).integer(24);
        QCOMPARE(playCountFor(plays.data(), me), 24);
        QCOMPARE(playCountFor(plays.data(), other), 0);
    }

    void generalPrefs()
    {
        // Settings > General > Streaming content: the exact catalog signatures
        // (Library::SetPreferEditedVersions / SetMqaPreference); encoded only, never sent live.
        const auto edited = corePrefCall(QStringLiteral("preferEdited"), true);
        QVERIFY(edited);
        QCOMPARE(methodSignature(QStringLiteral("Library"), edited->method, edited->types),
                 QStringLiteral("Sooloos.Broker.Api.Library::SetPreferEditedVersions(bool, Base.ResultCallback)"));
        QCOMPARE(edited->args.toHex(), QByteArray("01"));
        QCOMPARE(corePrefCall(QStringLiteral("preferEdited"), false)->args.toHex(), QByteArray("00"));
        const auto mqa = corePrefCall(QStringLiteral("mqa"), QStringLiteral("ReallyAvoid"));
        QVERIFY(mqa);
        QCOMPARE(methodSignature(QStringLiteral("Library"), mqa->method, mqa->types),
                 QStringLiteral("Sooloos.Broker.Api.Library::SetMqaPreference(string, Base.ResultCallback)"));
        QCOMPARE(mqa->args.toHex(), QByteArray("0b5265616c6c7941766f6964"));   // length 11, "ReallyAvoid" (method args: plain length, like GetRecents' "added")
        // The Core stores the raw string: anything but Roon's four never goes out.
        QVERIFY(!corePrefCall(QStringLiteral("mqa"), QStringLiteral("avoid ")));
        QVERIFY(!corePrefCall(QStringLiteral("mqa"), QString()));
        QVERIFY(!corePrefCall(QStringLiteral("preferEdited"), QStringLiteral("true")));
        QVERIFY(!corePrefCall(QStringLiteral("other"), true));
        // Library.MqaPreference as the Core holds it (her Core: "Avoid"); StringToMqaPreference is case-blind.
        QCOMPARE(normalizeMqaPreference(QStringLiteral("Avoid")), QStringLiteral("Avoid"));
        QCOMPARE(normalizeMqaPreference(QStringLiteral("reallyavoid")), QStringLiteral("ReallyAvoid"));
        QCOMPARE(normalizeMqaPreference(QString()), QStringLiteral("Default"));

        // Sort prefs -> ordering members, as AlbumFocus / PerformerFocus send them.
        const BrowsePrefs def = BrowsePrefs::fromMap({});
        QVERIFY(!def.artistsByLastName && def.composersByLastName && def.compilationsByTitle && !def.releaseDate && !def.includeHidden);
        const BrowsePrefs p = BrowsePrefs::fromMap({{QStringLiteral("artistSort"), QStringLiteral("last")}, {QStringLiteral("composerSort"), QStringLiteral("first")},
                                                   {QStringLiteral("compilationSort"), QStringLiteral("various")}, {QStringLiteral("albumDates"), QStringLiteral("release")},
                                                   {QStringLiteral("showHidden"), true}});
        QVERIFY(p.includeHidden);
        const Fields album = albumOrderingFields(p);
        const auto has = [](const Fields &f, const char *k, const QVariant &v) {
            return std::ranges::any_of(f, [&](const auto &kv) { return kv.first == QLatin1String(k) && kv.second == v; });
        };
        QVERIFY(has(album, "OrderByLastFirstName", true));
        QVERIFY(has(album, "OrderComposersByLastFirstName", false));
        QVERIFY(has(album, "OrderVariousArtistsByAlbumTitle", false));
        QVERIFY(has(album, "AlbumDatePreference", 1));   // ReleaseDate = 1 (client enum)
        QVERIFY(has(album, "VariousArtistsSortKey", QStringLiteral("Various Artists")));
        // "Use album title" sends no key: VirtualAlbumLiteQuery's sections would put every compilation under "V".
        QVERIFY(has(albumOrderingFields(def), "OrderVariousArtistsByAlbumTitle", true));
        QVERIFY(std::ranges::none_of(albumOrderingFields(def), [](const auto &kv) { return kv.first == QLatin1String("VariousArtistsSortKey"); }));
        const Fields perf = performerOrderingFields(p);
        QCOMPARE(perf.size(), 3);   // PerformerQueryOrdering has no Various Artists members
        // Tracks and works: the same three members (TrackFocus / WorkFocus), no Ordering override.
        const Fields track = trackOrderingFields(p);
        const Fields work = workOrderingFields(p);
        for (const Fields &f : {track, work}) {
            QCOMPARE(f.size(), 3);
            QVERIFY(has(f, "OrderByLastFirstName", true));
            QVERIFY(has(f, "OrderComposersByLastFirstName", false));
            QVERIFY(has(f, "AlbumDatePreference", 1));
        }
        // My Composers sorts by OrderByLastFirstName only (Core never sets SortAsComposer on performer lists).
        QVERIFY(has(composerListOrderingFields(p), "OrderByLastFirstName", false));
        QVERIFY(has(composerListOrderingFields(def), "OrderByLastFirstName", true));
        // "Show hidden tracks and albums" goes out as IncludeHidden on all four library queries.
        for (const char *crit : {"Album", "Performer", "Track", "Work"}) {
            const auto *schema = structSchema(QStringLiteral("Sooloos.Broker.Api.%1QueryCriteria").arg(QLatin1String(crit)));
            QVERIFY(schema);
            QVERIFY2(std::ranges::any_of(*schema, [](const StructMember &m) { return m.shortName == QLatin1String("IncludeHidden"); }), crit);
        }
        // Every member exists in the bundled schemas (buildStruct would drop unknown ones).
        for (const auto &[type, fields] : {std::pair{QStringLiteral("Sooloos.Broker.Api.AlbumQueryOrdering"), album},
                                           std::pair{QStringLiteral("Sooloos.Broker.Api.PerformerQueryOrdering"), perf},
                                           std::pair{QStringLiteral("Sooloos.Broker.Api.TrackQueryOrdering"), track},
                                           std::pair{QStringLiteral("Sooloos.Broker.Api.WorkQueryOrdering"), work}}) {
            const auto *schema = structSchema(type);
            QVERIFY(schema);
            for (const auto &kv : fields)
                QVERIFY2(std::ranges::any_of(*schema, [&](const StructMember &m) { return m.shortName == kv.first; }), qPrintable(kv.first));
        }
    }

    void localization()
    {
        // Truncated List bytes exactly as dumped from a live ArtistLite.LocalizedName:
        // count 2, inline (marker 1, type 0x55, len 0x1a), member 1 Languages (len 11:
        // 3 strings "*" "latn" "ms"), member 2 Text (len 3, cut off after "4").
        const QByteArray cut = QByteArray::fromHex("0201551a010b03012a046c61746e026d73020334");
        const auto partial = decodeLocalizedList(cut);
        QCOMPARE(partial.size(), 1);
        QCOMPARE(partial[0].languages, (QStringList{"*", "latn", "ms"}));
        QVERIFY(partial[0].text.isEmpty());
        // Every prefix must decode without crashing.
        for (qsizetype n = 0; n <= cut.size(); ++n)
            decodeLocalizedList(cut.left(n));

        // Live Neko Hacker prefix: languages * latn en nl.
        const auto nh = decodeLocalizedList(QByteArray::fromHex("0201552d010e04012a046c61746e02656e026e6c"));
        QCOMPARE(nh.size(), 1);
        QCOMPARE(nh[0].languages, (QStringList{"*", "latn", "en", "nl"}));

        // A complete list, built by hand.
        auto item = [](const QStringList &langs, const QString &text, const QString &sortKey, bool native) {
            BinaryWriter langBody;
            langBody.integer(int(langs.size()));
            for (const QString &l : langs)
                langBody.string(l);
            BinaryWriter body;
            body.flexInt(1).integer(int(langBody.size()));
            QByteArray b = body.data() + langBody.data();
            BinaryWriter rest;
            rest.flexInt(2).string(text).flexInt(3).string(sortKey);
            if (native)
                rest.flexInt(4).byte(1);
            rest.flexInt(0);
            b += rest.data();
            BinaryWriter o;
            o.flexInt(1).flexInt(0x55).integer(int(b.size()));
            return o.data() + b;
        };
        BinaryWriter head;
        head.integer(3);
        QByteArray list = head.data()
            + item({"*", "latn", "en"}, QStringLiteral("Saori Hayami"), QStringLiteral("hayami, saori"), false)
            + item({"ja"}, QStringLiteral("早見沙織"), QStringLiteral("早見沙織"), true)
            + item({"ko"}, QStringLiteral("하야미 사오리"), QStringLiteral("하야미 사오리"), false);
        const auto items = decodeLocalizedList(list);
        QCOMPARE(items.size(), 3);
        QCOMPARE(items[1].text, QStringLiteral("早見沙織"));
        QVERIFY(items[1].isNative);
        QVERIFY(!items[0].isNative);
        QCOMPARE(items[0].sortKey, QStringLiteral("hayami, saori"));
        for (qsizetype n = 0; n <= list.size(); ++n)
            decodeLocalizedList(list.left(n));

        const QString artist = QStringLiteral("artistName");
        // Default ["en"]: romanized wins; native "ja" scores 0.
        QCOMPARE(pickLocalization(items, {"en"}, artist).text, QStringLiteral("Saori Hayami"));
        // en+ko+ja: the native text beats everything (1000).
        QCOMPARE(pickLocalization(items, {"en", "ko", "ja"}, artist).text, QStringLiteral("早見沙織"));
        // ko only: ko is not native here, so its score 989 beats romanized "*" (1).
        QCOMPARE(pickLocalization(items, {"ko"}, artist).text, QStringLiteral("하야미 사오리"));
        // Nothing matches: first item wins.
        QCOMPARE(pickLocalization(items, {"fr"}, artist).text, QStringLiteral("Saori Hayami"));
        QCOMPARE(pickLocalization({}, {"en"}, artist).text, QString());

        // latn insertion: ["ja","en"] becomes [ja, en, latn]; the "latn" language of the
        // romanized item (score 987) beats its "*" (1) but loses to native ja.
        QList<LocalizedText> two{
            {false, {"*", "latn"}, QStringLiteral("Romaji"), QString()},
            {false, {"en"}, QStringLiteral("English"), QString()},
        };
        QCOMPARE(pickLocalization(two, {"ja", "en"}, artist).text, QStringLiteral("English"));   // en 988 > latn 987
        QCOMPARE(pickLocalization(two, {"ja"}, artist).text, QStringLiteral("Romaji"));          // no latn language selected: "*" scores 1, en 0
        // "latn" is inserted right after the first Latin-script language: [ko, en, latn, ja]
        // gives latn 987 > ja 986, so the latn item beats a non-native ja item.
        QList<LocalizedText> three{
            {false, {"ja"}, QStringLiteral("Ja"), QString()},
            {false, {"latn"}, QStringLiteral("Latn"), QString()},
        };
        QCOMPARE(pickLocalization(three, {"ko", "en", "ja"}, artist).text, QStringLiteral("Latn"));
        QCOMPARE(pickLocalization(three, {"ko", "ja"}, artist).text, QStringLiteral("Ja"));   // no latn language: latn scores 0
        // cyrl goes after the last Cyrillic language.
        QList<LocalizedText> cy{
            {false, {"uk"}, QStringLiteral("Uk"), QString()},
            {false, {"cyrl"}, QStringLiteral("Cyrl"), QString()},
        };
        QCOMPARE(pickLocalization(cy, {"ru", "uk"}, artist).text, QStringLiteral("Uk"));   // ru 989, uk 988, cyrl 987
        QCOMPARE(pickLocalization(cy, {"uk"}, artist).text, QStringLiteral("Uk"));
        // Native text in a script tag is not boosted for artistName ...
        QList<LocalizedText> nat{
            {true, {"latn"}, QStringLiteral("NativeLatn"), QString()},
            {false, {"en"}, QStringLiteral("En"), QString()},
        };
        QCOMPARE(pickLocalization(nat, {"en"}, artist).text, QStringLiteral("En"));
        // For other types the boost keys off the "*" language, not IsNative: "*" counts as
        // native, so an item containing both "*" and "en" scores 1000.
        QList<LocalizedText> star{
            {false, {"*", "en"}, QStringLiteral("Star"), QString()},
            {false, {"en"}, QStringLiteral("En"), QString()},
        };
        QCOMPARE(pickLocalization(star, {"en"}, QStringLiteral("title")).text, QStringLiteral("Star"));
        QCOMPARE(pickLocalization(star, {"en"}, artist).text, QStringLiteral("Star"));   // tie at 989: first wins

        // localizedName on the inline map.
        QVariantMap lookup{{"$type", "Sooloos.Broker.Api.LocalizedTextLookup"}, {"List", list},
                           {"Map", QByteArray(1, 0)}, {"Type", artist}};
        QCOMPARE(localizedName(lookup, {"en"}, QStringLiteral("fb")), QStringLiteral("Saori Hayami"));
        QCOMPARE(localizedName(lookup, {"en", "ko", "ja"}, QStringLiteral("fb")), QStringLiteral("早見沙織"));
        QCOMPARE(localizedName(lookup, {}, QStringLiteral("fb")), QStringLiteral("fb"));
        QCOMPARE(localizedName(QVariant(), {"en"}, QStringLiteral("fb")), QStringLiteral("fb"));
        QCOMPARE(localizedName(QVariantMap{{"List", QByteArray()}}, {"en"}, QStringLiteral("fb")), QStringLiteral("fb"));
        QCOMPARE(localizedName(QVariantMap{{"List", cut}, {"Type", artist}}, {"en"}, QStringLiteral("fb")),
                 QStringLiteral("fb"));   // truncated item has no text
    }

    void listenLaterAndVolumeCalls()
    {
        // Listen Later played thresholds (LibraryApi.cs): encoded only, never sent live.
        const QByteArray profile = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        const auto dur = listenLaterDurationCall(profile, 1800);
        QVERIFY(dur.has_value());
        QCOMPARE(methodSignature(QStringLiteral("Library"), dur->method, dur->types),
                 QStringLiteral("Sooloos.Broker.Api.Library::SetListenLaterDurationPreference(System.Sooid, int, Base.ResultCallback)"));
        QCOMPARE(dur->args, Args().sooid(profile).integer(1800).data());
        QVERIFY(!listenLaterDurationCall(profile, 123).has_value());

        const auto pct = listenLaterPercentCall(profile, 0.25);
        QVERIFY(pct.has_value());
        QCOMPARE(methodSignature(QStringLiteral("Library"), pct->method, pct->types),
                 QStringLiteral("Sooloos.Broker.Api.Library::SetListenLaterPercentPreference(System.Sooid, double, Base.ResultCallback)"));
        QCOMPARE(pct->args, Args().sooid(profile).f64(0.25).data());
        QVERIFY(!listenLaterPercentCall(profile, 0.33).has_value());

        // ZoneDisplay Activate / Deactivate and DspConfig SetEnabled / LoadPreset / DspConfigItem SetEnabled.
        const Call act = calls::zoneDisplayActivate(42);
        QCOMPARE(act.signature(), QStringLiteral("Sooloos.Broker.Api.ZoneDisplay::Activate(Sooloos.Broker.Api.Zone, Base.ResultCallback)"));
        QCOMPARE(act.args.toHex(), QByteArray("2a"));
        const Call deact = calls::zoneDisplayDeactivate();
        QCOMPARE(deact.signature(), QStringLiteral("Sooloos.Broker.Api.ZoneDisplay::Deactivate(Base.ResultCallback)"));
        QVERIFY(deact.args.isEmpty());

        const Call dspOn = calls::dspSetEnabled(true);
        QCOMPARE(dspOn.signature(), QStringLiteral("Sooloos.Broker.Api.DspConfig::SetEnabled(bool, Base.ResultCallback)"));
        QCOMPARE(dspOn.args.toHex(), QByteArray("01"));
        const Call dspPreset = calls::dspLoadPreset(99);
        QCOMPARE(dspPreset.signature(), QStringLiteral("Sooloos.Broker.Api.DspConfig::LoadPreset(Sooloos.Broker.Api.DspPreset, Base.ResultCallback)"));
        QCOMPARE(dspPreset.args.toHex(), QByteArray("63"));
        const Call dspItem = calls::dspItemSetEnabled(false);
        QCOMPARE(dspItem.signature(), QStringLiteral("Sooloos.Broker.Api.DspConfigItem::SetEnabled(bool, Base.ResultCallback)"));
        QCOMPARE(dspItem.args.toHex(), QByteArray("00"));
    }

    void playlistFolderAndDeleteCalls()
    {
        const QByteArray fid = QByteArray::fromHex("3f102030405060708090a0b0c0d0e0f001");
        const Call nf = calls::playlistNewFolder(QStringLiteral("Anime"), fid);
        QCOMPARE(nf.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::NewFolder(string, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)"));
        QCOMPARE(nf.args, Args().str(QStringLiteral("Anime")).sooid(fid).data());

        const Call rf = calls::playlistRenameFolder(fid, QStringLiteral("Yuri"));
        QCOMPARE(rf.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::RenameFolder(System.Sooid, string, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)"));
        QCOMPARE(rf.args, Args().sooid(fid).str(QStringLiteral("Yuri")).data());

        const Call df = calls::playlistDeleteFolder(fid);
        QCOMPARE(df.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::DeleteFolder(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)"));
        QCOMPARE(df.args, Args().sooid(fid).data());

        const Call mp = calls::playlistMove(77, fid);
        QCOMPARE(mp.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::MovePlaylist(Sooloos.Broker.Api.Playlist, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)"));
        QCOMPARE(mp.args, Args().ref(77).sooid(fid).data());

        const Call sp = calls::playlistSetProfile(77, 0);
        QCOMPARE(sp.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::SetProfile(Sooloos.Broker.Api.Playlist, Sooloos.Broker.Api.Profile, Base.ResultCallback)"));
        QCOMPARE(sp.args, Args().ref(77).ref(0).data());

        const Call gi = calls::playlistGenerateImprover(77);
        QCOMPARE(gi.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::GeneratePlaylistImprover(Sooloos.Broker.Api.Playlist, Base.ResultCallback)"));
        QCOMPARE(gi.args, Args().ref(77).data());

        const Call gf = calls::getFolderForTrack(123);
        QCOMPARE(gf.signature(), QStringLiteral("Sooloos.Broker.Api.Library::GetFolder(Sooloos.Broker.Api.TrackBase, Base.ResultCallback<Sooloos.Broker.Api.Folder>)"));
        QCOMPARE(gf.args, Args().ref(123).data());

        const Call pd = calls::previewDelete({1001, 1002});
        QCOMPARE(pd.signature(), QStringLiteral("Sooloos.Broker.Api.Library::PreviewDelete(System.Collections.Generic.IEnumerable<long>, Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.DeletePreview>>)"));

        Connection conn;
        Remoting rem(&conn);
        const Call cd = calls::commitDelete(rem, {{3, 0, 555}});
        QCOMPARE(cd.signature(), QStringLiteral("Sooloos.Broker.Api.Library::Delete(System.Collections.Generic.IList<Sooloos.Broker.Api.DeletePreview>, Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.DeleteResult>>)"));
        QVERIFY(!cd.args.isEmpty());

        const Call cp = calls::createProfile(rem, QStringLiteral("Guest"), QStringLiteral("2000-01-01"));
        QCOMPARE(cp.signature(), QStringLiteral("Sooloos.Broker.Api.Account::CreateProfile(Sooloos.Broker.Api.ProfileCreate, Base.ResultCallback<Sooloos.Broker.Api.Profile>)"));
        QVERIFY(!cp.args.isEmpty());
        const Call ep = calls::editProfile(rem, QStringLiteral("Renamed"));
        QCOMPARE(ep.signature(), QStringLiteral("Sooloos.Broker.Api.Profile::Edit(Sooloos.Broker.Api.ProfileEdit, Base.ResultCallback)"));
        QVERIFY(!ep.args.isEmpty());
        const Call dp = calls::deleteProfile();
        QCOMPARE(dp.signature(), QStringLiteral("Sooloos.Broker.Api.Profile::Delete(Base.ResultCallback)"));
        QVERIFY(dp.args.isEmpty());
    }

    void radioListenLaterAndPlaylistMoveCalls()
    {
        // Encode-only checks for mutating Core calls (never sent live).
        const QByteArray profile = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        const Call ll = calls::setListenLaterItems(profile, {501}, 0);
        QCOMPARE(ll.signature(), QStringLiteral("Sooloos.Broker.Api.Library::SetListenLaterState(System.Sooid, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.ListenLaterItem>, Sooloos.Broker.Api.ListenLaterState, Base.ResultCallback)"));
        QCOMPARE(ll.args, Args().sooid(profile).refCollection({501}).enumValue(0).data());

        const Call pm = calls::playlistMoveItems(88, {201}, Insertion::Before, 200);
        QCOMPARE(pm.signature(), QStringLiteral("Sooloos.Broker.Api.Playlists::MoveItems(Sooloos.Broker.Api.Playlist, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.PlaylistItem>, Sooloos.Broker.Api.InsertionPoint, Sooloos.Broker.Api.PlaylistItem, Base.ResultCallback)"));
        QCOMPARE(pm.args, Args().ref(88).refCollection({201}).enumValue(int(Insertion::Before)).ref(200).data());

        const Call ru = calls::radioAddChannelByUrl(QStringLiteral("https://example.com/stream.mp3"));
        QCOMPARE(ru.signature(), QStringLiteral("Sooloos.Broker.Api.Radio::AddChannelByUrl(string, Base.ResultCallback<Sooloos.Broker.Api.ChannelData>)"));
        QCOMPARE(ru.args, Args().str(QStringLiteral("https://example.com/stream.mp3")).data());

        Connection conn;
        Remoting rem(&conn);
        const Call rc = calls::radioCreateStation(rem, QStringLiteral("Yuru FM"), QStringLiteral("https://example.com/stream.mp3"), QStringLiteral("Test station"));
        QCOMPARE(rc.signature(), QStringLiteral("Sooloos.Broker.Api.Radio::CreateOrEdit(Sooloos.Broker.Api.ChannelData, Base.ResultCallback)"));
        QVERIFY(rc.args.contains("Yuru FM"));
        QVERIFY(rc.args.contains("https://example.com/stream.mp3"));
        QVERIFY(rc.args.contains("Test station"));
    }

    // ---- gap features (docs/ipc-protocol.md, gap-calls.md): every signature is the client's TypeDirectory.cs
    // string, verbatim; argument blocks are checked byte for byte (nothing here is ever sent).
    void gapSignaturesMatchTypeDirectory()
    {
        using namespace calls;
        Connection conn;
        Remoting rem(&conn);
        const QByteArray prof = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        const QString api = QStringLiteral("Sooloos.Broker.Api.");
        const QString res = QStringLiteral("Base.ResultCallback");
        const QString en = QStringLiteral("System.Collections.Generic.IEnumerable<");
        const QList<std::pair<Call, QString>> table{
            {hideAlbums(rem, {1}, true).first(), api + "Library::Edit(" + api + "LibraryEdit, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReIdentify"), QStringLiteral("AlbumBase"), {1}), api + "Library::ReIdentify(" + en + api + "AlbumBase>, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReIdentify"), QStringLiteral("TrackBase"), {1}), api + "Library::ReIdentify(" + en + api + "TrackBase>, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReAnalyze"), QStringLiteral("AlbumBase"), {1}), api + "Library::ReAnalyze(" + en + api + "AlbumBase>, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReAnalyze"), QStringLiteral("TrackBase"), {1}), api + "Library::ReAnalyze(" + en + api + "TrackBase>, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReScan"), QStringLiteral("AlbumBase"), {1}), api + "Library::ReScan(" + en + api + "AlbumBase>, " + res + ")"},
            {libraryRefsCall(QStringLiteral("ReScan"), QStringLiteral("TrackBase"), {1}), api + "Library::ReScan(" + en + api + "TrackBase>, " + res + ")"},
            {setProfileRating(prof, 1, 7), api + "Library::SetProfileRating(System.Sooid, " + api + "AlbumBase, int?, " + res + ")"},
            {getAlternateAlbumVersions({1}), api + "Library::GetAlternateAlbumVersions(" + en + api + "AlbumBase>, " + res + "<System.Collections.Generic.IList<" + api + "AlternateAlbumVersion>>)"},
            {deleteHistory({1}), api + "Library::DeleteHistory(" + en + api + "HistoryPlayBase>)"},
            {moveHistory({1}, 2), api + "Library::MoveHistory(" + en + api + "HistoryPlayBase>, " + api + "Profile, " + res + ")"},
            {setListenLaterBulk(prof, QStringLiteral("AlbumBase"), {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "AlbumBase>, " + api + "ListenLaterState, " + res + ")"},
            {setListenLaterBulk(prof, QStringLiteral("TrackBase"), {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "TrackBase>, " + api + "ListenLaterState, " + res + ")"},
            {setListenLaterBulk(prof, QStringLiteral("PerformerBase"), {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "PerformerBase>, " + api + "ListenLaterState, " + res + ")"},
            {zoneSetIconKey(QStringLiteral("dog")), api + "Zone::SetIconKey(string, " + res + ")"},
            {beginSetup(rem, QStringLiteral("RaatAudioDevice"), true), api + "RaatAudioDevice::BeginSetup(" + api + "BeginSetupParameters, " + res + "<" + api + "AudioDeviceSetup>)"},
            {beginSetup(rem, QStringLiteral("AudioDevice"), true), api + "AudioDevice::BeginSetup(" + api + "BeginSetupParameters, " + res + "<" + api + "AudioDeviceSetup>)"},
            {setupSetAutoSleep(600), api + "AudioDeviceSetup::SetAutoSleepSeconds(int?, " + res + ")"},
            {setupSetVolumeLimits(-60, 0, -20), api + "AudioDeviceSetup::SetVolumeLimits(double?, double?, double?, " + res + ")"},
            {setupSetProduct(1), api + "AudioDeviceSetup::SetProduct(" + api + "Product, " + res + ")"},
            {setupCommit(), api + "AudioDeviceSetup::Commit(" + res + ")"},
            {setupAbort(), api + "AudioDeviceSetup::Abort(" + res + ")"},
            {deviceDbGetProducts(rem, QStringLiteral("x")), api + "DeviceDb::GetProducts(" + api + "ProductCriteria, " + res + "<" + api + "DataList<" + api + "Product>>)"},
            {zonePause(), api + "Zone::Pause()"},
            {endpointSetMute(true), api + "Endpoint::SetMute(bool)"},
            {settingsSetMachineName(QStringLiteral("x")), api + "Settings::SetMachineName(string, " + res + ")"},
            {settingsSetEnableSqueezebox(true), api + "Settings::SetEnableSqueezebox(bool)"},
            {settingsSetEnableServer(true), api + "Settings::SetEnableServer(bool)"},
            {settingsSetUpdateMode(1), api + "Settings::SetUpdateMode(" + api + "UpdateMode, " + res + ")"},
            {transportSetSongcastSubnet(QStringLiteral("x")), api + "Transport::SetSongcastDirectSubnet(string, " + res + ")"},
            {transportAddHQPlayer(QStringLiteral("x")), api + "Transport::AddHQPlayerAudioDevice(string, " + res + ")"},
            {settingsSetAnalysisSpeed(1), api + "Settings::SetAnalysisSpeed(" + api + "AnalysisSpeed)"},
            {settingsSetOnDemandAnalysisSpeed(1), api + "Settings::SetOnDemandAnalysisSpeed(" + api + "AnalysisSpeed)"},
            {settingsSetParallelAnalysis(2), api + "Settings::SetParallelAnalysis(int)"},
            {settingsSetBackgroundWorkSchedule(1, 2), api + "Settings::SetBackgroundWorkSchedule(int, int)"},
            {settingsSetBackgroundWorkSchedulingDisabled(true), api + "Settings::SetBackgroundWorkSchedulingDisabled(bool)"},
            {backupsGetRestoreItems(1), api + "Backups::GetRestoreItems(" + api + "FileSystemEntry, " + res + "<System.Collections.Generic.IList<" + api + "RestoreItem>>)"},
            {backupsStartAutomaticNow(1), api + "Backups::StartAutomaticBackupNow(" + api + "AutomaticBackupDestination)"},
            {backupsStartImmediateNow(1), api + "Backups::StartImmediateBackupNow(" + api + "FileSystemEntry)"},
            {libraryGetMaintenanceInfo(), api + "Library::GetMaintenanceInfo(" + res + "<" + api + "LibraryMaintenanceInfo>)"},
            {libraryPerformMaintenance(rem, true, false, false), api + "Library::PerformMaintenance(" + api + "LibraryMaintenance, " + res + ")"},
            {libraryGetSkippedFiles(), api + "Library::GetSkippedFiles(" + res + "<System.Collections.Generic.IList<" + api + "SkippedFile>>)"},
            {libraryGetSettingsInfo(), api + "Library::GetSettingsInfo(" + res + "<" + api + "LibrarySettingsInfo>)"},
            {libraryEditSettings(rem, {{"UseLocalGenres", true}}), api + "Library::EditSettings(" + api + "LibrarySettingsEdit, " + res + ")"},
            {unifiedAutocomplete(rem, prof, QStringLiteral("x"), 8, false, QStringLiteral("k"), 8000), api + "Library::UnifiedAutocomplete(" + api + "AutocompleteParameters, " + res + "<" + api + "UnifiedAutocompleteSearchResults>)"},
            {getArtistDrops(1, prof), api + "Library::GetArtistDrops(long, System.Sooid, " + res + "<" + api + "ArtistDrops>)"},
            {setDiscoveryStripHidden(prof, 1, true), api + "Library::SetDiscoveryStripHidden(System.Sooid, " + api + "PerformerBase, bool, " + res + ")"},
            {songkickArtistEvents(1), api + "Songkick::GetArtistEvents(long, " + res + "<" + api + "SongkickArtistEvents>)"},
            {swimFeedback(1, QStringLiteral("bad_for_radio")), api + "Swim::Feedback(" + api + "TransportItem, string)"},
            {swimThumbsDown(1), api + "Swim::ThumbsDown(" + api + "TransportItem)"},
            {getAlbumEditInfo(1), api + "Library::GetAlbumEditInfo(" + api + "AlbumBase, " + res + "<" + api + "AlbumEditInfo>)"},
            {getTrackEditInfo(1), api + "Library::GetTrackEditInfo(" + api + "TrackBase, " + res + "<" + api + "TrackEditInfo>)"},
            {radioBrowseChannels(rem, prof, 1, 100, {QStringLiteral("en")}, 50), api + "Radio::BrowseChannels(System.Sooid, " + api + "RadioBrowseCriteria, int?, " + res + "<" + api + "DataList<" + api + "Channel>>)"},
            {radioBrowseLanguages(rem, prof, 1, 100), api + "Radio::BrowseLanguages(System.Sooid, " + api + "RadioBrowseCriteria, " + res + "<" + api + "DataList<string>>)"},
            {radioRecentlyPlayed(rem, prof), api + "Radio::ChannelQuery(System.Sooid, " + api + "ChannelQueryCriteria, " + res + "<" + api + "Query<" + api + "Channel>>)"},
            {radioGetChannelData(prof), api + "Radio::GetChannelData(System.Sooid, " + res + "<" + api + "ChannelData>)"},
            {radioEditStation(rem, {}, {{"Name", "x"}}), api + "Radio::CreateOrEdit(" + api + "ChannelData, " + res + ")"},
            {qobuzGenres(QString()), api + "Qobuz::GetGenres(string, " + res + "<System.Collections.Generic.IList<" + api + "QobuzGenre>>)"},
        };
        for (const auto &[c, expect] : table)
            QCOMPARE(c.signature(), expect);
        // The no-callback ones go out without a reply id.
        for (const Call &c : {deleteHistory({1}), zonePause(), endpointSetMute(true), settingsSetEnableSqueezebox(true), settingsSetEnableServer(true),
                              settingsSetAnalysisSpeed(1), settingsSetParallelAnalysis(1), backupsStartAutomaticNow(1), backupsStartImmediateNow(1),
                              swimFeedback(1, QStringLiteral("k")), swimThumbsDown(1)})
            QVERIFY2(!c.reply, qPrintable(c.signature()));
        QVERIFY(setupCommit().reply && setProfileRating(prof, 1, {}).reply && moveHistory({1}, 2).reply);
    }

    void gapArgumentBytes()
    {
        using namespace calls;
        const QByteArray prof = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        // 901 = 0x8705.
        QCOMPARE(setProfileRating(prof, 901, 7).args, Args().sooid(prof).data() + QByteArray::fromHex("8705" "01" "07"));
        QCOMPARE(setProfileRating(prof, 901, std::nullopt).args, Args().sooid(prof).data() + QByteArray::fromHex("8705" "00"));
        QCOMPARE(libraryRefsCall(QStringLiteral("ReScan"), QStringLiteral("AlbumBase"), {901, 902}).args.toHex(), QByteArray("05" "02" "8705" "8706"));
        QCOMPARE(deleteHistory({901}).args.toHex(), QByteArray("03" "01" "8705"));
        QCOMPARE(moveHistory({901}, 7).args.toHex(), QByteArray("03" "01" "8705" "07"));
        QCOMPARE(setListenLaterBulk(prof, QStringLiteral("AlbumBase"), {901}, 1).args, Args().sooid(prof).data() + QByteArray::fromHex("03" "01" "8705" "01"));
        QCOMPARE(zoneSetIconKey(QStringLiteral("bed2")).args.toHex(), QByteArray("04" "62656432"));
        QCOMPARE(endpointSetMute(true).args.toHex(), QByteArray("01"));
        QVERIFY(zonePause().args.isEmpty() && setupCommit().args.isEmpty() && setupAbort().args.isEmpty());
        // int? / double?: bool + value; "Never" is null.
        QCOMPARE(setupSetAutoSleep(600).args.toHex(), QByteArray("01" "8458"));   // 600 = 0x84 0x58
        QCOMPARE(setupSetAutoSleep(std::nullopt).args.toHex(), QByteArray("00"));
        BinaryWriter vl;
        vl.boolean(true).f64(-60.0).boolean(false).boolean(true).f64(-20.0);
        QCOMPARE(setupSetVolumeLimits(-60.0, std::nullopt, -20.0).args, vl.data());
        QCOMPARE(settingsSetBackgroundWorkSchedule(3600, 7200).args, BinaryWriter().integer(3600).integer(7200).data());
        QCOMPARE(settingsSetAnalysisSpeed(2).args.toHex(), QByteArray("02"));
        QCOMPARE(settingsSetUpdateMode(1).args.toHex(), QByteArray("01"));
        QCOMPARE(getArtistDrops(1523250, prof).args, Args().int64(1523250).sooid(prof).data());
        QCOMPARE(setDiscoveryStripHidden(prof, 901, true).args, Args().sooid(prof).data() + QByteArray::fromHex("8705" "01"));
        QCOMPARE(songkickArtistEvents(42).args.toHex(), QByteArray("2a"));
        QCOMPARE(swimFeedback(901, QStringLiteral("bad_for_radio")).args, Args().ref(901).str(QStringLiteral("bad_for_radio")).data());
        QCOMPARE(swimThumbsDown(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(getAlbumEditInfo(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(radioGetChannelData(prof).args, Args().sooid(prof).data());
        QCOMPARE(backupsStartImmediateNow(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(qobuzGenres(QString()).args.toHex(), QByteArray("8fffffff7f"));   // null string: integer(-1)
        QCOMPARE(qobuzGenres(QStringLiteral("a")).args.toHex(), QByteArray("0161"));
        QCOMPARE(setupSetProduct(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(getAlternateAlbumVersions({901, 902}).args.toHex(), QByteArray("05" "02" "8705" "8706"));
        QCOMPARE(getTrackEditInfo(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(backupsGetRestoreItems(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(backupsStartAutomaticNow(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(settingsSetMachineName(QStringLiteral("x")).args.toHex(), QByteArray("0178"));
        QCOMPARE(settingsSetEnableSqueezebox(true).args.toHex(), QByteArray("01"));
        QCOMPARE(settingsSetEnableServer(false).args.toHex(), QByteArray("00"));
        QCOMPARE(transportSetSongcastSubnet(QStringLiteral("a")).args.toHex(), QByteArray("0161"));
        QCOMPARE(transportAddHQPlayer(QStringLiteral("a")).args.toHex(), QByteArray("0161"));
        QCOMPARE(settingsSetParallelAnalysis(4).args.toHex(), QByteArray("04"));
        QCOMPARE(settingsSetOnDemandAnalysisSpeed(3).args.toHex(), QByteArray("03"));
        QCOMPARE(settingsSetBackgroundWorkSchedulingDisabled(true).args.toHex(), QByteArray("01"));
        QVERIFY(libraryGetMaintenanceInfo().args.isEmpty() && libraryGetSkippedFiles().args.isEmpty() && libraryGetSettingsInfo().args.isEmpty());
        // NullDate: integer(len) + integer(y << 16 | m << 8 | d); 0 = none.
        BinaryWriter inner;
        inner.integer((qint64(2020) << 16) | (3 << 8) | 4);
        QCOMPARE(nullDateValue(2020, 3, 4), BinaryWriter().integer(inner.size()).raw(inner.data()).data());
        QCOMPARE(nullDateValue(0, 0, 0).toHex(), QByteArray("01" "00"));
    }

    // Library::Edit trees, built the way Roon.Client.Models.* save them (client adapters in
    // Roon.Broker.Api.Remote: members ascending, nested units as inline value structs).
    void gapLibraryEditEncoding()
    {
        using namespace calls;
        Connection conn;
        Remoting rem(&conn);
        auto typeId = [&](const QString &name) {
            QList<TypeMemberDecl> d;
            for (const auto &m : *structSchema(name))
                d.append({m.fullName, m.propType});
            return rem.defineType(name, d);
        };
        auto wrap = [](int tid, const BinaryWriter &f) { return BinaryWriter().flexLong(1).flexInt(tid).flexInt(f.data().size()).raw(f.data()).data(); };
        auto list = [](const QList<QByteArray> &els) {
            BinaryWriter inner;
            inner.flexInt(els.size());
            for (const QByteArray &e : els)
                inner.raw(e);
            return BinaryWriter().integer(inner.size()).raw(inner.data()).data();
        };
        const QString api = QStringLiteral("Sooloos.Broker.Api.");

        // Hide an album: AlbumEdit{AlbumId, IsUserHidden: EditOptionalVal<bool>{EditValue = true}}; unhide: {ClearEdits}.
        const QList<Call> hide = hideAlbums(rem, {77}, true);
        const QList<Call> unhide = hideAlbums(rem, {77}, false);
        QCOMPARE(hide.size(), 1);
        auto albumHide = [&](const BinaryWriter &unitFields) {
            const QByteArray unit = wrap(typeId(api + "EditOptionalVal<bool>"), unitFields);
            BinaryWriter ae;
            ae.flexInt(1).flexLong(77).flexInt(23).raw(unit).flexInt(0);
            BinaryWriter le;   // LibraryEdit: 2 Albums
            le.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae)})).flexInt(0);
            return wrap(typeId(api + "LibraryEdit"), le);
        };
        QCOMPARE(hide.first().args.toHex(), albumHide(BinaryWriter().flexInt(5).optionalBoolean(true).flexInt(0)).toHex());
        QCOMPARE(unhide.first().args.toHex(), albumHide(BinaryWriter().flexInt(2).boolean(true).flexInt(0)).toHex());
        // Albums go ten to a call, tracks a hundred.
        QCOMPARE(hideAlbums(rem, QList<quint64>(25, 1), true).size(), 3);
        QCOMPARE(hideTracks(rem, QList<quint64>(250, 1), true).size(), 3);

        // Hide a track: LibraryEdit member 3 Tracks, TrackEdit{2 TrackId (1 is TracksFromAlbumId), 13 IsUserHidden}.
        {
            const QList<Call> th = hideTracks(rem, {55}, true);
            const QByteArray unit = wrap(typeId(api + "EditOptionalVal<bool>"), BinaryWriter().flexInt(5).optionalBoolean(true).flexInt(0));
            BinaryWriter te;
            te.flexInt(2).flexLong(55).flexInt(13).raw(unit).flexInt(0);
            BinaryWriter le;
            le.flexInt(3).raw(list({wrap(typeId(api + "TrackEdit"), te)})).flexInt(0);
            QCOMPARE(th.first().args.toHex(), wrap(typeId(api + "LibraryEdit"), le).toHex());
        }
        // Pick (editor save of "Edit"): ClearBaseValue true, ClearEdits true, EditValue true; AlbumEdit member 15.
        {
            const Call pick = albumPick(rem, 77, true);
            const QByteArray unit = wrap(typeId(api + "EditOptionalVal<bool>"),
                                         BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).optionalBoolean(true).flexInt(0));
            BinaryWriter ae;
            ae.flexInt(1).flexLong(77).flexInt(15).raw(unit).flexInt(0);
            BinaryWriter le;
            le.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae)})).flexInt(0);
            QCOMPARE(pick.args.toHex(), wrap(typeId(api + "LibraryEdit"), le).toHex());
            // Back to metadata: ClearBaseValue false, ClearEdits true.
            const Call back = albumPick(rem, 77, std::nullopt);
            const QByteArray u2 = wrap(typeId(api + "EditOptionalVal<bool>"), BinaryWriter().flexInt(1).optionalBoolean(false).flexInt(2).boolean(true).flexInt(0));
            BinaryWriter ae2;
            ae2.flexInt(1).flexLong(77).flexInt(15).raw(u2).flexInt(0);
            BinaryWriter le2;
            le2.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae2)})).flexInt(0);
            QCOMPARE(back.args.toHex(), wrap(typeId(api + "LibraryEdit"), le2).toHex());
        }
        // Make primary: P (album id 10, oid 901) is cleared, 11 and 12 point at P; AlbumEdit member 26 DuplicateOf.
        {
            const Call mp = versionsMakePrimary(rem, {10, 901}, {{10, 901}, {11, 902}, {12, 903}});
            const QString dup = api + "EditOptionalRef<" + api + "AlbumLite>";
            const QByteArray clear = wrap(typeId(dup), BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(0));
            const QByteArray point = wrap(typeId(dup), BinaryWriter().flexInt(5).flexLong(901).flexInt(0));
            auto ae = [&](quint64 id, const QByteArray &u) {
                BinaryWriter b;
                b.flexInt(1).flexLong(id).flexInt(26).raw(u).flexInt(0);
                return wrap(typeId(api + "AlbumEdit"), b);
            };
            BinaryWriter le;
            le.flexInt(2).raw(list({ae(10, clear), ae(11, point), ae(12, point)})).flexInt(0);
            QCOMPARE(mp.args.toHex(), wrap(typeId(api + "LibraryEdit"), le).toHex());
            // Remove from group: the same "clear" unit, alone.
            BinaryWriter le2;
            le2.flexInt(2).raw(list({ae(11, clear)})).flexInt(0);
            QCOMPARE(versionsRemove(rem, 11).args.toHex(), wrap(typeId(api + "LibraryEdit"), le2).toHex());
        }
        // Editor save of album title / version / date / genres (EditRefUnit.Save, EditListUnit.Save):
        {
            const QByteArray title = editRequiredRefUnit(rem, customEdit(QStringLiteral("New")));
            QCOMPARE(title.toHex(), wrap(typeId(api + "EditRequiredRef<string>"), BinaryWriter().flexInt(4).string(QStringLiteral("New")).flexInt(0)).toHex());
            QCOMPARE(editRequiredRefUnit(rem, revertEdit()).toHex(), wrap(typeId(api + "EditRequiredRef<string>"), BinaryWriter().flexInt(1).boolean(true).flexInt(0)).toHex());
            const QByteArray version = editOptionalRefUnit(rem, QStringLiteral("string"), customEdit(QStringLiteral("Remaster")));
            QCOMPARE(version.toHex(), wrap(typeId(api + "EditOptionalRef<string>"),
                     BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).string(QStringLiteral("Remaster")).flexInt(0)).toHex());
            const QByteArray date = editOptionalRefUnit(rem, QStringLiteral("Sooloos.NullDate"), customEdit(nullDateValue(1999, 12, 31)));
            QCOMPARE(date.toHex(), wrap(typeId(api + "EditOptionalRef<Sooloos.NullDate>"),
                     BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).raw(nullDateValue(1999, 12, 31)).flexInt(0)).toHex());
            const QByteArray genres = editStringListUnit(rem, {QStringLiteral("Jazz")}, {QStringLiteral("Pop")});
            auto strs = [](const QStringList &xs) {
                BinaryWriter inner;
                inner.flexInt(xs.size());
                for (const QString &x : xs)
                    inner.string(x);
                return BinaryWriter().integer(inner.size()).raw(inner.data()).data();
            };
            QCOMPARE(genres.toHex(), wrap(typeId(api + "EditList<string>"),
                     BinaryWriter().flexInt(2).boolean(true).flexInt(5).raw(strs({QStringLiteral("Jazz")})).flexInt(6).raw(strs({QStringLiteral("Pop")})).flexInt(0)).toHex());
        }
        // The two closed edit types whose EditValue differs from the open generic's default.
        QCOMPARE(structSchema(api + "EditOptionalVal<bool>")->at(4).propType, 12);
        QCOMPARE(structSchema(api + "EditOptionalRef<Sooloos.NullDate>")->at(4).propType, 24);
        QCOMPARE(structSchema(api + "EditOptionalVal<long>")->at(4).propType, 11);   // the generic T? fallback
    }

    void gapStructsAndShelves()
    {
        using namespace calls;
        Connection conn;
        Remoting rem(&conn);
        auto typeId = [&](const QString &name) {
            QList<TypeMemberDecl> d;
            for (const auto &m : *structSchema(name))
                d.append({m.fullName, m.propType});
            return rem.defineType(name, d);
        };
        auto wrap = [](int tid, const BinaryWriter &f) { return BinaryWriter().flexLong(1).flexInt(tid).flexInt(f.data().size()).raw(f.data()).data(); };
        const QString api = QStringLiteral("Sooloos.Broker.Api.");
        const QByteArray prof = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");

        QCOMPARE(deviceDbGetProducts(rem, QStringLiteral("x")).args.toHex(), wrap(typeId(api + "ProductCriteria"), BinaryWriter().flexInt(3).string(QStringLiteral("x")).flexInt(0)).toHex());
        const Call bl = radioBrowseLanguages(rem, prof, 1, 100);
        BinaryWriter lcrit;
        lcrit.flexInt(1).flexInt(1).flexInt(7).boolean(true).integer(100).flexInt(0);
        QCOMPARE(bl.args.toHex(), (Args().sooid(prof).data() + wrap(typeId(api + "RadioBrowseCriteria"), lcrit)).toHex());
        // All 45 members of LibrarySettingsEdit (TypeDirectory.cs of build 1732), DisplayDiscMetadata and the Disc* ones included.
        QCOMPARE(structSchema(api + "LibrarySettingsEdit")->size(), 45);
        const Call bs = beginSetup(rem, QStringLiteral("RaatAudioDevice"), true);
        QCOMPARE(bs.args.toHex(), wrap(typeId(api + "BeginSetupParameters"), BinaryWriter().flexInt(1).boolean(true).flexInt(0)).toHex());
        const Call pm = libraryPerformMaintenance(rem, true, false, true);
        QCOMPARE(pm.args.toHex(), wrap(typeId(api + "LibraryMaintenance"), BinaryWriter().flexInt(1).boolean(true).flexInt(2).boolean(false).flexInt(3).boolean(true).flexInt(0)).toHex());
        // LibrarySettingsEdit: only what changed, schema order (UseLocalGenres 2, TrackPreferLocalLyrics 20, ArtistTagDelimiters 44 in build 1732).
        const Call es = libraryEditSettings(rem, {{"ArtistTagDelimiters", ";"}, {"TrackPreferLocalLyrics", true}, {"UseLocalGenres", false}});
        QCOMPARE(es.args.toHex(), wrap(typeId(api + "LibrarySettingsEdit"),
                 BinaryWriter().flexInt(2).optionalBoolean(false).flexInt(20).optionalBoolean(true).flexInt(44).string(QStringLiteral(";")).flexInt(0)).toHex());
        // Autocomplete: Sooid, Terms, MaxCount, IncludeHidden, CancelKey, RequestTimeoutInMs 8000.
        const Call ac = unifiedAutocomplete(rem, prof, QStringLiteral("yuru"), 12, false, QStringLiteral("guid"), 8000);
        QCOMPARE(ac.args.toHex(), wrap(typeId(api + "AutocompleteParameters"),
                 BinaryWriter().flexInt(1).sooid(prof).flexInt(2).string(QStringLiteral("yuru")).flexInt(3).integer(12).flexInt(4).boolean(false).flexInt(5).string(QStringLiteral("guid")).flexInt(6).integer(8000).flexInt(0)).toHex());
        // Live Radio: Local stations = Ordering Location (1), MaxDistance 100, languages; count int?.
        const Call lr = radioBrowseChannels(rem, prof, 1, 100, {QStringLiteral("en")}, 50);
        BinaryWriter langs;
        langs.flexInt(1).string(QStringLiteral("en"));
        BinaryWriter crit;
        crit.flexInt(1).flexInt(1).flexInt(6).integer(langs.size()).raw(langs.data()).flexInt(7).boolean(true).integer(100).flexInt(0);
        QCOMPARE(lr.args.toHex(), (Args().sooid(prof).data() + wrap(typeId(api + "RadioBrowseCriteria"), crit) + QByteArray::fromHex("01" "32")).toHex());
        // Recently played: Ordering{LastPlayed 3, Descending 2} + RequireIsPlayed.
        const Call rp = radioRecentlyPlayed(rem, prof);
        const QByteArray oq = wrap(typeId(api + "ChannelQueryOrdering"), BinaryWriter().flexInt(1).flexInt(3).flexInt(2).flexInt(2).flexInt(0));
        QCOMPARE(rp.args.toHex(), (Args().sooid(prof).data() + wrap(typeId(api + "ChannelQueryCriteria"), BinaryWriter().flexInt(1).raw(oq).flexInt(3).boolean(true).flexInt(0))).toHex());
        // Edit station: the received ChannelData with only the Name replaced (id and urls ride along).
        QVariantMap got{{"ChannelId", prof}, {"Name", "Old"}, {"Description", "d"}, {"MediaUrls", QByteArray::fromHex("01" "0178")}};   // the body the graph decoded
        const Call es2 = radioEditStation(rem, got, {{"Name", "New"}});
        QCOMPARE(es2.args.toHex(), wrap(typeId(api + "ChannelData"),
                 BinaryWriter().flexInt(1).sooid(prof).flexInt(2).string(QStringLiteral("New")).flexInt(4).string(QStringLiteral("d")).flexInt(11).raw(QByteArray::fromHex("03" "01" "0178")).flexInt(0)).toHex());   // length prefix restored

        // Shelves: Qobuz album/playlist shelves take IList<string>, KKBOX / nugs ones don't (TD:1056-1074, 1023-1033, 975-993).
        QCOMPARE(allShelfSpecs().size(), 19 + 10 + 10);
        // Every shelf's signature, copied from TypeDirectory.cs (Qobuz 1056-1074, KKBox 1023-1033, nugs 975-993).
        static const QStringList verbatim{
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetNewAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetStillTrendingAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetPressAwardsAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetTopAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetQobuzissimesAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetIdealDiscographyAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetAllEditorPickPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetNewPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetFocusPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetListeningWithPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetLabelStoriesPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetMoodPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetArtistPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetEventPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetHiFiAudioPartnerPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetMyPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetFavoriteAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Qobuz::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetFavoriteAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetCollectedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetNewHitsPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetFeaturedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetSessionPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetRecommendedSeeds(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetGenres(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetMoods(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.KKBox::GetRadioCategories(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetFeaturedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetRecentlyPlayedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetRecentReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetPopularReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetRecommendedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetFavoriteReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetRecommendedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetFeaturedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)"),
            QStringLiteral("Sooloos.Broker.Api.Nugs::GetAllArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)")
        };
        QStringList built;
        for (const ShelfSpec &sp : allShelfSpecs())
            built << shelfCall(sp, 0, 50, {}).signature();
        built.sort();
        QStringList want = verbatim;
        want.sort();
        QCOMPARE(built, want);
        const ShelfSpec qn = *shelfSpec(QStringLiteral("qobuz"), QStringLiteral("GetNewAlbums"));
        QCOMPARE(shelfCall(qn, 0, 50, {}).signature(), QStringLiteral("Sooloos.Broker.Api.Qobuz::GetNewAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"));
        QCOMPARE(shelfCall(qn, 0, 50, {}).args.toHex(), QByteArray("00" "32" "01" "00"));   // an empty list, never null
        QCOMPARE(shelfCall(qn, 50, 50, {QStringLiteral("g1"), QStringLiteral("g2")}).args.toHex(), QByteArray("32" "32" "07" "02" "026731" "026732"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("Qobuz"), QStringLiteral("GetNewPlaylists")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.Qobuz::GetNewPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("qobuz"), QStringLiteral("GetMyPlaylists")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.Qobuz::GetMyPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("kkbox"), QStringLiteral("GetGenres")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.KKBox::GetGenres(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("kkbox"), QStringLiteral("GetFavoriteTracks")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.KKBox::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("nugs"), QStringLiteral("GetFeaturedArtists")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.Nugs::GetFeaturedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)"));
        QCOMPARE(shelfCall(*shelfSpec(QStringLiteral("nugs"), QStringLiteral("GetRecentReleases")), 0, 50, {}).signature(),
                 QStringLiteral("Sooloos.Broker.Api.Nugs::GetRecentReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)"));
        QVERIFY(!shelfSpec(QStringLiteral("tidal"), QStringLiteral("GetNewAlbums")));   // TIDAL keeps its own path
        // Every Qobuz album / playlist shelf has the filter, "My Qobuz" has not.
        for (const ShelfSpec &s : allShelfSpecs())
            if (s.service == QLatin1String("Qobuz"))
                QCOMPARE(s.genreFilter, !s.method.startsWith(QLatin1String("GetMy")) && !s.method.startsWith(QLatin1String("GetFavorite")));
            else
                QVERIFY(!s.genreFilter);
    }

    // buildStruct drops a member the catalog schema lacks (with a warning): every member the gap code
    // sends must be there.
    void gapSchemasHaveEveryMemberWeSend()
    {
        const QString api = QStringLiteral("Sooloos.Broker.Api.");
        const QList<std::pair<QString, QStringList>> need{
            {"AlbumEdit", {"AlbumId", "Title", "OriginalReleaseDate", "ReleaseDate", "Genres", "IsPick", "IsUserHidden", "Version", "DuplicateOf"}},
            {"TrackEdit", {"TrackId", "Title", "PerformanceStartDate", "PerformanceEndDate", "IsUserHidden"}},
            {"LibraryEdit", {"Albums", "Tracks"}},
            {"EditList<string>", {"ClearEdits", "AddValues", "RemoveValues"}},
            {"EditRequiredRef<string>", {"ClearEdits", "PreferLocalValue", "EditValue"}},
            {"EditOptionalRef<string>", {"ClearBaseValue", "ClearEdits", "PreferLocalValue", "EditValue"}},
            {"EditOptionalRef<Sooloos.Broker.Api.AlbumLite>", {"ClearBaseValue", "ClearEdits", "EditValue"}},
            {"AutocompleteParameters", {"ProfileId", "Terms", "MaxCount", "IncludeHidden", "CancelKey", "RequestTimeoutInMs"}},
            {"RadioBrowseCriteria", {"Ordering", "RequireLanguages", "MaxDistance"}},
            {"ChannelQueryCriteria", {"Ordering", "RequireIsPlayed"}},
            {"ChannelQueryOrdering", {"Ordering", "Direction"}},
            {"ChannelData", {"ChannelId", "Name", "Description", "Website", "MediaUrls"}},
            {"BeginSetupParameters", {"AvoidDisruption"}},
            {"LibraryMaintenance", {"CleanUpDeletedTracks", "CleanUpUnconfiguredStorageTracks", "CleanUpDisabledStorageTracks"}},
            {"ProductCriteria", {"TextFilter"}},
            // round 3: browser views, Play<Kind>Query, radio on a view, Discover
            {"TrackQueryCriteria", {"UiLanguage", "Ordering", "TextFilter", "TrackTitleTextFilter", "AlbumTitleTextFilter", "AlbumPerformedByTextFilter",
                                    "TrackMainPerformerTextFilter", "TrackComposerTextFilter", "PathTextFilter", "RequireIsFavorite", "RequireGenres",
                                    "RequirePerformers", "RequireComposers", "RequireProduction", "RequireLabels", "RequireLocations", "RequireRatings",
                                    "RequireFileFormats", "RequireSampleRates", "RequireBitsPerSample", "RequireChannelLayout", "MinDate", "MaxDate",
                                    "InvertDateRange", "MinImportDate", "MaxImportDate", "InvertImportDateRange", "RequirePlayedInLastNDays",
                                    "RequireImportedInLastNDays", "RequireInTheMostPlayedN", "RequireIsPick", "RequireIsMQA", "RequireIsLive", "RequireHasLyrics",
                                    "RequireIsCorrupt", "RequireIsIdentified", "RequireIsBanned", "RequireIsExportSupported", "RequireHidden", "IncludeHidden",
                                    "GenresMode", "PerformersMode", "ComposersMode", "ProductionMode", "LabelsMode"}},
            {"PerformerQueryCriteria", {"UiLanguage", "Ordering", "TextFilter", "RequireIsFavorite", "RequireGenres", "RequireTypes", "RequireCountries",
                                        "RequirePeriods", "RequireBirthPlaces", "RequireDeathPlaces", "RequireLocations", "RequirePerformerTags",
                                        "RequireComposerTags", "MinAlbumCount", "MaxAlbumCount", "RequireIsExportSupported", "RequireIsComposerExportSupported",
                                        "RequireIsBanned", "RequireHasGenres", "GenresMode", "CountriesMode", "PeriodsMode", "BirthPlacesMode", "DeathPlacesMode",
                                        "RequireIsMainPerformer", "RequireIsComposer", "RequireIsClassicalComposer"}},
            {"WorkQueryCriteria", {"UiLanguage", "Ordering", "TextFilter", "WorkTitleTextFilter", "WorkComposerTextFilter", "WorkPeriodTextFilter",
                                   "WorkFormTextFilter", "WorkInstrumentationTextFilter", "RequireIsFavorite", "RequireComposers", "RequirePeriods",
                                   "RequireForms", "RequireInstrumentations", "RequireTags", "RequireLocations", "MinCompositionDate", "MaxCompositionDate",
                                   "InvertCompositionDateRange", "MinPerformanceCount", "MaxPerformanceCount", "ComposersMode", "PeriodsMode", "FormsMode",
                                   "InstrumentationsMode"}},
            {"HistoryQueryCriteria", {"TextFilter"}},
            {"PlayParameters", {"Priority", "Shuffle"}},
            {"SwimParameters", {"BrokerId", "Priority", "TrackCriteria", "AlbumCriteria", "PerformerCriteria", "ComposerCriteria", "WorkCriteria",
                                "LimitToSeed", "LimitToLibrary", "PreplayTrackFromSeed", "IncludeHidden"}},
            {"GetDiscoverDataParameters", {"ProfileId", "BirthYear", "MaxCount"}},
        };
        for (const auto &[type, members] : need) {
            const auto *s = structSchema(api + type);
            QVERIFY2(s, qPrintable(type));
            for (const QString &m : members) {
                bool found = false;
                for (const StructMember &x : *s)
                    found = found || x.shortName == m;
                QVERIFY2(found, qPrintable(type + "::" + m));
            }
        }
    }

    // ---- round 3 (docs/ipc-protocol.md "Browser views" ... "Round 3 additions"): every signature is the client's TypeDirectory.cs
    // string, verbatim; argument blocks are checked byte for byte. Nothing here is ever sent.
    void moreSignaturesMatchTypeDirectory()
    {
        using namespace calls;
        Connection conn;
        Remoting rem(&conn);
        const QByteArray prof = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        const QString api = QStringLiteral("Sooloos.Broker.Api.");
        const QString res = QStringLiteral("Base.ResultCallback");
        const QString en = QStringLiteral("System.Collections.Generic.IEnumerable<");
        auto queryInfo = [&](const char *kind) {
            return api + "Library::Get" + kind + "QueryInfo(System.Sooid, " + api + kind + "QueryCriteria, " + res + "<" + api + kind + "QueryInfo>)";
        };
        auto playQ = [&](const char *kind, const char *crit) {
            return api + "Transport::Play" + kind + "Query(" + api + "Zone, System.Sooid, " + api + "PlayParameters, " + api + crit + ", " + res + "<" + api + "PlayFeedback>)";
        };
        const QList<std::pair<Call, QString>> table{
            {getQueryInfo(QStringLiteral("Track"), prof, {}), queryInfo("Track")},
            {getQueryInfo(QStringLiteral("Performer"), prof, {}), queryInfo("Performer")},
            {getQueryInfo(QStringLiteral("Work"), prof, {}), queryInfo("Work")},
            {getQueryInfo(QStringLiteral("History"), prof, {}), queryInfo("History")},
            {getQueryInfo(QStringLiteral("Album"), prof, {}), queryInfo("Album")},
            {disposeQueryInfo(QStringLiteral("Track")), api + "TrackQueryInfo::Dispose()"},
            {disposeQueryInfo(QStringLiteral("Performer")), api + "PerformerQueryInfo::Dispose()"},
            {disposeQueryInfo(QStringLiteral("Work")), api + "WorkQueryInfo::Dispose()"},
            {playQuery(rem, QStringLiteral("Track"), 1, prof, QStringLiteral("now"), {}), playQ("Track", "TrackQueryCriteria")},
            {playQuery(rem, QStringLiteral("Performer"), 1, prof, QStringLiteral("now"), {}), playQ("Performer", "PerformerQueryCriteria")},
            {playQuery(rem, QStringLiteral("Composer"), 1, prof, QStringLiteral("now"), {}), playQ("Composer", "PerformerQueryCriteria")},
            {playQuery(rem, QStringLiteral("Work"), 1, prof, QStringLiteral("now"), {}), playQ("Work", "WorkQueryCriteria")},
            {playViewRadio(rem, QStringLiteral("Track"), 1, prof, QByteArray(), {}, false),
             api + "Transport::PlaySwim(" + api + "Zone, System.Sooid, " + api + "SwimParameters, " + res + "<" + api + "PlayFeedback>)"},
            {zoneDisplaySetName(QStringLiteral("x")), api + "ZoneDisplay::SetName(string, " + res + ")"},
            {zoneDisplayAddAutomaticZone(1), api + "ZoneDisplay::AddAutomaticZone(" + api + "Zone, " + res + ")"},
            {zoneDisplayRemoveAutomaticZone(1), api + "ZoneDisplay::RemoveAutomaticZone(" + api + "Zone, " + res + ")"},
            {zoneDisplaySetIsEnabled(true), api + "ZoneDisplay::SetIsEnabled(bool, " + res + ")"},
            {zoneDisplaySetEnableLyrics(true), api + "ZoneDisplay::SetEnableLyrics(bool, " + res + ")"},
            {getTrackExportInfoForTracks({1}), api + "Library::GetTrackExportInfoForTracks(" + en + api + "TrackBase>, " + res + "<System.Collections.Generic.IList<" + api + "TrackExportInfo>>)"},
            {getDiscoverData(rem, prof, 1970, 12), api + "Library::GetDiscoverData(" + api + "GetDiscoverDataParameters, " + res + "<" + api + "DiscoverResult>)"},
            {discoverResultDispose(), api + "DiscoverResult::Dispose()"},
            {getProfileStats(1, QStringLiteral("week")), api + "Library::GetProfileStats(" + api + "Profile, string, " + res + "<" + api + "ProfileStats>)"},
            {profileStatsDiscard(), api + "ProfileStats::Discard()"},
            {getShareLink(prof, QStringLiteral("AlbumBase"), 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "AlbumBase, " + res + "<string>)"},
            {getShareLink(prof, QStringLiteral("TrackBase"), 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "TrackBase, " + res + "<string>)"},
            {getShareLink(prof, QStringLiteral("PerformerBase"), 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "PerformerBase, " + res + "<string>)"},
            {showDiscoveryStripForAll(prof), api + "Library::ShowDiscoveryStripForAllPerformers(System.Sooid, " + res + ")"},
            {getHiddenDiscoveryStripCount(prof), api + "Library::GetHiddenDiscoveryStripCount(System.Sooid, " + res + "<int>)"},
            {mixGetItems(), api + "Mix::GetItems(" + res + "<" + api + "DataList<" + api + "MixItem>>)"},
        };
        for (const auto &[c, expect] : table)
            QCOMPARE(c.signature(), expect);
        // Dispose / Discard have no callback: they go out without a reply id.
        for (const Call &c : {disposeQueryInfo(QStringLiteral("Track")), discoverResultDispose(), profileStatsDiscard()})
            QVERIFY2(!c.reply, qPrintable(c.signature()));
        QVERIFY(getQueryInfo(QStringLiteral("Track"), prof, {}).reply && playQuery(rem, QStringLiteral("Work"), 1, prof, QStringLiteral("now"), {}).reply);
    }

    void moreArgumentBytes()
    {
        using namespace calls;
        Connection conn;
        Remoting rem(&conn);
        const QByteArray prof = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        // 901 = 0x8705, 902 = 0x8706.
        QCOMPARE(zoneDisplaySetName(QStringLiteral("Kitchen")).args.toHex(), QByteArray("07" "4b69746368656e"));
        QCOMPARE(zoneDisplayAddAutomaticZone(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(zoneDisplayRemoveAutomaticZone(901).args.toHex(), QByteArray("8705"));
        QCOMPARE(zoneDisplaySetIsEnabled(true).args.toHex(), QByteArray("01"));
        QCOMPARE(zoneDisplaySetEnableLyrics(false).args.toHex(), QByteArray("00"));
        QCOMPARE(getTrackExportInfoForTracks({901, 902}).args.toHex(), QByteArray("05" "02" "8705" "8706"));
        QCOMPARE(getProfileStats(901, QStringLiteral("week")).args.toHex(), QByteArray("8705" "04" "7765656b"));
        QCOMPARE(getShareLink(prof, QStringLiteral("AlbumBase"), 901).args, Args().sooid(prof).data() + QByteArray::fromHex("8705"));
        QCOMPARE(showDiscoveryStripForAll(prof).args, Args().sooid(prof).data());
        QCOMPARE(getHiddenDiscoveryStripCount(prof).args, Args().sooid(prof).data());
        QVERIFY(mixGetItems().args.isEmpty() && discoverResultDispose().args.isEmpty() && profileStatsDiscard().args.isEmpty());

        // Library::Get<Kind>QueryInfo(Sooid, <Kind>QueryCriteria, cb): the Sooid, then the criteria struct as it is.
        const QByteArray crit = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.TrackQueryCriteria"),
                                            {{QStringLiteral("UiLanguage"), QStringLiteral("en")}, {QStringLiteral("TextFilter"), QStringLiteral("yuru")}});
        QCOMPARE(getQueryInfo(QStringLiteral("Track"), prof, crit).args, Args().sooid(prof).data() + crit);

        // Transport::Play<Kind>Query(Zone, Sooid, PlayParameters, <Kind>QueryCriteria, cb).
        auto playParams = [&](const QString &how) { return playQuery(rem, QStringLiteral("Track"), 901, prof, how, crit).args; };
        const QByteArray head = Args().ref(901).sooid(prof).data();
        for (const QString &how : {QStringLiteral("now"), QStringLiteral("shuffle"), QStringLiteral("next"), QStringLiteral("queue")}) {
            const QByteArray a = playParams(how);
            QVERIFY(a.startsWith(head));
            QVERIFY(a.endsWith(crit));
            // PlayParameters, as a struct: flexLong(1) + typeId + bodyLen + [member#, value]* + 0.
            BinaryReader r(a.mid(head.size()));
            QCOMPARE(r.flexLong(), quint64(1));
            r.flexInt();
            const quint32 len = r.flexInt();
            const qsizetype before = r.remaining();
            QList<std::pair<quint32, quint32>> members;   // (member + 1, value) for the enum / bool ones
            for (quint32 idx = r.flexInt(); idx != 0 && r.ok(); idx = r.flexInt())
                members.append({idx, r.flexInt()});
            QCOMPARE(qsizetype(len), before - r.remaining());
            // PlayParameters members: Priority 1 (PlayPriority: Now 0, Next 3, Queue 4), Shuffle 2.
            if (how == QLatin1String("now"))
                QVERIFY(members.isEmpty());
            else if (how == QLatin1String("shuffle"))
                QCOMPARE(members, (QList<std::pair<quint32, quint32>>{{2u, 1u}}));
            else
                QCOMPARE(members, (QList<std::pair<quint32, quint32>>{{1u, how == QLatin1String("next") ? 3u : 4u}}));
        }
        // The composer kind goes to PlayComposerQuery with the performer criteria type.
        QCOMPARE(playQuery(rem, QStringLiteral("Composer"), 901, prof, QStringLiteral("now"), crit).method, QStringLiteral("PlayComposerQuery"));
        // Start radio on a view: SwimParameters carries the criteria as its <Kind>Criteria member and limits nothing to the seed.
        const Call radio = playViewRadio(rem, QStringLiteral("Track"), 901, prof, QByteArray(16, 'b'), crit, true);
        QVERIFY(radio.args.startsWith(head));
        QVERIFY(radio.args.contains(crit));
        QVERIFY(radio.args.contains(QByteArray(16, 'b')));

        // GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount}.
        const QByteArray dd = getDiscoverData(rem, prof, 1970, 12).args;
        BinaryReader r(dd);
        QCOMPARE(r.flexLong(), quint64(1));
        r.flexInt();
        const quint32 bodyLen = r.flexInt();
        QCOMPARE(qsizetype(bodyLen), r.remaining());
        QCOMPARE(r.flexInt(), 1u);
        QCOMPARE(r.sooid(), prof);
        QCOMPARE(r.flexInt(), 2u);
        QCOMPARE(r.integer(), 1970);
        QCOMPARE(r.flexInt(), 3u);
        QCOMPARE(r.integer(), 12);
        QCOMPARE(r.flexInt(), 0u);
        QVERIFY(r.ok() && r.atEnd());
    }

    // ExportTrack's file names (Roon.Client.Models.ExportUtils.CleanPathComponent / ExportTrack._ComputeOutputPath).
    void exportNaming()
    {
        using namespace calls;
        QCOMPARE(exportCleanPath(QStringLiteral("AC/DC: Live?")), QStringLiteral("AC_DC_ Live_"));
        QCOMPARE(exportCleanPath(QStringLiteral("  ..Who's (Next) [1971] & {Co}, a_b-c..  ")), QStringLiteral("Who's (Next) [1971] & {Co}, a_b-c"));
        QCOMPARE(exportCleanPath(QStringLiteral("ゆるゆり 大室櫻子")), QStringLiteral("ゆるゆり 大室櫻子"));
        QCOMPARE(exportCleanPath(QString(100, QLatin1Char('x'))).size(), 70);
        QCOMPARE(exportCleanPath(QStringLiteral("a\u0301b")).size(), 3);   // letter + combining mark: the mark is not a letter -> "_"
        QCOMPARE(exportOutputPath(QStringLiteral("Kessoku Band"), QStringLiteral("Kessoku Band"), QStringLiteral("Deluxe"),
                                  QStringLiteral("Guitar, Loneliness and Blue Planet"), 3, 1, false, QStringLiteral("/music/x/y.flac")),
                 QStringLiteral("Kessoku Band/Kessoku Band (Deluxe)/1-03 Guitar, Loneliness and Blue Planet.flac"));
        QCOMPARE(exportOutputPath(QStringLiteral("A"), QStringLiteral("B"), QString(), QStringLiteral("T"), 7, 0, true, QStringLiteral("http://core/x/a.b/file")),
                 QStringLiteral("A/B/07 T.mqa"));   // no extension on the last path segment; MQA adds ".mqa"
        QCOMPARE(exportOutputPath(QString(), QString(), QString(), QString(), 0, 0, false, QStringLiteral("C:\\m\\z.M4A")),
                 QStringLiteral("Unknown Artist/Unknown Album/00 Unknown Title.M4A"));
    }

    void gapProfileRatingBlob()
    {
        // ProfileData<int?>: integer(n), then per profile sooid + optional integer (bool + value).
        const QByteArray a = QByteArray::fromHex("3f0102030405060708090a0b0c0d0e0f10");
        const QByteArray b = QByteArray::fromHex("3f1102030405060708090a0b0c0d0e0f10");
        BinaryWriter w;
        w.integer(2).sooid(a).boolean(true).integer(7).sooid(b).boolean(false);
        QCOMPARE(profileRatingFor(w.data(), a), 7);
        QCOMPARE(profileRatingFor(w.data(), b), -1);
        QCOMPARE(profileRatingFor(w.data(), QByteArray::fromHex("3fff")), -1);
        QCOMPARE(profileRatingFor(QByteArray(), a), -1);
    }
};

QTEST_GUILESS_MAIN(TestIntern)
#include "tst_intern.moc"
