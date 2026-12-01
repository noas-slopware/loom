// My Albums Focus and Create Smart Playlist, byte by byte. Nothing here talks to a Core:
// the read-only encodings were checked live with `loom-callprobe Focus` (FilteredTotalCount
// per value against Roon's own panel); Create Smart Playlist is a write, so it is only ever
// checked here, against the catalog signature and the PlaylistParameters schema.
#include "intern/AlbumFocus.h"
#include "intern/Args.h"
#include "intern/BrowserFocus.h"
#include "intern/Connection.h"
#include "intern/Remoting.h"
#include "intern/Wire.h"

#include <QTest>

using namespace loom::intern;

namespace {
QVariant f(const char *col, const QString &id, bool ex = false)
{
    return QVariantMap{{QStringLiteral("column"), QLatin1String(col)}, {QStringLiteral("id"), id}, {QStringLiteral("exclude"), ex}};
}
QVariant member(const QList<std::pair<QString, QVariant>> &c, const QString &name)
{
    for (const auto &[k, v] : c)
        if (k == name)
            return v;
    return {};
}
QByteArray hex(const QVariant &v) { return v.toByteArray().toHex(); }
} // namespace

class TestFocus : public QObject {
    Q_OBJECT
private slots:
    void listsAndFlags()
    {
        const auto c = focusCriteria({f("genres", QStringLiteral("Pop/Rock")), f("genres", QStringLiteral("Electronic")),
                                      f("types", QStringLiteral("1")), f("mostplayed", QStringLiteral("25")),
                                      f("other", QStringLiteral("live"), true), f("performers", QStringLiteral("901"))},
                                     {{QStringLiteral("genres"), QStringLiteral("any")}});
        // IList<string>: integer(bodyLen) + flexInt(n) + strings (integer(len) + utf8).
        QCOMPARE(hex(member(c, QStringLiteral("RequireGenres"))), QByteArray("1502" "08506f702f526f636b" "0a456c656374726f6e6963"));
        // IList<AlbumType>: flexInt per value (Single = 1).
        QCOMPARE(hex(member(c, QStringLiteral("RequireTypes"))), QByteArray("020101"));
        // IList<PerformerLite>: flexLong oids.
        QCOMPARE(hex(member(c, QStringLiteral("RequirePerformers"))), QByteArray("03018705"));
        // int? -> serializeValue(10) puts the presence byte in front.
        QCOMPARE(member(c, QStringLiteral("RequireInTheMostPlayedN")).toInt(), 25);
        QCOMPARE(serializeValue(10, 25).toHex(), QByteArray("0119"));
        QCOMPARE(member(c, QStringLiteral("ExcludeIsLive")).toBool(), true);
        QVERIFY(!member(c, QStringLiteral("RequireIsLive")).isValid());
        // Modes: genres "any" -> Or (1); labels start on Or like Roon; the rest And.
        QCOMPARE(member(c, QStringLiteral("GenresMode")).toInt(), 1);
        QCOMPARE(member(c, QStringLiteral("LabelsMode")).toInt(), 1);
        QCOMPARE(member(c, QStringLiteral("PerformersMode")).toInt(), 0);
    }

    void ratingsDecadeAndDays()
    {
        const auto c = focusCriteria({f("rating", QStringLiteral("8")), f("decade", QStringLiteral("2010"), true),
                                      f("played", QStringLiteral("31")), f("added", QStringLiteral("7"))}, {});
        // "4+ stars": 8, 9, 10 (half stars, RatingFocusUnit.Populate).
        QCOMPARE(hex(member(c, QStringLiteral("RequireRatings"))), QByteArray("040308090a"));
        // NullDate: integer(len) + flexInt(y << 16 | m << 8 | d); 2010-00-00 .. 2019-12-31, inverted.
        BinaryWriter lo, hi;
        lo.flexInt(qint64(2010) << 16);
        hi.flexInt((qint64(2019) << 16) | (12 << 8) | 31);
        QCOMPARE(member(c, QStringLiteral("MinDate")).toByteArray(), BinaryWriter().integer(lo.size()).raw(lo.data()).data());
        QCOMPARE(member(c, QStringLiteral("MaxDate")).toByteArray(), BinaryWriter().integer(hi.size()).raw(hi.data()).data());
        QCOMPARE(member(c, QStringLiteral("InvertDateRange")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("RequirePlayedInLastNDays")).toInt(), 31);
        QCOMPARE(member(c, QStringLiteral("RequireImportedInLastNDays")).toInt(), 7);
    }

    void rangesAndImportDate()
    {
        QVariantMap tc{{QStringLiteral("column"), QStringLiteral("trackcount")}, {QStringLiteral("id"), QStringLiteral("5-20")},
                       {QStringLiteral("min"), 5}, {QStringLiteral("max"), 20}};
        QVariantMap dc{{QStringLiteral("column"), QStringLiteral("disccount")}, {QStringLiteral("id"), QStringLiteral("2-4")},
                       {QStringLiteral("min"), 2}, {QStringLiteral("max"), 4}};
        const auto c = focusCriteria({tc, dc, f("added", QStringLiteral("2025-03-01..2026-11-26"), true)}, {});
        QCOMPARE(member(c, QStringLiteral("MinTrackCount")).toInt(), 5);
        QCOMPARE(member(c, QStringLiteral("MaxTrackCount")).toInt(), 20);
        QCOMPARE(member(c, QStringLiteral("MinMediaCount")).toInt(), 2);
        QCOMPARE(member(c, QStringLiteral("MaxMediaCount")).toInt(), 4);
        BinaryWriter lo, hi;
        lo.flexInt((qint64(2025) << 16) | (3 << 8) | 1);
        hi.flexInt((qint64(2026) << 16) | (11 << 8) | 26);
        QCOMPARE(member(c, QStringLiteral("MinImportDate")).toByteArray(), BinaryWriter().integer(lo.size()).raw(lo.data()).data());
        QCOMPARE(member(c, QStringLiteral("MaxImportDate")).toByteArray(), BinaryWriter().integer(hi.size()).raw(hi.data()).data());
        QCOMPARE(member(c, QStringLiteral("InvertImportDateRange")).toBool(), true);
    }

    // Every member a kind's focus criteria send must exist in the catalog schema: buildStruct drops an unknown one silently.
    static void allKnown(const QList<std::pair<QString, QVariant>> &c, const QString &type)
    {
        const QList<StructMember> *schema = structSchema(QStringLiteral("Sooloos.Broker.Api.") + type);
        QVERIFY2(schema, qPrintable(type));
        for (const auto &[k, v] : c) {
            bool found = false;
            for (const StructMember &m : *schema)
                found = found || m.shortName == k;
            QVERIFY2(found, qPrintable(type + "::" + k));
        }
    }

    void tracksShareTheAlbumMembers()
    {
        const QVariantMap rangeLive{{QStringLiteral("column"), QStringLiteral("other")}, {QStringLiteral("id"), QStringLiteral("live")}};
        const auto c = trackFocusCriteria({f("genres", QStringLiteral("Pop/Rock")), f("composers", QStringLiteral("901")), f("rating", QStringLiteral("picks")),
                                           f("other", QStringLiteral("mqa"), true), rangeLive, f("other", QStringLiteral("bootleg")), f("types", QStringLiteral("1")),
                                           f("inspector", QStringLiteral("lyrics")), f("inspector", QStringLiteral("corrupt"), true), f("inspector", QStringLiteral("hidden")),
                                           f("inspector", QStringLiteral("duplicates")), f("inspector2", QStringLiteral("pdf")), f("format", QStringLiteral("1")),
                                           f("samplerate", QStringLiteral("44100")), f("played", QStringLiteral("7"))},
                                          {{QStringLiteral("composers"), QStringLiteral("any")}});
        allKnown(c, QStringLiteral("TrackQueryCriteria"));
        QCOMPARE(hex(member(c, QStringLiteral("RequireGenres"))), QByteArray("0a01" "08506f702f526f636b"));
        QCOMPARE(hex(member(c, QStringLiteral("RequireComposers"))), QByteArray("03018705"));
        QCOMPARE(member(c, QStringLiteral("RequireIsPick")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("ExcludeIsMQA")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("RequireIsLive")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("RequireHasLyrics")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("ExcludeIsCorrupt")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("RequireHidden")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("RequirePlayedInLastNDays")).toInt(), 7);
        QCOMPARE(hex(member(c, QStringLiteral("RequireFileFormats"))), QByteArray("020101"));
        QCOMPARE(member(c, QStringLiteral("ComposersMode")).toInt(), 1);
        QCOMPARE(member(c, QStringLiteral("GenresMode")).toInt(), 0);
        // Album-only values never reach a track query: no album type, compilation, bootleg, duplicates or cover-sized members.
        for (const char *gone : {"RequireTypes", "RequireIsBootleg", "RequireDuplicates", "RequireHasPdf", "RequireMainImageSizes", "MinTrackCount"})
            QVERIFY2(!member(c, QLatin1String(gone)).isValid(), gone);
        // The album version still sends them.
        QVERIFY(member(focusCriteria({f("types", QStringLiteral("1"))}, {}), QStringLiteral("RequireTypes")).isValid());
    }

    void performersAndComposers()
    {
        QVariantMap albums{{QStringLiteral("column"), QStringLiteral("albumcount")}, {QStringLiteral("id"), QStringLiteral("3-9")}, {QStringLiteral("min"), 3}, {QStringLiteral("max"), 9}};
        const QList<QVariant> filters{f("genres", QStringLiteral("Jazz")), f("types", QStringLiteral("2")), f("countries", QStringLiteral("Japan"), true),
                                      f("tags", QStringLiteral("777")), f("storage", QStringLiteral("888")), f("flags", QStringLiteral("exportable")), albums,
                                      f("periods", QStringLiteral("Baroque"))};
        const auto a = performerFocusCriteria(false, filters, {{QStringLiteral("countries"), QStringLiteral("any")}});
        allKnown(a, QStringLiteral("PerformerQueryCriteria"));
        QCOMPARE(hex(member(a, QStringLiteral("RequireGenres"))), QByteArray("0601" "044a617a7a"));
        QCOMPARE(hex(member(a, QStringLiteral("RequireTypes"))), QByteArray("020102"));
        QCOMPARE(hex(member(a, QStringLiteral("ExcludeCountries"))), QByteArray("0701" "054a6170616e"));
        QCOMPARE(hex(member(a, QStringLiteral("RequirePerformerTags"))), QByteArray("0301" "8609"));   // 777 = 6 * 128 + 9
        QVERIFY(!member(a, QStringLiteral("RequireComposerTags")).isValid());
        QCOMPARE(hex(member(a, QStringLiteral("RequireLocations"))), QByteArray("0301" "8678"));   // 888 = 6 * 128 + 120
        QCOMPARE(member(a, QStringLiteral("RequireIsExportSupported")).toBool(), true);
        QVERIFY(!member(a, QStringLiteral("RequireIsComposerExportSupported")).isValid());
        QCOMPARE(member(a, QStringLiteral("MinAlbumCount")).toInt(), 3);
        QCOMPARE(member(a, QStringLiteral("MaxAlbumCount")).toInt(), 9);
        QCOMPARE(member(a, QStringLiteral("CountriesMode")).toInt(), 1);
        QCOMPARE(member(a, QStringLiteral("GenresMode")).toInt(), 0);
        // Composers use the composer tags and the composer export flag.
        const auto c = performerFocusCriteria(true, filters, {});
        allKnown(c, QStringLiteral("PerformerQueryCriteria"));
        QVERIFY(member(c, QStringLiteral("RequireComposerTags")).isValid() && !member(c, QStringLiteral("RequirePerformerTags")).isValid());
        QCOMPARE(member(c, QStringLiteral("RequireIsComposerExportSupported")).toBool(), true);
        QVERIFY(!member(c, QStringLiteral("RequireIsExportSupported")).isValid());
        // View more methods per kind.
        QCOMPARE(performerFocusMoreMethod(false, QStringLiteral("tags")).method, QStringLiteral("GetPerformerTags"));
        QCOMPARE(performerFocusMoreMethod(true, QStringLiteral("tags")).method, QStringLiteral("GetComposerTags"));
        QCOMPARE(performerFocusMoreMethod(false, QStringLiteral("countries")).valueType, QStringLiteral("string"));
        QVERIFY(performerFocusMoreMethod(false, QStringLiteral("types")).method.isEmpty());
    }

    void works()
    {
        QVariantMap perf{{QStringLiteral("column"), QStringLiteral("performancecount")}, {QStringLiteral("id"), QStringLiteral("2-5")}, {QStringLiteral("min"), 2}, {QStringLiteral("max"), 5}};
        const auto c = workFocusCriteria({f("composers", QStringLiteral("901")), f("forms", QStringLiteral("Symphony")), f("instrumentations", QStringLiteral("Piano"), true),
                                          f("periods", QStringLiteral("Romantic")), f("tags", QStringLiteral("5")), f("compositiondate", QStringLiteral("1800"), true), perf},
                                         {{QStringLiteral("forms"), QStringLiteral("any")}});
        allKnown(c, QStringLiteral("WorkQueryCriteria"));
        QCOMPARE(hex(member(c, QStringLiteral("RequireComposers"))), QByteArray("03018705"));
        QCOMPARE(hex(member(c, QStringLiteral("RequireForms"))), QByteArray("0a01" "0853796d70686f6e79"));
        QCOMPARE(hex(member(c, QStringLiteral("ExcludeInstrumentations"))), QByteArray("0701" "055069616e6f"));
        QCOMPARE(member(c, QStringLiteral("FormsMode")).toInt(), 1);
        QCOMPARE(member(c, QStringLiteral("ComposersMode")).toInt(), 0);
        QCOMPARE(member(c, QStringLiteral("InvertCompositionDateRange")).toBool(), true);
        QCOMPARE(member(c, QStringLiteral("MinPerformanceCount")).toInt(), 2);
        QCOMPARE(member(c, QStringLiteral("MaxPerformanceCount")).toInt(), 5);
        // 1800-00-00 .. 1809-12-31 as NullDate members.
        BinaryWriter lo, hi;
        lo.flexInt(qint64(1800) << 16);
        hi.flexInt((qint64(1809) << 16) | (12 << 8) | 31);
        QCOMPARE(member(c, QStringLiteral("MinCompositionDate")).toByteArray(), BinaryWriter().integer(lo.size()).raw(lo.data()).data());
        QCOMPARE(member(c, QStringLiteral("MaxCompositionDate")).toByteArray(), BinaryWriter().integer(hi.size()).raw(hi.data()).data());
        QCOMPARE(workFocusMoreMethod(QStringLiteral("composers")).valueType, QStringLiteral("PerformerLite"));
        QCOMPARE(workFocusMoreMethod(QStringLiteral("instrumentations")).method, QStringLiteral("GetInstrumentations"));
        QVERIFY(workFocusMoreMethod(QStringLiteral("periods")).method.isEmpty());
    }

    void filterOidsOfEveryKind()
    {
        const QList<QVariant> fl{f("performers", QStringLiteral("5")), f("tags", QStringLiteral("6")), f("genres", QStringLiteral("Jazz")), f("storage", QStringLiteral("7"))};
        QCOMPARE(browserFocusFilterOids(fl), (QList<quint64>{5, 6, 7}));
    }

    void smartPlaylistCall()
    {
        // The signature exactly as the catalog (decompiled Roon.Broker.Api) declares it.
        QCOMPARE(methodSignature(QStringLiteral("Playlists"), QStringLiteral("CreatePlaylistFromParameters"), smartPlaylistParamTypes()),
                 QStringLiteral("Sooloos.Broker.Api.Playlists::CreatePlaylistFromParameters(Sooloos.Broker.Api.PlaylistParameters, "
                                "Base.ResultCallback<Sooloos.Broker.Api.Playlist>)"));

        Connection conn;   // never opened: DEFTYPE frames go nowhere
        Remoting rem(&conn);
        const QList<std::pair<QString, QVariant>> crit = {{QStringLiteral("UiLanguage"), QStringLiteral("en")},
                                                          {QStringLiteral("RequireInTheMostPlayedN"), 25}};
        const QByteArray args = smartPlaylistArgs(rem, 4242, QStringLiteral("Top 25"), crit);
        const QByteArray nested = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.AlbumQueryCriteria"), crit);

        // Struct value: flexLong(1) + flexInt(typeId) + flexInt(bodyLen) + [flexInt(member# + 1) value]* + 0.
        BinaryReader r(args);
        QCOMPARE(r.flexLong(), quint64(1));
        r.flexInt();   // PlaylistParameters' local type id
        const quint32 len = r.flexInt();
        QCOMPARE(qsizetype(len), r.remaining());
        // PlaylistParameters members: PlaylistId 1, Profile 2, Name 3, Description 4, PlaylistFolderId 5,
        // AlbumCriteria 6, TrackCriteria 7 (catalog order). Profile is a ref, Name a string.
        QCOMPARE(r.flexInt(), 2u);
        QCOMPARE(r.flexLong(), quint64(4242));
        QCOMPARE(r.flexInt(), 3u);
        QCOMPARE(r.string().value_or(QString()), QStringLiteral("Top 25"));
        QCOMPARE(r.flexInt(), 6u);
        QCOMPARE(r.bytes(nested.size()), nested);
        QCOMPARE(r.flexInt(), 0u);
        QVERIFY(r.ok() && r.atEnd());
        const QList<StructMember> *schema = structSchema(QStringLiteral("Sooloos.Broker.Api.PlaylistParameters"));
        QVERIFY(schema);
        QCOMPARE(schema->at(1).shortName, QStringLiteral("Profile"));
        QCOMPARE(schema->at(2).shortName, QStringLiteral("Name"));
        QCOMPARE(schema->at(5).shortName, QStringLiteral("AlbumCriteria"));
        QCOMPARE(schema->at(6).shortName, QStringLiteral("TrackCriteria"));

        const QByteArray targs = trackSmartPlaylistArgs(rem, 4242, QStringLiteral("Fav Tracks"),
                                                        {{QStringLiteral("UiLanguage"), QStringLiteral("en")},
                                                         {QStringLiteral("RequireIsFavorite"), true}});
        BinaryReader tr(targs);
        QCOMPARE(tr.flexLong(), quint64(1));
        tr.flexInt();
        const quint32 tlen = tr.flexInt();
        QCOMPARE(qsizetype(tlen), tr.remaining());
        QCOMPARE(tr.flexInt(), 2u);
        QCOMPARE(tr.flexLong(), quint64(4242));
        QCOMPARE(tr.flexInt(), 3u);
        QCOMPARE(tr.string().value_or(QString()), QStringLiteral("Fav Tracks"));
        QCOMPARE(tr.flexInt(), 7u);
    }
};

QTEST_GUILESS_MAIN(TestFocus)
#include "tst_focus.moc"
