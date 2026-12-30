// tests/tst_intern.cpp, case for case, against the Qt-free port (src/roon2). Every hex expectation
// is the Qt test's, unchanged. Vectors marked "ref" come from
// roon-internal-api/src/proto/objects.test.ts and catalog/fixtures (MIT).
#include "Harness.h"

#include "roon2/Sood.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/CatalogCalls.h"
#include "roon2/intern/EditCalls.h"
#include "roon2/intern/EssentialsCalls.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/DetailBrowse.h"
#include "roon2/intern/DeviceCalls.h"
#include "roon2/intern/FolderCalls.h"
#include "roon2/intern/Frame.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/LibraryPrefs.h"
#include "roon2/intern/Localization.h"
#include "roon2/intern/MoreCalls.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/SchemaData.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/PlaylistCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/SelectionCalls.h"
#include "roon2/intern/AccountCalls.h"
#include "roon2/intern/SettingsCalls.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/TestZone.h"
#include "roon2/intern/TransportCalls.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <format>
#include <netinet/in.h>
#include <set>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

using namespace loom::intern2;
using loom::base::contains;
using loom::base::fromHex;
using loom::base::Json;
using loom::base::toHex;

namespace {

Bytes defType(int typeId, const std::string &name, const std::vector<std::pair<std::string, PropType>> &members)
{
    BinaryWriter w;
    w.flexInt(typeId).string(name).flexInt(int64_t(members.size()));
    for (const auto &[mn, pt] : members)
        w.string(mn).flexInt(int(pt));
    return encodeRequest(SrvDefType, w.data(), std::nullopt);
}

void feed(ObjectGraph &g, const Bytes &bytes)
{
    FrameParser p;
    for (const Frame &f : p.push(bytes))
        g.ingest(f);
}

uint64_t refOf(const Value &v)
{
    return v.isRef() ? v.refOid() : 0;
}

Json readJsonFile(const std::string &path)
{
    const auto data = loom::base::readFile(path);
    return data ? loom::base::parseJson(*data) : Json();
}

std::vector<TypeMemberDecl> declOf(const std::string &name)
{
    std::vector<TypeMemberDecl> d;
    for (const auto &m : *structSchema(name))
        d.push_back({m.fullName, m.propType});
    return d;
}

Bytes wrap(int tid, const BinaryWriter &f)
{
    return BinaryWriter().flexLong(1).flexInt(tid).flexInt(int64_t(f.data().size())).raw(f.data()).data();
}

} // namespace

TEST_CASE(flexInt)
{
    const std::vector<std::pair<int64_t, std::string>> rows{
        {0, "00"}, {127, "7f"}, {143, "810f"} /* ref: (1<<7)|15 */, {16384, "818000"}, {-1, "8fffffff7f"}};
    for (const auto &[value, hex] : rows) {
        std::string out;
        appendFlexInt(out, value);
        CHECK_EQ(toHex(out), hex);
        BinaryReader r(out);
        CHECK_EQ(int64_t(r.integer()), value);
        CHECK(r.ok());
        CHECK(r.atEnd());
    }
}

TEST_CASE(flexLongRoundTrip)
{
    for (uint64_t v : {0ull, 1ull, 127ull, 128ull, 901ull, 0x7fffffffffffull, ~0ull}) {
        std::string out;
        appendFlexLong(out, v);
        BinaryReader r(out);
        CHECK_EQ(r.flexLong(), v);
        CHECK(r.ok());
    }
    std::string out;
    appendFlexLong(out, 901);
    CHECK_EQ(toHex(out), "8705");   // ref: oid 901 in DataList vectors
}

TEST_CASE(readerUnderrunFails)
{
    const Bytes a = fromHex("87");
    BinaryReader r(a);
    r.flexLong();
    CHECK(!r.ok());
    const Bytes b = fromHex("05414243");   // string len 5, 3 bytes
    BinaryReader s(b);
    CHECK(!s.string().has_value());
    CHECK(!s.ok());
}

TEST_CASE(framesSplitAndCoalesced)
{
    const Bytes a = encodeRequest(CmdCall, "hello", 300u);
    const Bytes b = encodeResponse(7, "x", true);
    const Bytes c = encodeRequest(SrvPushObj, std::string(200, 'z'), std::nullopt);
    const Bytes all = a + b + c;
    FrameParser p;
    std::vector<Frame> frames;
    for (size_t i = 0; i < all.size(); i += 3)
        for (Frame &f : p.push(all.mid(i, 3)))
            frames.push_back(std::move(f));
    REQUIRE(frames.size() == 3);
    CHECK_EQ(frames[0].cmd, uint8_t(CmdCall));
    CHECK_EQ(*frames[0].rid, 300u);
    CHECK_EQ(frames[0].body, Bytes("hello"));
    CHECK(frames[1].isResponse && frames[1].isFinal);
    CHECK_EQ(*frames[1].rid, 7u);
    CHECK(!frames[2].rid);
    CHECK_EQ(frames[2].body.size(), size_t(200));
}

TEST_CASE(brokerIdReordersGuidGroups)
{
    // ref: site/src/content/docs/contributing.md
    CHECK_EQ(toHex(Connection::brokerIdFromCoreId("01234567-89ab-cdef-0123-456789abcdef")), "67452301ab89efcd0123456789abcdef");
    CHECK(Connection::brokerIdFromCoreId("nope").empty());
}

TEST_CASE(objectWithMixedFields)   // ref: "decodes a type + object with mixed field types"
{
    ObjectGraph g;
    feed(g, defType(10, "Sooloos.Broker.Api.TrackLite",
                    {
                        {"Sooloos.Broker.Api.TrackLite::RoonId", PropType::NullableLong},
                        {"Sooloos.Broker.Api.TrackLite::Title", PropType::String},
                        {"Sooloos.Broker.Api.TrackLite::Album", PropType::Object},
                        {"Sooloos.Broker.Api.TrackLite::IsFavorite", PropType::Bool},
                    }));
    BinaryWriter w;
    w.flexLong(99).flexInt(10);
    w.flexInt(1).boolean(true).flexLong(12345);
    w.flexInt(2).string("Hello");
    w.flexInt(3).flexLong(7);
    w.flexInt(4).boolean(true);
    w.flexInt(0);
    feed(g, encodeRequest(SrvPushObj, w.data(), std::nullopt));
    const RoonObject *o = g.object(99);
    REQUIRE(o);
    CHECK_EQ(o->typeName, "Sooloos.Broker.Api.TrackLite");
    CHECK_EQ(o->field("RoonId").toULongLong(), 12345ull);
    CHECK_EQ(o->str("Title"), "Hello");
    CHECK_EQ(o->ref("Album"), 7ull);
    CHECK_EQ(o->field("IsFavorite").toBool(), true);
    CHECK_EQ(g.byType("TrackLite").size(), size_t(1));
    CHECK_EQ(g.byType("Lite").size(), size_t(0));
}

TEST_CASE(nullRef)   // ref
{
    ObjectGraph g;
    feed(g, defType(20, "T", {{"x", PropType::Object}}));
    feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(1).flexInt(20).flexInt(1).flexLong(0).flexInt(0).data(), std::nullopt));
    CHECK(!g.object(1)->field("x").isValid());
}

TEST_CASE(updateReplacesFields)   // official Populate(initial: false) calls Reset() first
{
    ObjectGraph g;
    feed(g, defType(21, "Cfg", {{"Cfg::AutoApply", PropType::Bool}, {"Cfg::Name", PropType::String}}));
    feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(7).flexInt(21).flexInt(1).boolean(true).flexInt(2).string("a").flexInt(0).data(),
                          std::nullopt));
    CHECK_EQ(g.object(7)->field("AutoApply").toBool(), true);
    // The Core turns AutoApply off: the update carries only the non-default Name.
    feed(g, encodeRequest(SrvUpdateObj, BinaryWriter().flexLong(7).flexInt(21).flexInt(2).string("b").flexInt(0).data(), std::nullopt));
    CHECK(g.object(7)->field("AutoApply").isValid());   // absent = the default, not unknown
    CHECK_EQ(g.object(7)->field("AutoApply").toBool(), false);
    CHECK(!g.object(7)->field("NoSuchMember").isValid());
    CHECK_EQ(g.object(7)->str("Name"), "b");
}

// Node {Next: ref}, for the two below.
static void pushNode(ObjectGraph &g, uint64_t oid, uint64_t next)
{
    feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(int64_t(oid)).flexInt(22).flexInt(1).flexLong(int64_t(next)).flexInt(0).data(), std::nullopt));
}

TEST_CASE(markingInSlices)
{
    ObjectGraph g;
    feed(g, defType(22, "Node", {{"Node::Next", PropType::Object}}));
    for (uint64_t i = 1; i <= 1000; ++i)   // 1 -> 2 -> ... -> 1000
        pushNode(g, i, i < 1000 ? i + 1 : 0);
    for (uint64_t i = 2001; i <= 2005; ++i)   // nobody refers to these
        pushNode(g, i, i == 2001 ? 2002 : 0);

    // The same answer as following everything at once.
    g.startMarking({1});
    int slices = 1;
    while (!g.mark(0))   // the time is always up
        ++slices;
    CHECK(slices > 5);
    auto dead = g.unmarked();
    REQUIRE(dead.size() == 1);
    CHECK_EQ(dead.begin()->second.size(), size_t(5));
    CHECK_EQ(g.reachableFrom({1}).size(), size_t(1000));
    CHECK_EQ(g.reachableFrom({1}, [](const RoonObject &o) { return o.oid == 10; }).size(), size_t(10));   // the leaf is in, what follows isn't

    // While it runs: 1, already passed, is pushed again and refers to 2001 now; somebody keeps 2003; 2006 is new.
    g.startMarking({1});
    CHECK(!g.mark(0));
    pushNode(g, 1, 2001);
    g.markAlso(2003);
    pushNode(g, 2006, 0);
    while (!g.mark(0)) {
    }
    dead = g.unmarked();
    REQUIRE(dead.size() == 1);
    std::vector<uint64_t> oids;
    for (const auto &r : dead.begin()->second)
        oids.push_back(r.oid);
    std::ranges::sort(oids);
    CHECK(oids == (std::vector<uint64_t>{2004, 2005}));

    // Pushed again before it was dropped: it stays.
    pushNode(g, 2004, 0);
    CHECK(g.unchanged(dead.begin()->second) == std::vector<uint64_t>{2005});
    g.forget({2005});
    CHECK(!g.object(2005) && g.object(2004));
}

TEST_CASE(packedListsKeepTheirObjects)   // Channel.Streams: the references are inside the bytes of an IList<T> member
{
    ObjectGraph g;
    feed(g, defType(22, "Node", {{"Node::Next", PropType::Object}}));
    feed(g, defType(23, "Channel", {{"System.Collections.Generic.IList<string> Channel::Keywords", PropType::LengthPrefixed},
                                    {"System.Collections.Generic.IList<Sooloos.Broker.Api.ChannelStream> Channel::Streams", PropType::LengthPrefixed}}));
    const Bytes words = BinaryWriter().flexInt(1).string("jazz").data(), streams = BinaryWriter().flexInt(2).flexLong(11).flexLong(12).data();
    feed(g, encodeRequest(SrvPushObj, BinaryWriter().flexLong(10).flexInt(23).flexInt(1).integer(int64_t(words.size())).raw(words)
                                          .flexInt(2).integer(int64_t(streams.size())).raw(streams).flexInt(0).data(), std::nullopt));
    pushNode(g, 11, 13);
    for (uint64_t i : {12, 13, 14})
        pushNode(g, i, 0);
    CHECK_EQ(g.reachableFrom({10}).size(), size_t(4));
    g.startMarking({10});
    CHECK(g.mark(UINT64_MAX));
    const auto dead = g.unmarked();
    REQUIRE(dead.size() == 1);
    REQUIRE(dead.begin()->second.size() == 1);
    CHECK_EQ(dead.begin()->second[0].oid, 14ull);
}

TEST_CASE(readLog)
{
    ObjectGraph g;
    feed(g, defType(22, "Node", {{"Node::Next", PropType::Object}}));
    pushNode(g, 1, 2);
    pushNode(g, 2, 3);   // 3 isn't here
    pushNode(g, 4, 0);
    std::vector<ObjectGraph::Read> reads, outer;
    {
        const ObjectGraph::ReadLog all(g, &outer);
        g.object(4);
        const ObjectGraph::ReadLog log(g, &reads);
        for (uint64_t oid = 1; const RoonObject *o = g.object(oid); oid = o->ref("Next")) {
        }
        g.object(1);
    }
    g.object(4);   // nobody notes this one
    CHECK_EQ(reads.size(), size_t(3));
    CHECK_EQ(outer.size(), size_t(4));   // what an inner one saw counts for the outer one
    CHECK(g.current(reads) && g.current(outer));
    pushNode(g, 4, 1);
    CHECK(g.current(reads) && !g.current(outer));
    pushNode(g, 3, 0);   // the missing one lands
    CHECK(!g.current(reads));
    // Which objects there are: that is never current.
    {
        const ObjectGraph::ReadLog log(g, &reads);
        g.byType("Node");
    }
    CHECK(!g.current(reads));
}

TEST_CASE(schemasOneByOne)   // structSchema() parses one type's text at a time: the same as parsing all of it
{
    std::map<std::string, Json> all;
    for (const std::string_view text : {schemadata::structSchemas(), schemadata::structSchemasExtra()}) {
        const Json root = loom::base::parseJson(text);
        for (const auto &[name, members] : root.items())
            if (members.is_array())
                all[name] = members;
    }
    CHECK(all.size() > 380);
    for (const auto &[name, members] : all) {
        const std::vector<StructMember> *schema = structSchema(name);
        REQUIRE(schema);
        REQUIRE(schema->size() == members.size());
        for (size_t i = 0; i < members.size(); ++i)
            CHECK((*schema)[i].fullName == loom::base::jstr(members[i][0]) && (*schema)[i].shortName == loom::base::jstr(members[i][1])
                  && (*schema)[i].propType == loom::base::jint(members[i][2]));
    }
    CHECK(!structSchema("_comment"));
    CHECK(!structSchema("Sooloos.Broker.Api.NoSuchType"));
}

TEST_CASE(inlineList)   // ParametricEqualizerSpec.Bands: flexInt(count) + inline structs
{
    ObjectGraph g;
    feed(g, defType(57, "Band", {{"Band::Type", PropType::String}, {"Band::Q", PropType::NullableDouble}}));
    BinaryWriter body;
    body.flexInt(2);
    for (const char *t : {"low_shelf", "high_pass"}) {
        BinaryWriter f;
        f.flexInt(1).string(t).flexInt(2).boolean(true).f64(1.0).flexInt(0);
        body.flexLong(1).flexInt(57).flexInt(int64_t(f.size())).raw(f.data());
    }
    const ValueList l = g.decodeInlineList(body.data());
    REQUIRE(l.size() == 2);
    CHECK_EQ(l[1].get("Type").toString(), "high_pass");
    CHECK_EQ(l[0].get("Q").toDouble(), 1.0);
}

TEST_CASE(nestedReturnValue)   // ref: Get*EditInfo pattern
{
    ObjectGraph g;
    feed(g, defType(30, "Wrapper", {{"Wrapper::Value", PropType::String}, {"Wrapper::HasEditLayer", PropType::Bool}}));
    feed(g, defType(31, "Info", {{"Info::Title", PropType::Object}}));
    BinaryWriter wb;
    wb.flexInt(1).string("Hello").flexInt(2).boolean(true).flexInt(0);
    BinaryWriter wrapper;
    wrapper.flexLong(1).flexInt(30).flexInt(int64_t(wb.size())).raw(wb.data());
    BinaryWriter ib;
    ib.flexInt(1).raw(wrapper.data()).flexInt(0);
    BinaryWriter info;
    info.flexLong(1).flexInt(31).flexInt(int64_t(ib.size())).raw(ib.data());
    const Value d = g.decodeReturnValue(info.data());
    CHECK_EQ(d.get("$type").toString(), "Info");
    const Value &t = d.get("Title");
    CHECK_EQ(t.get("$type").toString(), "Wrapper");
    CHECK_EQ(t.get("Value").toString(), "Hello");
    CHECK_EQ(t.get("HasEditLayer").toBool(), true);
}

TEST_CASE(dataListEncoding)   // ref: "count is the first value"
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("63140287058706"), std::nullopt));
    const RoonObject *o = g.object(99);
    REQUIRE(o);
    CHECK_EQ(o->count, 2);
    REQUIRE(o->items.size() == 2);
    CHECK_EQ(refOf(o->items[0]), 901ull);
    CHECK_EQ(refOf(o->items[1]), 902ull);
    feed(g, encodeRequest(SrvUpdateObj, fromHex("6314018706"), std::nullopt));
    CHECK_EQ(o->count, 1);
    CHECK_EQ(refOf(o->items[0]), 902ull);
    feed(g, encodeRequest(SrvUpdateObj, fromHex("631400"), std::nullopt));
    CHECK_EQ(o->count, 0);
    CHECK_EQ(o->items.size(), size_t(0));
}

TEST_CASE(dataListTruncated)   // ref
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("631402870587"), std::nullopt));
    CHECK_EQ(g.object(99)->count, 2);
    CHECK_EQ(g.object(99)->items.size(), size_t(1));
    ObjectGraph h;
    feed(h, defType(20, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>", {}));
    feed(h, encodeRequest(SrvPushObj, fromHex("6314"), std::nullopt));
    CHECK_EQ(h.object(99)->count, -1);
}

TEST_CASE(dataListPrimitives)   // ref
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<string>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("63140201410142"), std::nullopt));
    CHECK(g.object(99)->items == (ValueList{"A", "B"}));
    feed(g, defType(21, "Sooloos.Broker.Api.DataList<int>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("6415020102"), std::nullopt));
    CHECK(g.object(100)->items == (ValueList{1, 2}));
}

TEST_CASE(dataListInlineValues)   // ref: DataList<TopSearchResult>
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.TopSearchResult>", {}));
    feed(g, defType(21, "Sooloos.Broker.Api.TopSearchResult", {{"TopSearchResult::Album", PropType::Object}}));
    feed(g, encodeRequest(SrvPushObj, fromHex("63140101150401870500"), std::nullopt));
    const RoonObject *o = g.object(99);
    REQUIRE(o);
    CHECK_EQ(o->count, 1);
    const Value &m = o->items[0];
    CHECK_EQ(m.get("$type").toString(), "Sooloos.Broker.Api.TopSearchResult");
    CHECK_EQ(refOf(m.get("Album")), 901ull);
}

TEST_CASE(inlineDataListMember)   // AlbumLite.Labels and .Genres: [Inline] DataList<string>, against one with an object of its own
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<string>", {}));
    feed(g, defType(21, "Sooloos.Broker.Api.AlbumLite", {{"AlbumLite::Labels", PropType::Object}, {"AlbumLite::Title", PropType::String}}));
    feed(g, encodeRequest(SrvPushObj, fromHex("6315" "01" "01" "14" "05" "0201410142" "02" "0154" "00"), std::nullopt));
    const RoonObject *o = g.object(99);
    REQUIRE(o);
    CHECK(g.listItems(o->field("Labels")) == (ValueList{"A", "B"}));
    CHECK_EQ(o->str("Title"), "T");
    feed(g, encodeRequest(SrvPushObj, fromHex("6414010143"), std::nullopt));
    feed(g, encodeRequest(SrvPushObj, fromHex("6515" "01" "64" "00"), std::nullopt));
    CHECK(g.listItems(g.object(101)->field("Labels")) == (ValueList{"C"}));
    CHECK(g.listItems(g.object(101)->field("Title")).empty());
}

TEST_CASE(stubKeepsPopulatedObject)   // ref
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.AlbumLite>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("6314018705"), std::nullopt));
    feed(g, encodeRequest(SrvPushStub, fromHex("6314"), std::nullopt));
    CHECK_EQ(g.object(99)->count, 1);
    CHECK_EQ(refOf(g.object(99)->items[0]), 901ull);
}

TEST_CASE(queryHeader)   // ref
{
    ObjectGraph g;
    feed(g, defType(20, "Sooloos.Broker.Api.Query<Sooloos.Broker.Api.AlbumLite>", {}));
    feed(g, encodeRequest(SrvPushObj, fromHex("631401020087058706"), std::nullopt));
    CHECK_EQ(g.object(99)->count, 2);
    CHECK_EQ(refOf(g.object(99)->items[1]), 902ull);
}

TEST_CASE(signaturesMatchCaptures)
{
    const Json captured = readJsonFile(LOOM_TEST_DATA "/captured_signatures.json");
    REQUIRE(captured.is_array());
    std::set<std::string> set;
    for (const Json &v : captured)
        set.insert(loom::base::jstr(v));
    CHECK_EQ(set.size(), size_t(67));
    const std::string vaq = methodSignature("Library", "VirtualAlbumQuery",
                                            {"Sooid", "AlbumQueryCriteria", "VirtualQueryParameters", "ResultCallback<VirtualAlbumLiteQuery>"});
    CHECK_MSG(set.contains(vaq), vaq);
    const std::string rp = methodSignature("VirtualAlbumLiteQuery", "RetainPage", {"int", "ResultCallback"});
    CHECK_MSG(set.contains(rp), rp);
    // Playback (DuxRoon's play actions): PlayTracks as captured from the official client.
    CHECK_EQ(methodSignature("Transport", "PlayTracks",
                             {"Zone", "Sooid", "PlayParameters", "IEnumerable<TrackBase>", "ResultCallback<PlayFeedback>"}),
             "Sooloos.Broker.Api.Transport::PlayTracks(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
    CHECK_EQ(methodSignature("Queue", "GetItems", {"ResultCallback<IList<TransportItem>>"}),
             "Sooloos.Broker.Api.Queue::GetItems(Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.TransportItem>>)");
    CHECK_EQ(formatType("byte[]"), "System.Byte[]");
    CHECK_EQ(formatType("int?"), "int?");
}

// My Library > Folders: every call DuxRoon makes, against Roon.Broker.Api as the catalog
// lists it (strings copied from catalog.json), and the argument blocks it sends.
// PlayFolderItemQuery and FavoriteOrBan change things on the Core: tested here only.
TEST_CASE(folderCallsMatchCatalog)
{
    namespace f = folders;
    CHECK_EQ(methodSignature("Library", "GetFolderBrowserToplevel", f::kToplevelTypes),
             "Sooloos.Broker.Api.Library::GetFolderBrowserToplevel(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.FolderBrowserToplevel>)");
    CHECK_EQ(methodSignature("Library", "GetFolder", f::kGetFolderTypes),
             "Sooloos.Broker.Api.Library::GetFolder(System.Guid, string, Base.ResultCallback<Sooloos.Broker.Api.Folder>)");
    CHECK_EQ(methodSignature("Library", "VirtualFolderItemQuery", f::kQueryTypes),
             "Sooloos.Broker.Api.Library::VirtualFolderItemQuery(System.Sooid, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FolderItemQueryCriteria, Sooloos.Broker.Api.VirtualQueryParameters, Base.ResultCallback<Sooloos.Broker.Api.VirtualFolderItemQuery>)");
    CHECK_EQ(methodSignature("VirtualFolderItemQuery", "RetainPage", {"int", "ResultCallback"}),
             "Sooloos.Broker.Api.VirtualFolderItemQuery::RetainPage(int, Base.ResultCallback)");
    std::vector<std::string> play{"Zone", "Sooid", "PlayParameters"};
    play.insert(play.end(), f::kPlayExtraTypes.begin(), f::kPlayExtraTypes.end());
    play.push_back("ResultCallback<PlayFeedback>");
    CHECK_EQ(methodSignature("Transport", "PlayFolderItemQuery", play),
             "Sooloos.Broker.Api.Transport::PlayFolderItemQuery(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FolderItemQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
    CHECK_EQ(methodSignature("Library", "FavoriteOrBan", f::kFavoriteTypes),
             "Sooloos.Broker.Api.Library::FavoriteOrBan(System.Sooid, Sooloos.Broker.Api.Folder, Sooloos.Broker.Api.FavoriteBanState, Base.ResultCallback)");

    // GetFolder(Guid, string): the Guid's 16 bytes as the Core sent them in ContentLocation, then the path.
    const Bytes loc = fromHex("a33e10ca2ecc714facca3755f849709d");
    CHECK_EQ(toHex(f::getFolderArgs(loc, "40mP")), std::string("a33e10ca2ecc714facca3755f849709d") + "04" + toHex("40mP"));
    // FavoriteOrBan(Sooid profile, Folder ref, FavoriteBanState Favorite 1 / None 0).
    const Bytes profile = fromHex("00112233445566778899aabbccddeeff");
    const Bytes sooid = BinaryWriter().integer(16).raw(profile).data();
    CHECK_EQ(toHex(f::favoriteArgs(profile, 901, true)), toHex(sooid + fromHex("8705") + fromHex("01")));
    CHECK_EQ(toHex(f::favoriteArgs(profile, 901, false)), toHex(sooid + fromHex("8705") + fromHex("00")));

    // FolderItemQueryCriteria: an inline struct (flexLong 1 + type id + length + fields) holding
    // the Ordering struct, UiLanguage and LanguagePreferences (FolderItemFocus.ToQueryCriteria);
    // the filter only when there is one.
    Connection idle;   // never opened: DEFTYPEs go nowhere
    Remoting rem(idle);
    f::FolderQuery q;
    q.languages = {"en", "ko", "ja", ">en"};
    const Bytes crit = f::criteria(rem, q);
    CHECK_EQ(crit.at(0), char(1));
    // Ordering members 1..6: Name 1, Ascending 1, artists by first name, composers by last
    // name, compilations by album title, OriginalReleaseDate 0; VariousArtistsSortKey left out.
    CHECK(contains(toHex(crit), "010102010300040105010600" "00"));
    CHECK(contains(toHex(crit), "04" "02656e"));                                   // UiLanguage "en"
    CHECK(contains(toHex(crit), "05" + toHex(f::stringListMember(q.languages))));  // LanguagePreferences
    CHECK(toHex(f::stringListMember(q.languages)).ends_with("04" "02656e" "026b6f" "026a61" "033e656e"));
    CHECK(!contains(toHex(crit), toHex("Bonobo")));
    f::FolderQuery byLength;
    byLength.ordering = 2;      // TrackLength
    byLength.direction = 2;     // Descending
    byLength.artistsByLastName = true;
    byLength.albumDate = 1;     // ReleaseDate
    CHECK(contains(toHex(f::criteria(rem, byLength)), "010202020301040105010601" "00"));
    f::FolderQuery filter;
    filter.textFilter = " Bonobo ";
    const Bytes filtered = f::criteria(rem, filter);
    CHECK(contains(toHex(filtered), "02" "06" + toHex("Bonobo")));   // member 2, trimmed TextFilter
    // PlayFolderItemQuery's arguments after PlayParameters: the Folder ref, then those criteria.
    CHECK_EQ(toHex(f::playExtraArgs(901, crit)), "8705" + toHex(crit));
}

// Search recents (Library::GetRecents "searches" / AddRecentSearch / RemoveRecent): mutating
// calls, so they are checked here by encoding only. Expected strings are copied from the
// catalog (Roon.Broker.Api.dll via MetadataLoadContext).
TEST_CASE(recentSearchSignatures)
{
    const std::string lib = "Library";
    CHECK_EQ(methodSignature(lib, "GetRecents", {"Profile", "string", "ResultCallback<DataList<RecentItem>>"}),
             "Sooloos.Broker.Api.Library::GetRecents(Sooloos.Broker.Api.Profile, string, Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.RecentItem>>)");
    CHECK_EQ(methodSignature(lib, "AddRecentSearch", {"Profile", "string"}),
             "Sooloos.Broker.Api.Library::AddRecentSearch(Sooloos.Broker.Api.Profile, string)");
    for (const char *t : {"AlbumBase", "TrackBase", "PerformerBase", "WorkBase", "TagBase", "PlaylistBase", "Channel", "BrowserGenre"})
        CHECK_EQ(methodSignature(lib, "AddRecentSearch", {"Profile", t}),
                 std::format("Sooloos.Broker.Api.Library::AddRecentSearch(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.{})", t));
    CHECK_EQ(methodSignature(lib, "RemoveRecent", {"RecentItem"}), "Sooloos.Broker.Api.Library::RemoveRecent(Sooloos.Broker.Api.RecentItem)");
    CHECK_EQ(methodSignature(lib, "UnifiedSearch", {"SearchParameters", "ResultCallback<UnifiedSearchResults>"}),
             "Sooloos.Broker.Api.Library::UnifiedSearch(Sooloos.Broker.Api.SearchParameters, Base.ResultCallback<Sooloos.Broker.Api.UnifiedSearchResults>)");
    // AddRecentSearch(Profile, string): ref + string.
    BinaryWriter w;
    w.flexLong(41).string("kessoku band");
    CHECK_EQ(Args().ref(41).str("kessoku band").data(), w.data());
}

TEST_CASE(recentItemReencoding)
{
    // Catalog member order (RecentItem): the 1-based wire index of each member.
    const std::vector<std::string> order{"ProfileId", "RecentId", "DataType", "Type",    "Time",  "Count", "Album", "Track",
                                         "Performer", "Work",     "Channel",  "Tag",     "Playlist", "Genre", "Text", "RoonMobileRecentId"};
    const auto *schema = structSchema("Sooloos.Broker.Api.RecentItem");
    REQUIRE(schema);
    std::vector<std::string> names;
    for (const StructMember &m : *schema)
        names.push_back(m.shortName);
    CHECK(names == order);

    Connection conn;   // never connected: DEFTYPE goes nowhere
    Remoting rem(conn);
    const Bytes profile = fromHex("0104f8f025da53d0498315a4c56ec489e8");
    // A text recent, as GetRecents decoded it on her Core (RecentId above 2^63).
    const ValueMap text{{"$type", "Sooloos.Broker.Api.RecentItem"},
                        {"ProfileId", profile},
                        {"RecentId", uint64_t(11331145572057096311ULL)},
                        {"DataType", "string"},
                        {"Type", "search"},
                        {"Time", int64_t(5250998287652077412LL)},
                        {"Text", "Mitsukiyo"}};
    BinaryWriter f;
    f.flexInt(1).sooid(profile).flexInt(2).flexLong(11331145572057096311ULL).flexInt(3).string("string")
        .flexInt(4).string("search").flexInt(5).flexLong(5250998287652077412ULL).flexInt(15).string("Mitsukiyo").flexInt(0);
    BinaryWriter e;
    e.flexLong(1).flexInt(1).flexInt(int64_t(f.size())).raw(f.data());
    CHECK_EQ(toHex(rebuildStruct(rem, "Sooloos.Broker.Api.RecentItem", text)), toHex(e.data()));

    // An album recent: the AlbumLite goes back as its oid (propType 23, a ref).
    ValueMap album = text;
    album.erase("Text");
    album["DataType"] = "album";
    album["Album"] = ObjRef{12095};
    BinaryWriter fa;
    fa.flexInt(1).sooid(profile).flexInt(2).flexLong(11331145572057096311ULL).flexInt(3).string("album")
        .flexInt(4).string("search").flexInt(5).flexLong(5250998287652077412ULL).flexInt(7).flexLong(12095).flexInt(0);
    BinaryWriter ea;
    ea.flexLong(1).flexInt(1).flexInt(int64_t(fa.size())).raw(fa.data());   // same type id: DEFTYPE'd once
    CHECK_EQ(toHex(rebuildStruct(rem, "Sooloos.Broker.Api.RecentItem", album)), toHex(ea.data()));
}

// Composition pages (Library work browsers, work/composer OneBoxes, PlayWork): the signatures
// DuxRoon builds, against the reference catalog's exact strings. PlayWork is mutating and is
// verified by encoding only (never sent to her Core from a test).
TEST_CASE(workSignaturesMatchCatalog)
{
    const std::string api = "Sooloos.Broker.Api.";
    CHECK_EQ(methodSignature("Transport", "PlayWork",
                             {"Zone", "Sooid", "PlayParameters", "WorkBase", "bool", "bool", "ResultCallback<PlayFeedback>"}),
             "Sooloos.Broker.Api.Transport::PlayWork(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.PlayParameters, Sooloos.Broker.Api.WorkBase, bool, bool, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
    // WorkBase ref + includehidden=false + includeallperformances=false.
    CHECK_EQ(toHex(Args().ref(5).boolean(false).boolean(false).data()), "050000");
    CHECK_EQ(methodSignature("Library", "GetWorkLite", {"long", "ResultCallback<WorkLite>"}),
             "Sooloos.Broker.Api.Library::GetWorkLite(long, Base.ResultCallback<Sooloos.Broker.Api.WorkLite>)");
    CHECK_EQ(methodSignature("Library", "GetWork", {"WorkBase", "ResultCallback<Work>"}),
             "Sooloos.Broker.Api.Library::GetWork(Sooloos.Broker.Api.WorkBase, Base.ResultCallback<Sooloos.Broker.Api.Work>)");
    CHECK_EQ(methodSignature("Library", "BrowseWorkTracks", {"Profile", "WorkLite", "TrackBrowserSpec", "ResultCallback<WorkTracksBrowser>"}),
             "Sooloos.Broker.Api.Library::BrowseWorkTracks(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.WorkLite, Sooloos.Broker.Api.TrackBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.WorkTracksBrowser>)");
    CHECK_EQ(methodSignature("Library", "BrowseWorkAlbums", {"Profile", "WorkLite", "AlbumBrowserSpec", "ResultCallback<WorkAlbumsBrowser>"}),
             "Sooloos.Broker.Api.Library::BrowseWorkAlbums(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.WorkLite, Sooloos.Broker.Api.AlbumBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.WorkAlbumsBrowser>)");
    CHECK_EQ(methodSignature("Library", "BrowsePerformerWorks",
                             {"Profile", "PerformerLite", "WorkBrowserSpec", "ResultCallback<PerformerWorksBrowser>"}),
             "Sooloos.Broker.Api.Library::BrowsePerformerWorks(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.PerformerLite, Sooloos.Broker.Api.WorkBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.PerformerWorksBrowser>)");
    for (const char *grp : {"WorkTracksGroup", "WorkAlbumsBrowser", "PerformerWorksBrowser"})
        CHECK_EQ(methodSignature(grp, "Load", {"int", "int", "ResultCallback"}), api + grp + "::Load(int, int, Base.ResultCallback)");
    CHECK_EQ(methodSignature("Library", "GetOneBoxWorkMoreForm", {"WorkLite", "Sooid", "ResultCallback<OneBox_WorksByForm>"}),
             "Sooloos.Broker.Api.Library::GetOneBoxWorkMoreForm(Sooloos.Broker.Api.WorkLite, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.OneBox_WorksByForm>)");
    CHECK_EQ(methodSignature("Library", "GetOneBoxComposerWorksByForm",
                             {"PerformerLite", "Sooid", "ResultCallback<DataList<OneBox_WorksByForm>>"}),
             "Sooloos.Broker.Api.Library::GetOneBoxComposerWorksByForm(Sooloos.Broker.Api.PerformerLite, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.OneBox_WorksByForm>>)");
    CHECK(structSchema("Sooloos.Broker.Api.WorkBrowserSpec"));
    CHECK(structSchema("Sooloos.Broker.Api.TrackBrowserFilter"));
}

// Mutating calls the shell sends (never run against a live Core): wire signature equal to
// ref-repo/catalog.json, argument bytes equal to deep-roon's buildArgs for the same values.
TEST_CASE(shellMutations)
{
    CHECK_EQ(methodSignature("Queue", "MoveItems", {"IEnumerable<TransportItem>", "InsertionPoint", "TransportItem", "ResultCallback"}),
             "Sooloos.Broker.Api.Queue::MoveItems(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TransportItem>, Sooloos.Broker.Api.InsertionPoint, Sooloos.Broker.Api.TransportItem, Base.ResultCallback)");
    // collection: flexInt(bodyLen 3) + [flexInt(count 1) + flexLong(901) 87 05], enum Before 3, ref 905 (87 09)
    CHECK_EQ(toHex(queueMoveArgs(901, 905, true)), "03018705038709");
    CHECK_EQ(toHex(queueMoveArgs(901, 905, false)), "03018705028709");   // After 2
    CHECK_EQ(methodSignature("Playlists", "CreatePlaylist", {"Profile", "string", "string", "bool", "ResultCallback<Playlist>"}),
             "Sooloos.Broker.Api.Playlists::CreatePlaylist(Sooloos.Broker.Api.Profile, string, string, bool, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)");
    // ref 3, string "Mix" (03 4d 69 78), string "" (00), bool false (00)
    CHECK_EQ(toHex(createPlaylistArgs(3, "Mix")), "03034d69780000");
}

TEST_CASE(structSchemasLoad)
{
    const auto *sp = structSchema("Sooloos.Broker.Api.SearchParameters");
    REQUIRE(sp);
    CHECK_EQ(sp->at(0).shortName, "ProfileId");
    CHECK_EQ(sp->at(0).propType, 4);
    CHECK_EQ(structSchema("Sooloos.Broker.Api.AlbumQueryCriteria")->size(), size_t(118));
}

TEST_CASE(nullableSerialization)
{
    CHECK_EQ(toHex(serializeValue(12, Value())), "02");
    CHECK_EQ(toHex(serializeValue(12, true)), "01");
    CHECK_EQ(toHex(serializeValue(10, Value())), "00");
    CHECK_EQ(toHex(serializeValue(10, 5)), "0105");
    CHECK_EQ(toHex(serializeValue(14, Value())), "8fffffff7f");
    CHECK_EQ(toHex(serializeValue(20, "en")), "02656e");
}

TEST_CASE(swimParametersForGenre)
{
    // Roon's play_genres: PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with
    // SwimParameters {BrokerId, Priority Now, Genres, LimitToSeed, LimitToLibrary, PreplayTrackFromSeed,
    // IncludeHidden}. Encoded only, never sent.
    CHECK_EQ(methodSignature("Transport", "PlaySwim", {"Zone", "Sooid", "SwimParameters", "ResultCallback<PlayFeedback>"}),
             "Sooloos.Broker.Api.Transport::PlaySwim(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.SwimParameters, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
    Connection conn;
    Remoting rem(conn);
    BinaryWriter inner;
    inner.flexInt(1).string("Pop/Rock");
    const Bytes seed = BinaryWriter().integer(int64_t(inner.data().size())).raw(inner.data()).data();
    const Bytes broker = fromHex("00112233445566778899aabbccddeeff");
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
        const int typeId = rem.defineType("Sooloos.Broker.Api.SwimParameters", declOf("Sooloos.Broker.Api.SwimParameters"));
        return toHex(BinaryWriter().flexLong(1).flexInt(typeId).flexInt(int64_t(f.data().size())).raw(f.data()).data());
    };
    CHECK_EQ(toHex(swimParameters(rem, "Genres", seed, broker, "now", false)), expect(true, false, true, false));
    CHECK_EQ(toHex(swimParameters(rem, "Genres", seed, broker, "shuffle", false)), expect(true, true, true, false));
    CHECK_EQ(toHex(swimParameters(rem, "Genres", seed, broker, "radio", false)), expect(false, false, true, false));
    // A broker id that isn't 16 bytes is left out instead of writing a malformed Guid.
    CHECK_EQ(toHex(swimParameters(rem, "Genres", seed, Bytes("x"), "now", false)), expect(true, false, false, false));
    // Show hidden on: IncludeHidden true (RootBase.ShowHidden).
    CHECK_EQ(toHex(swimParameters(rem, "Genres", seed, broker, "now", true)), expect(true, false, true, true));
}

TEST_CASE(closedGenericSchema)
{
    // The Core's own DEFTYPE for EditOptionalRefInfo<string> / <GenreLite> (probed 2026-11-26) names
    // the closed type in every member; the open catalog type EditOptionalRef`1 is instantiated the same way.
    const auto *s = structSchema("Sooloos.Broker.Api.EditOptionalRefInfo<string>");
    REQUIRE(s);
    CHECK_EQ(s->size(), size_t(11));
    CHECK_EQ(s->at(0).fullName, "string Sooloos.Broker.Api.EditOptionalRefInfo<string>::LocalValue");
    CHECK_EQ(s->at(0).propType, 20);
    CHECK_EQ(s->at(5).fullName, "bool? Sooloos.Broker.Api.EditOptionalRefInfo<string>::PreferLocalValue");
    CHECK_EQ(s->at(5).propType, 12);
    const auto *g = structSchema("Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>");
    REQUIRE(g);
    CHECK_EQ(g->at(6).fullName,
             "Sooloos.Broker.Api.GenreLite Sooloos.Broker.Api.EditOptionalRefInfo<Sooloos.Broker.Api.GenreLite>::EditValue");
    CHECK_EQ(g->at(6).propType, 23);
    const auto *r = structSchema("Sooloos.Broker.Api.EditOptionalRef<string>");
    REQUIRE(r);
    CHECK_EQ(r->size(), size_t(5));
    CHECK_EQ(r->at(4).fullName, "string Sooloos.Broker.Api.EditOptionalRef<string>::EditValue");
    CHECK(!structSchema("Sooloos.Broker.Api.NoSuchType<string>"));
}

TEST_CASE(genreEditEncoding)
{
    // Roon's Genres editor save: Library::Edit(LibraryEdit, ResultCallback). Encoded only, never sent.
    CHECK_EQ(methodSignature("Library", "Edit", {"LibraryEdit", "ResultCallback"}),
             "Sooloos.Broker.Api.Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)");
    CHECK_EQ(methodSignature("Library", "GetGenreEditInfo", {"string", "ResultCallback<GenreEditInfo>"}),
             "Sooloos.Broker.Api.Library::GetGenreEditInfo(string, Base.ResultCallback<Sooloos.Broker.Api.GenreEditInfo>)");
    Connection conn;
    Remoting rem(conn);
    auto typeId = [&](const std::string &name) { return rem.defineType(name, declOf(name)); };
    // Parent: custom, set to GenreLite @459. Description: back to metadata.
    const OptionalRefSave parent{true, true, Value(uint64_t(459))};
    const OptionalRefSave desc{true, false, Value()};
    const Bytes got = libraryGenreEdit(rem, "House", parent, desc);

    BinaryWriter pf;   // EditOptionalRef<GenreLite>: 1 ClearBaseValue bool?, 2 ClearEdits, 3 PreferLocalValue bool?, 5 EditValue
    pf.flexInt(2).boolean(true).flexInt(5).flexLong(459).flexInt(1).optionalBoolean(true).flexInt(0);
    BinaryWriter df;
    df.flexInt(3).optionalBoolean(false).flexInt(2).boolean(true).flexInt(0);
    BinaryWriter ge;   // GenreEdit: 1 Genre, 2 Parent, 3 Description
    ge.flexInt(1).string("House")
        .flexInt(2).raw(wrap(typeId("Sooloos.Broker.Api.EditOptionalRef<Sooloos.Broker.Api.GenreLite>"), pf))
        .flexInt(3).raw(wrap(typeId("Sooloos.Broker.Api.EditOptionalRef<string>"), df)).flexInt(0);
    BinaryWriter inner;
    inner.flexInt(1).raw(wrap(typeId("Sooloos.Broker.Api.GenreEdit"), ge));
    BinaryWriter le;   // LibraryEdit: 6 Genres
    le.flexInt(6).integer(int64_t(inner.data().size())).raw(inner.data()).flexInt(0);
    CHECK_EQ(toHex(got), toHex(wrap(typeId("Sooloos.Broker.Api.LibraryEdit"), le)));

    // An unchanged unit is an empty struct (nothing for the Core to apply).
    const Bytes same = editOptionalRef(rem, "string", OptionalRefSave{});
    CHECK_EQ(toHex(same), toHex(wrap(typeId("Sooloos.Broker.Api.EditOptionalRef<string>"), BinaryWriter().flexInt(0))));
}

TEST_CASE(dryRunReadList)
{
    // --dry-run lets reads through and stops everything else, unknown names included.
    for (const char *m : {"GetGenre", "GetGenreEditInfo", "GetAllTagLites", "GetToplevelGenres", "GetOneBoxGenreNewReleases",
                          "BrowsePerformerAlbums", "VirtualAlbumQuery", "UnifiedSearch", "UnifiedAutocomplete", "GetAlbumEditInfo",
                          "GetArtistDrops", "BrowseChannels", "RetainPage", "ReleasePage", "Dispose", "Load", "SelectAll", "SelectNone",
                          "GetSelected"})
        CHECK_MSG(Session::isReadOnlyMethod(m), m);
    for (const char *m : {"PlaySwim", "PlayAlbum", "PlayAlbumQuery", "EditTag", "CreateTag", "Edit", "FavoriteOrBan", "SetListenLaterState",
                          "DeleteHistory", "MoveHistory", "ReScan", "ReIdentify", "ReAnalyze", "SetProfileRating", "Commit", "Abort",
                          "PerformMaintenance", "EditSettings", "CreateOrEdit", "Feedback", "StartImmediateBackupNow",
                          "PlayFromHere", "RemoveAll", "SetSleepTimer", "Transfer", "Get", "Getaway", "LoadAll", "Something"})
        CHECK_MSG(!Session::isReadOnlyMethod(m), m);
}

TEST_CASE(testZoneGuard)
{
    // Two zones of one output each, "Loom Test" (100) and hers (200); profiles 5 "Loom Test Profile" and 6 "Home".
    ObjectGraph g;
    const std::string api = "Sooloos.Broker.Api.";
    auto type = [&](int id, const std::string &name, const std::vector<std::pair<std::string, PropType>> &m) {
        std::vector<std::pair<std::string, PropType>> full;
        for (const auto &[n, t] : m)
            full.emplace_back(api + name + "::" + n, t);
        feed(g, defType(id, api + name, full));
    };
    type(10, "Zone", {{"Name", PropType::String}, {"Endpoints", PropType::Object}, {"Queue", PropType::Object}, {"Swim", PropType::Object}});
    type(11, "Endpoint", {{"Name", PropType::String}, {"Device", PropType::Object}});
    type(12, "AudioDevice", {{"CommonConfig", PropType::Object}});
    type(13, "Profile", {{"ProfileId", PropType::Sooid}, {"Name", PropType::String}});
    type(14, "DspConfig", {{"Item", PropType::Object}, {"Presets", PropType::Object}});
    type(15, "CrossfeedItem", {{"Next", PropType::Object}});
    type(16, "DspPresets", {{"Item", PropType::Object}});
    type(18, "SpeakerSetupRule", {{"DistanceCm", PropType::Double}});
    feed(g, defType(17, "Sooloos.Broker.DataList<Sooloos.Broker.Api.Endpoint>", {}));
    auto push = [&](const BinaryWriter &w) { feed(g, encodeRequest(SrvPushObj, w.data(), std::nullopt)); };
    const Bytes mine = fromHex("0104f8f025da53d0498315a4c56ec489e8"), hers = fromHex("0104f8f025da53d0498315a4c56ec489e9");
    auto zone = [&](uint64_t oid, const std::string &name, const std::vector<uint64_t> &eps) {
        push(BinaryWriter().flexLong(oid).flexInt(10).flexInt(1).string(name).flexInt(2).flexLong(oid + 1).flexInt(3).flexLong(oid + 2).flexInt(4).flexLong(oid + 3).flexInt(0));
        BinaryWriter l;
        l.flexLong(oid + 1).flexInt(17).flexInt(int64_t(eps.size()));
        for (uint64_t e : eps)
            l.flexLong(e);
        push(l);
    };
    auto endpoint = [&](uint64_t oid, const std::string &name) {
        push(BinaryWriter().flexLong(oid).flexInt(11).flexInt(1).string(name).flexInt(2).flexLong(oid + 1).flexInt(0));
        push(BinaryWriter().flexLong(oid + 1).flexInt(12).flexInt(1).flexLong(oid + 2).flexInt(0));
    };
    endpoint(110, "Loom Test");
    endpoint(210, "Desk");
    zone(100, "", {110});
    zone(200, "", {210});
    push(BinaryWriter().flexLong(5).flexInt(13).flexInt(1).sooid(mine).flexInt(2).string("Loom Test Profile").flexInt(0));
    push(BinaryWriter().flexLong(6).flexInt(13).flexInt(1).sooid(hers).flexInt(2).string("Home").flexInt(0));
    push(BinaryWriter().flexLong(120).flexInt(14).flexInt(1).flexLong(121).flexInt(2).flexLong(122).flexInt(0));
    push(BinaryWriter().flexLong(121).flexInt(15).flexInt(1).flexLong(123).flexInt(0));
    push(BinaryWriter().flexLong(123).flexInt(18).flexInt(0));
    push(BinaryWriter().flexLong(223).flexInt(18).flexInt(0));
    push(BinaryWriter().flexLong(122).flexInt(16).flexInt(1).flexLong(221).flexInt(0));
    push(BinaryWriter().flexLong(221).flexInt(15).flexInt(0));
    REQUIRE(g.resolveItems(g.object(101)).size() == 1);

    TestZone t{"Loom Test"};
    CHECK_EQ(t.zone(g), uint64_t(100));
    CHECK_EQ(t.deviceConfig(g), uint64_t(112));
    CHECK_EQ(TestZone{}.zone(g), uint64_t(0));
    CHECK_EQ(TestZone{"Nowhere"}.zone(g), uint64_t(0));
    auto ok = [&](uint64_t oid, const Call &c, const Bytes &profile) { return t.allows(g, profile, oid, c.service, c.method, c.types, c.args); };
    CHECK(ok(100, calls::zonePlayPause(), mine));
    CHECK(!ok(200, calls::zonePlayPause(), mine));
    CHECK(!ok(0, calls::zonePlayPause(), mine));
    CHECK(ok(110, calls::endpointSetVolumeDouble(20), mine));
    CHECK(!ok(210, calls::endpointSetVolumeDouble(20), mine));
    CHECK(!ok(110, calls::endpointSetName("x"), mine));
    CHECK(ok(102, calls::queuePlay(9), mine));
    CHECK(!ok(202, calls::queuePlay(9), mine));
    // Two zones in one call, whichever comes first, and groups.
    CHECK(!ok(77, calls::transportTransfer(100, 200), mine));
    CHECK(!ok(77, calls::transportTransfer(200, 100), mine));
    CHECK(!ok(77, calls::transportLinkEndpoints(100, {210}), mine));
    CHECK(!ok(77, calls::transportUnlinkEndpoints({110}), mine));
    // Plays: the zone and the profile both have to be the test's; no radio.
    const std::vector<std::string> play{"Zone", "Sooid", "PlayParameters", "AlbumBase", "bool", "bool", "ResultCallback<PlayFeedback>"};
    CHECK(t.allows(g, mine, 77, "Transport", "PlayAlbum", play, Args().ref(100).data()));
    CHECK(!t.allows(g, mine, 77, "Transport", "PlayAlbum", play, Args().ref(200).data()));
    CHECK(!t.allows(g, hers, 77, "Transport", "PlayAlbum", play, Args().ref(100).data()));
    CHECK(!t.allows(g, {}, 77, "Transport", "PlayAlbum", play, Args().ref(100).data()));
    CHECK(!t.allows(g, mine, 77, "Transport", "PlayAlbum", play, {}));
    CHECK(!t.allows(g, mine, 77, "Transport", "PlaySwim", play, Args().ref(100).data()));
    CHECK(t.allows(g, mine, 100, "Zone", "SetAutoSwim", {"bool"}, Args().boolean(false).data()));
    CHECK(!t.allows(g, mine, 100, "Zone", "SetAutoSwim", {"bool"}, Args().boolean(true).data()));
    // The library and the settings stay closed.
    for (const char *m : {"DeleteAlbums", "EditTag", "FavoriteOrBan"})
        CHECK_MSG(!t.allows(g, mine, 100, "Library", m, {"Zone"}, Args().ref(100).data()), m);
    // MUSE: only once its device was asked for the config, only that config and its filters, never the presets.
    CHECK(!t.allows(g, mine, 120, "DspConfig", "SetEnabled", {"bool"}, {}));
    t.dspConfig = 120;
    t.dspDevice = 112;
    CHECK(t.allows(g, mine, 120, "DspConfig", "SetEnabled", {"bool"}, {}));
    CHECK(!t.allows(g, mine, 120, "DspConfig", "SaveToActivePreset", {}, {}));
    CHECK(t.allows(g, mine, 121, "CrossfeedItem", "SetLevel", {"int"}, {}));
    CHECK(!t.allows(g, mine, 221, "CrossfeedItem", "SetLevel", {"int"}, {}));   // only the presets lead there
    CHECK(!t.allows(g, mine, 122, "DspPresets", "Save", {}, {}));
    CHECK(t.allows(g, mine, 123, "SpeakerSetupRule", "SetDistanceCm", {"double"}, {}));
    CHECK(!t.allows(g, mine, 223, "SpeakerSetupRule", "SetDistanceCm", {"double"}, {}));   // another zone's speaker
    t.dspDevice = 212;
    CHECK(!t.allows(g, mine, 120, "DspConfig", "SetEnabled", {"bool"}, {}));
    t.dspDevice = 112;
    // The settings of its device can be opened, changed, saved and closed; what product it is can not be changed.
    const Call open = calls::beginSetupPlain("AudioDevice"), save = calls::setupCommit(), close = calls::setupAbort();
    CHECK(ok(111, open, mine));
    CHECK(!ok(211, open, mine));
    CHECK(!ok(130, close, mine));
    CHECK(!ok(130, save, mine));
    t.setup = 130;
    CHECK(ok(130, close, mine));
    CHECK(!ok(230, close, mine));
    CHECK(ok(130, save, mine));
    CHECK(!ok(230, save, mine));
    CHECK(t.allows(g, mine, 130, "AudioDeviceSetup", "SetIsPrivate", {"bool"}, {}));
    CHECK(!t.allows(g, mine, 230, "AudioDeviceSetup", "SetIsPrivate", {"bool"}, {}));
    CHECK(!ok(130, calls::setupSetProduct(5), mine));
    CHECK(!ok(130, calls::setupSetBridgedProduct(5), mine));
    // Grouped with another output: nothing goes out. The same for two zones of that name.
    zone(100, "", {110, 210});
    CHECK(!ok(100, calls::zonePlayPause(), mine));
    zone(100, "", {110});
    CHECK(ok(100, calls::zonePlayPause(), mine));
    zone(200, "Loom Test", {210});
    CHECK(!ok(100, calls::zonePlayPause(), mine));
    CHECK(!ok(200, calls::zonePlayPause(), mine));
}

// The parity batches 4 to 6 (PageCalls.h): signatures exactly as the client's TypeDirectory.cs has them, argument bytes as the
// client's Roon.Broker.Api.Remote proxies write them (RemotingUtils: BeginLengthPrefix + count + items, a char as an integer,
// a ByRef object as its oid). None of the mutations here was ever sent to a real Core while testing.
TEST_CASE(pageCallsMatchCatalog)
{
    const Json doc = readJsonFile(LOOM_TEST_DATA "/catalog_page_signatures.json");
    std::set<std::string> catalog;
    for (const Json &v : loom::base::jget(doc, "signatures"))
        catalog.insert(loom::base::jstr(v));
    CHECK(catalog.size() > 30);
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const Bytes prof = fromHex("00112233445566778899aabbccddeeff");
    const Bytes folder = fromHex("0102030405060708090a0b0c0d0e0f1011");
    const Bytes dest = fromHex("01aabbccddeeff00112233445566778899");
    const std::vector<Call> all{
        alphaNavNextChars("VirtualAlbumLiteQuery", "ab"), alphaNavIndexOf("VirtualAlbumLiteQuery", "ab"),
        alphaIndexOf("VirtualAlbumLiteQuery", "1990/01", 0), numericIndexOf("VirtualAlbumLiteQuery", 5),
        alphaIndexOf("VirtualTrackLiteQuery", "x", 1), alphaIndexOf("VirtualHistoryPlayQuery", "2020/01", 0),
        alphaNavNextChars("VirtualPerformerLiteQuery", "a"), numericIndexOf("VirtualWorkLiteQuery", 3),
        dismissRecommendations("NewReleasesForYou", {901}), getRecentsV2(7, "played", {"en"}),
        getNewReleasesForYouLocalized(prof, "Wikipedia:en"), getOneBoxGenresForYou(prof), getOneBoxRecommendedPerformers(prof, {"en"}),
        profileListeningDetails(3, 9), getMix(prof, {"en"}), streamingAlbum("Tidal", 5),
        streamingAlbum("Qobuz", 5), favoriteOrBanFolder(prof, 901, FavBan::Ban), favoriteOrBanOne(prof, "AlbumBase", 901, FavBan::Ban),
        getPlaylistFolder(folder), moveFolder(folder, dest), updatePlaylist(rem, 50, {{"ClearCoverImage", Value(true)}}),
        addImage(Bytes("png")), commitImprovements({901}), checkDuplicate(rem, 50, "media", {1523250})};
    for (const Call &c : all)
        CHECK_MSG(catalog.contains(c.signature()), c.signature());

    // AlphaNavPrefix("Ab"): lower-cased, one IList<char> { c } per character: list(2) of list(1) of integer(char).
    CHECK_EQ(toHex(alphaNavNextChars("VirtualAlbumLiteQuery", "Ab").args), "07" "02" "020161" "020162");
    CHECK_EQ(toHex(alphaNavIndexOf("VirtualAlbumLiteQuery", "").args), "0100");
    // A character outside the BMP goes as its two UTF-16 units (C# chars): U+1F3B5 = D83C DFB5.
    CHECK_EQ(alphaNavPrefix("\xF0\x9F\x8E\xB5"),
             Args().collection({Args().collection({BinaryWriter().integer(0xD83C).data()}).data(),
                                Args().collection({BinaryWriter().integer(0xDFB5).data()}).data()}).data());
    // AlphaIndexOf(string, AlphaIndexOfMode FirstGreaterThanOrEqual 0 | FirstPrefixMatch 1); NumericIndexOf(int).
    CHECK_EQ(alphaIndexOf("VirtualAlbumLiteQuery", "x", 1).args, Args().str("x").enumValue(1).data());
    CHECK_EQ(toHex(numericIndexOf("VirtualAlbumLiteQuery", 5).args), "05");
    // DismissRecommendations: str(rectype) + list(1) of ref(901 = 0x8705) (Library proxy: PutObject per item).
    CHECK_EQ(dismissRecommendations("NewReleasesForYou", {901}).args, Args().str("NewReleasesForYou").data() + fromHex("03018705"));
    // GetRecentsv2: ref(profile) + str(type) + list of str.
    CHECK_EQ(toHex(getRecentsV2(7, "played", {"en"}).args), "07" "06706c61796564" "04" "01" "02656e");
    CHECK_EQ(toHex(profileListeningDetails(3, 9).args), "030a");   // through day 9
    CHECK_EQ(moveFolder(folder, dest).args, Args().sooid(folder).sooid(dest).data());
    CHECK_EQ(toHex(commitImprovements({901}).args), "03018705");
    CHECK_EQ(favoriteOrBanFolder(prof, 901, FavBan::Ban).args, Args().sooid(prof).data() + fromHex("8705" "02"));
    // UpdatePlaylist: ref(playlist) + the PlaylistParameters struct with only ClearCoverImage (member 9, bool) or CoverImageId
    // (member 8, long?): never an empty struct (both members are in the compiled schema).
    {
        const Bytes clear = updatePlaylist(rem, 50, {{"ClearCoverImage", Value(true)}}).args;
        CHECK_EQ(clear.substr(0, 1), Bytes(fromHex("32")));
        CHECK_EQ(clear.substr(1), buildStruct(rem, "Sooloos.Broker.Api.PlaylistParameters", {{"ClearCoverImage", Value(true)}}));
        CHECK(contains(toHex(clear), "0901" "00"));   // member 9 = true, then the end marker
        const Bytes cover = updatePlaylist(rem, 50, {{"CoverImageId", Value(uint64_t(77))}}).args;
        CHECK(contains(toHex(cover), "08" "01" "4d" "00"));   // member 8: has-value true, flexLong 77, end
    }
    // CheckDuplicate: the Playlist member (1) as an object ref, MediaIds (2) as a list of longs.
    CHECK(contains(toHex(checkDuplicate(rem, 50, "media", {1523250}).args), "0132"));
    // Images::AddImage(byte[]): a length-prefixed byte array (the Images proxy's WriteBytes).
    CHECK_EQ(addImage(Bytes("png")).args, Args().bytes("png").data());
    // The mutations never pass as read-only in a dry run (Session::isReadOnlyMethod).
    for (const char *m : {"DismissRecommendations", "MoveFolder", "UpdatePlaylist", "CommitImprovements", "AddImage", "FavoriteOrBan"})
        CHECK_MSG(!Session::isReadOnlyMethod(m), m);
}

// Every ⋯-menu / queue mutation DuxRoon sends: signature exactly as Roon.Broker.Api's catalog
// has it, argument bytes as deep-roon's working calls (or the official client's call site) build them.
TEST_CASE(menuCallsMatchCatalog)
{
    const Json doc = readJsonFile(LOOM_TEST_DATA "/catalog_menu_signatures.json");
    std::set<std::string> catalog;
    for (const Json &v : loom::base::jget(doc, "signatures"))
        catalog.insert(loom::base::jstr(v));
    CHECK(catalog.size() > 40);
    using namespace calls;
    const Bytes prof = fromHex("00112233445566778899aabbccddeeff");
    const Bytes link = fromHex("0105");   // stand-in for an inline *Link struct
    const std::vector<Call> all{
        queueMove({901}, Insertion::Before, 902), queuePlay(901),
        favoriteOrBan(prof, "TrackBase", {link}, FavBan::Ban),
        favoriteOrBan(prof, "AlbumBase", {link}, FavBan::Ban),
        favoriteOrBan(prof, "PerformerBase", {link}, FavBan::Ban),
        addToLibrary(7, "TrackBase", 901), addToLibrary(7, "AlbumBase", 901),
        setListenLater(prof, "PerformerBase", 901, 1),
        playlistAddMedia(50, {1523250}), playlistAddAlbums(50, {901}), playlistAddPerformers(50, {901}),
        playlistAddPlaylists(7, 50, {51}), playlistCreate(7, "x", {1523250}),
        playlistRemoveItems(50, {901}), playlistRename(50, "x"), playlistDelete(50),
        playlistCopy(7, "x", 50), extendedTrackInfo({901})};
    for (const Call &c : all)
        CHECK_MSG(catalog.contains(c.signature()), c.signature());
    // No-callback methods go out without a reply id.
    CHECK(!queuePlay(1).reply && !addToLibrary(1, "TrackBase", 2).reply && !playlistRemoveItems(1, {2}).reply);
    CHECK(queueMove({1}, Insertion::End, 0).reply && playlistAddMedia(1, {2}).reply);

    // deep-roon queueMove: collection([ref(oid)]) + enum(point) + ref(rel). 901 = 0x8705.
    CHECK_EQ(toHex(queueMove({901}, Insertion::Before, 902).args), "03018705" "03" "8706");
    CHECK_EQ(toHex(queueMove({901}, Insertion::End, 0).args), "03018705" "01" "00");
    // deep-roon playlist add: ref(playlist) + collection(long ids) + enum(End=1) + ref(null).
    // 1523250 as flexLong = 0xdcfc32 (7-bit groups, high first).
    std::string id;
    appendFlexLong(id, 1523250);
    CHECK_EQ(toHex(playlistAddMedia(50, {1523250}).args),
             std::string("32") + std::format("{:02x}", 1 + id.size()) + "01" + toHex(id) + "01" "00");
    // deep-roon playlistCreate: ref(profile) + str(name) + str("") + bool(false) + collection(long ids).
    CHECK_EQ(toHex(playlistCreate(7, "x", {5}).args), "07" "0178" "00" "00" "0201" "05");
    // deep-roon playlist rename: ref + str + bool(false).
    CHECK_EQ(toHex(playlistRename(50, "x").args), "32" "0178" "00");
    // deep-roon playlist remove: ref(playlist) + collection([ref(item)]).
    CHECK_EQ(toHex(playlistRemoveItems(50, {901}).args), "32" "03018705");
    // deep-roon favorite: sooid + collection([link struct]) + enum(state); Ban = 2.
    CHECK_EQ(favoriteOrBan(prof, "TrackBase", {link}, FavBan::Ban).args, Args().sooid(prof).data() + fromHex("03010105" "02"));
    // deep-roon listenLaterSet: sooid + ref + enum.
    CHECK_EQ(setListenLater(prof, "PerformerBase", 901, 1).args, Args().sooid(prof).data() + fromHex("8705" "01"));
    // Official client (RootBase.method_add_to_library): AddToLibrary(current Profile, TrackBase).
    CHECK_EQ(toHex(addToLibrary(7, "TrackBase", 901).args), "07" "8705");
    // Official client Playlists.cs Copy: (profile, name, null description, overwrite, playlist).
    CHECK_EQ(playlistCopy(7, "x", 50).args, Args().ref(7).str("x").nullStr().boolean(false).ref(50).data());
}

// The selection bar's calls (SelectionCalls.h): signatures exactly as the client's TypeDirectory.cs has them, list
// arguments as the client adapter writes IEnumerable / IList (collection of refs), the merge mappings as Roon's
// Library.method_merge_performers / merge_works fill them.
TEST_CASE(selectionCallsMatchCatalog)
{
    using namespace calls;
    const Bytes prof = fromHex("00112233445566778899aabbccddeeff");
    CHECK_EQ(setListenLaterList(prof, "AlbumBase", {901, 902}, 1).signature(),
             "Sooloos.Broker.Api.Library::SetListenLaterState(System.Sooid, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.AlbumBase>, "
             "Sooloos.Broker.Api.ListenLaterState, Base.ResultCallback)");
    // sooid + collection(2 refs: 901 = 8705, 902 = 8706) + enum(Pending = 1)
    CHECK_EQ(setListenLaterList(prof, "AlbumBase", {901, 902}, 1).args, Args().sooid(prof).data() + fromHex("0502" "8705" "8706" "01"));
    CHECK_EQ(addToLibraryList(7, "TrackBase", {901}).signature(),
             "Sooloos.Broker.Api.Library::AddToLibrary(Sooloos.Broker.Api.Profile, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>)");
    CHECK(!addToLibraryList(7, "TrackBase", {901}).reply);
    CHECK_EQ(toHex(addToLibraryList(7, "TrackBase", {901}).args), "07" "03018705");
    CHECK_EQ(getPerformerLites({901}).signature(),
             "Sooloos.Broker.Api.Library::GetPerformerLites(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.PerformerBase>, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.PerformerLite>>)");
    CHECK_EQ(getWorkLites({901}).signature(),
             "Sooloos.Broker.Api.Library::GetWorkLites(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.WorkBase>, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.WorkLite>>)");
    CHECK_EQ(deleteTags({901, 902}).signature(),
             "Sooloos.Broker.Api.Library::DeleteTags(System.Collections.Generic.IList<Sooloos.Broker.Api.TagBase>, Base.ResultCallback)");
    CHECK_EQ(toHex(deleteTags({901, 902}).args), "0502" "8705" "8706");
    CHECK_EQ(getTrackEditInfoList({901}).signature(),
             "Sooloos.Broker.Api.Library::GetTrackEditInfo(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.TrackEditInfo>>)");
    CHECK_EQ(getAlbumEditInfoList({901}).signature(),
             "Sooloos.Broker.Api.Library::GetAlbumEditInfo(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.AlbumBase>, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.AlbumEditInfo>>)");
    CHECK_EQ(selectionBatch("album"), size_t(10));
    CHECK_EQ(selectionBatch("artist"), size_t(10));
    CHECK_EQ(selectionBatch("work"), size_t(50));
    CHECK_EQ(selectionBatch("track"), size_t(100));

    Connection conn;
    Remoting rem(conn);
    CHECK_EQ(getMultiAlbumEditInfo(rem, {901}, {"en"}).signature(),
             "Sooloos.Broker.Api.Library::GetMultiAlbumEditInfo(Sooloos.Broker.Api.AlbumEditInfoParameters, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.AlbumEditInfo>>)");
    const Call m = mergePerformers(rem, {902, 901, 903, 903}, 901);
    CHECK_EQ(m.signature(), "Sooloos.Broker.Api.Library::EditPerformerMappings(Sooloos.Broker.Api.PerformerMappingEdit, Base.ResultCallback)");
    // One PerformerMapping per other performer, duplicates dropped, in the selection's order: Source (member 1), Target (member 2).
    const std::string mh = toHex(m.args);
    CHECK(contains(mh, "018706028705"));
    CHECK(contains(mh, "018707028705"));
    CHECK(mh.find("018706028705") < mh.find("018707028705"));
    CHECK(mh.find("018707028705") == mh.rfind("018707028705"));
    CHECK(!contains(mh, "018705028705"));
    CHECK_EQ(mergeWorks(rem, {902, 901}, 901).signature(),
             "Sooloos.Broker.Api.Library::EditWorkMappings(Sooloos.Broker.Api.WorkMappingEdit, Base.ResultCallback)");
}

// Roon's QueueMovePlanner.ToDrop for a single dragged row.
TEST_CASE(queueDropPlan)
{
    // 6 items, item 2 playing.
    CHECK(!planQueueDrop(6, 2, 2, 5));                 // the playing item can't move
    CHECK(!planQueueDrop(6, 2, 4, 4));                 // dropped on itself
    CHECK(!planQueueDrop(6, 2, 4, 5));                 // right before the next one: already there
    auto p = planQueueDrop(6, 2, 5, 3);                // last item up, before item 3
    CHECK(p && p->where == Insertion::Before && p->anchorIndex == 3);
    p = planQueueDrop(6, 2, 3, 6);                     // to the end
    CHECK(p && p->where == Insertion::End && p->anchorIndex == -1);
    CHECK(!planQueueDrop(6, 2, 5, 6));                 // last stays last
    p = planQueueDrop(6, 2, 3, 5);                     // down one: before item 5
    CHECK(p && p->where == Insertion::Before && p->anchorIndex == 5);
    p = planQueueDrop(6, 2, 4, 0);                     // into the played part (Roon allows it)
    CHECK(p && p->where == Insertion::Before && p->anchorIndex == 0);
}

// Playlist edits: never sent to her Core while testing, so they are checked here, byte
// for byte. Signatures are the catalog's (scratchpad ref-repo/catalog.json) verbatim;
// argument bytes were computed by hand (scratchpad: independent python encoder).
TEST_CASE(playlistEditEncoding)
{
    const auto sig = [](const PlaylistCall &c) { return methodSignature("Playlists", c.method, c.paramTypes); };
    Connection conn;               // never opened: Remoting's DEFTYPE goes nowhere
    Remoting remoting(conn);
    const Bytes folder = fromHex("0a01db43bd2f2833144591b53303e447c95c");
    const PlaylistCall create = createPlaylistCall(remoting, 98, "Songs for 夜", folder);
    CHECK_EQ(sig(create),
             "Sooloos.Broker.Api.Playlists::CreatePlaylistFromParameters(Sooloos.Broker.Api.PlaylistParameters, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)");
    // flexLong(1) inline struct, type id 1 (first DEFTYPE), body 0x26 bytes:
    // field 2 Profile = ref 98, field 3 Name, field 5 PlaylistFolderId = sooid, end 0.
    CHECK_EQ(toHex(create.args), "0101260262030d536f6e677320666f7220e5a49c05120a01db43bd2f2833144591b53303e447c95c00");
    const auto *pp = structSchema("Sooloos.Broker.Api.PlaylistParameters");
    REQUIRE(pp);
    // catalog: PlaylistId, Profile, Name, Description, PlaylistFolderId, AlbumCriteria, TrackCriteria, and (struct-schemas-extra.json,
    // TypeDirectory.cs:8127-8128) CoverImageId, ClearCoverImage.
    CHECK_EQ(pp->size(), size_t(9));
    CHECK_EQ(pp->at(1).shortName, "Profile");
    CHECK_EQ(pp->at(1).propType, 23);
    CHECK_EQ(pp->at(2).shortName, "Name");
    CHECK_EQ(pp->at(4).shortName, "PlaylistFolderId");
    CHECK_EQ(pp->at(4).propType, 14);

    const PlaylistCall rename = renamePlaylistCall(25924, "ドライブ用");
    CHECK_EQ(sig(rename), "Sooloos.Broker.Api.Playlists::Rename(Sooloos.Broker.Api.Playlist, string, Base.ResultCallback)");
    CHECK_EQ(toHex(rename.args), "81ca440fe38389e383a9e382a4e38396e794a8");

    const PlaylistCall del = deletePlaylistCall(25924);
    CHECK_EQ(sig(del), "Sooloos.Broker.Api.Playlists::Delete(Sooloos.Broker.Api.Playlist, Base.ResultCallback)");
    CHECK_EQ(toHex(del.args), "81ca44");
}

TEST_CASE(refCollectionFraming)
{
    // flexInt(bodyLen) + flexInt(count) + flexLong elements
    CHECK_EQ(toHex(Args().refCollection({901, 2}).data()), "0402870502");
}

TEST_CASE(soodRoundTrip)
{
    using loom::roon2::Sood;
    const Bytes q = Sood::buildQuery("t1");
    CHECK(q.starts_with("SOOD\x02Q"));
    Bytes reply("SOOD\x02R");
    auto prop = [&](const std::string &n, const std::string &v) {
        reply += char(n.size());
        reply += n;
        reply += char(v.size() >> 8);
        reply += char(v.size() & 0xff);
        reply += v;
    };
    prop("service_id", "00720724-5143-4a9b-abac-0e50cba674bb");
    prop("http_port", "9330");
    reply += char(4);
    reply += "null";
    reply += char(0xff);
    reply += char(0xff);
    const auto props = Sood::parseReply(reply);
    REQUIRE(props);
    CHECK_EQ(loom::base::jstr(*props, "http_port"), "9330");
    CHECK(loom::base::jhas(*props, "null"));
    CHECK(!Sood::parseReply(Bytes("SOOD\x02R\x05" "ab")));
}

// ProfileData<bool> / ProfileData<PlayInfo> in the client's layout (ProfileData_*_CustomValue).
TEST_CASE(profileData)
{
    const Bytes me = fromHex("8c3f0104f8f025da53d0498315a4c56ec489e8");
    const Bytes other = fromHex("0102030405060708090a0b0c0d0e0f1011");
    CHECK_EQ(profileFlag(Value(Bytes(1, '\0')), me), false);          // n = 0: the "0x00" blob
    BinaryWriter fav;
    fav.integer(2).sooid(other).boolean(false).sooid(me).boolean(true);
    CHECK_EQ(profileFlag(Value(fav.data()), me), true);
    CHECK_EQ(profileFlag(Value(fav.data()), Bytes("nobody")), false);
    BinaryWriter notFav;
    notFav.integer(1).sooid(me).boolean(false);
    CHECK_EQ(profileFlag(Value(notFav.data()), me), false);
    BinaryWriter plays;
    plays.integer(1).sooid(me).flexLong(5250825957023909966ULL).integer(24);
    CHECK_EQ(playCountFor(plays.data(), me), 24);
    CHECK_EQ(playCountFor(plays.data(), other), 0);
}

TEST_CASE(generalPrefs)
{
    // Settings > General > Streaming content: the exact catalog signatures
    // (Library::SetPreferEditedVersions / SetMqaPreference); encoded only, never sent live.
    const auto edited = corePrefCall("preferEdited", true);
    REQUIRE(edited);
    CHECK_EQ(methodSignature("Library", edited->method, edited->types),
             "Sooloos.Broker.Api.Library::SetPreferEditedVersions(bool, Base.ResultCallback)");
    CHECK_EQ(toHex(edited->args), "01");
    CHECK_EQ(toHex(corePrefCall("preferEdited", false)->args), "00");
    const auto mqa = corePrefCall("mqa", "ReallyAvoid");
    REQUIRE(mqa);
    CHECK_EQ(methodSignature("Library", mqa->method, mqa->types), "Sooloos.Broker.Api.Library::SetMqaPreference(string, Base.ResultCallback)");
    CHECK_EQ(toHex(mqa->args), "0b5265616c6c7941766f6964");   // length 11, "ReallyAvoid" (method args: plain length, like GetRecents' "added")
    // The Core stores the raw string: anything but Roon's four never goes out.
    CHECK(!corePrefCall("mqa", "avoid "));
    CHECK(!corePrefCall("mqa", ""));
    CHECK(!corePrefCall("preferEdited", "true"));
    CHECK(!corePrefCall("other", true));
    // Library.MqaPreference as the Core holds it (her Core: "Avoid"); StringToMqaPreference is case-blind.
    CHECK_EQ(normalizeMqaPreference("Avoid"), "Avoid");
    CHECK_EQ(normalizeMqaPreference("reallyavoid"), "ReallyAvoid");
    CHECK_EQ(normalizeMqaPreference(""), "Default");

    // Sort prefs -> ordering members, as AlbumFocus / PerformerFocus send them.
    const BrowsePrefs def = BrowsePrefs::fromMap(Json::object());
    CHECK(!def.artistsByLastName && def.composersByLastName && def.compilationsByTitle && !def.releaseDate && !def.includeHidden);
    const BrowsePrefs p = BrowsePrefs::fromMap(Json{{"artistSort", "last"}, {"composerSort", "first"}, {"compilationSort", "various"},
                                                    {"albumDates", "release"}, {"showHidden", true}});
    CHECK(p.includeHidden);
    const Fields album = albumOrderingFields(p);
    const auto has = [](const Fields &f, const char *k, const Value &v) {
        return std::ranges::any_of(f, [&](const auto &kv) { return kv.first == k && kv.second == v; });
    };
    CHECK(has(album, "OrderByLastFirstName", true));
    CHECK(has(album, "OrderComposersByLastFirstName", false));
    CHECK(has(album, "OrderVariousArtistsByAlbumTitle", false));
    CHECK(has(album, "AlbumDatePreference", 1));   // ReleaseDate = 1 (client enum)
    CHECK(has(album, "VariousArtistsSortKey", "Various Artists"));
    // "Use album title" sends no key: VirtualAlbumLiteQuery's sections would put every compilation under "V".
    CHECK(has(albumOrderingFields(def), "OrderVariousArtistsByAlbumTitle", true));
    CHECK(std::ranges::none_of(albumOrderingFields(def), [](const auto &kv) { return kv.first == "VariousArtistsSortKey"; }));
    const Fields perf = performerOrderingFields(p);
    CHECK_EQ(perf.size(), size_t(3));   // PerformerQueryOrdering has no Various Artists members
    // Tracks and works: the same three members (TrackFocus / WorkFocus), no Ordering override.
    const Fields track = trackOrderingFields(p);
    const Fields work = workOrderingFields(p);
    for (const Fields &f : {track, work}) {
        CHECK_EQ(f.size(), size_t(3));
        CHECK(has(f, "OrderByLastFirstName", true));
        CHECK(has(f, "OrderComposersByLastFirstName", false));
        CHECK(has(f, "AlbumDatePreference", 1));
    }
    // My Composers sorts by OrderByLastFirstName only (Core never sets SortAsComposer on performer lists).
    CHECK(has(composerListOrderingFields(p), "OrderByLastFirstName", false));
    CHECK(has(composerListOrderingFields(def), "OrderByLastFirstName", true));
    // "Show hidden tracks and albums" goes out as IncludeHidden on all four library queries.
    for (const char *crit : {"Album", "Performer", "Track", "Work"}) {
        const auto *schema = structSchema(std::format("Sooloos.Broker.Api.{}QueryCriteria", crit));
        REQUIRE(schema);
        CHECK_MSG(std::ranges::any_of(*schema, [](const StructMember &m) { return m.shortName == "IncludeHidden"; }), crit);
    }
    // Every member exists in the bundled schemas (buildStruct would drop unknown ones).
    for (const auto &[type, fields] : {std::pair{std::string("Sooloos.Broker.Api.AlbumQueryOrdering"), album},
                                       std::pair{std::string("Sooloos.Broker.Api.PerformerQueryOrdering"), perf},
                                       std::pair{std::string("Sooloos.Broker.Api.TrackQueryOrdering"), track},
                                       std::pair{std::string("Sooloos.Broker.Api.WorkQueryOrdering"), work}}) {
        const auto *schema = structSchema(type);
        REQUIRE(schema);
        for (const auto &kv : fields)
            CHECK_MSG(std::ranges::any_of(*schema, [&](const StructMember &m) { return m.shortName == kv.first; }), kv.first);
    }
}

TEST_CASE(localization)
{
    using Langs = std::vector<std::string>;
    // Truncated List bytes exactly as dumped from a live ArtistLite.LocalizedName:
    // count 2, inline (marker 1, type 0x55, len 0x1a), member 1 Languages (len 11:
    // 3 strings "*" "latn" "ms"), member 2 Text (len 3, cut off after "4").
    const Bytes cut = fromHex("0201551a010b03012a046c61746e026d73020334");
    const auto partial = decodeLocalizedList(cut);
    REQUIRE(partial.size() == 1);
    CHECK(partial[0].languages == (Langs{"*", "latn", "ms"}));
    CHECK(partial[0].text.empty());
    // Every prefix must decode without crashing.
    for (size_t n = 0; n <= cut.size(); ++n)
        decodeLocalizedList(cut.left(n));

    // Live Neko Hacker prefix: languages * latn en nl.
    const auto nh = decodeLocalizedList(fromHex("0201552d010e04012a046c61746e02656e026e6c"));
    REQUIRE(nh.size() == 1);
    CHECK(nh[0].languages == (Langs{"*", "latn", "en", "nl"}));

    // A complete list, built by hand.
    auto item = [](const Langs &langs, const std::string &text, const std::string &sortKey, bool native) {
        BinaryWriter langBody;
        langBody.integer(int64_t(langs.size()));
        for (const std::string &l : langs)
            langBody.string(l);
        BinaryWriter body;
        body.flexInt(1).integer(int64_t(langBody.size()));
        Bytes b = body.data() + langBody.data();
        BinaryWriter rest;
        rest.flexInt(2).string(text).flexInt(3).string(sortKey);
        if (native)
            rest.flexInt(4).byte(1);
        rest.flexInt(0);
        b += rest.data();
        BinaryWriter o;
        o.flexInt(1).flexInt(0x55).integer(int64_t(b.size()));
        return o.data() + b;
    };
    BinaryWriter head;
    head.integer(3);
    const Bytes list = head.data() + item({"*", "latn", "en"}, "Saori Hayami", "hayami, saori", false)
                     + item({"ja"}, "早見沙織", "早見沙織", true) + item({"ko"}, "하야미 사오리", "하야미 사오리", false);
    const auto items = decodeLocalizedList(list);
    REQUIRE(items.size() == 3);
    CHECK_EQ(items[1].text, "早見沙織");
    CHECK(items[1].isNative);
    CHECK(!items[0].isNative);
    CHECK_EQ(items[0].sortKey, "hayami, saori");
    for (size_t n = 0; n <= list.size(); ++n)
        decodeLocalizedList(list.left(n));

    const std::string artist = "artistName";
    // Default ["en"]: romanized wins; native "ja" scores 0.
    CHECK_EQ(pickLocalization(items, {"en"}, artist).text, "Saori Hayami");
    // en+ko+ja: the native text beats everything (1000).
    CHECK_EQ(pickLocalization(items, {"en", "ko", "ja"}, artist).text, "早見沙織");
    // ko only: ko is not native here, so its score 989 beats romanized "*" (1).
    CHECK_EQ(pickLocalization(items, {"ko"}, artist).text, "하야미 사오리");
    // Nothing matches: first item wins.
    CHECK_EQ(pickLocalization(items, {"fr"}, artist).text, "Saori Hayami");
    CHECK_EQ(pickLocalization({}, {"en"}, artist).text, "");

    // latn insertion: ["ja","en"] becomes [ja, en, latn]; the "latn" language of the
    // romanized item (score 987) beats its "*" (1) but loses to native ja.
    const std::vector<LocalizedText> two{{false, {"*", "latn"}, "Romaji", ""}, {false, {"en"}, "English", ""}};
    CHECK_EQ(pickLocalization(two, {"ja", "en"}, artist).text, "English");   // en 988 > latn 987
    CHECK_EQ(pickLocalization(two, {"ja"}, artist).text, "Romaji");          // no latn language selected: "*" scores 1, en 0
    // "latn" is inserted right after the first Latin-script language: [ko, en, latn, ja]
    // gives latn 987 > ja 986, so the latn item beats a non-native ja item.
    const std::vector<LocalizedText> three{{false, {"ja"}, "Ja", ""}, {false, {"latn"}, "Latn", ""}};
    CHECK_EQ(pickLocalization(three, {"ko", "en", "ja"}, artist).text, "Latn");
    CHECK_EQ(pickLocalization(three, {"ko", "ja"}, artist).text, "Ja");   // no latn language: latn scores 0
    // cyrl goes after the last Cyrillic language.
    const std::vector<LocalizedText> cy{{false, {"uk"}, "Uk", ""}, {false, {"cyrl"}, "Cyrl", ""}};
    CHECK_EQ(pickLocalization(cy, {"ru", "uk"}, artist).text, "Uk");   // ru 989, uk 988, cyrl 987
    CHECK_EQ(pickLocalization(cy, {"uk"}, artist).text, "Uk");
    // Native text in a script tag is not boosted for artistName ...
    const std::vector<LocalizedText> nat{{true, {"latn"}, "NativeLatn", ""}, {false, {"en"}, "En", ""}};
    CHECK_EQ(pickLocalization(nat, {"en"}, artist).text, "En");
    // For other types the boost keys off the "*" language, not IsNative: "*" counts as
    // native, so an item containing both "*" and "en" scores 1000.
    const std::vector<LocalizedText> star{{false, {"*", "en"}, "Star", ""}, {false, {"en"}, "En", ""}};
    CHECK_EQ(pickLocalization(star, {"en"}, "title").text, "Star");
    CHECK_EQ(pickLocalization(star, {"en"}, artist).text, "Star");   // tie at 989: first wins

    // localizedName on the inline map.
    const Value lookup = ValueMap{{"$type", "Sooloos.Broker.Api.LocalizedTextLookup"}, {"List", list}, {"Map", Bytes(1, '\0')}, {"Type", artist}};
    CHECK_EQ(localizedName(lookup, {"en"}, "fb"), "Saori Hayami");
    CHECK_EQ(localizedName(lookup, {"en", "ko", "ja"}, "fb"), "早見沙織");
    CHECK_EQ(localizedName(lookup, {}, "fb"), "fb");
    CHECK_EQ(localizedName(Value(), {"en"}, "fb"), "fb");
    CHECK_EQ(localizedName(ValueMap{{"List", Bytes()}}, {"en"}, "fb"), "fb");
    CHECK_EQ(localizedName(ValueMap{{"List", cut}, {"Type", artist}}, {"en"}, "fb"), "fb");   // truncated item has no text
}

TEST_CASE(listenLaterAndVolumeCalls)
{
    // Listen Later played thresholds (LibraryApi.cs): encoded only, never sent live.
    const Bytes profile = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    const auto dur = listenLaterDurationCall(profile, 1800);
    REQUIRE(dur.has_value());
    CHECK_EQ(methodSignature("Library", dur->method, dur->types),
             "Sooloos.Broker.Api.Library::SetListenLaterDurationPreference(System.Sooid, int, Base.ResultCallback)");
    CHECK_EQ(dur->args, Args().sooid(profile).integer(1800).data());
    CHECK(!listenLaterDurationCall(profile, 123).has_value());

    const auto pct = listenLaterPercentCall(profile, 0.25);
    REQUIRE(pct.has_value());
    CHECK_EQ(methodSignature("Library", pct->method, pct->types),
             "Sooloos.Broker.Api.Library::SetListenLaterPercentPreference(System.Sooid, double, Base.ResultCallback)");
    CHECK_EQ(pct->args, Args().sooid(profile).f64(0.25).data());
    CHECK(!listenLaterPercentCall(profile, 0.33).has_value());

    // ZoneDisplay Activate / Deactivate and DspConfig SetEnabled / LoadPreset / DspConfigItem SetEnabled.
    const Call act = calls::zoneDisplayActivate(42);
    CHECK_EQ(act.signature(), "Sooloos.Broker.Api.ZoneDisplay::Activate(Sooloos.Broker.Api.Zone, Base.ResultCallback)");
    CHECK_EQ(toHex(act.args), "2a");
    const Call deact = calls::zoneDisplayDeactivate();
    CHECK_EQ(deact.signature(), "Sooloos.Broker.Api.ZoneDisplay::Deactivate(Base.ResultCallback)");
    CHECK(deact.args.empty());

    const Call dspOn = calls::dspSetEnabled(true);
    CHECK_EQ(dspOn.signature(), "Sooloos.Broker.Api.DspConfig::SetEnabled(bool, Base.ResultCallback)");
    CHECK_EQ(toHex(dspOn.args), "01");
    const Call dspPreset = calls::dspLoadPreset(99);
    CHECK_EQ(dspPreset.signature(), "Sooloos.Broker.Api.DspConfig::LoadPreset(Sooloos.Broker.Api.DspPreset, Base.ResultCallback)");
    CHECK_EQ(toHex(dspPreset.args), "63");
    const Call dspItem = calls::dspItemSetEnabled(false);
    CHECK_EQ(dspItem.signature(), "Sooloos.Broker.Api.DspConfigItem::SetEnabled(bool, Base.ResultCallback)");
    CHECK_EQ(toHex(dspItem.args), "00");
}

TEST_CASE(playlistFolderAndDeleteCalls)
{
    const Bytes fid = fromHex("3f102030405060708090a0b0c0d0e0f001");
    const Call nf = calls::playlistNewFolder("Anime", fid);
    CHECK_EQ(nf.signature(), "Sooloos.Broker.Api.Playlists::NewFolder(string, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)");
    CHECK_EQ(nf.args, Args().str("Anime").sooid(fid).data());

    const Call rf = calls::playlistRenameFolder(fid, "Yuri");
    CHECK_EQ(rf.signature(), "Sooloos.Broker.Api.Playlists::RenameFolder(System.Sooid, string, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)");
    CHECK_EQ(rf.args, Args().sooid(fid).str("Yuri").data());

    const Call df = calls::playlistDeleteFolder(fid);
    CHECK_EQ(df.signature(), "Sooloos.Broker.Api.Playlists::DeleteFolder(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.PlaylistFolder>)");
    CHECK_EQ(df.args, Args().sooid(fid).data());

    const Call mp = calls::playlistMove(77, fid);
    CHECK_EQ(mp.signature(), "Sooloos.Broker.Api.Playlists::MovePlaylist(Sooloos.Broker.Api.Playlist, System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.Playlist>)");
    CHECK_EQ(mp.args, Args().ref(77).sooid(fid).data());

    const Call sp = calls::playlistSetProfile(77, 0);
    CHECK_EQ(sp.signature(), "Sooloos.Broker.Api.Playlists::SetProfile(Sooloos.Broker.Api.Playlist, Sooloos.Broker.Api.Profile, Base.ResultCallback)");
    CHECK_EQ(sp.args, Args().ref(77).ref(0).data());

    const Call gi = calls::playlistGenerateImprover(77);
    CHECK_EQ(gi.signature(), "Sooloos.Broker.Api.Playlists::GeneratePlaylistImprover(Sooloos.Broker.Api.Playlist, Base.ResultCallback)");
    CHECK_EQ(gi.args, Args().ref(77).data());

    const Call gf = calls::getFolderForTrack(123);
    CHECK_EQ(gf.signature(), "Sooloos.Broker.Api.Library::GetFolder(Sooloos.Broker.Api.TrackBase, Base.ResultCallback<Sooloos.Broker.Api.Folder>)");
    CHECK_EQ(gf.args, Args().ref(123).data());

    const Call pd = calls::previewDelete({1001, 1002});
    CHECK_EQ(pd.signature(), "Sooloos.Broker.Api.Library::PreviewDelete(System.Collections.Generic.IEnumerable<long>, Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.DeletePreview>>)");

    Connection conn;
    Remoting rem(conn);
    const Call cd = calls::commitDelete(rem, {{3, 0, 555}});
    CHECK_EQ(cd.signature(), "Sooloos.Broker.Api.Library::Delete(System.Collections.Generic.IList<Sooloos.Broker.Api.DeletePreview>, Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.DeleteResult>>)");
    CHECK(!cd.args.empty());

    const Call cp = calls::createProfile(rem, "Guest", "2000-01-01");
    CHECK_EQ(cp.signature(), "Sooloos.Broker.Api.Account::CreateProfile(Sooloos.Broker.Api.ProfileCreate, Base.ResultCallback<Sooloos.Broker.Api.Profile>)");
    CHECK(!cp.args.empty());
    const Call ep = calls::editProfile(rem, "Renamed");
    CHECK_EQ(ep.signature(), "Sooloos.Broker.Api.Profile::Edit(Sooloos.Broker.Api.ProfileEdit, Base.ResultCallback)");
    CHECK(!ep.args.empty());
    const Call dp = calls::deleteProfile();
    CHECK_EQ(dp.signature(), "Sooloos.Broker.Api.Profile::Delete(Base.ResultCallback)");
    CHECK(dp.args.empty());
}

TEST_CASE(radioListenLaterAndPlaylistMoveCalls)
{
    // Encode-only checks for mutating Core calls (never sent live).
    const Bytes profile = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    const Call ll = calls::setListenLaterItems(profile, {501}, 0);
    CHECK_EQ(ll.signature(), "Sooloos.Broker.Api.Library::SetListenLaterState(System.Sooid, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.ListenLaterItem>, Sooloos.Broker.Api.ListenLaterState, Base.ResultCallback)");
    CHECK_EQ(ll.args, Args().sooid(profile).refCollection({501}).enumValue(0).data());

    const Call pm = calls::playlistMoveItems(88, {201}, Insertion::Before, 200);
    CHECK_EQ(pm.signature(), "Sooloos.Broker.Api.Playlists::MoveItems(Sooloos.Broker.Api.Playlist, System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.PlaylistItem>, Sooloos.Broker.Api.InsertionPoint, Sooloos.Broker.Api.PlaylistItem, Base.ResultCallback)");
    CHECK_EQ(pm.args, Args().ref(88).refCollection({201}).enumValue(int(Insertion::Before)).ref(200).data());

    const Call ru = calls::radioAddChannelByUrl("https://example.com/stream.mp3");
    CHECK_EQ(ru.signature(), "Sooloos.Broker.Api.Radio::AddChannelByUrl(string, Base.ResultCallback<Sooloos.Broker.Api.ChannelData>)");
    CHECK_EQ(ru.args, Args().str("https://example.com/stream.mp3").data());

    Connection conn;
    Remoting rem(conn);
    const Call rc = calls::radioCreateStation(rem, "Yuru FM", "https://example.com/stream.mp3", "Test station");
    CHECK_EQ(rc.signature(), "Sooloos.Broker.Api.Radio::CreateOrEdit(Sooloos.Broker.Api.ChannelData, Base.ResultCallback)");
    CHECK(contains(rc.args, "Yuru FM"));
    CHECK(contains(rc.args, "https://example.com/stream.mp3"));
    CHECK(contains(rc.args, "Test station"));
}

// ---- gap features (docs/ipc-protocol.md, gap-calls.md): every signature is the client's TypeDirectory.cs
// string, verbatim; argument blocks are checked byte for byte (nothing here is ever sent).
TEST_CASE(gapSignaturesMatchTypeDirectory)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const Bytes prof = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    const std::string api = "Sooloos.Broker.Api.";
    const std::string res = "Base.ResultCallback";
    const std::string en = "System.Collections.Generic.IEnumerable<";
    const std::vector<std::pair<Call, std::string>> table{
        {hideAlbums(rem, {1}, true).front(), api + "Library::Edit(" + api + "LibraryEdit, " + res + ")"},
        {libraryRefsCall("ReIdentify", "AlbumBase", {1}), api + "Library::ReIdentify(" + en + api + "AlbumBase>, " + res + ")"},
        {libraryRefsCall("ReIdentify", "TrackBase", {1}), api + "Library::ReIdentify(" + en + api + "TrackBase>, " + res + ")"},
        {libraryRefsCall("ReAnalyze", "AlbumBase", {1}), api + "Library::ReAnalyze(" + en + api + "AlbumBase>, " + res + ")"},
        {libraryRefsCall("ReAnalyze", "TrackBase", {1}), api + "Library::ReAnalyze(" + en + api + "TrackBase>, " + res + ")"},
        {libraryRefsCall("ReScan", "AlbumBase", {1}), api + "Library::ReScan(" + en + api + "AlbumBase>, " + res + ")"},
        {libraryRefsCall("ReScan", "TrackBase", {1}), api + "Library::ReScan(" + en + api + "TrackBase>, " + res + ")"},
        {setProfileRating(prof, 1, 7), api + "Library::SetProfileRating(System.Sooid, " + api + "AlbumBase, int?, " + res + ")"},
        {setProfilePlayCount(prof, 1, 7), api + "Library::SetProfilePlayCount(System.Sooid, " + api + "TrackBase, int?, " + res + ")"},
        {copyAlbumEdits(1, 2), api + "Library::CopyAlbumEdits(" + api + "AlbumBase, " + api + "AlbumBase, " + res + "<System.Collections.Generic.IList<string>>)"},
        {exportMaintenanceAlbums(), api + "Library::ExportMaintenanceAlbums(" + res + "<" + api + "DumpToExcelResult>)"},
        {setAuxFilePreview(1, "x"), api + "Library::SetAuxFilePreview(" + api + "AuxFile, System.Byte[], " + res + ")"},
        {getContinueListening(prof, "z"), api + "Transport::GetContinueListening(System.Sooid, string, " + res + "<string>)"},
        {playContinueListening(1, prof, "z"), api + "Transport::PlayContinueListening(" + api + "Zone, System.Sooid, string, " + res + ")"},
        {dismissContinueListening(prof, "z", 1), api + "Transport::DismissContinueListening(System.Sooid, string, System.DateTime, " + res + ")"},
        {settingsSetContinueListeningEnabled(true), api + "Settings::SetContinueListeningEnabled(bool)"},
        {locationsSnoozeStorageIssue("k"), api + "Locations::SnoozeStorageIssue(string)"},
        {getAlternateAlbumVersions({1}), api + "Library::GetAlternateAlbumVersions(" + en + api + "AlbumBase>, " + res + "<System.Collections.Generic.IList<" + api + "AlternateAlbumVersion>>)"},
        {deleteHistory({1}), api + "Library::DeleteHistory(" + en + api + "HistoryPlayBase>)"},
        {moveHistory({1}, 2), api + "Library::MoveHistory(" + en + api + "HistoryPlayBase>, " + api + "Profile, " + res + ")"},
        {setListenLaterBulk(prof, "AlbumBase", {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "AlbumBase>, " + api + "ListenLaterState, " + res + ")"},
        {setListenLaterBulk(prof, "TrackBase", {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "TrackBase>, " + api + "ListenLaterState, " + res + ")"},
        {setListenLaterBulk(prof, "PerformerBase", {1}, 1), api + "Library::SetListenLaterState(System.Sooid, " + en + api + "PerformerBase>, " + api + "ListenLaterState, " + res + ")"},
        {zoneSetIconKey("dog"), api + "Zone::SetIconKey(string, " + res + ")"},
        {beginSetup(rem, "RaatAudioDevice", true), api + "RaatAudioDevice::BeginSetup(" + api + "BeginSetupParameters, " + res + "<" + api + "AudioDeviceSetup>)"},
        {beginSetup(rem, "AudioDevice", true), api + "AudioDevice::BeginSetup(" + api + "BeginSetupParameters, " + res + "<" + api + "AudioDeviceSetup>)"},
        {setupSetAutoSleep(600), api + "AudioDeviceSetup::SetAutoSleepSeconds(int?, " + res + ")"},
        {setupSetVolumeLimits(-60, 0, -20), api + "AudioDeviceSetup::SetVolumeLimits(double?, double?, double?, " + res + ")"},
        {setupSetProduct(1), api + "AudioDeviceSetup::SetProduct(" + api + "Product, " + res + ")"},
        {setupCommit(), api + "AudioDeviceSetup::Commit(" + res + ")"},
        {setupAbort(), api + "AudioDeviceSetup::Abort(" + res + ")"},
        {deviceDbGetProducts(rem, "x"), api + "DeviceDb::GetProducts(" + api + "ProductCriteria, " + res + "<" + api + "DataList<" + api + "Product>>)"},
        {zonePause(), api + "Zone::Pause()"},
        {endpointSetMute(true), api + "Endpoint::SetMute(bool)"},
        {settingsSetMachineName("x"), api + "Settings::SetMachineName(string, " + res + ")"},
        {settingsSetEnableSqueezebox(true), api + "Settings::SetEnableSqueezebox(bool)"},
        {settingsSetEnableServer(true), api + "Settings::SetEnableServer(bool)"},
        {settingsSetUpdateMode(1), api + "Settings::SetUpdateMode(" + api + "UpdateMode, " + res + ")"},
        {transportSetSongcastSubnet("x"), api + "Transport::SetSongcastDirectSubnet(string, " + res + ")"},
        {transportAddHQPlayer("x"), api + "Transport::AddHQPlayerAudioDevice(string, " + res + ")"},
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
        {libraryEditSettings(rem, Json{{"UseLocalGenres", true}}), api + "Library::EditSettings(" + api + "LibrarySettingsEdit, " + res + ")"},
        {unifiedAutocomplete(rem, prof, "x", 8, false, "k", 8000), api + "Library::UnifiedAutocomplete(" + api + "AutocompleteParameters, " + res + "<" + api + "UnifiedAutocompleteSearchResults>)"},
        {getArtistDrops(1, prof), api + "Library::GetArtistDrops(long, System.Sooid, " + res + "<" + api + "ArtistDrops>)"},
        {getDropsTrack("x", "y"), api + "Library::GetDropsTrack(string, string, " + res + "<" + api + "TrackLite>)"},
        {getDropsTrack("x"), api + "Library::GetDropsTrack(string, " + res + "<" + api + "TrackLite>)"},
        {setListenLaterOne(prof, "TrackBase", 1, 1), api + "Library::SetListenLaterState(System.Sooid, " + api + "TrackBase, " + api + "ListenLaterState, " + res + ")"},
        {setListenLaterOne(prof, "AlbumBase", 1, 0), api + "Library::SetListenLaterState(System.Sooid, " + api + "AlbumBase, " + api + "ListenLaterState, " + res + ")"},
        {setDiscoveryStripHidden(prof, 1, true), api + "Library::SetDiscoveryStripHidden(System.Sooid, " + api + "PerformerBase, bool, " + res + ")"},
        {songkickArtistEvents(1), api + "Songkick::GetArtistEvents(long, " + res + "<" + api + "SongkickArtistEvents>)"},
        {swimFeedback(1, "bad_for_radio"), api + "Swim::Feedback(" + api + "TransportItem, string)"},
        {swimThumbsDown(1), api + "Swim::ThumbsDown(" + api + "TransportItem)"},
        {getAlbumEditInfo(1), api + "Library::GetAlbumEditInfo(" + api + "AlbumBase, " + res + "<" + api + "AlbumEditInfo>)"},
        {getTrackEditInfo(1), api + "Library::GetTrackEditInfo(" + api + "TrackBase, " + res + "<" + api + "TrackEditInfo>)"},
        {radioBrowseChannels(rem, prof, 1, 100, {"en"}, 50), api + "Radio::BrowseChannels(System.Sooid, " + api + "RadioBrowseCriteria, int?, " + res + "<" + api + "DataList<" + api + "Channel>>)"},
        {radioBrowseLanguages(rem, prof, 1, 100), api + "Radio::BrowseLanguages(System.Sooid, " + api + "RadioBrowseCriteria, " + res + "<" + api + "DataList<string>>)"},
        {radioRecentlyPlayed(rem, prof), api + "Radio::ChannelQuery(System.Sooid, " + api + "ChannelQueryCriteria, " + res + "<" + api + "Query<" + api + "Channel>>)"},
        {radioGetChannelData(prof), api + "Radio::GetChannelData(System.Sooid, " + res + "<" + api + "ChannelData>)"},
        {radioEditStation(rem, {}, Json{{"Name", "x"}}), api + "Radio::CreateOrEdit(" + api + "ChannelData, " + res + ")"},
        {qobuzGenres(""), api + "Qobuz::GetGenres(string, " + res + "<System.Collections.Generic.IList<" + api + "QobuzGenre>>)"},
    };
    for (const auto &[c, expect] : table)
        CHECK_EQ(c.signature(), expect);
    // The no-callback ones go out without a reply id.
    for (const Call &c : {deleteHistory({1}), zonePause(), endpointSetMute(true), settingsSetEnableSqueezebox(true), settingsSetEnableServer(true),
                          settingsSetAnalysisSpeed(1), settingsSetParallelAnalysis(1), backupsStartAutomaticNow(1), backupsStartImmediateNow(1),
                          swimFeedback(1, "k"), swimThumbsDown(1)})
        CHECK_MSG(!c.reply, c.signature());
    CHECK(setupCommit().reply && setProfileRating(prof, 1, {}).reply && moveHistory({1}, 2).reply);
}

// An entry of struct-schemas-extra.json replaces the catalog's whole type: none may hide a member the catalog has.
TEST_CASE(newerMembersAreKnown)
{
    for (const char *type : {"AlbumEdit", "AlbumEditInfo", "LibrarySettingsEdit", "LibrarySettingsInfo"}) {
        const auto *schema = structSchema(std::string("Sooloos.Broker.Api.") + type);
        REQUIRE(schema);
        CHECK_MSG(std::ranges::any_of(*schema, [](const auto &m) { return m.shortName == "DisplayDiscMetadata"; }), type);
    }
}

TEST_CASE(gapArgumentBytes)
{
    using namespace calls;
    const Bytes prof = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    // 901 = 0x8705.
    CHECK_EQ(setProfileRating(prof, 901, 7).args, Args().sooid(prof).data() + fromHex("8705" "01" "07"));
    CHECK_EQ(setProfileRating(prof, 901, std::nullopt).args, Args().sooid(prof).data() + fromHex("8705" "00"));
    CHECK_EQ(setProfilePlayCount(prof, 901, 7).args, Args().sooid(prof).data() + fromHex("8705" "01" "07"));
    CHECK_EQ(setProfilePlayCount(prof, 901, std::nullopt).args, Args().sooid(prof).data() + fromHex("8705" "00"));
    CHECK_EQ(toHex(copyAlbumEdits(901, 7).args), "8705" "07");
    CHECK(!settingsSetContinueListeningEnabled(true).reply && !locationsSnoozeStorageIssue("k").reply);
    CHECK_EQ(toHex(libraryRefsCall("ReScan", "AlbumBase", {901, 902}).args), "05" "02" "8705" "8706");
    CHECK_EQ(toHex(deleteHistory({901}).args), "03" "01" "8705");
    CHECK_EQ(toHex(moveHistory({901}, 7).args), "03" "01" "8705" "07");
    CHECK_EQ(setListenLaterBulk(prof, "AlbumBase", {901}, 1).args, Args().sooid(prof).data() + fromHex("03" "01" "8705" "01"));
    CHECK_EQ(toHex(zoneSetIconKey("bed2").args), "04" "62656432");
    CHECK_EQ(toHex(endpointSetMute(true).args), "01");
    CHECK(zonePause().args.empty() && setupCommit().args.empty() && setupAbort().args.empty());
    // int? / double?: bool + value; "Never" is null.
    CHECK_EQ(toHex(setupSetAutoSleep(600).args), "01" "8458");   // 600 = 0x84 0x58
    CHECK_EQ(toHex(setupSetAutoSleep(std::nullopt).args), "00");
    BinaryWriter vl;
    vl.boolean(true).f64(-60.0).boolean(false).boolean(true).f64(-20.0);
    CHECK_EQ(setupSetVolumeLimits(-60.0, std::nullopt, -20.0).args, vl.data());
    CHECK_EQ(settingsSetBackgroundWorkSchedule(3600, 7200).args, BinaryWriter().integer(3600).integer(7200).data());
    CHECK_EQ(toHex(settingsSetAnalysisSpeed(2).args), "02");
    CHECK_EQ(toHex(settingsSetUpdateMode(1).args), "01");
    CHECK_EQ(getArtistDrops(1523250, prof).args, Args().int64(1523250).sooid(prof).data());
    CHECK_EQ(getDropsTrack("roon:t:12").args, Args().str("roon:t:12").data());
    CHECK_EQ(setListenLaterOne(prof, "AlbumBase", 77, 1).args, Args().sooid(prof).ref(77).enumValue(1).data());
    CHECK_EQ(setDiscoveryStripHidden(prof, 901, true).args, Args().sooid(prof).data() + fromHex("8705" "01"));
    CHECK_EQ(toHex(songkickArtistEvents(42).args), "2a");
    CHECK_EQ(swimFeedback(901, "bad_for_radio").args, Args().ref(901).str("bad_for_radio").data());
    CHECK_EQ(toHex(swimThumbsDown(901).args), "8705");
    CHECK_EQ(toHex(getAlbumEditInfo(901).args), "8705");
    CHECK_EQ(radioGetChannelData(prof).args, Args().sooid(prof).data());
    CHECK_EQ(toHex(backupsStartImmediateNow(901).args), "8705");
    CHECK_EQ(toHex(qobuzGenres("").args), "8fffffff7f");   // null string: integer(-1)
    CHECK_EQ(toHex(qobuzGenres("a").args), "0161");
    CHECK_EQ(toHex(setupSetProduct(901).args), "8705");
    CHECK_EQ(toHex(getAlternateAlbumVersions({901, 902}).args), "05" "02" "8705" "8706");
    CHECK_EQ(toHex(getTrackEditInfo(901).args), "8705");
    CHECK_EQ(toHex(backupsGetRestoreItems(901).args), "8705");
    CHECK_EQ(toHex(backupsStartAutomaticNow(901).args), "8705");
    CHECK_EQ(toHex(settingsSetMachineName("x").args), "0178");
    CHECK_EQ(toHex(settingsSetEnableSqueezebox(true).args), "01");
    CHECK_EQ(toHex(settingsSetEnableServer(false).args), "00");
    CHECK_EQ(toHex(transportSetSongcastSubnet("a").args), "0161");
    CHECK_EQ(toHex(transportAddHQPlayer("a").args), "0161");
    CHECK_EQ(toHex(settingsSetParallelAnalysis(4).args), "04");
    CHECK_EQ(toHex(settingsSetOnDemandAnalysisSpeed(3).args), "03");
    CHECK_EQ(toHex(settingsSetBackgroundWorkSchedulingDisabled(true).args), "01");
    CHECK(libraryGetMaintenanceInfo().args.empty() && libraryGetSkippedFiles().args.empty() && libraryGetSettingsInfo().args.empty());
    // NullDate: integer(len) + integer(y << 16 | m << 8 | d); 0 = none.
    BinaryWriter inner;
    inner.integer((int64_t(2020) << 16) | (3 << 8) | 4);
    CHECK_EQ(nullDateValue(2020, 3, 4), BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data());
    CHECK_EQ(toHex(nullDateValue(0, 0, 0)), "01" "00");
}

// Library::Edit trees, built the way Roon.Client.Models.* save them (client adapters in
// Roon.Broker.Api.Remote: members ascending, nested units as inline value structs).
TEST_CASE(gapLibraryEditEncoding)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    auto typeId = [&](const std::string &name) { return rem.defineType(name, declOf(name)); };
    auto list = [](const std::vector<Bytes> &els) {
        BinaryWriter inner;
        inner.flexInt(int64_t(els.size()));
        for (const Bytes &e : els)
            inner.raw(e);
        return BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
    };
    const std::string api = "Sooloos.Broker.Api.";

    // Hide an album: AlbumEdit{AlbumId, IsUserHidden: EditOptionalVal<bool>{EditValue = true}}; unhide: {ClearEdits}.
    const std::vector<Call> hide = hideAlbums(rem, {77}, true);
    const std::vector<Call> unhide = hideAlbums(rem, {77}, false);
    CHECK_EQ(hide.size(), size_t(1));
    auto albumHide = [&](const BinaryWriter &unitFields) {
        const Bytes unit = wrap(typeId(api + "EditOptionalVal<bool>"), unitFields);
        BinaryWriter ae;
        ae.flexInt(1).flexLong(77).flexInt(23).raw(unit).flexInt(0);
        BinaryWriter le;   // LibraryEdit: 2 Albums
        le.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae)})).flexInt(0);
        return wrap(typeId(api + "LibraryEdit"), le);
    };
    CHECK_EQ(toHex(hide.front().args), toHex(albumHide(BinaryWriter().flexInt(5).optionalBoolean(true).flexInt(0))));
    CHECK_EQ(toHex(unhide.front().args), toHex(albumHide(BinaryWriter().flexInt(2).boolean(true).flexInt(0))));
    // Albums go ten to a call, tracks a hundred.
    CHECK_EQ(hideAlbums(rem, calls::Oids(25, 1), true).size(), size_t(3));
    CHECK_EQ(hideTracks(rem, calls::Oids(250, 1), true).size(), size_t(3));

    // Hide a track: LibraryEdit member 3 Tracks, TrackEdit{2 TrackId (1 is TracksFromAlbumId), 13 IsUserHidden}.
    {
        const std::vector<Call> th = hideTracks(rem, {55}, true);
        const Bytes unit = wrap(typeId(api + "EditOptionalVal<bool>"), BinaryWriter().flexInt(5).optionalBoolean(true).flexInt(0));
        BinaryWriter te;
        te.flexInt(2).flexLong(55).flexInt(13).raw(unit).flexInt(0);
        BinaryWriter le;
        le.flexInt(3).raw(list({wrap(typeId(api + "TrackEdit"), te)})).flexInt(0);
        CHECK_EQ(toHex(th.front().args), toHex(wrap(typeId(api + "LibraryEdit"), le)));
    }
    // Pick (editor save of "Edit"): ClearBaseValue true, ClearEdits true, EditValue true; AlbumEdit member 15.
    {
        const Call pick = albumPick(rem, 77, true);
        const Bytes unit = wrap(typeId(api + "EditOptionalVal<bool>"),
                                BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).optionalBoolean(true).flexInt(0));
        BinaryWriter ae;
        ae.flexInt(1).flexLong(77).flexInt(15).raw(unit).flexInt(0);
        BinaryWriter le;
        le.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae)})).flexInt(0);
        CHECK_EQ(toHex(pick.args), toHex(wrap(typeId(api + "LibraryEdit"), le)));
        // Back to metadata: ClearBaseValue false, ClearEdits true.
        const Call back = albumPick(rem, 77, std::nullopt);
        const Bytes u2 = wrap(typeId(api + "EditOptionalVal<bool>"), BinaryWriter().flexInt(1).optionalBoolean(false).flexInt(2).boolean(true).flexInt(0));
        BinaryWriter ae2;
        ae2.flexInt(1).flexLong(77).flexInt(15).raw(u2).flexInt(0);
        BinaryWriter le2;
        le2.flexInt(2).raw(list({wrap(typeId(api + "AlbumEdit"), ae2)})).flexInt(0);
        CHECK_EQ(toHex(back.args), toHex(wrap(typeId(api + "LibraryEdit"), le2)));
    }
    // Make primary: P (album id 10, oid 901) is cleared, 11 and 12 point at P; AlbumEdit member 25 DuplicateOf.
    {
        const Call mp = versionsMakePrimary(rem, {10, 901}, {{10, 901}, {11, 902}, {12, 903}});
        const std::string dup = api + "EditOptionalRef<" + api + "AlbumLite>";
        const Bytes clear = wrap(typeId(dup), BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(0));
        const Bytes point = wrap(typeId(dup), BinaryWriter().flexInt(5).flexLong(901).flexInt(0));
        auto ae = [&](uint64_t id, const Bytes &u) {
            BinaryWriter b;
            b.flexInt(1).flexLong(id).flexInt(26).raw(u).flexInt(0);   // DuplicateOf
            return wrap(typeId(api + "AlbumEdit"), b);
        };
        BinaryWriter le;
        le.flexInt(2).raw(list({ae(10, clear), ae(11, point), ae(12, point)})).flexInt(0);
        CHECK_EQ(toHex(mp.args), toHex(wrap(typeId(api + "LibraryEdit"), le)));
        // Remove from group: the same "clear" unit, alone.
        BinaryWriter le2;
        le2.flexInt(2).raw(list({ae(11, clear)})).flexInt(0);
        CHECK_EQ(toHex(versionsRemove(rem, 11).args), toHex(wrap(typeId(api + "LibraryEdit"), le2)));
    }
    // Editor save of album title / version / date / genres (EditRefUnit.Save, EditListUnit.Save):
    {
        const Bytes title = editRequiredRefUnit(rem, customEdit("New"));
        CHECK_EQ(toHex(title), toHex(wrap(typeId(api + "EditRequiredRef<string>"), BinaryWriter().flexInt(4).string("New").flexInt(0))));
        CHECK_EQ(toHex(editRequiredRefUnit(rem, revertEdit())),
                 toHex(wrap(typeId(api + "EditRequiredRef<string>"), BinaryWriter().flexInt(1).boolean(true).flexInt(0))));
        const Bytes version = editOptionalRefUnit(rem, "string", customEdit("Remaster"));
        CHECK_EQ(toHex(version), toHex(wrap(typeId(api + "EditOptionalRef<string>"),
                                            BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).string("Remaster").flexInt(0))));
        const Bytes date = editOptionalRefUnit(rem, "Sooloos.NullDate", customEdit(nullDateValue(1999, 12, 31)));
        CHECK_EQ(toHex(date), toHex(wrap(typeId(api + "EditOptionalRef<Sooloos.NullDate>"),
                                         BinaryWriter().flexInt(1).optionalBoolean(true).flexInt(2).boolean(true).flexInt(5).raw(nullDateValue(1999, 12, 31)).flexInt(0))));
        const Bytes genres = editStringListUnit(rem, {"Jazz"}, {"Pop"});
        auto strs = [](const std::vector<std::string> &xs) {
            BinaryWriter inner;
            inner.flexInt(int64_t(xs.size()));
            for (const std::string &x : xs)
                inner.string(x);
            return BinaryWriter().integer(int64_t(inner.size())).raw(inner.data()).data();
        };
        CHECK_EQ(toHex(genres), toHex(wrap(typeId(api + "EditList<string>"),
                                           BinaryWriter().flexInt(2).boolean(true).flexInt(5).raw(strs({"Jazz"})).flexInt(6).raw(strs({"Pop"})).flexInt(0))));
    }
    // The two closed edit types whose EditValue differs from the open generic's default.
    CHECK_EQ(structSchema(api + "EditOptionalVal<bool>")->at(4).propType, 12);
    CHECK_EQ(structSchema(api + "EditOptionalRef<Sooloos.NullDate>")->at(4).propType, 24);
    CHECK_EQ(structSchema(api + "EditOptionalVal<long>")->at(4).propType, 11);   // the generic T? fallback
}

TEST_CASE(gapStructsAndShelves)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    auto typeId = [&](const std::string &name) { return rem.defineType(name, declOf(name)); };
    const std::string api = "Sooloos.Broker.Api.";
    const Bytes prof = fromHex("3f0102030405060708090a0b0c0d0e0f10");

    CHECK_EQ(toHex(deviceDbGetProducts(rem, "x").args), toHex(wrap(typeId(api + "ProductCriteria"), BinaryWriter().flexInt(3).string("x").flexInt(0))));
    const Call bl = radioBrowseLanguages(rem, prof, 1, 100);
    BinaryWriter lcrit;
    lcrit.flexInt(1).flexInt(1).flexInt(7).boolean(true).integer(100).flexInt(0);
    CHECK_EQ(toHex(bl.args), toHex(Args().sooid(prof).data() + wrap(typeId(api + "RadioBrowseCriteria"), lcrit)));
    // All 45 members of LibrarySettingsEdit (TypeDirectory.cs of build 1732), DisplayDiscMetadata and the Disc* ones included.
    CHECK_EQ(structSchema(api + "LibrarySettingsEdit")->size(), size_t(45));
    const Call bs = beginSetup(rem, "RaatAudioDevice", true);
    CHECK_EQ(toHex(bs.args), toHex(wrap(typeId(api + "BeginSetupParameters"), BinaryWriter().flexInt(1).boolean(true).flexInt(0))));
    const Call pm = libraryPerformMaintenance(rem, true, false, true);
    CHECK_EQ(toHex(pm.args), toHex(wrap(typeId(api + "LibraryMaintenance"),
                                        BinaryWriter().flexInt(1).boolean(true).flexInt(2).boolean(false).flexInt(3).boolean(true).flexInt(0))));
    // LibrarySettingsEdit: only what changed, schema order (UseLocalGenres 2, TrackPreferLocalLyrics 20, ArtistTagDelimiters 44 in build 1732).
    const Call es = libraryEditSettings(rem, Json{{"ArtistTagDelimiters", ";"}, {"TrackPreferLocalLyrics", true}, {"UseLocalGenres", false}});
    CHECK_EQ(toHex(es.args), toHex(wrap(typeId(api + "LibrarySettingsEdit"),
                                        BinaryWriter().flexInt(2).optionalBoolean(false).flexInt(20).optionalBoolean(true).flexInt(44).string(";").flexInt(0))));
    // Autocomplete: Sooid, Terms, MaxCount, IncludeHidden, CancelKey, RequestTimeoutInMs 8000.
    const Call ac = unifiedAutocomplete(rem, prof, "yuru", 12, false, "guid", 8000);
    CHECK_EQ(toHex(ac.args), toHex(wrap(typeId(api + "AutocompleteParameters"),
                                        BinaryWriter().flexInt(1).sooid(prof).flexInt(2).string("yuru").flexInt(3).integer(12).flexInt(4).boolean(false)
                                            .flexInt(5).string("guid").flexInt(6).integer(8000).flexInt(0))));
    // Live Radio: Local stations = Ordering Location (1), MaxDistance 100, languages; count int?.
    const Call lr = radioBrowseChannels(rem, prof, 1, 100, {"en"}, 50);
    BinaryWriter langs;
    langs.flexInt(1).string("en");
    BinaryWriter crit;
    crit.flexInt(1).flexInt(1).flexInt(6).integer(int64_t(langs.size())).raw(langs.data()).flexInt(7).boolean(true).integer(100).flexInt(0);
    CHECK_EQ(toHex(lr.args), toHex(Args().sooid(prof).data() + wrap(typeId(api + "RadioBrowseCriteria"), crit) + fromHex("01" "32")));
    // Recently played: Ordering{LastPlayed 3, Descending 2} + RequireIsPlayed.
    const Call rp = radioRecentlyPlayed(rem, prof);
    const Bytes oq = wrap(typeId(api + "ChannelQueryOrdering"), BinaryWriter().flexInt(1).flexInt(3).flexInt(2).flexInt(2).flexInt(0));
    CHECK_EQ(toHex(rp.args), toHex(Args().sooid(prof).data() + wrap(typeId(api + "ChannelQueryCriteria"), BinaryWriter().flexInt(1).raw(oq).flexInt(3).boolean(true).flexInt(0))));
    // Edit station: the received ChannelData with only the Name replaced (id and urls ride along).
    const ValueMap got{{"ChannelId", prof}, {"Name", "Old"}, {"Description", "d"}, {"MediaUrls", fromHex("01" "0178")}};   // the body the graph decoded
    const Call es2 = radioEditStation(rem, got, Json{{"Name", "New"}});
    CHECK_EQ(toHex(es2.args), toHex(wrap(typeId(api + "ChannelData"),
                                         BinaryWriter().flexInt(1).sooid(prof).flexInt(2).string("New").flexInt(4).string("d").flexInt(11).raw(fromHex("03" "01" "0178")).flexInt(0))));   // length prefix restored

    // Shelves: Qobuz album/playlist shelves take IList<string>, KKBOX / nugs ones don't (TD:1056-1074, 1023-1033, 975-993).
    CHECK_EQ(allShelfSpecs().size(), size_t(19 + 10 + 10 + 23));
    // Every shelf's signature, copied from TypeDirectory.cs (Qobuz 1056-1074, KKBox 1023-1033, nugs 975-993, TIDAL 1027-1057
    // without GetPromotions and the TidalGenre / TidalMood ones).
    static const std::vector<std::string> verbatim{
        "Sooloos.Broker.Api.Qobuz::GetNewAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetStillTrendingAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetPressAwardsAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetTopAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetQobuzissimesAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetIdealDiscographyAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetAllEditorPickPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetNewPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetFocusPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetListeningWithPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetLabelStoriesPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetMoodPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetArtistPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetEventPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetHiFiAudioPartnerPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetMyPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Qobuz::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetFavoriteAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Qobuz::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.KKBox::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.KKBox::GetFavoriteAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.KKBox::GetCollectedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetNewHitsPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetFeaturedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetSessionPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetRecommendedSeeds(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetGenres(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetMoods(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.KKBox::GetRadioCategories(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Nugs::GetFeaturedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetRecentlyPlayedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetRecentReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetPopularReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetRecommendedReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetFavoriteReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Nugs::GetRecommendedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)",
        "Sooloos.Broker.Api.Nugs::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)",
        "Sooloos.Broker.Api.Nugs::GetFeaturedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)",
        "Sooloos.Broker.Api.Nugs::GetAllArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)",
        "Sooloos.Broker.Api.Tidal::GetNewPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetRecommendedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetExclusivePlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetMastersPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetPopularPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetEssentialPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetNewAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetRecommendedAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetTopAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetNewTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.Tidal::GetRecommendedTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.Tidal::GetTopTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.Tidal::GetHiResHeadphoneClassicsPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetRecentlyUpdatedPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetForgottenFavoritePlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetRisingAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetRisingTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.Tidal::GetFavoriteAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetFavoriteArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.PerformerLite>>)",
        "Sooloos.Broker.Api.Tidal::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)",
        "Sooloos.Broker.Api.Tidal::GetMastersAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)",
        "Sooloos.Broker.Api.Tidal::GetDailyMixes(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)",
        "Sooloos.Broker.Api.Tidal::GetHistoryMixes(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)"};
    std::vector<std::string> built;
    for (const ShelfSpec &sp : allShelfSpecs())
        built.push_back(shelfCall(sp, 0, 50, {}).signature());
    std::ranges::sort(built);
    std::vector<std::string> want = verbatim;
    std::ranges::sort(want);
    CHECK(built == want);
    const ShelfSpec qn = *shelfSpec("qobuz", "GetNewAlbums");
    CHECK_EQ(shelfCall(qn, 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Qobuz::GetNewAlbums(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)");
    CHECK_EQ(toHex(shelfCall(qn, 0, 50, {}).args), "00" "32" "01" "00");   // an empty list, never null
    CHECK_EQ(toHex(shelfCall(qn, 50, 50, {"g1", "g2"}).args), "32" "32" "07" "02" "026731" "026732");
    CHECK_EQ(shelfCall(*shelfSpec("Qobuz", "GetNewPlaylists"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Qobuz::GetNewPlaylists(int, int, System.Collections.Generic.IList<string>, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)");
    CHECK_EQ(shelfCall(*shelfSpec("qobuz", "GetMyPlaylists"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Qobuz::GetMyPlaylists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)");
    CHECK_EQ(shelfCall(*shelfSpec("kkbox", "GetGenres"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.KKBox::GetGenres(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.Playlist>>)");
    CHECK_EQ(shelfCall(*shelfSpec("kkbox", "GetFavoriteTracks"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.KKBox::GetFavoriteTracks(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.TrackLite>>)");
    CHECK_EQ(shelfCall(*shelfSpec("nugs", "GetFeaturedArtists"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Nugs::GetFeaturedArtists(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)");
    CHECK_EQ(shelfCall(*shelfSpec("nugs", "GetRecentReleases"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Nugs::GetRecentReleases(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)");
    // TIDAL: the same (int, int) call as LiveSource2::loadShelf built before the table had TIDAL (bytes "00" "32").
    CHECK_EQ(shelfCall(*shelfSpec("tidal", "GetNewAlbums"), 0, 50, {}).signature(),
             "Sooloos.Broker.Api.Tidal::GetNewAlbums(int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)");
    CHECK_EQ(toHex(shelfCall(*shelfSpec("tidal", "GetNewAlbums"), 0, 50, {}).args), "00" "32");
    // MY TIDAL COLLECTION (desktoptidal.broo tab_collection): Favorite Artists / Albums / Tracks.
    CHECK_EQ(shelfSpec("tidal", "GetFavoriteArtists")->element, "PerformerLite");
    CHECK_EQ(shelfSpec("tidal", "GetFavoriteAlbums")->element, "AlbumLite");
    CHECK_EQ(shelfSpec("tidal", "GetFavoriteTracks")->element, "TrackLite");
    CHECK(!shelfSpec("tidal", "GetGenreAlbums"));   // TidalGenre first: loadShelf's own path
    CHECK(!shelfSpec("tidal", "GetPromotions"));
    // Every Qobuz album / playlist shelf has the filter, "My Qobuz" has not.
    for (const ShelfSpec &s : allShelfSpecs())
        if (s.service == "Qobuz")
            CHECK_EQ(s.genreFilter, !s.method.starts_with("GetMy") && !s.method.starts_with("GetFavorite"));
        else
            CHECK(!s.genreFilter);
}

// buildStruct drops a member the catalog schema lacks (with a warning): every member the gap code
// sends must be there.
TEST_CASE(gapSchemasHaveEveryMemberWeSend)
{
    const std::string api = "Sooloos.Broker.Api.";
    const std::vector<std::pair<std::string, std::vector<std::string>>> need{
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
        CHECK_MSG(s, type);
        if (!s)
            continue;
        for (const std::string &m : members) {
            bool found = false;
            for (const StructMember &x : *s)
                found = found || x.shortName == m;
            CHECK_MSG(found, type + "::" + m);
        }
    }
}

// ---- round 3 (docs/ipc-protocol.md "Browser views" ... "Round 3 additions"): every signature is the client's TypeDirectory.cs
// string, verbatim; argument blocks are checked byte for byte. Nothing here is ever sent.
TEST_CASE(moreSignaturesMatchTypeDirectory)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const Bytes prof = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    const std::string api = "Sooloos.Broker.Api.";
    const std::string res = "Base.ResultCallback";
    const std::string en = "System.Collections.Generic.IEnumerable<";
    auto queryInfo = [&](const std::string &kind) {
        return api + "Library::Get" + kind + "QueryInfo(System.Sooid, " + api + kind + "QueryCriteria, " + res + "<" + api + kind + "QueryInfo>)";
    };
    auto playQ = [&](const std::string &kind, const std::string &crit) {
        return api + "Transport::Play" + kind + "Query(" + api + "Zone, System.Sooid, " + api + "PlayParameters, " + api + crit + ", " + res + "<" + api + "PlayFeedback>)";
    };
    const std::vector<std::pair<Call, std::string>> table{
        {getQueryInfo("Track", prof, {}), queryInfo("Track")},
        {getQueryInfo("Performer", prof, {}), queryInfo("Performer")},
        {getQueryInfo("Work", prof, {}), queryInfo("Work")},
        {getQueryInfo("History", prof, {}), queryInfo("History")},
        {getQueryInfo("Album", prof, {}), queryInfo("Album")},
        {disposeQueryInfo("Track"), api + "TrackQueryInfo::Dispose()"},
        {disposeQueryInfo("Performer"), api + "PerformerQueryInfo::Dispose()"},
        {disposeQueryInfo("Work"), api + "WorkQueryInfo::Dispose()"},
        {playQuery(rem, "Track", 1, prof, "now", {}), playQ("Track", "TrackQueryCriteria")},
        {playQuery(rem, "Performer", 1, prof, "now", {}), playQ("Performer", "PerformerQueryCriteria")},
        {playQuery(rem, "Composer", 1, prof, "now", {}), playQ("Composer", "PerformerQueryCriteria")},
        {playQuery(rem, "Work", 1, prof, "now", {}), playQ("Work", "WorkQueryCriteria")},
        {playViewRadio(rem, "Track", 1, prof, Bytes(), {}, false),
         api + "Transport::PlaySwim(" + api + "Zone, System.Sooid, " + api + "SwimParameters, " + res + "<" + api + "PlayFeedback>)"},
        {zoneDisplaySetName("x"), api + "ZoneDisplay::SetName(string, " + res + ")"},
        {zoneDisplayAddAutomaticZone(1), api + "ZoneDisplay::AddAutomaticZone(" + api + "Zone, " + res + ")"},
        {zoneDisplayRemoveAutomaticZone(1), api + "ZoneDisplay::RemoveAutomaticZone(" + api + "Zone, " + res + ")"},
        {zoneDisplaySetIsEnabled(true), api + "ZoneDisplay::SetIsEnabled(bool, " + res + ")"},
        {zoneDisplaySetEnableLyrics(true), api + "ZoneDisplay::SetEnableLyrics(bool, " + res + ")"},
        {getTrackExportInfoForTracks({1}), api + "Library::GetTrackExportInfoForTracks(" + en + api + "TrackBase>, " + res + "<System.Collections.Generic.IList<" + api + "TrackExportInfo>>)"},
        {getDiscoverData(rem, prof, 1970, 12), api + "Library::GetDiscoverData(" + api + "GetDiscoverDataParameters, " + res + "<" + api + "DiscoverResult>)"},
        {discoverResultDispose(), api + "DiscoverResult::Dispose()"},
        {getProfileStats(1, "week"), api + "Library::GetProfileStats(" + api + "Profile, string, " + res + "<" + api + "ProfileStats>)"},
        {profileStatsDiscard(), api + "ProfileStats::Discard()"},
        {getShareLink(prof, "AlbumBase", 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "AlbumBase, " + res + "<string>)"},
        {getShareLink(prof, "TrackBase", 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "TrackBase, " + res + "<string>)"},
        {getShareLink(prof, "PerformerBase", 1), api + "Sharing::GetShareLink(System.Sooid, " + api + "PerformerBase, " + res + "<string>)"},
        {showDiscoveryStripForAll(prof), api + "Library::ShowDiscoveryStripForAllPerformers(System.Sooid, " + res + ")"},
        {getHiddenDiscoveryStripCount(prof), api + "Library::GetHiddenDiscoveryStripCount(System.Sooid, " + res + "<int>)"},
        {mixGetItems(), api + "Mix::GetItems(" + res + "<" + api + "DataList<" + api + "MixItem>>)"},
    };
    for (const auto &[c, expect] : table)
        CHECK_EQ(c.signature(), expect);
    // Dispose / Discard have no callback: they go out without a reply id.
    for (const Call &c : {disposeQueryInfo("Track"), discoverResultDispose(), profileStatsDiscard()})
        CHECK_MSG(!c.reply, c.signature());
    CHECK(getQueryInfo("Track", prof, {}).reply && playQuery(rem, "Work", 1, prof, "now", {}).reply);
}

TEST_CASE(moreArgumentBytes)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const Bytes prof = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    // 901 = 0x8705, 902 = 0x8706.
    CHECK_EQ(toHex(zoneDisplaySetName("Kitchen").args), "07" "4b69746368656e");
    CHECK_EQ(toHex(zoneDisplayAddAutomaticZone(901).args), "8705");
    CHECK_EQ(toHex(zoneDisplayRemoveAutomaticZone(901).args), "8705");
    CHECK_EQ(toHex(zoneDisplaySetIsEnabled(true).args), "01");
    CHECK_EQ(toHex(zoneDisplaySetEnableLyrics(false).args), "00");
    CHECK_EQ(toHex(getTrackExportInfoForTracks({901, 902}).args), "05" "02" "8705" "8706");
    CHECK_EQ(toHex(getProfileStats(901, "week").args), "8705" "04" "7765656b");
    CHECK_EQ(getShareLink(prof, "AlbumBase", 901).args, Args().sooid(prof).data() + fromHex("8705"));
    CHECK_EQ(showDiscoveryStripForAll(prof).args, Args().sooid(prof).data());
    CHECK_EQ(getHiddenDiscoveryStripCount(prof).args, Args().sooid(prof).data());
    CHECK(mixGetItems().args.empty() && discoverResultDispose().args.empty() && profileStatsDiscard().args.empty());

    // Library::Get<Kind>QueryInfo(Sooid, <Kind>QueryCriteria, cb): the Sooid, then the criteria struct as it is.
    const Bytes crit = buildStruct(rem, "Sooloos.Broker.Api.TrackQueryCriteria", {{"UiLanguage", "en"}, {"TextFilter", "yuru"}});
    CHECK_EQ(getQueryInfo("Track", prof, crit).args, Args().sooid(prof).data() + crit);

    // Transport::Play<Kind>Query(Zone, Sooid, PlayParameters, <Kind>QueryCriteria, cb).
    auto playParams = [&](const std::string &how) { return playQuery(rem, "Track", 901, prof, how, crit).args; };
    const Bytes head = Args().ref(901).sooid(prof).data();
    for (const std::string how : {"now", "shuffle", "next", "queue"}) {
        const Bytes a = playParams(how);
        CHECK(a.starts_with(head));
        CHECK(a.ends_with(crit));
        // PlayParameters, as a struct: flexLong(1) + typeId + bodyLen + [member#, value]* + 0.
        const Bytes tail = a.mid(head.size());
        BinaryReader r(tail);
        CHECK_EQ(r.flexLong(), uint64_t(1));
        r.flexInt();
        const uint32_t len = r.flexInt();
        const int64_t before = r.remaining();
        std::vector<std::pair<uint32_t, uint32_t>> members;   // (member + 1, value) for the enum / bool ones
        for (uint32_t idx = r.flexInt(); idx != 0 && r.ok(); idx = r.flexInt()) {
            const uint32_t v = r.flexInt();
            members.push_back({idx, v});
        }
        CHECK_EQ(int64_t(len), before - r.remaining());
        // PlayParameters members: Priority 1 (PlayPriority: Now 0, Next 3, Queue 4), Shuffle 2.
        if (how == "now")
            CHECK(members.empty());
        else if (how == "shuffle")
            CHECK(members == (std::vector<std::pair<uint32_t, uint32_t>>{{2u, 1u}}));
        else
            CHECK(members == (std::vector<std::pair<uint32_t, uint32_t>>{{1u, how == "next" ? 3u : 4u}}));
    }
    // The composer kind goes to PlayComposerQuery with the performer criteria type.
    CHECK_EQ(playQuery(rem, "Composer", 901, prof, "now", crit).method, "PlayComposerQuery");
    // Start radio on a view: SwimParameters carries the criteria as its <Kind>Criteria member and limits nothing to the seed.
    const Call radio = playViewRadio(rem, "Track", 901, prof, Bytes(16, 'b'), crit, true);
    CHECK(radio.args.starts_with(head));
    CHECK(contains(radio.args, crit));
    CHECK(contains(radio.args, Bytes(16, 'b')));

    // GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount}.
    const Bytes dd = getDiscoverData(rem, prof, 1970, 12).args;
    BinaryReader r(dd);
    CHECK_EQ(r.flexLong(), uint64_t(1));
    r.flexInt();
    const uint32_t bodyLen = r.flexInt();
    CHECK_EQ(int64_t(bodyLen), r.remaining());
    CHECK_EQ(r.flexInt(), 1u);
    CHECK_EQ(r.sooid(), prof);
    CHECK_EQ(r.flexInt(), 2u);
    CHECK_EQ(r.integer(), 1970);
    CHECK_EQ(r.flexInt(), 3u);
    CHECK_EQ(r.integer(), 12);
    CHECK_EQ(r.flexInt(), 0u);
    CHECK(r.ok() && r.atEnd());
}

// ExportTrack's file names (Roon.Client.Models.ExportUtils.CleanPathComponent / ExportTrack._ComputeOutputPath).
// Item menus (docs "Item menus"): the strings are TypeDirectory.cs's, the bytes the usual ref collections.
TEST_CASE(itemMenuCalls)
{
    using namespace calls;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string res = "Base.ResultCallback";
    const std::string en = "System.Collections.Generic.IEnumerable<";
    const std::string il = "System.Collections.Generic.IList<";
    const std::string infos = res + "<" + il + api + "TrackExportInfo>>)";
    const std::vector<std::pair<Call, std::string>> table{
        {getTrackExportInfoFor("Tracks", {1}), api + "Library::GetTrackExportInfoForTracks(" + en + api + "TrackBase>, " + infos},
        {getTrackExportInfoFor("Albums", {1}), api + "Library::GetTrackExportInfoForAlbums(" + en + api + "AlbumBase>, " + infos},
        {getTrackExportInfoFor("Performers", {1}), api + "Library::GetTrackExportInfoForPerformers(" + en + api + "PerformerBase>, " + infos},
        {getTrackExportInfoFor("Composers", {1}), api + "Library::GetTrackExportInfoForComposers(" + en + api + "PerformerBase>, " + infos},
        {getTrackExportInfoFor("Works", {1}), api + "Library::GetTrackExportInfoForWorks(" + en + api + "WorkBase>, " + infos},
        {getTrackExportInfoFor("Performances", {1}), api + "Library::GetTrackExportInfoForPerformances(" + en + api + "PerformanceBase>, " + infos},
        {reportJunkContent({1}), api + "Library::ReportJunkContent(" + il + api + "AlbumBase>, " + res + ")"},
        {setMainImage(1, 2), api + "Library::SetMainImage(" + api + "AlbumBase, " + api + "AuxFileBase, " + res + ")"},
        {radioLibrary(true, {1}), api + "Radio::AddToLibrary(" + il + api + "Channel>, " + res + ")"},
        {radioLibrary(false, {1}), api + "Radio::RemoveFromLibrary(" + il + api + "Channel>, " + res + ")"},
    };
    for (const auto &[c, expect] : table) {
        CHECK_EQ(c.signature(), expect);
        CHECK_MSG(c.reply, c.signature());
    }
    // The typed export is the old Tracks call for tracks, byte for byte. 901 = 0x8705, 902 = 0x8706.
    CHECK_EQ(getTrackExportInfoFor("Tracks", {901, 902}).args, getTrackExportInfoForTracks({901, 902}).args);
    CHECK_EQ(toHex(getTrackExportInfoFor("Albums", {901}).args), "03" "01" "8705");
    CHECK_EQ(toHex(reportJunkContent({901, 902}).args), "05" "02" "8705" "8706");
    CHECK_EQ(toHex(setMainImage(901, 902).args), "8705" "8706");
    CHECK_EQ(toHex(radioLibrary(false, {902}).args), "03" "01" "8706");
}

TEST_CASE(exportNaming)
{
    using namespace calls;
    CHECK_EQ(exportCleanPath("AC/DC: Live?"), "AC_DC_ Live_");
    CHECK_EQ(exportCleanPath("  ..Who's (Next) [1971] & {Co}, a_b-c..  "), "Who's (Next) [1971] & {Co}, a_b-c");
    CHECK_EQ(exportCleanPath("ゆるゆり 大室櫻子"), "ゆるゆり 大室櫻子");
    CHECK_EQ(exportCleanPath(std::string(100, 'x')).size(), size_t(70));
    CHECK_EQ(exportCleanPath("a\u0301b").size(), size_t(3));   // letter + combining mark: the mark is not a letter -> "_"
    CHECK_EQ(exportOutputPath("Kessoku Band", "Kessoku Band", "Deluxe", "Guitar, Loneliness and Blue Planet", 3, 1, false, "/music/x/y.flac"),
             "Kessoku Band/Kessoku Band (Deluxe)/1-03 Guitar, Loneliness and Blue Planet.flac");
    CHECK_EQ(exportOutputPath("A", "B", "", "T", 7, 0, true, "http://core/x/a.b/file"),
             "A/B/07 T.mqa");   // no extension on the last path segment; MQA adds ".mqa"
    CHECK_EQ(exportOutputPath(std::nullopt, std::nullopt, "", std::nullopt, 0, 0, false, "C:\\m\\z.M4A"),
             "Unknown Artist/Unknown Album/00 Unknown Title.M4A");

    // What QChar did per UTF-16 unit, which the port has to spell out: a code point outside the BMP is two surrogates,
    // each neither letter nor digit, so it becomes two underscores; the 70 is a count of UTF-16 units.
    CHECK_EQ(exportCleanPath("x\U0001D11Ey"), "x__y");              // MUSICAL SYMBOL G CLEF
    CHECK_EQ(exportCleanPath("\U0001F600"), "__");                   // emoji
    CHECK_EQ(exportCleanPath("\U00020BB7"), "__");                   // CJK Extension B letter: still two surrogates
    CHECK_EQ(exportCleanPath("\u00e9\u3042\u0661\u2167"), "\u00e9\u3042\u0661_");   // é, hiragana, ARABIC-INDIC DIGIT ONE kept; ROMAN NUMERAL EIGHT (Nl) is neither letter nor digit
    CHECK_EQ(exportCleanPath("\u00b2\u00bd"), "__");                // No is not a digit either
    CHECK_EQ(exportCleanPath("\u3000a\u3000"), "_a_");              // IDEOGRAPHIC SPACE is cleaned to "_" before trimming sees it
    CHECK_EQ(exportCleanPath(std::string(60, 'x') + "\U0001F600" + std::string(20, 'y')), std::string(60, 'x') + "__" + std::string(8, 'y'));
    CHECK_EQ(exportCleanPath(std::string(69, 'x') + "\u3042z"), std::string(69, 'x') + "\u3042");   // 70 units: the cut is after the hiragana
    CHECK_EQ(exportCleanPath(std::string(70, ' ') + "z"), "");        // 70 spaces, cut, trimmed
    // Names come out NFC: decomposed Hangul jamo compose, the Angstrom sign becomes A with ring above.
    CHECK_EQ(exportOutputPath("\u1112\u1161\u11ab", "\u212b", "", "T", 1, 0, false, "/x/y.flac"), "\ud55c/\u00c5/01 T.flac");
    // Only the extension of the source path is not cleaned: it goes through NFC as it is (a BOM stays, QString::normalized() keeps it too).
    CHECK_EQ(exportOutputPath("A", "B", "", "T", 1, 0, false, "/x/y.fl\ufeffac"), "A/B/01 T.fl\ufeffac");
    CHECK_EQ(exportOutputPath("A", "B", "", "T", 1, 0, false, "/x/y.e\u0301"), "A/B/01 T.\u00e9");
}

TEST_CASE(gapProfileRatingBlob)
{
    // ProfileData<int?>: integer(n), then per profile sooid + optional integer (bool + value).
    const Bytes a = fromHex("3f0102030405060708090a0b0c0d0e0f10");
    const Bytes b = fromHex("3f1102030405060708090a0b0c0d0e0f10");
    BinaryWriter w;
    w.integer(2).sooid(a).boolean(true).integer(7).sooid(b).boolean(false);
    CHECK_EQ(profileRatingFor(w.data(), a), 7);
    CHECK_EQ(profileRatingFor(w.data(), b), -1);
    CHECK_EQ(profileRatingFor(w.data(), fromHex("3fff")), -1);
    CHECK_EQ(profileRatingFor(Bytes(), a), -1);
}

// ---- beyond tst_intern: the graph value's QVariant rules. Right-hand sides were printed by Qt 6.12
// (QVariant(...).toInt() etc. in a scratch oracle) where Qt has an answer.
TEST_CASE(valueConversionsFollowQVariant)
{
    CHECK_EQ(Value("3.7").toInt(), 0);              // QVariant(QString("3.7")).toInt()
    CHECK_EQ(Value(" 42 ").toInt(), 42);
    CHECK_EQ(Value(3.7).toInt(), 4);                // doubles round
    CHECK_EQ(Value("0x10").toInt(), 0);
    CHECK_EQ(Value(-1).toULongLong(), 18446744073709551615ull);
    CHECK_EQ(Value("-1").toULongLong(), 0ull);
    CHECK_EQ(Value("False").toBool(), false);
    CHECK_EQ(Value("no").toBool(), true);
    CHECK_EQ(Value("0").toBool(), false);
    CHECK_EQ(Value(" ").toBool(), true);
    CHECK_EQ(Value(Bytes("FALSE")).toBool(), false);
    CHECK_EQ(Value(Bytes(1, '\0')).toBool(), true);
    CHECK_EQ(Value(5).toByteArray(), Bytes("5"));
    CHECK_EQ(Value(true).toByteArray(), Bytes("true"));
    CHECK_EQ(Value(" 2.5 ").toDouble(), 2.5);
    CHECK_EQ(Value("1e3").toDouble(), 1000.0);
    CHECK_EQ(toHex(Value(Bytes("\xff" "a")).toString()), "efbfbd61");
    CHECK_EQ(Value(0.25).toString(), "0.25");
    CHECK_EQ(Value(uint64_t(11331145572057096311ULL)).toString(), "11331145572057096311");
    // A ref converts to no number (QVariant::fromValue(ObjRef).toULongLong() is 0), only refOid() reads it.
    CHECK_EQ(Value(ObjRef{901}).toULongLong(), 0ull);
    CHECK_EQ(Value(ObjRef{901}).refOid(), 901ull);
    CHECK_EQ(Value(ObjRef{901}).toString(), "");
    // Numbers compare across kinds, text and bytes don't.
    CHECK(Value(1) == Value(true));
    CHECK(Value(1) == Value(uint64_t(1)));
    CHECK(Value(2) == Value(2.0));
    CHECK(!(Value(-1) == Value(uint64_t(18446744073709551615ull))));
    CHECK(!(Value("a") == Value(Bytes("a"))));
    CHECK(Value() == Value());
    CHECK(!Value().isValid());
    // Text vs bytes pick different encodings in a struct member (propType 23: bytes go raw).
    CHECK_EQ(toHex(serializeValue(23, Bytes("\x05"))), "05");
    CHECK_EQ(toHex(serializeValue(23, uint64_t(901))), "8705");
    CHECK_EQ(toHex(serializeValue(21, Value())), "8fffffff7f");   // a null QByteArray
    CHECK_EQ(toHex(serializeValue(21, Bytes())), "00");
    // The prop boundary.
    const Value m = ValueMap{{"b", Bytes("x")}, {"r", ObjRef{7}}, {"l", ValueList{1, "two"}}, {"n", Value()}};
    CHECK_EQ(loom::base::dumpJson(m.toJson()), R"({"b":"x","l":[1,"two"],"n":null,"r":null})");
    CHECK(Value::fromJson(Json::parse(R"({"a":[1,-2,2.5,"s",true,null]})")) ==
          Value(ValueMap{{"a", ValueList{1, -2, 2.5, "s", true, Value()}}}));
}

// ---- beyond tst_intern: a whole Session against a fake Core in this process (127.0.0.1) ----------
// The ROON handshake, ConnectRequest, GETSVC(root) answered after the initial FLUSH (as her Core
// does), a CALL with its DEFMETHOD, a server PING that wants an answer, then the Core hanging up.
TEST_CASE(sessionAgainstFakeCore)
{
    const int lfd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    REQUIRE(lfd >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t al = sizeof a;
    if (::bind(lfd, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0 || ::listen(lfd, 1) < 0) {
        ::close(lfd);
        std::printf("    (skipped: no loopback)\n");
        return;
    }
    getsockname(lfd, reinterpret_cast<sockaddr *>(&a), &al);
    const uint16_t port = ntohs(a.sin_port);
    const Bytes profileId = fromHex("0104f8f025da53d0498315a4c56ec489e8");

    std::string serverLog;
    std::atomic<bool> callAnswered{false};
    std::thread core([&] {
        const int c = ::accept(lfd, nullptr, nullptr);
        if (c < 0)
            return;
        timeval tv{5, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        auto readN = [&](size_t n) {
            std::string out;
            char buf[256];
            while (out.size() < n) {
                const ssize_t r = ::recv(c, buf, std::min(sizeof buf, n - out.size()), 0);
                if (r <= 0)
                    break;
                out.append(buf, size_t(r));
            }
            return out;
        };
        auto sendAll = [&](const std::string &b) { ::send(c, b.data(), b.size(), MSG_NOSIGNAL); };
        FrameParser parser;
        std::vector<Frame> pending;
        auto nextFrame = [&]() -> std::optional<Frame> {
            char buf[4096];
            while (pending.empty()) {
                const ssize_t r = ::recv(c, buf, sizeof buf, 0);
                if (r <= 0)
                    return std::nullopt;
                for (Frame &f : parser.push(std::string_view(buf, size_t(r))))
                    pending.push_back(std::move(f));
            }
            Frame f = std::move(pending.front());
            pending.erase(pending.begin());
            return f;
        };
        const std::string hello = readN(38);   // ROON 01 04 + server broker + client broker
        serverLog += hello.substr(0, 6) == std::string("ROON\x01\x04", 6) && hello.substr(6, 16) == std::string(Connection::brokerIdFromCoreId("01234567-89ab-cdef-0123-456789abcdef")) ? "hello;" : "badhello;";
        sendAll(std::string("ROON\x01\x80", 6));
        serverLog += readN(6) == std::string("ROON\x01\x02", 6) ? "step2;" : "badstep2;";
        sendAll(std::string("ROON\x01\x82", 6) + std::string(16, 's'));
        auto cr = nextFrame();   // the ConnectRequest: SENDMSG with rid 1
        serverLog += cr && cr->cmd == CmdSendMsg && cr->rid == 1u ? "connect;" : "badconnect;";
        sendAll(encodeResponse(1, ""));   // ConnectResponse
        auto getsvc = nextFrame();
        if (!getsvc || getsvc->cmd != CmdGetSvc || !getsvc->rid) {
            serverLog += "badgetsvc;";
            ::close(c);
            return;
        }
        serverLog += toHex(getsvc->body) == "bcd36e8478a3e111b2725b4a6188709b" ? "getsvc;" : "badguid;";
        // The initial graph, its FLUSH, then the GETSVC answer (null status = success, root oid 77).
        sendAll(defType(10, "Sooloos.Broker.Api.Profile", {{"Sooloos.Broker.Api.Profile::ProfileId", PropType::Sooid}})
                + encodeRequest(SrvPushObj, BinaryWriter().flexLong(5).flexInt(10).flexInt(1).sooid(profileId).flexInt(0).data(), std::nullopt)
                + encodeRequest(SrvFlush, "", std::nullopt)
                + encodeResponse(*getsvc->rid, BinaryWriter().nullString().flexLong(77).data()));
        auto defm = nextFrame();
        serverLog += defm && defm->cmd == CmdDefMethod && !defm->rid ? "defmethod;" : "baddefmethod;";
        auto call = nextFrame();
        if (call && call->cmd == CmdCall && call->rid) {
            BinaryReader r(call->body);
            serverLog += std::format("call@{};", r.flexLong());
            sendAll(encodeResponse(*call->rid, BinaryWriter().string("Success").byte(42).data()));
        }
        while (!callAnswered)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        sendAll(encodeRequest(SrvPing, "", 99u));
        auto pong = nextFrame();
        serverLog += pong && pong->isResponse && pong->rid == 99u && pong->isFinal ? "pong;" : "badpong;";
        ::close(c);
    });

    Session session;
    bool ready = false;
    std::string closedReason;
    std::vector<Session::State> states;
    session.ready.connect([&] { ready = true; });
    session.closed.connect([&](const std::string &r) { closedReason = r; });
    session.stateChanged.connect([&](Session::State s) { states.push_back(s); });
    session.open("127.0.0.1", "01234567-89ab-cdef-0123-456789abcdef", port);
    auto spin = [](const std::function<bool()> &done) {
        const int64_t end = loom::base::Loop::nowMs() + 5000;
        while (!done() && loom::base::Loop::nowMs() < end)
            loom::base::Loop::instance().processEvents(50);
        return done();
    };
    CHECK(spin([&] { return ready; }));
    CHECK_EQ(session.rootOid(), uint64_t(77));
    CHECK_EQ(session.profileId(), profileId);
    CHECK_EQ(session.serviceOid("Profile"), uint64_t(5));
    CallResult got;
    bool answered = false;
    session.call(1234, "Library", "GetSomething", {"ResultCallback"}, {}, [&](const CallResult &r) {
        got = r;
        answered = true;
        callAnswered = true;
    });
    CHECK(spin([&] { return answered; }));
    CHECK(got.success);
    CHECK_EQ(toHex(got.payload), "2a");
    CHECK(spin([&] { return !closedReason.empty(); }));
    core.join();
    ::close(lfd);
    CHECK_EQ(serverLog, "hello;step2;connect;getsvc;defmethod;call@1234;pong;");
    CHECK_EQ(session.pingsReceived(), 1);
    CHECK_EQ(closedReason, "The remote host closed the connection");
    CHECK(states == (std::vector<Session::State>{Session::State::Connecting, Session::State::Loading, Session::State::Ready,
                                                 Session::State::Closed}));
}

// ---- Device Setup and Settings > Audio (DeviceCalls.h): every setter of the table against TypeDirectory.cs's
// AudioDeviceSetup strings (all 41 listed; the table covers every Set* but SetProduct / SetBridgedProduct /
// SetVolumeLimits, which have their own builders), the device actions, and the argument blocks.
TEST_CASE(deviceSetupSignaturesMatchTypeDirectory)
{
    using namespace calls;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string res = "Base.ResultCallback";
    const std::set<std::string> catalog{
        "Sooloos.Broker.Api.AudioDeviceSetup::Abort(Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::AirPlay_SetIsCompatMode(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Commit(Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Devialet_SetBufferSize(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetBufferSize(double?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetClockMasterPriority(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetDisableMQADeviceSupport(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetEventDrivenMode(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetForceMaxVolume(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetIntegerMode(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetNastyFormatProbe(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetSyncAdjustment(double?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetUseMaxBufferSize(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RAAT_SetUsePowerOfTwoBufferSize(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::RestoreDefaults(Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetAutoSleepSeconds(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetBridgedProduct(Sooloos.Broker.Api.Product, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetDsdStrategy(Sooloos.Broker.Api.DsdStrategy, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetEnableMQACoreDecoder(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetEnableStereoChannelMapping(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetExclusiveMode(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetExternalSourceControls(System.Collections.Generic.IList<Sooloos.Broker.Api.ExternalSourceControl>, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetIsPrivate(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetMaxBitsPerSample(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetMaxDsdSampleRateMultiplier(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetMaxSampleRateMultiplier(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetMQACapabilities(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetOutputChannels(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetOutputMixing(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetProduct(Sooloos.Broker.Api.Product, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetResyncDelay(double, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetSwapRearAndSurroundChannels(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetVolumeControl(Sooloos.Broker.Api.AudioDeviceVolumeControl, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::SetVolumeLimits(double?, double?, double?, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetBrightness(int, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetInactiveDisplay(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetNowPlayingDisplay2(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetNowPlayingDisplay(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetTimeZone(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetUse24HourClock(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.AudioDeviceSetup::Squeezebox_SetUseFlacCompression(bool, Base.ResultCallback)",
    };
    CHECK_EQ(catalog.size(), size_t(41));
    std::set<std::string> covered;
    for (const SetupField &f : setupFields()) {
        const std::string sig = setupSet(f, {}).signature();
        CHECK_MSG(catalog.contains(sig), sig);
        CHECK_MSG(covered.insert(sig).second, sig);   // one row per setter
        CHECK_MSG(setupField(f.key) == &f, f.key);
    }
    for (const Call &c : {setupRestoreDefaults(), setupSetBridgedProduct(1), setupSetProduct(1), setupCommit(), setupAbort(),
                          setupSetVolumeLimits(0, 0, 0)})
        covered.insert(c.signature());
    // Every setter of the catalog is reachable.
    CHECK_EQ(covered, catalog);

    Connection conn;
    Remoting rem(conn);
    const std::vector<std::pair<Call, std::string>> table{
        {beginSetupPlain("RaatServerAudioDevice"), api + "RaatServerAudioDevice::BeginSetup(" + res + "<" + api + "AudioDeviceSetup>)"},
        {beginSetupPlain("AirPlayAudioDevice"), api + "AirPlayAudioDevice::BeginSetup(" + res + "<" + api + "AudioDeviceSetup>)"},
        {deviceEnable("RaatServerAudioDevice"), api + "RaatServerAudioDevice::Enable(" + res + "<" + api + "Endpoint>)"},
        {deviceEnable("RaatAudioDevice"), api + "RaatAudioDevice::Enable(" + res + "<" + api + "Endpoint>)"},
        {deviceDisable("RaatServerAudioDevice"), api + "RaatServerAudioDevice::Disable(" + res + ")"},
        {airplayEnable(std::string("1234")), api + "AirPlayAudioDevice::Enable(string, " + res + "<" + api + "Endpoint>)"},
        {airplayStartPin(), api + "AirPlayAudioDevice::StartPin(" + res + "<bool>)"},
        {raatServerRefresh(), api + "RaatServer::Refresh(" + res + ")"},
        {raatServerDeviceRetry(), api + "RaatServerAudioDevice::Retry(" + res + ")"},
        {raatDeviceForceExit(), api + "RaatAudioDevice::ForceExit()"},
        {hqplayerRemove(), api + "HQPlayerAudioDevice::Remove(" + res + ")"},
        {deviceDbGetVendors(rem, "x", 0, false), api + "DeviceDb::GetVendors(" + api + "VendorCriteria, " + res + "<" + api + "DataList<" + api + "Vendor>>)"},
        {deviceDbGetProductsBy(rem, "x", 5, true, 7), api + "DeviceDb::GetProducts(" + api + "ProductCriteria, " + res + "<" + api + "DataList<" + api + "Product>>)"},
    };
    for (const auto &[c, expect] : table)
        CHECK_EQ(c.signature(), expect);
    CHECK(!raatDeviceForceExit().reply);
    CHECK(raatServerRefresh().reply && hqplayerRemove().reply);
}

TEST_CASE(deviceSetupArgumentBytes)
{
    using namespace calls;
    using loom::base::Json;
    // bool, int, int? (null = Default), double, double?, string, enum by name, a ref, a ref list.
    CHECK_EQ(toHex(*setupArgs(SetupArg::Bool, Json(true))), "01");
    CHECK_EQ(toHex(*setupArgs(SetupArg::Int, Json(-1))), toHex(BinaryWriter().integer(-1).data()));
    CHECK_EQ(toHex(*setupArgs(SetupArg::NullableInt, Json(nullptr))), "00");
    CHECK_EQ(toHex(*setupArgs(SetupArg::NullableInt, Json(4))), "0104");
    CHECK_EQ(*setupArgs(SetupArg::Double, Json(0.5)), BinaryWriter().f64(0.5).data());
    CHECK_EQ(*setupArgs(SetupArg::NullableDouble, Json(0.25)), BinaryWriter().boolean(true).f64(0.25).data());
    CHECK_EQ(toHex(*setupArgs(SetupArg::NullableDouble, Json(nullptr))), "00");
    CHECK_EQ(toHex(*setupArgs(SetupArg::String, Json("downmix_only"))), toHex(BinaryWriter().string("downmix_only").data()));
    // DsdStrategy: ConvertToPcm 0, EncapsulateDcs 1, EncapsulateDop 2, Native 3 (Roon.Broker.Api/DsdStrategy.cs).
    CHECK_EQ(toHex(*setupArgs(SetupArg::DsdStrategy, Json("EncapsulateDop"))), "02");
    CHECK_EQ(toHex(*setupArgs(SetupArg::DsdStrategy, Json("Native"))), "03");
    CHECK(!setupArgs(SetupArg::DsdStrategy, Json("Bogus")));
    CHECK_EQ(toHex(*setupArgs(SetupArg::Ref, Json("901"))), "8705");
    CHECK_EQ(*setupArgs(SetupArg::RefList, Json::array({"901", "902"})), Args().refCollection({901, 902}).data());
    // Wrong kinds are refused, not coerced.
    CHECK(!setupArgs(SetupArg::Bool, Json(1)));
    CHECK(!setupArgs(SetupArg::String, Json(3)));
    CHECK(!setupArgs(SetupArg::Ref, Json(nullptr)));
    CHECK_EQ(toHex(setupSetBridgedProduct(901).args), "8705");
    CHECK(setupRestoreDefaults().args.empty() && raatServerRefresh().args.empty() && airplayStartPin().args.empty());
    CHECK_EQ(airplayEnable(std::string("ab")).args, Args().str("ab").data());
    CHECK_EQ(airplayEnable(std::nullopt).args, Args().nullStr().data());
    // The picker's criteria: TextFilter, AutodetectDevice / AutodetectBridgedDevice, RequireVendors [vendor].
    Connection conn;
    Remoting rem(conn);
    const Bytes plain = deviceDbGetProductsBy(rem, "dac", 0, false, 0).args;
    CHECK_EQ(plain, deviceDbGetProducts(rem, "dac").args);   // the same struct the old picker sent
    const Bytes vendor = deviceDbGetProductsBy(rem, "", 0, false, 901).args;
    CHECK(contains(vendor, fromHex("0301" "8705")));          // IList member: len 3, count 1, ref 901
    const Bytes detect = deviceDbGetVendors(rem, "", 901, true).args;
    CHECK(contains(detect, fromHex("8705")));
}

// ---- Settings that need the Core (SettingsCalls.h): TypeDirectory.cs strings verbatim, then the argument blocks.
TEST_CASE(settingsSignaturesMatchTypeDirectory)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const std::set<std::string> catalog{
        "Sooloos.Broker.Api.Backups::AddAutomaticBackupDestination(Sooloos.Broker.Api.AutomaticBackupDestinationConfig, Base.ResultCallback<Sooloos.Broker.Api.AutomaticBackupDestination>)",
        "Sooloos.Broker.Api.Backups::ClearRestoreProgress()",
        "Sooloos.Broker.Api.Backups::EditAutomaticBackupDestination(Sooloos.Broker.Api.AutomaticBackupDestination, Sooloos.Broker.Api.AutomaticBackupDestinationEditConfig, Base.ResultCallback)",
        "Sooloos.Broker.Api.Backups::RemoveAutomaticBackupDestination(Sooloos.Broker.Api.AutomaticBackupDestination, Base.ResultCallback)",
        "Sooloos.Broker.Api.Backups::RemoveBackup(Sooloos.Broker.Api.FileSystemEntry, string, string, Base.ResultCallback<Sooloos.Broker.Api.BackupStatus>)",
        "Sooloos.Broker.Api.Backups::RestoreBackup2(Sooloos.Broker.Api.FileSystemEntry, string, string)",
        "Sooloos.Broker.Api.KKBox::SetDesiredStreamFormat(Sooloos.Broker.Api.KKBoxStreamFormat, Base.ResultCallback)",
        "Sooloos.Broker.Api.KKBox::SyncLibrary()",
        "Sooloos.Broker.Api.Library::SetPreferredStreamingService(string, Base.ResultCallback)",
        "Sooloos.Broker.Api.Locations::SetImportLocation(Sooloos.Broker.Api.Location)",
        "Sooloos.Broker.Api.Mobile::SetCurrentPort(int?, Base.ResultCallback)",
        "Sooloos.Broker.Api.Mobile::VerifyPortForward(Base.ResultCallback)",
        "Sooloos.Broker.Api.Nugs::SetDesiredStreamFormat(Sooloos.Broker.Api.NugsStreamFormat, Base.ResultCallback)",
        "Sooloos.Broker.Api.Profile::Edit(Sooloos.Broker.Api.ProfileEdit, Base.ResultCallback)",
        "Sooloos.Broker.Api.Profile::SetScrobbleRadioTracksLastFm(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.Profile::SetScrobbleRadioTracksListenBrainz(bool, Base.ResultCallback)",
        "Sooloos.Broker.Api.Qobuz::SetDesiredStreamFormat(Sooloos.Broker.Api.QobuzStreamFormat, Base.ResultCallback)",
        "Sooloos.Broker.Api.Qobuz::SyncLibrary()",
        "Sooloos.Broker.Api.RoonApiExtension::GetSettings(Base.ResultCallback<Sooloos.Broker.Api.RoonApiSettings>)",
        "Sooloos.Broker.Api.RoonApiSettings::ButtonPress(string, string, Base.ResultCallback<Sooloos.Broker.Api.RoonApiSettingsButtonPressResult>)",
        "Sooloos.Broker.Api.RoonApiSettings::Destroy()",
        "Sooloos.Broker.Api.RoonApiSettings::SaveSettings(string, bool, Base.ResultCallback<Sooloos.Broker.Api.RoonApiSettingsSaveResult>)",
        "Sooloos.Broker.Api.Tidal::SetDesiredStreamFormat(Sooloos.Broker.Api.TidalStreamFormat, Base.ResultCallback)",
        "Sooloos.Broker.Api.Tidal::SyncLibrary()",
    };
    ProfileEditArgs pe;
    pe.name = std::string("Noa");
    const std::vector<Call> mine{
        backupsAddDestination(rem, 3600, 86400, 10, 901), backupsClearRestoreProgress(), backupsEditDestination(rem, 900, 3600, 86400, 10, 0),
        backupsRemoveDestination(900), backupsRemoveBackup(901, "m", "b"), backupsRestore2(901, "m", "b"),
        serviceSetDesiredStreamFormat("KKBox", 3), serviceSyncLibrary("KKBox"), librarySetPreferredStreamingService("Tidal"),
        locationsSetImportLocation(901), mobileSetCurrentPort(std::nullopt), mobileVerifyPortForward(),
        serviceSetDesiredStreamFormat("Nugs", 2), profileEdit(rem, pe), profileSetScrobbleRadio(false, true),
        profileSetScrobbleRadio(true, true), serviceSetDesiredStreamFormat("Qobuz", 3), serviceSyncLibrary("Qobuz"),
        extensionGetSettings(), extensionButtonPress("b", "{}"), extensionSettingsDestroy(), extensionSaveSettings("{}", true),
        serviceSetDesiredStreamFormat("Tidal", 0), serviceSyncLibrary("Tidal"),
    };
    std::set<std::string> got;
    for (const Call &c : mine) {
        CHECK_MSG(catalog.contains(c.signature()), c.signature());
        got.insert(c.signature());
    }
    CHECK_EQ(got, catalog);
    // No-callback ones go out without a reply id.
    for (const Call &c : {backupsClearRestoreProgress(), backupsRestore2(1, "m", "b"), serviceSyncLibrary("Tidal"),
                          locationsSetImportLocation(1), extensionSettingsDestroy()})
        CHECK_MSG(!c.reply, c.signature());
}

// Signing in (AccountCalls.h), the same way.
TEST_CASE(accountSignaturesMatchTypeDirectory)
{
    using namespace calls;
    Connection conn;
    Remoting rem(conn);
    const std::string a = "Sooloos.Broker.Api.", cb = "Base.ResultCallback";
    std::set<std::string> catalog{
        a + "Accounts::LoginSSOGenerateUrl(" + cb + "<string>)", a + "Accounts::LoginSSOConfirm(string)", a + "Accounts::Logout()",
        a + "Accounts::RefreshAccountData(" + cb + ")", a + "Accounts::RefreshMachineStatus(" + cb + ")", a + "Accounts::BumpMachine(string, " + cb + ")",
        a + "Qobuz::Login(string, string, " + cb + ")", a + "Qobuz::RetryLogin(" + cb + ")", a + "Qobuz::ClearLogin()", a + "Qobuz::SetDisabled(bool, " + cb + ")",
        a + "Dropbox::GetAuthenticationUrl(" + cb + "<string>)", a + "Dropbox::Authenticate(string, " + cb + ")", a + "Dropbox::ClearAuthentication()",
        a + "Dropbox::RetryAuthentication()", a + "Profile::Edit(" + a + "ProfileEdit, " + cb + ")", a + "Profile::RetryLastFmConnection(" + cb + ")",
        a + "Profile::RetryListenBrainzConnection(" + cb + ")",
    };
    std::vector<Call> mine{accountsLoginUrl(), accountsLoginConfirm("c"), accountsLogout(), accountsRefreshAccountData(), accountsRefreshMachineStatus(),
                           accountsBumpMachine("m"), qobuzLogin("u", "p"), serviceRetryLogin("Qobuz"), serviceClearLogin("Qobuz"),
                           serviceSetDisabled("Qobuz", true), dropboxAuthenticationUrl(), dropboxAuthenticate("c"), dropboxClear(), dropboxRetry(),
                           profileSetScrobbler(rem, true, "t"), profileRetryScrobbler(false), profileRetryScrobbler(true)};
    for (const char *s : {"Tidal", "KKBox", "Nugs"}) {
        const std::string t = a + s;
        catalog.insert({t + "::StartOauth(string, " + cb + "<" + a + "OauthTransactionFinisher>)", t + "::RetryOauth(" + cb + ")", t + "::ClearLogin()",
                        t + "::SetDisabled(bool, " + cb + ")"});
        for (const Call &c : {serviceStartOauth(s, "en"), serviceRetryLogin(s), serviceClearLogin(s), serviceSetDisabled(s, false)})
            mine.push_back(c);
    }
    std::set<std::string> got;
    for (const Call &c : mine) {
        CHECK_MSG(catalog.contains(c.signature()), c.signature());
        CHECK_EQ(c.reply, c.signature().find("ResultCallback") != std::string::npos);
        got.insert(c.signature());
    }
    CHECK_EQ(got, catalog);
    CHECK_EQ(toHex(qobuzLogin("u", "p").args), toHex(Args().str("u").str("p").data()));
}

TEST_CASE(settingsArgumentBytes)
{
    using namespace calls;
    CHECK_EQ(librarySetPreferredStreamingService("Qobuz").args, Args().str("Qobuz").data());
    CHECK_EQ(toHex(locationsSetImportLocation(901).args), "8705");
    CHECK_EQ(toHex(serviceSetDesiredStreamFormat("Tidal", 2).args), "02");
    CHECK(serviceSyncLibrary("Tidal").args.empty());
    CHECK_EQ(toHex(profileSetScrobbleRadio(true, false).args), "00");
    CHECK_EQ(toHex(mobileSetCurrentPort(std::nullopt).args), "00");   // automatic ("Reset")
    CHECK_EQ(mobileSetCurrentPort(55000).args, BinaryWriter().boolean(true).integer(55000).data());
    CHECK_EQ(toHex(mobileSetCurrentPort(0).args), "0100");               // remote access off
    CHECK_EQ(toHex(backupsRemoveDestination(901).args), "8705");
    CHECK_EQ(backupsRemoveBackup(901, "mid", "bk").args, Args().ref(901).str("mid").str("bk").data());
    CHECK_EQ(backupsRestore2(901, "mid", "bk").args, Args().ref(901).str("mid").str("bk").data());
    CHECK_EQ(extensionSaveSettings("{\"values\":{}}", true).args, Args().str("{\"values\":{}}").boolean(true).data());
    CHECK_EQ(extensionButtonPress("go", "{}").args, Args().str("go").str("{}").data());
    // Structs: the members the client sets, by name (schema order is the encoder's job).
    Connection conn;
    Remoting rem(conn);
    const Bytes add = backupsAddDestination(rem, 7200, 604800, 5, 901).args;
    CHECK(contains(add, fromHex("8705")));
    const Bytes edit = backupsEditDestination(rem, 900, 7200, 604800, 5, 0).args;
    CHECK(edit.starts_with(fromHex("8704")));                            // the destination ref first, then the struct
    ProfileEditArgs clear;
    clear.birthDate = std::string();
    clear.setImage = true;   // no bytes: "Remove photo"
    const Bytes ce = profileEdit(rem, clear).args;
    ProfileEditArgs set;
    set.birthDate = std::string("19990101");
    set.setImage = true;
    set.image = Bytes("\xFF\xD8\xFF\xE0", 4);
    const Bytes se = profileEdit(rem, set).args;
    CHECK(contains(se, "19990101"));
    CHECK(contains(se, std::string_view("\xFF\xD8\xFF\xE0", 4)));
    CHECK(!contains(ce, "19990101") && ce != se);
}

// Backend batches 7, 11 and 13 (CatalogCalls.h): every signature exactly as the 2.75 client's TypeDirectory.cs has it,
// the argument blocks checked by hand where they are plain.
TEST_CASE(catalogShellShareCallsMatchTypeDirectory)
{
    using namespace calls;
    const Bytes prof = fromHex("00112233445566778899aabbccddeeff");
    // nugs pages
    CHECK_EQ(nugsAllPerformanceYears().signature(),
             "Sooloos.Broker.Api.Nugs::GetAllPerformanceYears(Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.NugsDecade>>)");
    CHECK_EQ(nugsArtistsByYear(1977).signature(),
             "Sooloos.Broker.Api.Nugs::GetArtistsByYear(int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.NugsArtist>>)");
    CHECK_EQ(nugsArtistsByYear(1977).args, Args().integer(1977).data());
    CHECK_EQ(nugsSongReleases("Scarlet Begonias", 0, 50).signature(),
             "Sooloos.Broker.Api.Nugs::GetSongReleases(string, int, int, Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)");
    CHECK_EQ(nugsSongReleases("Scarlet Begonias", 50, 50).args, Args().str("Scarlet Begonias").integer(50).integer(50).data());
    CHECK_EQ(nugsReleasesByVenues({12, 7}, 0, 50).signature(),
             "Sooloos.Broker.Api.Nugs::GetReleasesByVenues(System.Collections.Generic.IList<int>, int, int, "
             "Base.ResultCallback<Sooloos.Broker.Api.PartialList<Sooloos.Broker.Api.AlbumLite>>)");
    // IList<int> as an argument: flexInt(bodyLen) + flexInt(count) + integers.
    CHECK_EQ(toHex(nugsReleasesByVenues({12, 7}, 0, 50).args), "03020c07" + toHex(Args().integer(0).integer(50).data()));
    // Live Radio pages
    CHECK_EQ(radioGetCategory(prof).signature(), "Sooloos.Broker.Api.Radio::GetCategory(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.RadioCategory>)");
    CHECK_EQ(radioGetChannel(prof).signature(), "Sooloos.Broker.Api.Radio::GetChannel(System.Sooid, Base.ResultCallback<Sooloos.Broker.Api.Channel>)");
    CHECK_EQ(radioMakeStreamDefault(901, 902).signature(),
             "Sooloos.Broker.Api.Radio::MakeStreamDefault(Sooloos.Broker.Api.Channel, Sooloos.Broker.Api.ChannelStream, Base.ResultCallback)");
    CHECK_EQ(toHex(radioMakeStreamDefault(901, 902).args), "87058706");
    CHECK_EQ(playChannelStream(5, prof, 901, 902).signature(),
             "Sooloos.Broker.Api.Transport::PlayChannel(Sooloos.Broker.Api.Zone, System.Sooid, Sooloos.Broker.Api.Channel, "
             "Sooloos.Broker.Api.ChannelStream, Base.ResultCallback<Sooloos.Broker.Api.PlayFeedback>)");
    CHECK_EQ(imagesAddImage(Bytes(std::string("\x89PNG"))).signature(),
             "Sooloos.Broker.Api.Images::AddImage(System.Byte[], Base.ResultCallback<Sooloos.Broker.Api.Image>)");
    // shell
    CHECK_EQ(clientDataPut("bookmark_x", "{}").signature(), "Sooloos.Broker.Api.ClientData::Put(string, string)");
    CHECK(!clientDataPut("bookmark_x", "{}").reply);
    CHECK_EQ(clientDataPut("bookmark_x", "{}").args, Args().str("bookmark_x").str("{}").data());
    CHECK_EQ(clientDataDelete("bookmark_x").signature(), "Sooloos.Broker.Api.ClientData::Delete(string)");
    CHECK(!clientDataDelete("bookmark_x").reply);
    CHECK_EQ(messageNotifySeen().signature(), "Sooloos.Broker.Api.Message::NotifySeen()");
    CHECK_EQ(messageNotifyEngaged().signature(), "Sooloos.Broker.Api.Message::NotifyEngaged()");
    CHECK_EQ(messageDismiss().signature(), "Sooloos.Broker.Api.Message::Dismiss()");
    CHECK(!messageDismiss().reply);
    CHECK_EQ(messagingGetMessages().signature(), "Sooloos.Broker.Api.Messaging::GetMessages(Base.ResultCallback)");
    CHECK_EQ(translateShareLink(prof, "open/album", "id=1").signature(),
             "Sooloos.Broker.Api.Sharing::TranslateShareLink(System.Sooid, string, string, Base.ResultCallback<Sooloos.Broker.Api.TranslateShareLinkResponse>)");
    CHECK_EQ(translateShareLink(prof, "open/album", "id=1").args, Args().sooid(prof).str("open/album").str("id=1").data());
    CHECK_EQ(setImportLocation(901).signature(), "Sooloos.Broker.Api.Locations::SetImportLocation(Sooloos.Broker.Api.Location)");
    CHECK(!setImportLocation(901).reply);
    // export and share
    CHECK_EQ(dumpSoundiiz("TrackBase", {901}).signature(),
             "Sooloos.Broker.Api.Library::DumpTracksSoundiiz(System.Collections.Generic.IList<Sooloos.Broker.Api.TrackBase>, "
             "Base.ResultCallback<Sooloos.Broker.Api.DumpToExcelResult>)");
    CHECK_EQ(toHex(dumpSoundiiz("TrackBase", {901}).args), "03018705");
    CHECK_EQ(dumpSoundiiz("AlbumBase", {901}).signature(),
             "Sooloos.Broker.Api.Library::DumpAlbumsSoundiiz(System.Collections.Generic.IList<Sooloos.Broker.Api.AlbumBase>, "
             "Base.ResultCallback<Sooloos.Broker.Api.DumpToExcelResult>)");
    CHECK_EQ(dumpSoundiiz("PerformerBase", {901}).signature(),
             "Sooloos.Broker.Api.Library::DumpPerformersSoundiiz(System.Collections.Generic.IList<Sooloos.Broker.Api.PerformerBase>, "
             "Base.ResultCallback<Sooloos.Broker.Api.DumpToExcelResult>)");
    CHECK_EQ(dumpPlaylistSoundiiz(901).signature(),
             "Sooloos.Broker.Api.Library::DumpPlaylistSoundiiz(Sooloos.Broker.Api.Playlist, Base.ResultCallback<Sooloos.Broker.Api.DumpToExcelResult>)");
    CHECK_EQ(playlistItemsForPlayback().signature(),
             "Sooloos.Broker.Api.Playlist::GetItemsForPlayback(Sooloos.Broker.Api.PlaylistItem, "
             "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.PlaylistItem>>)");
    CHECK_EQ(toHex(playlistItemsForPlayback().args), "00");
    CHECK_EQ(imageShareNotifyShared(7).signature(), "Sooloos.Broker.Api.ImageShare::NotifyShared(Sooloos.Broker.Api.Profile)");
    CHECK_EQ(imageShareDestroy().signature(), "Sooloos.Broker.Api.ImageShare::Destroy()");

    Connection conn;   // never connected: DEFTYPE goes nowhere
    Remoting rem(conn);
    CHECK_EQ(radioBrowseCategories(rem, prof, 901).signature(),
             "Sooloos.Broker.Api.Radio::BrowseCategories(System.Sooid, Sooloos.Broker.Api.RadioBrowseCriteria, "
             "Base.ResultCallback<Sooloos.Broker.Api.DataList<Sooloos.Broker.Api.RadioCategory>>)");
    const Call share = newImageShare(rem);
    CHECK_EQ(share.signature(),
             "Sooloos.Broker.Api.Sharing::NewImageShare(Sooloos.Broker.Api.ImageShareParameters, Base.ResultCallback<Sooloos.Broker.Api.ImageShare>)");
    // An inline value with no members: marker 1, the type id, length 1, the terminating 0.
    REQUIRE(share.args.size() >= 4);
    CHECK_EQ(toHex(share.args.substr(share.args.size() - 2)), "0100");
    AlbumShare album;
    album.album = 901;
    album.artistName = "Miles Davis";
    album.quote = {"  so good  ", "Noa"};
    album.credits = {{902, "Trumpet"}};
    album.genres = {"Jazz"};
    const Call a = generateAlbumImage(rem, album);
    CHECK_EQ(a.signature(), "Sooloos.Broker.Api.ImageShare::GenerateAlbumImage(Sooloos.Broker.Api.GenerateAlbumImageParameters, Base.ResultCallback)");
    CHECK(contains(std::string(a.args), "so good") && !contains(std::string(a.args), "  so good  "));   // the client trims the quote
    CHECK(contains(std::string(a.args), "Trumpet"));
    TrackShare track;
    track.track = 901;
    CHECK_EQ(generateTrackImage(rem, track).signature(),
             "Sooloos.Broker.Api.ImageShare::GenerateTrackImage(Sooloos.Broker.Api.GenerateTrackImageParameters, Base.ResultCallback)");
    ArtistShare artist;
    artist.artist = 901;
    CHECK_EQ(generateArtistImage(rem, artist).signature(),
             "Sooloos.Broker.Api.ImageShare::GenerateArtistImage(Sooloos.Broker.Api.GenerateArtistImageParameters, Base.ResultCallback)");
    CHECK_EQ(dumpToExcel(rem, "Albums", {901}, true, false, {"en"}).signature(),
             "Sooloos.Broker.Api.Library::DumpToExcel2(Sooloos.Broker.Api.DumpToExcelSpec, Base.ResultCallback<Sooloos.Broker.Api.DumpToExcelResult>)");
}

// DataDictionary<string, string> (ClientData.Data, Message.UserData): integer(count) + (key, value) string pairs, the whole
// dictionary on every populate (the client proxy's Populate).
TEST_CASE(stringDictionaryEncoding)
{
    ObjectGraph g;
    feed(g, defType(30, "Sooloos.Broker.Api.DataDictionary<string, string>", {}));
    BinaryWriter w;
    w.flexLong(99).flexInt(30).integer(2).string("bookmark_a").string("{\"mode\":\"a\"}").string("other").string("x");
    feed(g, encodeRequest(SrvPushObj, w.data(), std::nullopt));
    const RoonObject *o = g.object(99);
    REQUIRE(o);
    CHECK(o->isCollection);
    REQUIRE(o->items.size() == 2);
    CHECK_EQ(o->items[0].get("Key").toString(), "bookmark_a");
    CHECK_EQ(o->items[0].get("Value").toString(), "{\"mode\":\"a\"}");
    BinaryWriter u;
    u.flexLong(99).flexInt(30).integer(1).string("other").string("y");
    feed(g, encodeRequest(SrvUpdateObj, u.data(), std::nullopt));
    REQUIRE(o->items.size() == 1);
    CHECK_EQ(o->items[0].get("Value").toString(), "y");
}

// Transport, zone, endpoint and Roon Radio calls (TransportCalls.h, roon-parity batches 2 and 3): the catalog's strings
// verbatim (Roon.Broker.Api TypeDirectory), argument bytes as the client's call sites send them.
TEST_CASE(transportCallSignatures)
{
    using namespace calls;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string res = "Base.ResultCallback";
    const std::string en = "System.Collections.Generic.IEnumerable<";
    const std::string il = "System.Collections.Generic.IList<";
    const std::vector<std::pair<Call, std::string>> table{
        {zonePlayPause(), api + "Zone::PlayPause()"},
        {zoneNext(), api + "Zone::Next()"},
        {zonePrevious(), api + "Zone::Previous()"},
        {zoneSuspend(), api + "Zone::Suspend()"},
        {zoneSetLoop(1), api + "Zone::SetLoop(" + api + "LoopMode)"},
        {zoneSetShuffle(true), api + "Zone::SetShuffle(bool)"},
        {zoneSeek(1), api + "Zone::Seek(int, " + res + ")"},
        {zoneSkip(), api + "Zone::Skip()"},
        {zoneUndo(), api + "Zone::Undo()"},
        {zoneSetLevelingTarget(-14), api + "Zone::SetVolumeLevelingTargetLevel(double)"},
        {zoneSetLevelingDefault(-3), api + "Zone::SetVolumeLevelingDefaultAdjustment(double)"},
        {endpointSetName("x"), api + "Endpoint::SetName(string)"},
        {endpointIncrementVolumeDouble(1), api + "Endpoint::IncrementVolumeDouble(double, " + res + ")"},
        {endpointSetVolumeDouble(1), api + "Endpoint::SetVolumeDouble(double, " + res + ")"},
        {endpointToggleStandby(), api + "Endpoint::ToggleStandby()"},
        {endpointConvenienceSwitch(), api + "Endpoint::ConvenienceSwitch(" + res + ")"},
        {transportLinkEndpoints(1, {2}), api + "Transport::LinkEndpoints(" + api + "Zone, " + en + api + "Endpoint>, " + res + ")"},
        {transportUnlinkEndpoints({2}), api + "Transport::UnlinkEndpoints(" + en + api + "Endpoint>, " + res + ")"},
        {transportTransfer(1, 2), api + "Transport::Transfer(" + api + "Zone, " + api + "Zone, " + res + ")"},
        {swimUpcomingItemsQuery(), api + "Swim::UpcomingItemsQuery(" + res + "<" + api + "Query<" + api + "TransportItem>>)"},
        {swimAddToQueue({1}), api + "Swim::AddToQueue(" + il + api + "TransportItem>, " + res + ")"},
        {swimPickAnother({1}), api + "Swim::PickAnother(" + il + api + "TransportItem>, " + res + ")"},
    };
    for (const auto &[c, expect] : table)
        CHECK_EQ(c.signature(), expect);
    for (const Call &c : {zonePlayPause(), zoneNext(), zonePrevious(), zoneSuspend(), zoneSetLoop(0), zoneSetShuffle(false), zoneSkip(), zoneUndo(), zoneSetLevelingTarget(-14), zoneSetLevelingDefault(-1), endpointSetName("x"), endpointToggleStandby()})
        CHECK_MSG(!c.reply, c.signature());
    for (const Call &c : {zoneSeek(0), endpointIncrementVolumeDouble(1), endpointConvenienceSwitch(), transportTransfer(1, 2), swimAddToQueue({1})})
        CHECK_MSG(c.reply, c.signature());
    CHECK(zoneSkip().args.empty() && zoneUndo().args.empty() && endpointToggleStandby().args.empty());
    CHECK_EQ(toHex(zoneSetLoop(2).args), "02");
    CHECK_EQ(toHex(zoneSetShuffle(true).args), "01");
    CHECK_EQ(zoneSeek(95).args, BinaryWriter().integer(95).data());
    CHECK_EQ(zoneSetLevelingTarget(-14.0).args, BinaryWriter().f64(-14.0).data());
    CHECK_EQ(endpointSetName("Kitchen").args, BinaryWriter().string("Kitchen").data());
    // 901 = 0x8705: Zone ref, then the IEnumerable (body length, count, refs).
    CHECK_EQ(toHex(transportLinkEndpoints(901, {902}).args), "8705" "03" "01" "8706");
    CHECK_EQ(toHex(transportUnlinkEndpoints({902, 903}).args), "05" "02" "8706" "8707");
    CHECK_EQ(toHex(transportTransfer(901, 902).args), "8705" "8706");
    CHECK_EQ(toHex(swimPickAnother({901}).args), "03" "01" "8705");
}

// IList<Tuple<string, string>> (ExtendedTrackInfo.FileTagsMulti, TrackExportInfo.FileTags) as the generated adapter writes it:
// count, then per tuple an integer and the two strings in line. Roon_Broker_Api_TrackExportInfo_Adapter.cs case 7.
TEST_CASE(stringPairListDecoding)
{
    BinaryWriter w;
    w.flexInt(2).integer(2).string("TITLE").string("One").integer(2).string("ALBUM").string("Harbor Lights");
    const auto pairs = ObjectGraph::decodeStringPairs(w.data());
    REQUIRE(pairs.size() == 2);
    CHECK_EQ(pairs[0].first, std::string("TITLE"));
    CHECK_EQ(pairs[0].second, std::string("One"));
    CHECK_EQ(pairs[1].first, std::string("ALBUM"));
    CHECK_EQ(pairs[1].second, std::string("Harbor Lights"));
    CHECK(ObjectGraph::decodeStringPairs(Bytes()).empty());
    // A truncated body keeps what was whole.
    Bytes cut = w.data();
    cut.resize(cut.size() - 3);
    CHECK_EQ(ObjectGraph::decodeStringPairs(cut).size(), size_t(1));
}

// Parity round 2, agent F (DetailBrowse.h): the detail-page browsers' calls against TypeDirectory.cs, their argument bytes,
// the Focus values as filter members, and Roon's words (artistdetails.broo, albumdetails.broo, folderbrowser.broo).
TEST_CASE(detailBrowseCalls)
{
    const Json doc = readJsonFile(LOOM_TEST_DATA "/catalog_detail_signatures.json");
    std::set<std::string> catalog;
    for (const Json &v : loom::base::jget(doc, "signatures"))
        catalog.insert(loom::base::jstr(v));
    CHECK_EQ(catalog.size(), size_t(13));
    using namespace calls;
    const Bytes prof = fromHex("00112233445566778899aabbccddeeff");
    const std::vector<Call> all{browsePerformerTracks(7, 901, Bytes("x")), browsePerformerAlbums(7, 901, Bytes("x")),
                                browserLoad("PerformerHistogramBrowser", 0, 5), browserLoad("WorkHistogramBrowser", 0, 5),
                                browserLoad("PerformerTracksGroup", 0, 5), browserLoad("PerformerAlbumsGroup", 0, 5),
                                nugsArtistAlbums("GetArtistReleases", 901, 0, 30), nugsArtistAlbums("GetArtistRecentReleases", 901, 0, 30),
                                nugsArtistAlbums("GetPopularArtistReleases", 901, 0, 30), nugsSimilarReleases(901, 0, 100),
                                oneBoxMoreFromGenre(901, prof), getAlbumById(7211),
                                openableAlbums({7211, 1ull << 40}, {"One", "Two"})};
    for (const Call &c : all) {
        CHECK_MSG(catalog.contains(c.signature()), c.signature());
        CHECK_MSG(Session::isReadOnlyMethod(c.method), c.method);   // all of them only read
    }
    // PerformerLite as its oid (901 = 0x8705), the ints as the proxies write them; Profile then PerformerLite then the spec.
    CHECK_EQ(toHex(nugsArtistAlbums("GetArtistReleases", 901, 30, 30).args), "8705" "1e" "1e");
    CHECK_EQ(toHex(browserLoad("PerformerTracksGroup", 0, 5).args), "00" "05");
    CHECK_EQ(browsePerformerTracks(7, 901, Bytes("x")).args, Args().ref(7).ref(901).raw("x").data());
    CHECK_EQ(oneBoxMoreFromGenre(901, prof).args, Args().ref(901).sooid(prof).data());
    CHECK_EQ(getAlbumById(7211).args, Args().int64(7211).data());
    CHECK_EQ(openableAlbums({7211, 1ull << 40}, {"One", "Two"}).args,
             Args().collection({Args().int64(7211).data(), Args().int64(1ull << 40).data()}).collection({Args().str("One").data(), Args().str("Two").data()}).data());

    // Focus values -> *BrowserFilter members: each column's Require / Exclude list, Match any as <stem>Mode Or (1); a column
    // the browser's filter lacks (Group on tracks, Works on albums) sends nothing; a Match-all column sends no mode.
    auto names = [](const Fields &f) {
        std::set<std::string> out;
        for (const auto &[k, v] : f)
            out.insert(k);
        return out;
    };
    const Json filters = Json::array({Json{{"column", "format"}, {"id", "high"}},
                                      Json{{"column", "source"}, {"id", "128"}, {"exclude", true}},
                                      Json{{"column", "performers"}, {"id", "901"}},
                                      Json{{"column", "type"}, {"id", "OtherAlbums"}},
                                      Json{{"column", "works"}, {"id", "905"}},
                                      Json{{"column", "label"}, {"id", "Blue Note"}}});
    const Json modes{{"performers", "any"}, {"label", "all"}};
    const Fields albums = detailFilterFields(DetailFocus::Discography, false, filters, modes);
    CHECK((names(albums) == std::set<std::string>{"RequireQualities", "ExcludeSources", "RequirePerformers", "RequireGroups",
                                                   "RequireLabels", "PerformersMode"}));
    const Fields tracks = detailFilterFields(DetailFocus::Recordings, false, filters, Json::object());
    // Label defaults to Match any on the recordings panel (artistdetails.broo:3095 'Label' 'Or').
    CHECK((names(tracks) == std::set<std::string>{"RequireQualities", "ExcludeSources", "RequirePerformers", "RequireWorks",
                                                   "RequireLabels", "LabelsMode"}));
    CHECK(detailFilterFields(DetailFocus::Compositions, false, filters, modes).empty());
    {
        Connection conn;
        Remoting rem(conn);
        CHECK(!buildStruct(rem, "Sooloos.Broker.Api.AlbumBrowserFilter", albums).empty());
        CHECK(!buildStruct(rem, "Sooloos.Broker.Api.TrackBrowserFilter", tracks).empty());
        // ExcludeSources: member 15, LengthPrefixed list(1) of integer(128).
        const Fields one = detailFilterFields(DetailFocus::Discography, false, Json::array({filters[1]}), Json::object());
        CHECK(contains(toHex(buildStruct(rem, "Sooloos.Broker.Api.AlbumBrowserFilter", one)),
                       "0f" + toHex(BinaryWriter().integer(int64_t(BinaryWriter().flexInt(1).integer(128).size())).data()) + "01" +
                           toHex(BinaryWriter().integer(128).data())));
    }
    // The panels' columns in Roon's order; Group has no builder case (only Type reads .groups), Works is titled Compositions.
    std::vector<std::string> ids;
    for (const DetailColumn &c : detailFocusDefaults(DetailFocus::Discography, true))
        ids.push_back(c.id);
    CHECK_EQ(loom::base::join(ids, ","), std::string("type,format,source,performers,conductors,ensembles,label,genre,producers"));
    ids.clear();
    for (const DetailColumn &c : detailFocusDefaults(DetailFocus::Recordings, true))
        ids.push_back(c.id + ":" + c.mode);
    CHECK_EQ(loom::base::join(ids, ","), std::string("format:,source:,composers:all,instrumentation:all,form:any,period:any,conductors:all,"
                                                     "ensembles:all,performers:all,producers:all,genre:all,role:all,label:any,works:all"));
    CHECK_EQ(detailFocusDefaults(DetailFocus::Recordings, false).back().title, std::string("Compositions"));
    CHECK_EQ(detailHistogramBrowsers(DetailFocus::Compositions, true).size(), size_t(0));
    CHECK_EQ(detailHistogramBrowsers(DetailFocus::Recordings, false).back().second, std::string("WorkHistogramBrowser"));

    // Roon's words.
    CHECK_EQ(qualityText("high"), std::string("Hi-Res"));
    CHECK_EQ(qualityText("cd"), std::string("CD Quality"));
    CHECK_EQ(mediaSourceText(0x80), std::string("TIDAL"));
    CHECK_EQ(mediaSourceText(0x800), std::string("KKBOX"));
    CHECK_EQ(mediaSourceText(1), std::string());
    CHECK_EQ(discographyGroupText("OtherAlbums"), std::string("Singles and EPs"));
    CHECK_EQ(discographyGroupText("DeemphasizedMainAlbums"), std::string("More from"));
    CHECK_EQ(discographyGroupTitle("DeemphasizedMainAlbums", "", "The Beatles"), std::string("More from The Beatles"));
    CHECK_EQ(discographyGroupTitle("WithCollaboratorAlbums", "Cream", "Eric Clapton"), std::string("With Cream"));
    CHECK_EQ(discographyGroupTitle("MainAlbums", "", "The Beatles"), std::string("Main albums"));
    CHECK_EQ(discographyViewAllText("OtherAlbums"), std::string("All singles and EPs"));
    CHECK_EQ(discographyViewAllText("AppearanceAlbums", "Miles Davis"), std::string("All with Miles Davis"));
    CHECK_EQ(discographyViewAllText("AppearanceAlbums"), std::string("All appearances"));
    CHECK_EQ(discographyOrdering(""), std::string("Popularity"));
    CHECK_EQ(discographyOrdering("Date"), std::string("OriginalReleaseDate"));
    CHECK_EQ(recordingsOrdering("Date"), std::string("Date"));
    CHECK_EQ(recordingsOrdering("ReleaseDate"), std::string("OriginalReleaseDate"));
    CHECK_EQ(folderCountText(1, 0), std::string("1 folder"));
    CHECK_EQ(folderCountText(3, 1), std::string("3 folders · 1 file"));
    CHECK_EQ(folderCountText(0, 12), std::string("12 files"));
}

#include "tst_intern2_K.inc"

HARNESS_MAIN()
