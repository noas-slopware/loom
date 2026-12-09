// tests/tst_focus.cpp against the Qt-free port (src/roon2/intern/AlbumFocus), same expectations,
// plus focusColumns on a hand-built AlbumQueryInfo (the Qt tests don't cover it).
#include "Harness.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/BrowserFocus.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Frame.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"

#include <map>
#include <set>

using namespace loom::intern2;
using loom::base::fromHex;
using loom::base::Json;
using loom::base::toHex;

namespace {
Json f(const char *col, const std::string &id, bool ex = false)
{
    return Json{{"column", col}, {"id", id}, {"exclude", ex}};
}
Value member(const Fields &c, const std::string &name)
{
    for (const auto &[k, v] : c)
        if (k == name)
            return v;
    return {};
}
std::string hex(const Value &v) { return toHex(v.toByteArray()); }
} // namespace

TEST_CASE(listsAndFlags)
{
    const auto c = focusCriteria(Json::array({f("genres", "Pop/Rock"), f("genres", "Electronic"), f("types", "1"), f("mostplayed", "25"),
                                              f("other", "live", true), f("performers", "901")}),
                                 Json{{"genres", "any"}});
    // IList<string>: integer(bodyLen) + flexInt(n) + strings (integer(len) + utf8).
    CHECK_EQ(hex(member(c, "RequireGenres")), "1502" "08506f702f526f636b" "0a456c656374726f6e6963");
    // IList<AlbumType>: flexInt per value (Single = 1).
    CHECK_EQ(hex(member(c, "RequireTypes")), "020101");
    // IList<PerformerLite>: flexLong oids.
    CHECK_EQ(hex(member(c, "RequirePerformers")), "03018705");
    // int? -> serializeValue(10) puts the presence byte in front.
    CHECK_EQ(member(c, "RequireInTheMostPlayedN").toInt(), 25);
    CHECK_EQ(toHex(serializeValue(10, 25)), "0119");
    CHECK_EQ(member(c, "ExcludeIsLive").toBool(), true);
    CHECK(!member(c, "RequireIsLive").isValid());
    // Modes: genres "any" -> Or (1); labels start on Or like Roon; the rest And.
    CHECK_EQ(member(c, "GenresMode").toInt(), 1);
    CHECK_EQ(member(c, "LabelsMode").toInt(), 1);
    CHECK_EQ(member(c, "PerformersMode").toInt(), 0);
    // The five *Mode members come last, in a fixed order (Qt's QHash order varied per run).
    std::vector<std::string> modes;
    for (const auto &[k, v] : c)
        if (k.ends_with("Mode"))
            modes.push_back(k);
    CHECK(modes == (std::vector<std::string>{"GenresMode", "PerformersMode", "ComposersMode", "ProductionMode", "LabelsMode"}));
}

TEST_CASE(ratingsDecadeAndDays)
{
    const auto c = focusCriteria(Json::array({f("rating", "8"), f("decade", "2010", true), f("played", "31"), f("added", "7")}), Json::object());
    // "4+ stars": 8, 9, 10 (half stars, RatingFocusUnit.Populate).
    CHECK_EQ(hex(member(c, "RequireRatings")), "040308090a");
    // NullDate: integer(len) + flexInt(y << 16 | m << 8 | d); 2010-00-00 .. 2019-12-31, inverted.
    BinaryWriter lo, hi;
    lo.flexInt(int64_t(2010) << 16);
    hi.flexInt((int64_t(2019) << 16) | (12 << 8) | 31);
    CHECK_EQ(member(c, "MinDate").toByteArray(), BinaryWriter().integer(int64_t(lo.size())).raw(lo.data()).data());
    CHECK_EQ(member(c, "MaxDate").toByteArray(), BinaryWriter().integer(int64_t(hi.size())).raw(hi.data()).data());
    CHECK_EQ(member(c, "InvertDateRange").toBool(), true);
    CHECK_EQ(member(c, "RequirePlayedInLastNDays").toInt(), 31);
    CHECK_EQ(member(c, "RequireImportedInLastNDays").toInt(), 7);
}

TEST_CASE(rangesAndImportDate)
{
    const Json tc{{"column", "trackcount"}, {"id", "5-20"}, {"min", 5}, {"max", 20}};
    const Json dc{{"column", "disccount"}, {"id", "2-4"}, {"min", 2}, {"max", 4}};
    const auto c = focusCriteria(Json::array({tc, dc, f("added", "2025-03-01..2026-11-26", true)}), Json::object());
    CHECK_EQ(member(c, "MinTrackCount").toInt(), 5);
    CHECK_EQ(member(c, "MaxTrackCount").toInt(), 20);
    CHECK_EQ(member(c, "MinMediaCount").toInt(), 2);
    CHECK_EQ(member(c, "MaxMediaCount").toInt(), 4);
    BinaryWriter lo, hi;
    lo.flexInt((int64_t(2025) << 16) | (3 << 8) | 1);
    hi.flexInt((int64_t(2026) << 16) | (11 << 8) | 26);
    CHECK_EQ(member(c, "MinImportDate").toByteArray(), BinaryWriter().integer(int64_t(lo.size())).raw(lo.data()).data());
    CHECK_EQ(member(c, "MaxImportDate").toByteArray(), BinaryWriter().integer(int64_t(hi.size())).raw(hi.data()).data());
    CHECK_EQ(member(c, "InvertImportDateRange").toBool(), true);
}

TEST_CASE(smartPlaylistCall)
{
    // The signature exactly as the catalog (decompiled Roon.Broker.Api) declares it.
    CHECK_EQ(methodSignature("Playlists", "CreatePlaylistFromParameters", smartPlaylistParamTypes()),
             "Sooloos.Broker.Api.Playlists::CreatePlaylistFromParameters(Sooloos.Broker.Api.PlaylistParameters, "
             "Base.ResultCallback<Sooloos.Broker.Api.Playlist>)");

    Connection conn;   // never opened: DEFTYPE frames go nowhere
    Remoting rem(conn);
    const Fields crit = {{"UiLanguage", "en"}, {"RequireInTheMostPlayedN", 25}};
    const Bytes args = smartPlaylistArgs(rem, 4242, "Top 25", crit);
    const Bytes nested = buildStruct(rem, "Sooloos.Broker.Api.AlbumQueryCriteria", crit);

    // Struct value: flexLong(1) + flexInt(typeId) + flexInt(bodyLen) + [flexInt(member# + 1) value]* + 0.
    BinaryReader r(args);
    CHECK_EQ(r.flexLong(), uint64_t(1));
    r.flexInt();   // PlaylistParameters' local type id
    const uint32_t len = r.flexInt();
    CHECK_EQ(int64_t(len), r.remaining());
    // PlaylistParameters members: PlaylistId 1, Profile 2, Name 3, Description 4, PlaylistFolderId 5,
    // AlbumCriteria 6, TrackCriteria 7 (catalog order). Profile is a ref, Name a string.
    CHECK_EQ(r.flexInt(), 2u);
    CHECK_EQ(r.flexLong(), uint64_t(4242));
    CHECK_EQ(r.flexInt(), 3u);
    CHECK_EQ(r.string().value_or(std::string()), "Top 25");
    CHECK_EQ(r.flexInt(), 6u);
    CHECK_EQ(r.bytes(int64_t(nested.size())), nested);
    CHECK_EQ(r.flexInt(), 0u);
    CHECK(r.ok() && r.atEnd());
    const auto *schema = structSchema("Sooloos.Broker.Api.PlaylistParameters");
    REQUIRE(schema);
    CHECK_EQ(schema->at(1).shortName, "Profile");
    CHECK_EQ(schema->at(2).shortName, "Name");
    CHECK_EQ(schema->at(5).shortName, "AlbumCriteria");
    CHECK_EQ(schema->at(6).shortName, "TrackCriteria");

    const Bytes targs = trackSmartPlaylistArgs(rem, 4242, "Fav Tracks", {{"UiLanguage", "en"}, {"RequireIsFavorite", true}});
    BinaryReader tr(targs);
    CHECK_EQ(tr.flexLong(), uint64_t(1));
    tr.flexInt();
    const uint32_t tlen = tr.flexInt();
    CHECK_EQ(int64_t(tlen), tr.remaining());
    CHECK_EQ(tr.flexInt(), 2u);
    CHECK_EQ(tr.flexLong(), uint64_t(4242));
    CHECK_EQ(tr.flexInt(), 3u);
    CHECK_EQ(tr.string().value_or(std::string()), "Fav Tracks");
    CHECK_EQ(tr.flexInt(), 7u);
}

TEST_CASE(filterOids)
{
    const Json filters = Json::array({f("performers", "901"), f("genres", "Jazz"), Json{{"column", "storage"}, {"id", 77}}});
    CHECK(focusFilterOids(filters) == (std::vector<uint64_t>{901, 77}));
}

// focusColumns over a hand-built AlbumQueryInfo: histogram DataLists of inline HistogramItem
// structs, performers as refs to PerformerLite objects.
TEST_CASE(columnsFromInfo)
{
    ObjectGraph g;
    FrameParser p;
    auto feed = [&](const Bytes &b) {
        for (const Frame &fr : p.push(b))
            g.ingest(fr);
    };
    auto defType = [&](int id, const std::string &name, const std::vector<std::pair<std::string, PropType>> &members) {
        BinaryWriter w;
        w.flexInt(id).string(name).flexInt(int64_t(members.size()));
        for (const auto &[mn, pt] : members)
            w.string(mn).flexInt(int(pt));
        feed(encodeRequest(SrvDefType, w.data(), std::nullopt));
    };
    defType(1, "Sooloos.Broker.Api.AlbumQueryInfo",
            {{"X::Performers", PropType::Object}, {"X::Years", PropType::Object}, {"X::IsPickCount", PropType::Int}});
    defType(2, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.HistogramItem<Sooloos.Broker.Api.PerformerLite>>", {});
    defType(3, "Sooloos.Broker.Api.HistogramItem<Sooloos.Broker.Api.PerformerLite>",
            {{"H::Value", PropType::Object}, {"H::Count", PropType::Int}, {"H::IsPriority", PropType::Bool}});
    defType(4, "Sooloos.Broker.Api.PerformerLite", {{"P::Name", PropType::String}});
    defType(5, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.HistogramItem<int>>", {});
    defType(6, "Sooloos.Broker.Api.HistogramItem<int>", {{"H::Value", PropType::Int}, {"H::Count", PropType::Int}});

    auto performer = [&](uint64_t oid, const std::string &name) {
        feed(encodeRequest(SrvPushObj, BinaryWriter().flexLong(oid).flexInt(4).flexInt(1).string(name).flexInt(0).data(), std::nullopt));
    };
    performer(501, "Beta");
    performer(502, "Alpha");
    performer(503, "Gamma");
    auto histItem = [](uint64_t ref, int count) {
        BinaryWriter f;
        f.flexInt(1).flexLong(ref).flexInt(2).integer(count).flexInt(0);
        return BinaryWriter().flexLong(1).flexInt(3).flexInt(int64_t(f.size())).raw(f.data()).data();
    };
    BinaryWriter list;
    list.flexLong(600).flexInt(2).integer(3).raw(histItem(501, 5)).raw(histItem(502, 5)).raw(histItem(503, 9));
    feed(encodeRequest(SrvPushObj, list.data(), std::nullopt));
    auto yearItem = [](int year, int count) {
        BinaryWriter f;
        f.flexInt(1).integer(year).flexInt(2).integer(count).flexInt(0);
        return BinaryWriter().flexLong(1).flexInt(6).flexInt(int64_t(f.size())).raw(f.data()).data();
    };
    BinaryWriter years;
    years.flexLong(601).flexInt(5).integer(2).raw(yearItem(1975, 3)).raw(yearItem(2001, 1));
    feed(encodeRequest(SrvPushObj, years.data(), std::nullopt));
    feed(encodeRequest(SrvPushObj, BinaryWriter().flexLong(700).flexInt(1).flexInt(1).flexLong(600).flexInt(2).flexLong(601).flexInt(3).integer(4).flexInt(0).data(),
                       std::nullopt));

    const RoonObject *info = g.object(700);
    REQUIRE(info);
    bool complete = true;
    const Json cols = focusColumns(g, *info, Json::array({f("performers", "502", true)}),
                                   [](const RoonObject &o) { return o.str("Name"); }, &complete);
    CHECK(!complete);   // ToplevelGenres and the other histograms are missing from this info
    REQUIRE(cols.is_array());
    const Json *perf = nullptr;
    const Json *decade = nullptr;
    const Json *rating = nullptr;
    for (const Json &c : cols) {
        if (loom::base::jstr(c, "id") == "performers") perf = &c;
        if (loom::base::jstr(c, "id") == "decade") decade = &c;
        if (loom::base::jstr(c, "id") == "rating") rating = &c;
    }
    REQUIRE(perf && decade && rating);
    // By count, then name: Gamma 9, then Alpha / Beta (5 each) in locale order; ids are oids.
    const Json &vals = (*perf)["values"];
    REQUIRE(vals.size() == 3);
    CHECK_EQ(loom::base::jstr(vals[0], "text"), "Gamma");
    CHECK_EQ(loom::base::jstr(vals[1], "text"), "Alpha");
    CHECK_EQ(loom::base::jstr(vals[1], "id"), "502");
    CHECK_EQ(loom::base::jbool(vals[1], "selected"), true);
    CHECK_EQ(loom::base::jbool(vals[1], "exclude"), true);
    CHECK_EQ(loom::base::jstr(vals[2], "text"), "Beta");
    CHECK_EQ(loom::base::jstr(*perf, "more"), "remote");
    // 1975..2001 is stretched to 30 years back from 2001: decades 1970 .. 2000.
    const Json &dec = (*decade)["all"];
    REQUIRE(dec.size() == 4);
    CHECK_EQ(loom::base::jstr(dec[0], "text"), "1970s");
    CHECK_EQ(loom::base::jstr(dec[3], "id"), "2000");
    // Picks come from IsPickCount.
    CHECK_EQ(loom::base::jint(loom::base::jat((*rating)["all"], 5), "count"), 4);
}

// Every member a kind's focus criteria send must exist in the catalog schema: buildStruct drops an unknown one silently.
static void allKnown(const Fields &c, const std::string &type)
{
    const std::vector<StructMember> *schema = structSchema("Sooloos.Broker.Api." + type);
    CHECK_MSG(schema, type);
    if (!schema)
        return;
    for (const auto &[k, v] : c) {
        bool found = false;
        for (const StructMember &m : *schema)
            found = found || m.shortName == k;
        CHECK_MSG(found, type + "::" + k);
    }
}

TEST_CASE(tracksShareTheAlbumMembers)
{
    const Json rangeLive{{"column", "other"}, {"id", "live"}};
    const auto c = trackFocusCriteria(Json::array({f("genres", "Pop/Rock"), f("composers", "901"), f("rating", "picks"), f("other", "mqa", true), rangeLive,
                                                   f("other", "bootleg"), f("types", "1"), f("inspector", "lyrics"), f("inspector", "corrupt", true),
                                                   f("inspector", "hidden"), f("inspector", "duplicates"), f("inspector2", "pdf"), f("format", "1"),
                                                   f("samplerate", "44100"), f("played", "7")}),
                                      Json{{"composers", "any"}});
    allKnown(c, "TrackQueryCriteria");
    CHECK_EQ(hex(member(c, "RequireGenres")), "0a01" "08506f702f526f636b");
    CHECK_EQ(hex(member(c, "RequireComposers")), "03018705");
    CHECK_EQ(member(c, "RequireIsPick").toBool(), true);
    CHECK_EQ(member(c, "ExcludeIsMQA").toBool(), true);
    CHECK_EQ(member(c, "RequireIsLive").toBool(), true);
    CHECK_EQ(member(c, "RequireHasLyrics").toBool(), true);
    CHECK_EQ(member(c, "ExcludeIsCorrupt").toBool(), true);
    CHECK_EQ(member(c, "RequireHidden").toBool(), true);
    CHECK_EQ(member(c, "RequirePlayedInLastNDays").toInt(), 7);
    CHECK_EQ(hex(member(c, "RequireFileFormats")), "020101");
    CHECK_EQ(member(c, "ComposersMode").toInt(), 1);
    CHECK_EQ(member(c, "GenresMode").toInt(), 0);
    // Album-only values never reach a track query: no album type, compilation, bootleg, duplicates or cover-sized members.
    for (const char *gone : {"RequireTypes", "RequireIsBootleg", "RequireDuplicates", "RequireHasPdf", "RequireMainImageSizes", "MinTrackCount"})
        CHECK_MSG(!member(c, gone).isValid(), gone);
    // The album version still sends them.
    CHECK(member(focusCriteria(Json::array({f("types", "1")}), Json::object()), "RequireTypes").isValid());
}

TEST_CASE(performersAndComposers)
{
    const Json albums{{"column", "albumcount"}, {"id", "3-9"}, {"min", 3}, {"max", 9}};
    const Json filters = Json::array({f("genres", "Jazz"), f("types", "2"), f("countries", "Japan", true), f("tags", "777"), f("storage", "888"),
                                      f("flags", "exportable"), albums, f("periods", "Baroque")});
    const auto a = performerFocusCriteria(false, filters, Json{{"countries", "any"}});
    allKnown(a, "PerformerQueryCriteria");
    CHECK_EQ(hex(member(a, "RequireGenres")), "0601" "044a617a7a");
    CHECK_EQ(hex(member(a, "RequireTypes")), "020102");
    CHECK_EQ(hex(member(a, "ExcludeCountries")), "0701" "054a6170616e");
    CHECK_EQ(hex(member(a, "RequirePerformerTags")), "0301" "8609");   // 777 = 6 * 128 + 9
    CHECK(!member(a, "RequireComposerTags").isValid());
    CHECK_EQ(hex(member(a, "RequireLocations")), "0301" "8678");   // 888 = 6 * 128 + 120
    CHECK_EQ(member(a, "RequireIsExportSupported").toBool(), true);
    CHECK(!member(a, "RequireIsComposerExportSupported").isValid());
    CHECK_EQ(member(a, "MinAlbumCount").toInt(), 3);
    CHECK_EQ(member(a, "MaxAlbumCount").toInt(), 9);
    CHECK_EQ(member(a, "CountriesMode").toInt(), 1);
    CHECK_EQ(member(a, "GenresMode").toInt(), 0);
    // Composers use the composer tags and the composer export flag.
    const auto c = performerFocusCriteria(true, filters, Json::object());
    allKnown(c, "PerformerQueryCriteria");
    CHECK(member(c, "RequireComposerTags").isValid() && !member(c, "RequirePerformerTags").isValid());
    CHECK_EQ(member(c, "RequireIsComposerExportSupported").toBool(), true);
    CHECK(!member(c, "RequireIsExportSupported").isValid());
    // View more methods per kind.
    CHECK_EQ(performerFocusMoreMethod(false, "tags").method, "GetPerformerTags");
    CHECK_EQ(performerFocusMoreMethod(true, "tags").method, "GetComposerTags");
    CHECK_EQ(performerFocusMoreMethod(false, "countries").valueType, "string");
    CHECK(performerFocusMoreMethod(false, "types").method.empty());
}

TEST_CASE(works)
{
    const Json perf{{"column", "performancecount"}, {"id", "2-5"}, {"min", 2}, {"max", 5}};
    const auto c = workFocusCriteria(Json::array({f("composers", "901"), f("forms", "Symphony"), f("instrumentations", "Piano", true), f("periods", "Romantic"),
                                                  f("tags", "5"), f("compositiondate", "1800", true), perf}),
                                     Json{{"forms", "any"}});
    allKnown(c, "WorkQueryCriteria");
    CHECK_EQ(hex(member(c, "RequireComposers")), "03018705");
    CHECK_EQ(hex(member(c, "RequireForms")), "0a01" "0853796d70686f6e79");
    CHECK_EQ(hex(member(c, "ExcludeInstrumentations")), "0701" "055069616e6f");
    CHECK_EQ(member(c, "FormsMode").toInt(), 1);
    CHECK_EQ(member(c, "ComposersMode").toInt(), 0);
    CHECK_EQ(member(c, "InvertCompositionDateRange").toBool(), true);
    CHECK_EQ(member(c, "MinPerformanceCount").toInt(), 2);
    CHECK_EQ(member(c, "MaxPerformanceCount").toInt(), 5);
    // 1800-00-00 .. 1809-12-31 as NullDate members.
    BinaryWriter lo, hi;
    lo.flexInt(int64_t(1800) << 16);
    hi.flexInt((int64_t(1809) << 16) | (12 << 8) | 31);
    CHECK_EQ(member(c, "MinCompositionDate").toByteArray(), BinaryWriter().integer(int64_t(lo.size())).raw(lo.data()).data());
    CHECK_EQ(member(c, "MaxCompositionDate").toByteArray(), BinaryWriter().integer(int64_t(hi.size())).raw(hi.data()).data());
    CHECK_EQ(workFocusMoreMethod("composers").valueType, "PerformerLite");
    CHECK_EQ(workFocusMoreMethod("instrumentations").method, "GetInstrumentations");
    CHECK(workFocusMoreMethod("periods").method.empty());
}

TEST_CASE(filterOidsOfEveryKind)
{
    const Json fl = Json::array({f("performers", "5"), f("tags", "6"), f("genres", "Jazz"), f("storage", "7")});
    CHECK(browserFocusFilterOids(fl) == (std::vector<uint64_t>{5, 6, 7}));
}

// The Qt tests don't cover the columns of the new panels; these are the shapes the ported code is meant to keep.
TEST_CASE(browserAndTrackColumns)
{
    ObjectGraph g;
    RoonObject info;
    info.fields["IsMQACount"] = Value(3);
    info.fields["HasLyricsCount"] = Value(7);
    info.fields["IsCompilationCount"] = Value(9);   // an album-only count: not shown for tracks
    bool complete = true;
    const NameFn name = [](const RoonObject &o) { return o.str("Name"); };
    auto ids = [](const Json &cols) {
        std::vector<std::string> out;
        for (const Json &c : cols)
            out.push_back(loom::base::jstr(c, "id"));
        return out;
    };
    auto column = [](const Json &cols, const std::string &id) -> const Json * {
        for (const Json &c : cols)
            if (loom::base::jstr(c, "id") == id)
                return &c;
        return nullptr;
    };

    const Json tracks = trackFocusColumns(g, info, Json::array({f("inspector", "banned", true)}), name, &complete);
    CHECK(!complete);   // none of the histograms exist on this info
    // Roon's Tracks panel (LB-59): no Most played, Rating or Labels; Picks and Lyrics under Other; Tags last.
    CHECK(ids(tracks) == (std::vector<std::string>{"genres", "decade", "performers", "composers", "production", "played", "added",
                                                    "other", "storage", "inspector", "format", "samplerate", "bitdepth",
                                                    "channels", "tags"}));
    const Json *other = column(tracks, "other");
    REQUIRE(other);
    REQUIRE((*other)["all"].size() == 2);   // MQA and Lyrics: Live and Picks have no count, compilation and bootleg are album-only
    CHECK_EQ(loom::base::jstr((*other)["all"][0], "id"), "mqa");
    CHECK_EQ(loom::base::jstr((*other)["all"][1], "id"), "lyrics");
    CHECK_EQ(loom::base::jint((*other)["all"][1], "count"), 7);
    CHECK_EQ(loom::base::jstr(*other, "empty"), "Nothing to show");
    const Json *inspector = column(tracks, "inspector");
    REQUIRE(inspector);
    REQUIRE((*inspector)["all"].size() == 5);   // Exportable, Banned (in library), Identified, Corrupt, Available
    CHECK_EQ(loom::base::jstr((*inspector)["all"][1], "id"), "banned");
    CHECK_EQ(loom::base::jbool((*inspector)["all"][1], "exclude"), true);
    CHECK_EQ(loom::base::jint((*inspector)["all"][1], "count"), -1);
    CHECK_EQ(loom::base::jstr((*inspector)["all"][4], "id"), "available");
    CHECK_EQ(loom::base::jstr(*column(tracks, "storage"), "empty"), "No Storage locations");
    CHECK_EQ(loom::base::jstr(*column(tracks, "format"), "empty"), "None available");
    // The Tracks criteria: Picks and Lyrics under Other, Available, the Tags picker and the lossy bitrate limits.
    {
        const auto c = trackFocusCriteria(Json::array({f("other", "picks"), f("other", "lyrics", true), f("inspector", "available"),
                                                       f("tags", "901"), Json{{"column", "bitrate"}, {"id", ""}, {"min", 128}, {"max", 320}}}),
                                          Json::object());
        allKnown(c, "TrackQueryCriteria");
        CHECK_EQ(member(c, "RequireIsPick").toBool(), true);
        CHECK_EQ(member(c, "ExcludeHasLyrics").toBool(), true);
        CHECK_EQ(member(c, "RequireIsAvailable").toBool(), true);
        CHECK_EQ(hex(member(c, "RequireTags")), "03018705");
        CHECK_EQ(member(c, "MinLossyBitRate").toInt(), 128);
        CHECK_EQ(member(c, "MaxLossyBitRate").toInt(), 320);
        const auto a = focusCriteria(Json::array({f("tags", "901", true)}), Json::object());
        allKnown(a, "AlbumQueryCriteria");
        CHECK_EQ(hex(member(a, "ExcludeTags")), "03018705");
        CHECK_EQ(focusMoreMethod("tags").method, "GetTags");
        // The album inspector's Available (LB-122): IsAvailableTrack.
        CHECK_EQ(member(focusCriteria(Json::array({f("inspector", "available")}), Json::object()), "RequireIsAvailableTrack").toBool(), true);
    }
    // The album panel keeps its own columns.
    const Json albums = focusColumns(g, info, Json::array(), name, &complete);
    CHECK(column(albums, "types") && column(albums, "inspector2"));
    {
        bool hasAvailable = false;
        for (const Json &v : (*column(albums, "inspector"))["all"])
            hasAvailable = hasAvailable || loom::base::jstr(v, "id") == "available";
        CHECK(hasAvailable);
    }
    REQUIRE(column(albums, "other"));
    CHECK_EQ((*column(albums, "other"))["all"].size(), size_t(2));   // MQA and Compilation

    // Artists, Composers, Compositions: the spec columns, then the fixed ones, in this order.
    // Roon's Artists (LB-43): Countries, Genres, Performer type, Storage locations, Inspector (Album count + flags), Tags.
    const Json artists = performerFocusColumns(false, g, info, Json::array({f("flags", "hasgenres")}), name, &complete);
    CHECK(ids(artists) == (std::vector<std::string>{"countries", "genres", "types", "storage", "albumcount", "flags", "tags"}));
    CHECK_EQ(loom::base::jstr(*column(artists, "types"), "title"), "Performer type");
    CHECK_EQ(loom::base::jstr(*column(artists, "countries"), "title"), "Countries");
    CHECK_EQ(loom::base::jstr((*column(artists, "flags"))["all"][1], "text"), "Export supported");
    // Composers (LB-48): Periods, Countries, Birth places, Death places, Genres, Storage locations, Inspector, Tags.
    const Json composers = performerFocusColumns(true, g, info, Json::array(), name, &complete);
    CHECK(ids(composers) == (std::vector<std::string>{"periods", "countries", "birthplaces", "deathplaces", "genres", "storage", "flags",
                                                       "tags"}));
    CHECK_EQ((*column(composers, "flags"))["all"].size(), size_t(2));
    const Json *flags = column(artists, "flags");
    REQUIRE(flags);
    CHECK_EQ(loom::base::jbool((*flags)["values"][0], "selected"), true);   // Has genres comes first in Roon's Inspector
    CHECK_EQ(loom::base::jbool((*flags)["values"][2], "selected"), false);
    const Json *albumCount = column(artists, "albumcount");
    REQUIRE(albumCount);
    CHECK_EQ(loom::base::jint((*albumCount)["values"][0], "rangeMin"), 1);
    CHECK_EQ(loom::base::jint((*albumCount)["values"][0], "rangeMax"), 50);
    const Json works = workFocusColumns(g, info, Json::array(), name, &complete);
    // Compositions (LB-68): Periods, Instrumentations, Forms, Composers, Storage locations, Inspector (Recording count, Banned), Tags.
    CHECK(ids(works) == (std::vector<std::string>{"periods", "instrumentations", "forms", "composers", "storage", "performancecount", "flags",
                                                   "tags"}));
    CHECK_EQ(member(workFocusCriteria(Json::array({f("flags", "banned")}), Json::object()), "RequireIsBanned").toBool(), true);
    CHECK_EQ(loom::base::jstr(*column(works, "composers"), "more"), "remote");
    CHECK_EQ(loom::base::jstr(*column(works, "periods"), "more"), "");
}

// A browser bookmark's focus comes back from the Core as the criteria struct (DeserializeAlbumQuery): focusFromCriteria is
// focusCriteria's inverse, so every filter the panel can apply survives the round trip with its chip text.
TEST_CASE(criteriaBackToFilters)
{
    const Json in = Json::array({f("genres", "Pop/Rock"), f("genres", "Jazz", true), f("labels", "PONY CANYON"), f("types", "1"),
                                 f("format", "1"), f("samplerate", "96000"), f("bitdepth", "24", true), f("mostplayed", "25"),
                                 f("played", "31"), f("added", "7", true), f("rating", "6"), f("rating", "picks", true),
                                 f("other", "live"), f("inspector", "identified"), f("inspector2", "backcover", true),
                                 f("inspector2", "large"), f("inspector", "hidden"), f("decade", "1990"), f("channels", "5.1"),
                                 f("performers", "4242")});
    Json year = f("decade", "2001");
    year["min"] = 2001;
    year["max"] = 2004;
    Json tc = f("trackcount", "3-12");
    tc["min"] = 3;
    tc["max"] = 12;
    const Fields c = focusCriteria(in, Json{{"genres", "any"}});
    ValueMap m;
    for (const auto &[k, v] : c)
        m[k] = v;
    m["TextFilter"] = Value(std::string("haruhi"));
    m["RequireIsFavorite"] = Value(true);
    ObjectGraph g;
    bool complete = true;
    const Json out = focusFromCriteria(false, Value(m), g, [](const RoonObject &o) { return o.str("Name"); }, &complete);
    CHECK(!complete);   // the performer object isn't in this graph
    CHECK_EQ(loom::base::jstr(out, "filter"), std::string("haruhi"));
    CHECK(loom::base::jbool(out, "favorites"));
    CHECK_EQ(loom::base::jstr(loom::base::jget(out, "modes"), "genres"), std::string("any"));
    CHECK_EQ(loom::base::jstr(loom::base::jget(out, "modes"), "labels"), std::string("any"));   // Roon starts labels on any
    std::set<std::string> want, got;
    std::map<std::string, std::string> text;
    for (const Json &x : in)
        want.insert(loom::base::jstr(x, "column") + "/" + loom::base::jstr(x, "id") + (loom::base::jbool(x, "exclude") ? "-" : "+"));
    for (const Json &x : loom::base::jget(out, "focus")) {
        const std::string k = loom::base::jstr(x, "column") + "/" + loom::base::jstr(x, "id") + (loom::base::jbool(x, "exclude") ? "-" : "+");
        got.insert(k);
        text[k] = loom::base::jstr(x, "text");
    }
    CHECK(want == got);
    CHECK_EQ(text["genres/Pop/Rock+"], std::string("Pop/Rock"));
    CHECK_EQ(text["types/1+"], std::string("Single"));
    CHECK_EQ(text["format/1+"], std::string("FLAC"));
    CHECK_EQ(text["samplerate/96000+"], std::string("96kHz"));
    CHECK_EQ(text["bitdepth/24-"], std::string("24bit"));
    CHECK_EQ(text["mostplayed/25+"], std::string("25 Most played"));
    CHECK_EQ(text["played/31+"], std::string("Played in the last month"));
    CHECK_EQ(text["added/7-"], std::string("Added in the last week"));
    CHECK_EQ(text["rating/6+"], std::string("3+ stars"));
    CHECK_EQ(text["decade/1990+"], std::string("1990s"));
    CHECK_EQ(text["inspector2/large+"], std::string("Large Cover"));

    // The Year dialog's range and a track count range come back with their bounds.
    const Fields c2 = focusCriteria(Json::array({year, tc}), Json::object());
    ValueMap m2;
    for (const auto &[k, v] : c2)
        m2[k] = v;
    const Json out2 = focusFromCriteria(false, Value(m2), g, [](const RoonObject &o) { return o.str("Name"); }, &complete);
    const Json &fs = loom::base::jget(out2, "focus");
    REQUIRE(fs.size() == 2);
    CHECK_EQ(loom::base::jstr(fs[0], "text"), std::string("Year: 2001–2004"));
    CHECK_EQ(loom::base::jint(fs[0], "min"), 2001);
    CHECK_EQ(loom::base::jstr(fs[1], "column"), std::string("trackcount"));
    CHECK_EQ(loom::base::jint(fs[1], "max"), 12);
    // and they give the same criteria again
    const Fields again = focusCriteria(fs, Json::object());
    CHECK_EQ(hex(member(again, "MinDate")), hex(member(c2, "MinDate")));
    CHECK_EQ(member(again, "MaxTrackCount").toInt(), 12);
}

HARNESS_MAIN()
