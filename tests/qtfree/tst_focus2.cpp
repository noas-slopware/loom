// tests/tst_focus.cpp against the Qt-free port (src/roon2/intern/AlbumFocus), same expectations,
// plus focusColumns on a hand-built AlbumQueryInfo (the Qt tests don't cover it).
#include "Harness.h"

#include "roon2/intern/AlbumFocus.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Frame.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"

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

HARNESS_MAIN()
