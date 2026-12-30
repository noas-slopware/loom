// loom_daemon2: the Qt-compatible JSON writer, PropStore, RowModel, DaemonState and DaemonServer2,
// and the golden transcript: tests/qtfree/data/ipc-golden-script.jsonl played against
// DaemonServer2 must give every client what the Qt DaemonServer gave it (ipc_golden_qt recorded
// tests/qtfree/data/ipc-golden.jsonl; LOOM_GOLDEN=<file> compares with a fresh recording instead).
//
// Every socket here lives in a private scratch directory; nothing talks to a Core, the session
// bus or a running loomd.
#include "base/ApiLevel.h"
#include "Harness.h"


#include "daemon2/Controller.h"
#include "daemon2/Daemon2.h"
#include "daemon2/DaemonServer2.h"
#include "daemon2/DaemonState.h"
#include "daemon2/Ipc.h"
#include "daemon2/Models.h"
#include "daemon2/PropStore.h"
#include "daemon2/RaatEndpointManager2.h"
#include "daemon2/live/FeatureTexts2.h"
#include "daemon2/live/ItemMenu2.h"
#include "daemon2/live/LiveRows2.h"

#include "base/IniSettings.h"
#include "base/JsonWriter.h"
#include "base/Loop.h"
#include "base/Socket.h"
#include "base/Strings.h"
#include "base/System.h"

#include <utility>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <csignal>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace loom::base;
using namespace loom::daemon2;

namespace {

std::string scratchDir(const std::string &tag)
{
    // Short: socket paths must fit sockaddr_un. Never one of the names a real or test loomd uses.
    const char *base = std::getenv("LOOM_TEST_TMPDIR");
    std::string dir = std::string(base && *base ? base : "/tmp") + "/loom2tst-" + tag + "-" + std::to_string(getpid());
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

void spin(int ms)
{
    const int64_t until = Loop::nowMs() + ms;
    while (Loop::nowMs() < until)
        Loop::instance().processEvents(5);
}

std::vector<std::string> readLines(const std::string &path)
{
    std::vector<std::string> out;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line))
        if (!trimmed(line).empty())
            out.push_back(line);
    return out;
}

// What a command-sink call looks like in a test: name + args.
struct StubCommands : DaemonCommands {
    explicit StubCommands(DaemonState &s) : state(s) {}
    DaemonState &state;
    std::vector<std::pair<std::string, Json>> calls;

    void chooseSort(const std::string &page, const std::string &key) override { calls.push_back({"chooseSort", Json{page, key}}); }
    void setTagsView(const Json &view) override { calls.push_back({"setTagsView", view}); }
    void setFolderView(const Json &view) override { calls.push_back({"setFolderView", view}); }
    void refreshShelves() override { calls.push_back({"refreshShelves", nullptr}); }
    void setPref(const std::string &key, const Json &value) override { calls.push_back({"setPref", Json{key, value}}); }
    // What RoonController does for the two keys the golden script uses.
    bool applySetting(const std::string &key, const Json &value) override
    {
        calls.push_back({"applySetting", Json{key, value}});
        if (key == "showTrackNumbers" && value.is_boolean()) {
            state.props.set(key, value);
            return true;
        }
        return false;
    }
    void setAutoApproveExtensions(bool on) override
    {
        calls.push_back({"setAutoApproveExtensions", on});
        if (on == jbool(state.props.get("autoApproveExtensions")))
            return;
        state.props.set("autoApproveExtensions", on);
        state.command("autoApproveChanged", Json{{"on", on}});
    }
    void setManualCoreHost(const std::string &host) override { calls.push_back({"setManualCoreHost", host}); }
};

// A raw IPC client, like the GTK frontend.
struct Client {
    std::unique_ptr<UnixConnection> sock;
    std::string buf;
    std::vector<std::string> lines;

    bool open(const std::string &path)
    {
        sock = std::make_unique<UnixConnection>();
        sock->onData = [this](const Bytes &d) {
            buf += d;
            size_t nl;
            while ((nl = buf.find('\n')) != std::string::npos) {
                lines.push_back(buf.substr(0, nl));
                buf.erase(0, nl + 1);
            }
        };
        return sock->connectToPath(path);
    }
    void send(const Json &msg) { sock->write(dumpJsonQtCompact(msg) + "\n"); }
    std::vector<Json> take()
    {
        std::vector<Json> out;
        for (const std::string &l : std::exchange(lines, {}))
            out.push_back(parseJson(l));
        return out;
    }
};

} // namespace

// ---- Roon's item menu (docs "Item menus (Roon's entries and order)") -------------------------------------------------------
// Each expectation is Roon's lab order (docs/roon-ui-survey.md N9b, :276-:307) or add_menu's own item order.

namespace {

std::string ids(const Json &menu)
{
    std::vector<std::string> out;
    for (const Json &e : jget(menu, "entries"))
        out.push_back(jstr(e, "id"));
    return loom::base::join(out, " ");
}

std::string labels(const Json &menu)
{
    std::vector<std::string> out;
    for (const Json &e : jget(menu, "entries"))
        out.push_back(jstr(e, "label"));
    return loom::base::join(out, " | ");
}

std::string tiles(const Json &menu)
{
    std::vector<std::string> out;
    for (const Json &t : jget(menu, "quick"))
        out.push_back(jstr(t, "label") + (jbool(t, "enabled") ? "+" : "-") + (jbool(t, "selected") ? "*" : ""));
    return loom::base::join(out, ", ");
}

} // namespace

TEST_CASE(itemMenuRoonOrder)
{
    using loom::daemon2::MenuFacts;
    using loom::daemon2::buildItemMenu;
    MenuFacts base;
    base.hasStreamingService = true;

    // Library track, album page row (N9b): no heart on the desktop row menu.
    MenuFacts t = base;
    t.kind = "track"; t.oid = "901"; t.context = "albumTrack";
    t.libraryObject = t.localFiles = t.identified = t.hasCredits = true;
    t.albumKey = "7001"; t.workKey = "55"; t.artists = {{"11", "John Coltrane"}};
    Json m = buildItemMenu(t);
    CHECK_EQ(labels(m), std::string("Add to tag | View credits... | Go to composition | View file info... | Share... | Export... | "
                                    "Go to folder... | Edit... | Ban this track"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string(""));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist+, Add to Listen Later+"));
    // Its calls: export and the ban go to loomd as they stand.
    for (const Json &e : jget(m, "entries")) {
        if (jstr(e, "id") == "export")
            CHECK_EQ(dumpJsonQtCompact(jget(e, "call")), std::string("{\"args\":{\"kind\":\"track\",\"oid\":\"901\"},\"method\":\"itemExport\"}"));
        if (jstr(e, "id") == "ban")
            CHECK_EQ(jstr(jget(jget(e, "call"), "args"), "action"), std::string("ban"));
    }
    // The same on a phone layout: heart, no file info / export / edit.
    t.smallscreen = true;
    m = buildItemMenu(t);
    CHECK_EQ(ids(m), std::string("addTag credits goWork share goFolder ban"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string("favorite"));
    t.smallscreen = false;
    // My Tracks (:304).
    t.context = "tracks";
    CHECK_EQ(ids(buildItemMenu(t)), std::string("addTag fileInfo share export goFolder edit ban"));
    // A banned library TIDAL track in History: Go to album and artists, "View TIDAL info...", Unban.
    t.context = "history"; t.localFiles = false; t.contentService = "tidal"; t.banned = true;
    m = buildItemMenu(t);
    CHECK_EQ(labels(m), std::string("Add to tag | Go to album | Go to John Coltrane | View TIDAL info... | Share... | Export... | "
                                    "Edit... | Unban this track"));
    CHECK_EQ(tiles(m), std::string("Remove from library+*, Add to playlist+, Add to Listen Later+"));

    // Streaming track from search (:284): Go to album, Go to <artist> (3 at most), Share..., Export..., Ban.
    MenuFacts s = base;
    s.kind = "track"; s.oid = "902"; s.context = "search"; s.contentService = "tidal"; s.identified = true; s.albumKey = "7002";
    s.artists = {{"1", "A"}, {"2", "B"}, {"3", "C"}, {"4", "D"}};
    m = buildItemMenu(s);
    CHECK_EQ(ids(m), std::string("goAlbum goArtist goArtist goArtist share export ban"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string(""));
    CHECK_EQ(tiles(m), std::string("Add to library+, Add to playlist+, Add to Listen Later+"));
    // Its library copy exists: the tile greys out.
    s.libraryCopy = true;
    CHECK_EQ(tiles(buildItemMenu(s)), std::string("Add to library-, Add to playlist+, Add to Listen Later+"));

    // Library album, album page header (:306).
    MenuFacts a = base;
    a.kind = "album"; a.oid = "1110"; a.context = "albumPage"; a.libraryObject = a.localFiles = a.identified = true;
    a.artists = {{"11", "John Coltrane"}};
    m = buildItemMenu(a);
    CHECK_EQ(labels(m), std::string("Add to tag | Share... | Export... | Go to folder... | Edit... | Ban this album"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string("favorite"));
    // From Listen Later: Go to <artist> too.
    a.context = "listenLater"; a.listenLater = true;
    m = buildItemMenu(a);
    CHECK_EQ(ids(m), std::string("addTag goArtist share export goFolder edit ban"));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist+, Remove from Listen Later+"));

    // A TIDAL album on a shelf / grid: no heart, Add to tag or Edit (they need a library object), no Go to <artist>.
    MenuFacts sa = base;
    sa.kind = "album"; sa.oid = "1120"; sa.context = "grid"; sa.contentService = "tidal"; sa.identified = true;
    sa.artists = {{"11", "John Coltrane"}};
    m = buildItemMenu(sa);
    CHECK_EQ(labels(m), std::string("Share... | Export... | Ban this album"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string(""));
    CHECK_EQ(tiles(m), std::string("Add to library+, Add to playlist+, Add to Listen Later+"));

    // Artist page (:307), with Edit... (the artist editor, editLoad {kind: artist}).
    MenuFacts ar = base;
    ar.kind = "artist"; ar.oid = "5"; ar.context = "artistPage"; ar.libraryObject = ar.identified = true; ar.roonPerformerId = "123";
    ar.essentialsAvailable = ar.essentialsPopulated = true;
    m = buildItemMenu(ar);
    CHECK_EQ(labels(m), std::string("Add to tag | Share... | Export... | View tracks in library | "
                                    "View albums in library | Edit... | Hide Essentials for this artist | "
                                    "Ban this artist"));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist+, Add to Listen Later+"));

    // Own playlist (:276), TIDAL playlist (:281).
    MenuFacts p = base;
    p.kind = "playlist"; p.oid = "77"; p.libraryObject = true; p.playlistType = "Sooloos"; p.deletable = true;
    m = buildItemMenu(p);
    CHECK_EQ(labels(m), std::string("Add to tag | Export... | Edit... | Move... | Copy... | Delete playlist"));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist+, Add to Listen Later-"));
    p.libraryObject = false; p.playlistType = "Tidal"; p.readOnly = true; p.deletable = false;
    CHECK_EQ(labels(buildItemMenu(p)), std::string("Export... | Copy..."));

    // Work page (:299): all three tiles greyed.
    MenuFacts w = base;
    w.kind = "work"; w.oid = "60"; w.context = "workPage"; w.libraryObject = true; w.artists = {{"8", "Brahms"}};
    m = buildItemMenu(w);
    CHECK_EQ(ids(m), std::string("addTag export edit ban"));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist-, Add to Listen Later-"));
    w.context = "grid";
    CHECK_EQ(labels(buildItemMenu(w)), std::string("Add to tag | Go to Brahms | Export... | Edit... | Ban this work"));

    // Queue row: Remove from queue right before Ban; the item's own call is the queue item.
    MenuFacts q = base;
    q.kind = "queue"; q.oid = "5600"; q.trackOid = "901"; q.context = "queue"; q.libraryObject = q.localFiles = q.identified = true;
    q.albumKey = "7001"; q.hasLyrics = true;
    m = buildItemMenu(q);
    CHECK_EQ(ids(m), std::string("addTag lyrics goAlbum fileInfo share export goFolder edit removeQueue ban"));
    CHECK_EQ(jstr(jget(m, "header"), "heart"), std::string(""));
    // The track calls take the row's Track, the row's own calls the queue item.
    std::map<std::string, std::string> calls;
    for (const Json &e : jget(m, "entries"))
        calls[jstr(e, "id")] = dumpJsonQtCompact(jget(e, "call"));
    CHECK_EQ(calls["lyrics"], std::string("{\"args\":{\"action\":\"lyrics\",\"oid\":\"901\"},\"method\":\"trackAction\"}"));
    CHECK_EQ(calls["share"], std::string("{\"args\":{\"kind\":\"track\",\"oid\":\"901\"},\"method\":\"shareLink\"}"));
    CHECK_EQ(calls["goFolder"], std::string("{\"args\":{\"kind\":\"track\",\"oid\":\"901\"},\"method\":\"goToFolder\"}"));
    CHECK_EQ(calls["fileInfo"], std::string("{\"args\":{\"action\":\"fileInfo\",\"kind\":\"queue\",\"oid\":\"5600\"},\"method\":\"itemAction\"}"));
    CHECK_EQ(calls["export"], std::string("{\"args\":{\"kind\":\"queue\",\"oid\":\"5600\"},\"method\":\"itemExport\"}"));
    CHECK_EQ(calls["removeQueue"], std::string("{\"args\":{\"action\":\"remove\",\"kind\":\"queue\",\"oid\":\"5600\"},\"method\":\"itemAction\"}"));
    CHECK_EQ(calls["ban"], std::string("{\"args\":{\"action\":\"ban\",\"kind\":\"queue\",\"oid\":\"5600\"},\"method\":\"itemAction\"}"));

    // Tag, genre, station, mix, recording.
    MenuFacts tg = base;
    tg.kind = "tag"; tg.oid = "3";
    m = buildItemMenu(tg);
    CHECK_EQ(labels(m), std::string("Add to tag | Edit... | Delete tag"));
    CHECK_EQ(tiles(m), std::string("Add to library-, Add to playlist-, Add to Listen Later-"));
    tg.kind = "genre";
    CHECK_EQ(ids(buildItemMenu(tg)), std::string("addTag edit"));
    MenuFacts st = base;
    st.kind = "station"; st.oid = "4"; st.stationInLibrary = st.stationEditable = true;
    m = buildItemMenu(st);
    CHECK_EQ(ids(m), std::string("edit"));
    CHECK_EQ(tiles(m), std::string("Remove from library+*, Add to playlist-, Add to Listen Later-"));
    MenuFacts mx = base;
    mx.kind = "mix"; mx.oid = "9";
    CHECK_EQ(labels(buildItemMenu(mx)), std::string("Export... | Save daily mix"));
    MenuFacts pf = base;
    pf.kind = "performance"; pf.oid = "10"; pf.albumKey = "7001"; pf.exportSupported = true;
    CHECK_EQ(ids(buildItemMenu(pf)), std::string("goAlbum export"));

    // Listen Later off (the bit): the third tile is "Add to tag" and the list's first entry goes.
    t.context = "albumTrack"; t.banned = false; t.listenLaterOn = false;
    m = buildItemMenu(t);
    CHECK_EQ(tiles(m), std::string("Remove from library+*, Add to playlist+, Add to tag+"));
    CHECK(ids(m).find("addTag") == std::string::npos);

    // Go to <name> carries the PerformerId openArtist takes next to the object id (when it is known).
    MenuFacts h = s;
    h.artists = {{"21", "Ines Varga", "77"}, {"22", "Dana Whitcomb", ""}};
    m = buildItemMenu(h);
    std::vector<std::string> opens;
    for (const Json &e : jget(m, "entries"))
        if (jstr(e, "id") == "goArtist")
            opens.push_back(dumpJsonQtCompact(jget(e, "open")));
    CHECK_EQ(loom::base::join(opens, " "), std::string("{\"key\":\"77\",\"oid\":\"21\",\"page\":\"artist\"} {\"oid\":\"22\",\"page\":\"artist\"}"));
}

// Roon's queue ⋮ (queue_add_menu, queue.broo:1291-1294): Add to a playlist... always, Add to tag... when the queue holds an
// available library track, Export... off the phone layout; on a phone the Roon Radio entries follow.
TEST_CASE(queueMenuRoonOrder)
{
    using loom::daemon2::QueueMenuFacts;
    using loom::daemon2::buildQueueMenu;
    QueueMenuFacts f;
    Json m = buildQueueMenu(f);
    CHECK_EQ(labels(m), std::string("Add to a playlist... | Export..."));
    CHECK_EQ(jstr(jget(m, "header"), "title"), std::string("Queue"));
    CHECK(jget(m, "quick").empty());
    f.anyLibraryTrack = f.anyExportSupported = true;
    m = buildQueueMenu(f);
    CHECK_EQ(ids(m), std::string("queuePlaylist queueTag queueExport"));
    CHECK(jbool(jat(jget(m, "entries"), 2), "copyToFolder"));
    // Phone: no Export...; the explicit-content switch always (greyed without Swim support), Limit ... to library with a
    // streaming service signed in, Copy ... Debug ID when there is one.
    f.smallscreen = true;
    f.supportsExplicitFilter = false;
    CHECK_EQ(labels(buildQueueMenu(f)), std::string("Add to a playlist... | Add to tag... | Filter explicit content in Roon Radio"));
    f.streamingSignedIn = f.supportsLibraryOnly = f.libraryOnly = true;
    f.debugId = "abc";
    m = buildQueueMenu(f);
    CHECK_EQ(labels(m), std::string("Add to a playlist... | Add to tag... | Filter explicit content in Roon Radio | "
                                    "Limit Roon Radio to library | Copy Roon Radio Debug ID"));
    const Json &lib = jat(jget(m, "entries"), 3);
    CHECK(jbool(lib, "checkable") && jbool(lib, "checked") && jbool(lib, "enabled"));
    CHECK_EQ(dumpJsonQtCompact(jget(lib, "call")), std::string("{\"args\":{\"on\":false},\"method\":\"setRadioLibraryOnly\"}"));
    CHECK(!jbool(jat(jget(m, "entries"), 2), "enabled"));
    CHECK_EQ(jstr(jat(jget(m, "entries"), 4), "copy"), std::string("abc"));
}

// ---- JSON as Qt writes it ------------------------------------------------------------------------

TEST_CASE(jsonWriterMatchesQt)
{
    // Expected bytes: Qt 6.12's QJsonDocument::toJson(Compact) of the same values (probed once).
    Json a = Json::array();
    for (double d : {50.0, 1e7, 1e6, 123456.0, 1234567.0, 0.1, 1e-5, 0.0001, 123456789012.0, -0.0, 2.5, 1e21, 1e15, 1e16,
                     9007199254740993.0, 1.0 / 3, 100.0, 1e5})
        a.push_back(d);
    a.push_back(int64_t(9007199254740993LL));
    a.push_back(uint64_t(18446744073709551615ULL));
    a.push_back(7);
    a.push_back(7.0);
    a.push_back(std::nan(""));
    a.push_back("a\x01\x7f\"\\/\t\xe2\x80\xa8 \xed\x9f\xbf");
    a.push_back(std::string("ab\xff"));
    a.push_back(nullptr);
    a.push_back(Json{"x", "y"});
    a.push_back(Json::object());
    CHECK_EQ(dumpJsonQtCompact(a),
             std::string("[50,10000000,1000000,123456,1234567,0.1,1e-05,1e-04,123456789012,0,2.5,1e+21,1000000000000000,1e+16,"
                         "9007199254740992,0.3333333333333333,100,100000,9007199254740993,18446744073709552000,7,7,null,"
                         "\"a\\u0001\x7f\\\"\\\\/\\t\xe2\x80\xa8 \xed\x9f\xbf\",\"ab\xef\xbf\xbd\",null,[\"x\",\"y\"],{}]"));
    CHECK_EQ(dumpJsonQtCompact(Json{{"b", 1}, {"a", 2}, {"B", 3}, {"\xc3\xa9", 4}, {"_", 5}}),
             std::string("{\"B\":3,\"_\":5,\"a\":2,\"b\":1,\"\xc3\xa9\":4}"));
    // UTF-16 key order: U+FF01 sorts after U+1F3B5 in QString order (surrogates 0xD83C < 0xFF01).
    CHECK_EQ(dumpJsonQtCompact(Json{{"\xef\xbc\x81", 1}, {"\xf0\x9f\x8e\xb5", 2}}),
             std::string("{\"\xf0\x9f\x8e\xb5\":2,\"\xef\xbc\x81\":1}"));
    CHECK_EQ(ipc::encodeMessage(Json{{"event", "position"}, {"sec", 12.0}}), std::string("{\"event\":\"position\",\"sec\":12}\n"));
    // QJsonDocument::toJson() (Indented), probed the same way.
    CHECK_EQ(dumpJsonQtIndented(parseJsonQt("{\"tokens\":{}}")), std::string("{\n    \"tokens\": {\n    }\n}\n"));
    CHECK_EQ(dumpJsonQtIndented(parseJsonQt("{\"tokens\":{\"a\":\"b\",\"c\":\"d\"},\"x\":[1,{},[],{\"k\":2.5}],\"e\":[]}")),
             std::string("{\n    \"e\": [\n    ],\n    \"tokens\": {\n        \"a\": \"b\",\n        \"c\": \"d\"\n    },\n    \"x\": [\n"
                         "        1,\n        {\n        },\n        [\n        ],\n        {\n            \"k\": 2.5\n        }\n    ]\n}\n"));
    CHECK_EQ(dumpJsonQtIndented(Json::object()), std::string("{\n}\n"));
    CHECK_EQ(dumpJsonQtIndented(Json::array({1})), std::string("[\n    1\n]\n"));
    // QJsonDocument::fromJson typing: integral numbers that fit qint64 are integers whatever their spelling.
    CHECK_EQ(dumpJsonQtCompact(parseJsonQt("[1e16,1e19,2.0,1e300,-0.0,12345678901234567890,9007199254740993,9007199254740993.0,1.5e17,-1e16,123.0e1]")),
             std::string("[10000000000000000,1e+19,2,1e+300,0,12345678901234567000,9007199254740993,9007199254740992,150000000000000000,"
                         "-10000000000000000,1230]"));
}

TEST_CASE(qjsonValueConversions)
{
    CHECK_EQ(qjInt(Json(3)), 3);
    CHECK_EQ(qjInt(Json(3.0)), 3);
    CHECK_EQ(qjInt(Json(3.5), 7), 7);
    CHECK_EQ(qjInt(Json("3"), 7), 7);
    CHECK_EQ(qjInt(Json(int64_t(1) << 40), 9), 9);
    CHECK_EQ(qjInt(Json(), 100), 100);
    CHECK_EQ(qjBool(Json(1), false), false);
    CHECK_EQ(qjBool(Json(true), false), true);
    CHECK_EQ(qjString(Json(5), "d"), std::string("d"));
    CHECK_EQ(qjString(Json("x"), "d"), std::string("x"));
    CHECK_EQ(qjDouble(Json("1"), 100), 100.0);
    CHECK_EQ(qjDouble(Json(2), 100), 2.0);
    CHECK(qjObject(Json::array()).is_object());
    CHECK_EQ(ipc::socketPath("codes.noa.Loomd-1"), std::string("/tmp/codes.noa.Loomd-1"));
    CHECK_EQ(ipc::socketPath("/run/x.sock"), std::string("/run/x.sock"));
}

// ---- PropStore -----------------------------------------------------------------------------------

TEST_CASE(propStoreBatchesAndDiffs)
{
    PropStore p;
    p.seed(Json{{"a", 1}, {"b", Json{{"x", 1}}}});
    std::vector<Json> batches;
    std::vector<std::string> changed, written;
    p.flushed.connect([&](const std::vector<std::string> &names) { batches.push_back(p.some(names)); });
    p.changed.connect([&](const std::string &n) { changed.push_back(n); });
    p.written.connect([&](const std::string &n) { written.push_back(n); });

    CHECK(!p.set("a", 1.0));   // 1 == 1.0, like QVariant
    CHECK(p.set("b", Json{{"x", 2}}));
    CHECK(p.set("c", "new"));
    CHECK(p.set("c", "newer"));
    CHECK_EQ(changed.size(), size_t(3));
    CHECK_EQ(written.size(), size_t(4));
    CHECK(p.flushPending());
    spin(20);
    REQUIRE(batches.size() == 1);
    CHECK(batches[0] == (Json{{"b", Json{{"x", 2}}}, {"c", "newer"}}));

    // Changed and changed back within one batch: nothing goes out.
    p.set("a", 2);
    p.set("a", 1);
    spin(20);
    CHECK_EQ(batches.size(), size_t(1));

    // resend(): out again although unchanged; a name that is no prop sends nothing.
    p.resend("c");
    p.resend("nothere");
    spin(20);
    REQUIRE(batches.size() == 2);
    CHECK(batches[1] == (Json{{"c", "newer"}}));
    CHECK(p.all() == (Json{{"a", 1}, {"b", Json{{"x", 2}}}, {"c", "newer"}}));

    // merge(): some keys of an object; the batch has all of it.
    CHECK(p.merge("b", Json{{"y", 3}}));
    CHECK(!p.merge("b", Json{{"y", 3}, {"x", 2}}));
    CHECK(!p.merge("b", Json::object()));
    CHECK(p.merge("d", Json{{"z", 1}}));   // not there yet
    spin(20);
    REQUIRE(batches.size() == 3);
    CHECK(batches[2] == (Json{{"b", Json{{"x", 2}, {"y", 3}}}, {"d", Json{{"z", 1}}}}));
}

// A big value is freed in turns, whichever way it is replaced; what the store has and sends is the same.
TEST_CASE(propStoreBigValues)
{
    const auto page = [](int seed) {
        Json albums = Json::array();
        for (int i = 0; i < 5000; ++i)
            albums.push_back(Json{{"key", std::to_string(seed + i)}, {"tags", Json::array({"a", Json{{"b", i}}})}});
        return Json{{"key", seed}, {"albums", std::move(albums)}};
    };
    PropStore p;
    p.seed(Json{{"page", page(1)}});
    std::vector<Json> batches;
    p.flushed.connect([&](const std::vector<std::string> &names) { batches.push_back(p.some(names)); });
    p.set("page", page(2));
    p.set("page", page(3));                                  // the one between, never sent
    p.merge("page", Json{{"albums", page(4).at("albums")}});   // a member, and the one last sent
    spin(200);
    Json want = page(4);
    want["key"] = 3;
    REQUIRE(batches.size() == 1);
    CHECK(batches[0].at("page") == want);
    p.set("page", Json{{"key", 5}});
    spin(200);
    REQUIRE(batches.size() == 2);
    CHECK(batches[1] == (Json{{"page", Json{{"key", 5}}}}));
    p.set("page", page(6));
    p.set("page", page(7));   // the store goes away while there is something left to free
}

// ---- RowModel ------------------------------------------------------------------------------------

TEST_CASE(rowsMadeOnDemand)
{
    RowModel m({"id", "title"});
    std::vector<std::string> titles{"a", "b", "c", "d"};
    int made = 0;
    bool able = true;
    m.setMaker([&](size_t i) {
        ++made;
        return able ? Json{{"id", int(i)}, {"title", titles.at(i)}} : Json::object();
    });
    int inserted = 0, removed = 0, counts = 0, totals = 0;
    std::vector<int> data;
    m.rowsInserted.connect([&] { ++inserted; });
    m.rowsRemoved.connect([&] { ++removed; });
    m.countChanged.connect([&] { ++counts; });
    m.totalChanged.connect([&] { ++totals; });
    m.dataChanged.connect([&](int a, int b) {
        CHECK_EQ(a, b);
        data.push_back(a);
    });
    CHECK(m.loading());
    m.update(0, 0, std::vector<Json>(4), {});
    CHECK(!m.loading());
    CHECK_EQ(m.count(), 4);
    CHECK_EQ(made, 0);   // nobody asked
    CHECK_EQ(inserted, 1);
    CHECK_EQ(jstr(m.get(1), "title"), std::string("b"));
    m.get(1);
    CHECK_EQ(made, 1);   // once
    CHECK(m.get(4).empty());

    // Changed rows: 1 was seen and differs, 2 was never seen, 0 was seen and turns out the same.
    m.get(0);
    made = 0;
    titles = {"a", "B", "C", "d"};
    m.update(0, 0, {}, [] { std::vector<std::pair<size_t, Json>> c; for (size_t i : {0, 1, 2}) c.emplace_back(i, Json()); return c; }());
    CHECK_EQ(made, 2);
    CHECK(data == std::vector<int>{1});
    CHECK_EQ(totals, 2);
    CHECK_EQ(counts, 1);
    CHECK_EQ(jstr(m.get(2), "title"), std::string("C"));

    // Nothing changed: nobody is told.
    m.update(0, 0, {}, {});
    CHECK_EQ(totals, 2);

    // One goes, two come in its place; the others keep what was made of them.
    titles = {"a", "x", "y", "C", "d"};
    made = 0;
    m.update(1, 1, std::vector<Json>(2), {});
    CHECK_EQ(removed, 1);
    CHECK_EQ(m.count(), 5);
    CHECK_EQ(jstr(m.get(3), "title"), std::string("C"));
    CHECK_EQ(made, 0);
    CHECK_EQ(jstr(m.get(1), "title"), std::string("x"));

    // A row that can't be made now is {} and asked for again.
    able = false;
    CHECK(m.get(4).empty());
    able = true;
    CHECK_EQ(jstr(m.get(4), "title"), std::string("d"));
    m.update(0, 5, std::vector<Json>(3), {});
    CHECK_EQ(m.rows().size(), size_t(3));   // whoever reads them all gets them all
    CHECK_EQ(jstr(m.rows()[2], "title"), std::string("y"));
}

TEST_CASE(rowModelDiffsLikeQt)
{
    RowModel m({"id", "title"});
    int resets = 0, inserted = 0, removed = 0, loading = 0, total = 0, count = 0;
    std::vector<std::pair<int, int>> data;
    m.modelReset.connect([&] { ++resets; });
    m.rowsInserted.connect([&] { ++inserted; });
    m.rowsRemoved.connect([&] { ++removed; });
    m.loadingChanged.connect([&] { ++loading; });
    m.totalChanged.connect([&] { ++total; });
    m.countChanged.connect([&] { ++count; });
    m.dataChanged.connect([&](int a, int b) { data.push_back({a, b}); });

    CHECK(m.loading());   // nothing yet
    m.setRows(Json::array({Json{{"id", 1}}, Json{{"id", 2}}}));
    CHECK(!m.loading());
    CHECK_EQ(loading, 1);
    CHECK_EQ(inserted, 1);
    CHECK_EQ(count, 1);
    CHECK_EQ(total, 1);

    // Same ids, one changed: in place.
    m.setRows(Json::array({Json{{"id", 1}}, Json{{"id", 2}, {"title", "x"}}}));
    CHECK_EQ(inserted, 1);
    CHECK(data == (std::vector<std::pair<int, int>>{{1, 1}}));
    CHECK_EQ(count, 1);
    CHECK_EQ(total, 2);

    // Middle insert, tail kept.
    m.setRows(Json::array({Json{{"id", 1}}, Json{{"id", 9}}, Json{{"id", 2}, {"title", "x"}}}));
    CHECK_EQ(inserted, 2);
    CHECK_EQ(removed, 0);
    CHECK(m.get(1) == (Json{{"id", 9}}));
    CHECK(m.get(7) == Json::object());

    // Identical: nothing at all.
    const int before = total;
    m.setRows(Json::array({Json{{"id", 1}}, Json{{"id", 9}}, Json{{"id", 2}, {"title", "x"}}}));
    CHECK_EQ(total, before);

    m.setTotal(50);
    CHECK_EQ(m.total(), 50);
    m.setLoading(true);
    CHECK(m.loading());
    CHECK_EQ(resets, 0);
}

#include "tst_daemon2_G.inc"
#include "tst_daemon2_J.inc"
#include "tst_daemon2_K.inc"

TEST_CASE(modelStoreIds)
{
    ModelStore s;
    for (const char *id : {"queue", "albums", "artists", "recent", "dailyPicks", "playlists", "railPlaylists"})
        CHECK(s.model(id) != nullptr);
    std::vector<std::string> set;
    s.modelSet.connect([&](const std::string &id, Model *) { set.push_back(id); });
    RowModel *l = s.listModel("tags");
    CHECK(l == s.model("list:tags"));
    CHECK(s.listModel("tags") == l);
    CHECK(s.shelfModel("tidal/x") == s.model("shelf:tidal/x"));
    {
        RowModel paged({"key"});
        s.setModel("albums", &paged);
        CHECK(s.model("albums") == &paged);
    }
    // Gone: the store's own rows are back.
    CHECK(s.model("albums") == s.rows("albums"));
    CHECK(set == (std::vector<std::string>{"list:tags", "shelf:tidal/x", "albums", "albums"}));
}

// ---- DaemonState ---------------------------------------------------------------------------------

TEST_CASE(zonesKeepTheChosenOne)
{
    const std::string dir = scratchDir("zones");
    DaemonState st(dir + "/Loom.conf");
    auto zones = [](std::initializer_list<const char *> ids) {
        Json a = Json::array();
        for (const char *id : ids)
            a.push_back(Json{{"id", id}, {"nowPlaying", Json{{"title", std::string("t-") + id}}}});
        return a;
    };
    int cur = 0;
    st.currentZoneChanged.connect([&] { ++cur; });
    st.setZones(zones({"a", "b"}));
    CHECK_EQ(st.currentZoneId(), std::string("a"));
    CHECK_EQ(cur, 1);
    st.setCurrentZoneId("b");
    CHECK_EQ(IniSettings(dir + "/Loom.conf").stringValue("ui/zone"), std::string("b"));
    CHECK(st.nowPlaying() == (Json{{"title", "t-b"}}));
    st.setZones(zones({"a"}));          // b gone for a moment
    CHECK_EQ(st.currentZoneId(), std::string("a"));
    CHECK_EQ(st.chosenZoneId(), std::string("b"));   // an open device setup stays open on this (LiveSource2Core.cpp)
    st.setZones(zones({"a", "b"}));     // back: the choice wins
    CHECK_EQ(st.currentZoneId(), std::string("b"));
    CHECK_EQ(IniSettings(dir + "/Loom.conf").stringValue("ui/zone"), std::string("b"));
    // A new state starts on the remembered zone.
    DaemonState again(dir + "/Loom.conf");
    CHECK_EQ(again.currentZoneId(), std::string("b"));

    st.setArtBase("http://core:9330");
    CHECK_EQ(st.artUrl("api:abc", 600), std::string("http://core:9330/api/image/abc?scale=fit&width=600&height=600"));
    CHECK_EQ(st.artUrl("abc", 600), std::string("http://core:9330/image/abc.1by1_600.jpg"));
    CHECK_EQ(st.artUrl("abc"), std::string("http://core:9330/image/abc.jpg"));
    CHECK_EQ(st.artUrl("https://x/y.jpg", 600), std::string("https://x/y.jpg"));
    CHECK_EQ(st.artUrl(""), std::string());

    std::vector<std::pair<std::string, Json>> cmds;
    st.commandRequested.connect([&](const std::string &n, const Json &a) { cmds.push_back({n, a}); });
    st.setPlayback(10, false);
    st.seekMs(-5);
    CHECK_EQ(st.position(), 0.0);
    st.seekMs(61500);
    CHECK_EQ(st.position(), 61.5);
    CHECK(cmds.back().second == (Json{{"seconds", 61.5}}));
    std::filesystem::remove_all(dir);
}

// ---- Roon's toast texts (alerts.broo:321-366, live/AlertTexts2.cpp) -------------------------------

TEST_CASE(alertToastTexts)
{
    using loom::daemon2::live::AirPlayAlertDevice;
    using loom::daemon2::live::alertToastText;
    const Json none = Json::object();
    // Every key of the script's chain, with its parameters where it reads one.
    const std::vector<std::pair<std::string, std::string>> plain = {
        {"source_select_failed", "Audio device refused to switch input to Roon."},
        {"source_select_failed_hqplayer", "Playback failed because Roon couldn't connect to HQPlayer."},
        {"auth_error_hqplayer", "Playback Couldn’t Start: Authorization Error"},
        {"sig_error_hqplayer", "Playback Couldn’t Start: Signature Error"},
        {"version_error_hqplayer", "Playback couldn’t start: HQPlayer may require an update."},
        {"waiting_for_device_startup", "Starting playback on your Audio device. This may take a moment!"},
        {"waiting_for_device_startup_devialet", "Devialet Expert powering up. This may take a moment!"},
        {"playback_error_missing_codec", "Playback failed because a required CODEC is not available."},
        {"playback_error_endpoint_lost", "Roon lost control of the Audio device."},
        {"playback_error_endpoint_error", "Playback was interrupted because the audio device reported an error."},
        {"playback_error_endpoint_interrupted", "Playback was interrupted by another app."},
        {"playback_error_endpoint_unplugged", "Audio device was disconnected."},
        {"playback_error_endpoint_standby", "Roon lost control of the Audio device because it was turned off."},
        {"playback_error_endpoint_setup", "Roon lost control of the Audio device because it is in setup mode."},
        {"playback_error_endpoint_firmware_update", "Roon lost control of the Audio device because of a firmware update."},
        {"playback_error_endpoint_source_deselected", "Roon lost control of the Audio device because the input was switched."},
        {"playback_error_endpoint_device_in_use", "Audio device in use"},
        {"playback_error_endpoint_device_init_failed", "Failed to initialize the Audio device"},
        {"playback_error_endpoint_device_open_failed", "Failed to open the Audio device"},
        {"playback_error_track_start_failed", "Playback was interrupted because a track failed to load."},
        {"playback_start_error_unexpected", "Unexpected error communicating with Audio device."},
        {"sonavox_source_allocation_failed", "Playback failed because too many streams are active."},
        {"music_corrupt_error", "Playback was interrupted because of a corrupt audio file."},
        {"music_media_slow", "An audio file is loading slowly. This may indicate a performance or hardware problem."},
        {"media_interrupted_slow", "Playback was interrupted because media took too long to load."},
        {"radio_network_error", "Unable to play this station. Its address may have changed, or it may be temporarily unavailable."},
        {"radio_network_ended", "Unable to connect to this station. Check your internet connection and try again."},
        {"tidal_media_slow", "TIDAL media is loading slowly. This may indicate a networking or connectivity problem."},
        {"tidal_account_error", "This track is not currently available from TIDAL."},
        {"tidal_subscription_error", "Unable to start streaming. Check your TIDAL account and try again."},
        {"qobuz_media_slow", "Qobuz media is loading slowly. This may indicate a networking or connectivity problem."},
        {"qobuz_track_not_available", "This track is not currently available from Qobuz."},
        {"qobuz_account_error", "Unable to start streaming. Check your Qobuz account and try again."},
        {"kkbox_not_in_territory", "This track is not currently available from KKBox in your region."},
        {"played_empty_swim", "Roon Radio: Nothing Similar to play!"},
        {"stopping_too_many_failures", "Too many failures. Stopping playback."},
        {"swim_offline_network_error", "Network error: Limiting Roon Radio to library"},
        {"swim_offline_unexpected_error", "Unexpected error: Limiting Roon Radio to library"},
        {"swim_offline_seed_not_found", "Nothing similar found: Limiting Roon Radio to library"},
        {"nugs_account_error", "This content may not be available, please check with nugs."},
        // Not in the chain: Roon shows the key (ErrorCatalog has the same "kkbox_account_error" text).
        {"kkbox_account_error", "kkbox_account_error"},
        {"upnp_multicast_listen_failed", "upnp_multicast_listen_failed"},
    };
    for (const auto &[key, text] : plain)
        CHECK_EQ(alertToastText(key, none), text);
    CHECK_EQ(alertToastText("skipped_unavailable_tracks", Json{{"count", "1"}}), std::string("1 track skipped due to unavailability."));
    CHECK_EQ(alertToastText("skipped_unavailable_tracks", Json{{"count", "3"}}), std::string("3 tracks skipped due to unavailability."));
    // AirPlay: the zone the Core names, the device found by ip_address, the generic sentences without either.
    const Json zone{{"zone_name", "Kitchen"}, {"ip_address", "192.0.2.7"}};
    const AirPlayAlertDevice paired{true, "Kitchen", true}, other{true, "HomePod", false};
    CHECK_EQ(alertToastText("airplay_unauthorized", none), std::string("Playback failed because the AirPlay password was incorrect"));
    CHECK_EQ(alertToastText("airplay_unauthorized", zone, paired), std::string("Kitchen needs to be paired again."));
    CHECK_EQ(alertToastText("airplay_unauthorized", zone), std::string("Playback failed because the AirPlay password was incorrect"));
    CHECK_EQ(alertToastText("airplay_unauthorized", Json{{"zone_name", "Kitchen"}, {"access", "restricted"}}),
             std::string("Kitchen only accepts AirPlay from some senders. Change its AirPlay access setting to allow everyone on the same network."));
    CHECK_EQ(alertToastText("airplay_refuses_roon", zone, other),
             std::string("Kitchen (HomePod) cannot play from Roon. It refused both AirPlay 2 and AirPlay 1."));
    CHECK_EQ(alertToastText("airplay_refuses_roon", none), std::string("An AirPlay device cannot play from Roon. It refused both AirPlay 2 and AirPlay 1."));
    CHECK_EQ(alertToastText("airplay_not_accepted", none, other),
             std::string("HomePod did not allow Roon to play. Play again, and click Allow on the Mac."));
    CHECK_EQ(alertToastText("airplay_not_accepted", none), std::string("A Mac did not allow Roon to play. Play again, and click Allow on the Mac."));
}

// ---- DaemonServer2: what goes to the command sink -------------------------------------------------

TEST_CASE(sinkRouting)
{
    const std::string dir = scratchDir("route");
    DaemonState st(dir + "/Loom.conf");
    StubCommands sink(st);
    DaemonServer2 server(st, sink, "0.1.0");
    REQUIRE(server.listen(dir + "/s.sock"));
    struct stat sb {};
    REQUIRE(::stat((dir + "/s.sock").c_str(), &sb) == 0);
    CHECK_EQ(int(sb.st_mode & 0777), 0700);
    Client c;
    REQUIRE(c.open(dir + "/s.sock"));
    c.send(Json{{"cmd", "call"}, {"method", "chooseSort"}, {"args", Json{{"page", "albums"}, {"key", "added"}}}});
    c.send(Json{{"cmd", "call"}, {"method", "loadList"}, {"args", Json{{"name", "tags"}, {"sort", "name"}}}});
    c.send(Json{{"cmd", "call"}, {"method", "loadList"}, {"args", Json{{"name", "other"}}}});
    c.send(Json{{"cmd", "call"}, {"method", "refreshShelves"}});
    c.send(Json{{"cmd", "call"}, {"method", "setPref"}, {"args", Json{{"key", "k"}, {"value", Json::array({1})}}}});
    c.send(Json{{"cmd", "setProp"}, {"name", "tagsView"}, {"value", Json{{"shared", true}}}});
    c.send(Json{{"cmd", "setProp"}, {"name", "folderView"}, {"value", "notamap"}});
    c.send(Json{{"cmd", "setProp"}, {"name", "manualCoreHost"}, {"value", 5}});
    std::vector<std::pair<std::string, Json>> cmds;
    st.commandRequested.connect([&](const std::string &n, const Json &a) { cmds.push_back({n, a}); });
    spin(60);
    CHECK(sink.calls == (std::vector<std::pair<std::string, Json>>{
                            {"chooseSort", Json{"albums", "added"}},
                            {"setTagsView", Json{{"sort", "name"}}},
                            {"refreshShelves", nullptr},
                            {"setPref", Json{"k", Json::array({1})}},
                            {"setTagsView", Json{{"shared", true}}},
                            {"setFolderView", Json::object()},
                            {"setManualCoreHost", "5"},
                        }));
    // loadList of anything but tags is an ordinary command.
    CHECK(cmds == (std::vector<std::pair<std::string, Json>>{{"loadList", Json{{"name", "other"}}}}));
    std::filesystem::remove_all(dir);
}

// A row that moved and changed must not reach a client before the new layout: at its new place the client still has another row.
TEST_CASE(changedRowsWaitForTheirReset)
{
    const std::string dir = scratchDir("rows");
    DaemonState st(dir + "/Loom.conf");
    StubCommands sink(st);
    DaemonServer2 server(st, sink, "0.1.0");
    REQUIRE(server.listen(dir + "/s.sock"));
    Client c;
    REQUIRE(c.open(dir + "/s.sock"));
    c.send(Json{{"v", 1}, {"cmd", "hello"}, {"client", "test"}, {"role", "gui"}, {"subscribe", "full"}});
    RowModel *m = st.models.listModel("tags");
    m->setRows(Json::array({Json{{"key", "b"}, {"title", "Road trip"}}}));
    spin(100);
    c.take();
    const auto events = [&] {
        std::vector<Json> out;
        for (const Json &e : c.take())
            if (jstr(e, "id") == "list:tags")
                out.push_back(e);
        return out;
    };
    m->setRows(Json::array({Json{{"key", "a"}, {"title", "Autumn"}}, Json{{"key", "b"}, {"title", "Road trip"}, {"count", 2}}}));
    spin(100);
    std::vector<Json> got = events();
    REQUIRE(got.size() == 1);
    CHECK_EQ(jstr(got[0], "event"), std::string("modelReset"));
    CHECK_EQ(jint(got[0]["rows"][1], "count"), 2);
    // A change alone still goes out as just that row.
    m->setRows(Json::array({Json{{"key", "a"}, {"title", "Autumn"}}, Json{{"key", "b"}, {"title", "Road trip"}, {"count", 3}}}));
    spin(100);
    got = events();
    REQUIRE(!got.empty());
    CHECK_EQ(jstr(got[0], "event"), std::string("modelRows"));
    CHECK_EQ(jint(got[0], "start"), 1);
    std::filesystem::remove_all(dir);
}

// ---- RAAT endpoint manager (never started here: that would open RAAT/SOOD ports) ------------------

TEST_CASE(raatSettingsAndState)
{
    const std::string dir = scratchDir("raat");
    const std::string conf = dir + "/Loom.conf";
    {
        IniSettings s(conf);
        s.setValue("raat/backend", "bogus");
        s.setValue("raat/name", "  Desk  ");
    }
    DaemonState st(conf);
    RaatEndpointManager2 raat(st);
    const Json s0 = st.props.get("raatEndpoint");
    CHECK(s0["enabled"] == false);
    CHECK(s0["running"] == false);
    CHECK(s0["name"] == "Desk");
    CHECK(s0["effectiveName"] == "Desk");
    CHECK(s0["backend"] == (s0["hasPipeWire"] == true ? "pipewire" : "alsa"));   // an unknown backend falls back
    // A patch persists like QSettings did; empty texts remove their key. Disabled: nothing starts.
    st.command("setRaatEndpoint", Json{{"backend", " ALSA "}, {"name", ""}, {"raatflectorServer", "rf.example:1"}, {"raatflectorToken", "t"}});
    const Json s1 = st.props.get("raatEndpoint");
    CHECK(s1["backend"] == "alsa");
    CHECK(s1["name"] == "");
    CHECK(jstr(s1, "effectiveName").starts_with("Loom"));
    CHECK(s1["raatflectorServer"] == "rf.example:1");
    CHECK(!raat.isRunning());
    const IniSettings after(conf);
    CHECK_EQ(after.stringValue("raat/backend"), std::string("alsa"));
    CHECK(!after.contains("raat/name"));
    CHECK_EQ(after.stringValue("raat/raatflectorServer"), std::string("rf.example:1"));
    CHECK(s1.size() == 14);
    std::filesystem::remove_all(dir);
}

// ---- main: command line, single instance, migration ----------------------------------------------

TEST_CASE(commandLineLikeQCommandLineParser)
{
    CHECK_EQ(parseOptions({"--socket", "x"}).socket, std::string("x"));
    CHECK_EQ(parseOptions({"--socket=y", "--dry-run"}).socket, std::string("y"));
    CHECK(parseOptions({"--dry-run", "--quit"}).dryRun);
    CHECK(parseOptions({"--quit"}).quit);
    CHECK(parseOptions({"--replace"}).replace);
    CHECK(!parseOptions({"--replace=1"}).error.empty());
    CHECK(parseOptions({"-h"}).help);
    CHECK(parseOptions({"-v"}).version);
    CHECK(parseOptions({"--help-all"}).helpAll);
    CHECK_EQ(parseOptions({"--bogus"}).error, std::string("Unknown option 'bogus'."));
    CHECK_EQ(parseOptions({"--socket"}).error, std::string("Missing value after '--socket'."));
    CHECK_EQ(parseOptions({"--a", "--b"}).error, std::string("Unknown options: a, b."));
    CHECK(parseOptions({"positional", "--", "--bogus"}).error.empty());
    CHECK_EQ(parseOptions({"--open-url", "roon://login?code=x"}).openUrl, std::string("roon://login?code=x"));
    CHECK_EQ(parseOptions({"--open-url", "https://example.com"}).error, std::string("--open-url takes a roon:// link."));
    // What Qt 6.12's loomd --help printed, and --open-url.
    CHECK_EQ(helpText("loomd", false),
             std::string("Usage: loomd [options]\nLoom headless Roon backend daemon.\n\nOptions:\n"
                         "  -h, --help       Displays help on commandline options.\n"
                         "  --help-all       Displays help, including generic Qt options.\n"
                         "  -v, --version    Displays version information.\n"
                         "  --socket <name>  IPC socket name (default: codes.noa.Loomd-<uid>).\n"
                         "  --dry-run        Read-only mode: log mutating Core calls instead of sending\n"
                         "                   them.\n"
                         "  --open-url <url> Open a roon:// link (the end of a sign-in, a shared album) in\n"
                         "                   the running loomd, or start one for it.\n"
                         "  --quit           Stop a running loomd instance.\n"
                         "  --replace        Stop a running loomd instance, then start in its place.\n"));
}

TEST_CASE(instanceLockLikeQLockFile)
{
    const std::string dir = scratchDir("lock");
    const std::string path = dir + "/s.sock.lock";
    {
        InstanceLock a(path);
        REQUIRE(a.tryLock());
        const auto lines = split(*readFile(path), '\n');
        CHECK(lines.size() >= 5);
        CHECK_EQ(lines[0], std::to_string(getpid()));
        InstanceLock b(path);
        CHECK(!b.tryLock());   // alive, same program: not stale, never by age
    }
    CHECK(!fileExists(path));
    // A dead holder's lock is taken over.
    {
        char host[256] = {};
        gethostname(host, sizeof host - 1);
        std::ofstream f(path);
        f << "999999999\nloomd\n" << host << "\nx\ny\n";
    }
    InstanceLock c(path);
    CHECK(c.tryLock());
    std::filesystem::remove_all(dir);
}

TEST_CASE(migrationFromDuxRoon)
{
    const std::string dir = scratchDir("migrate");
    const std::string oldConfig = envString("XDG_CONFIG_HOME"), oldState = envString("XDG_STATE_HOME");
    ::setenv("XDG_CONFIG_HOME", (dir + "/config").c_str(), 1);
    ::setenv("XDG_STATE_HOME", (dir + "/state").c_str(), 1);
    std::filesystem::create_directories(dir + "/config/noa.codes");
    std::filesystem::create_directories(dir + "/state/DuxRoon");
    writeFileAtomic(dir + "/config/noa.codes/DuxRoon.conf", "[ui]\nzone=z1\n", mode_t(0640));
    writeFileAtomic(dir + "/state/DuxRoon/pairing.json", "{}", mode_t(0600));
    migrateFromDuxRoon();
    CHECK_EQ(std::string(*readFile(dir + "/config/noa.codes/Loom.conf")), std::string("[ui]\nzone=z1\n"));
    struct stat st {};
    ::stat((dir + "/config/noa.codes/Loom.conf").c_str(), &st);
    CHECK_EQ(int(st.st_mode & 0777), 0640);
    CHECK(fileExists(dir + "/state/Loom/pairing.json"));
    // Never over an existing file.
    writeFileAtomic(dir + "/config/noa.codes/DuxRoon.conf", "[ui]\nzone=z2\n");
    migrateFromDuxRoon();
    CHECK_EQ(std::string(*readFile(dir + "/config/noa.codes/Loom.conf")), std::string("[ui]\nzone=z1\n"));
    if (oldConfig.empty()) ::unsetenv("XDG_CONFIG_HOME"); else ::setenv("XDG_CONFIG_HOME", oldConfig.c_str(), 1);
    if (oldState.empty()) ::unsetenv("XDG_STATE_HOME"); else ::setenv("XDG_STATE_HOME", oldState.c_str(), 1);
    std::filesystem::remove_all(dir);
}

// ---- the golden transcript -----------------------------------------------------------------------

namespace {

struct Transcript {
    Json initialProps;
    std::map<std::pair<int, std::string>, std::vector<std::string>> lines;   // (step, client) -> raw lines
    std::map<int, Json> commands;
    std::map<int, int> launches;
    int steps = 0;
};

Transcript loadTranscript(const std::string &path)
{
    Transcript t;
    for (const std::string &l : readLines(path)) {
        const Json r = parseJson(l);
        if (r.contains("initialProps"))
            t.initialProps = r["initialProps"];
        else if (r.contains("lines"))
            for (const Json &x : r["lines"])
                t.lines[{jint(r, "step"), jstr(r, "client")}].push_back(x.get<std::string>());
        else if (r.contains("commands"))
            t.commands[jint(r, "step")] = r["commands"];
        else if (r.contains("launches"))
            t.launches[jint(r, "step")] = jint(r, "launches");
        else if (r.contains("steps"))
            t.steps = jint(r, "steps");
    }
    return t;
}

// A paged model as DaemonServer sees one (what phase 2b's PagedQuery will be): RemotePagedModel's
// behaviour, line for line, which the Qt oracle uses on its side.
class PagedStub : public Model {
public:
    explicit PagedStub(std::vector<std::string> roles) : Model(std::move(roles)) {}
    int count() const override { return int(m_rows.size()); }
    int total() const override { return m_total; }
    bool loading() const override { return m_loading; }
    Json get(int row) const override { return row >= 0 && row < count() ? m_rows[size_t(row)] : Json::object(); }
    void applyMeta(int total, bool loading)
    {
        const bool loadChanged = m_loading != loading;
        m_loading = loading;
        if (total != count()) {
            m_total = std::max(0, total);
            m_rows.assign(size_t(m_total), Json::object());
            modelReset.emit();
            countChanged.emit();
            totalChanged.emit();
        }
        if (loadChanged)
            loadingChanged.emit();
    }
    void applyRows(int start, const Json &rows)
    {
        const int end = std::min(start + int(rows.size()), count());
        if (start < 0 || end <= start)
            return;
        for (int i = start; i < end; ++i)
            m_rows[size_t(i)] = rows[size_t(i - start)];
        dataChanged.emit(start, end - 1);
    }

private:
    std::vector<Json> m_rows;
    int m_total = 0;
    bool m_loading = false;
};

// Plays the script against DaemonServer2, in the same shape ipc_golden_qt records.
Transcript playScript(const std::vector<std::string> &script, const Json &initialProps)
{
    const std::string work = scratchDir("golden");
    std::filesystem::create_directories(work + "/bin");
    std::filesystem::create_directories(work + "/config/noa.codes");
    {
        std::ofstream fake(work + "/bin/loom-dms");
        fake << "#!/bin/sh\necho launched >> \"$LOOM_GOLDEN_LAUNCH_LOG\"\n";
    }
    ::chmod((work + "/bin/loom-dms").c_str(), 0700);
    ::setenv("PATH", (work + "/bin").c_str(), 1);
    ::setenv("XDG_CURRENT_DESKTOP", "", 1);
    ::setenv("LOOM_GOLDEN_LAUNCH_LOG", (work + "/launches.log").c_str(), 1);

    Transcript t;
    t.initialProps = initialProps;
    DaemonState state(work + "/config/noa.codes/Loom.conf");
    state.props.seed(initialProps);
    StubCommands sink(state);
    DaemonServer2 server(state, sink, "0.1.0");
    Json commands = Json::array();
    state.commandRequested.connect([&](const std::string &n, const Json &a) { commands.push_back(Json{n, a}); });
    server.quitRequested.connect([&] { commands.push_back(Json{"<quitRequested>", Json::object()}); });
    const std::string sock = work + "/new.sock";
    if (!server.listen(sock))
        return t;

    std::map<std::string, Client> clients;
    std::map<std::string, std::unique_ptr<PagedStub>> paged;
    int step = 0;
    for (const std::string &raw : script) {
        ++step;
        const Json op = parseJsonQt(raw);
        const std::string kind = jstr(op, "op");
        const std::string cname = jstr(op, "client");
        if (kind == "connect") {
            clients[cname].open(sock);
        } else if (kind == "send") {
            clients[cname].send(op["msg"]);
        } else if (kind == "sendRaw") {
            clients[cname].sock->write(jstr(op, "text"));
        } else if (kind == "close") {
            clients[cname].sock->close();
        } else if (kind == "prop") {
            const std::string name = jstr(op, "name");
            if (name == "zones")
                state.setZones(op["value"]);
            else if (name == "currentZoneId")
                state.setCurrentZoneId(jstr(op["value"]));
            else
                state.props.set(name, op["value"]);
        } else if (kind == "rows" || kind == "total" || kind == "loading") {
            const std::string id = jstr(op, "model");
            RowModel *m = id.starts_with("list:")    ? state.models.listModel(id.substr(5))
                          : id.starts_with("shelf:") ? state.models.shelfModel(id.substr(6))
                                                     : state.models.rows(id);
            if (kind == "rows")
                m->setRows(op["rows"]);
            else if (kind == "total")
                m->setTotal(jint(op, "total"));
            else
                m->setLoading(jbool(op, "on"));
        } else if (kind == "rowsN") {
            const std::string id = jstr(op, "model");
            RowModel *m = id.starts_with("list:") ? state.models.listModel(id.substr(5)) : state.models.shelfModel(id.substr(6));
            Json rows = Json::array();
            for (int i = 0; i < jint(op, "n"); ++i)
                rows.push_back(Json{{"key", "k" + std::to_string(i)}, {"title", "Row " + std::to_string(i)}});
            m->setRows(rows);
        } else if (kind == "paged") {
            const std::string id = jstr(op, "model");
            auto &m = paged[id];
            m = std::make_unique<PagedStub>(op["roles"].get<std::vector<std::string>>());
            state.models.setModel(id, m.get());
        } else if (kind == "pagedMeta") {
            paged[jstr(op, "model")]->applyMeta(jint(op, "total"), jbool(op, "loading"));
        } else if (kind == "pagedRows") {
            paged[jstr(op, "model")]->applyRows(jint(op, "start"), op["rows"]);
        } else if (kind == "playback") {
            state.setPlayback(jdouble(op, "sec"), jbool(op, "playing"), jbool(op, "exact"));
        } else if (kind == "lyrics") {
            state.setLyricsData(jstr(op, "lrc"), jstr(op, "plain"), jstr(op, "source"));
        } else if (kind == "message") {
            state.notify(jstr(op, "text"));
        } else if (kind == "playlistDeleted") {
            state.emitPlaylistDeleted(jstr(op, "oid"));
        } else if (kind == "folderResolved") {
            state.emitFolderResolved(jstr(op, "location"), jstr(op, "path"));
        }
        // Same settling as ipc_golden_qt: at least the step's wait, then until 60 ms pass quietly.
        {
            const int64_t start = Loop::nowMs(), minMs = jhas(op, "wait") ? jint(op, "wait") : 60;
            int64_t lastData = start;
            size_t seen = 0;
            for (;;) {
                Loop::instance().processEvents(5);
                size_t now = 0;
                for (const auto &[name, c] : clients)
                    now += c.lines.size() + c.buf.size();
                if (now != seen) {
                    seen = now;
                    lastData = Loop::nowMs();
                }
                const int64_t t = Loop::nowMs();
                if (t - start > 5000 || (t - start >= minMs && t - lastData >= 60))
                    break;
            }
        }
        for (auto &[name, c] : clients) {
            for (const std::string &l : std::exchange(c.lines, {}))
                t.lines[{step, name}].push_back(l);
        }
        if (!commands.empty())
            t.commands[step] = std::exchange(commands, Json::array());
        if (const auto log = readFile(work + "/launches.log")) {
            const int n = int(std::count(log->begin(), log->end(), '\n'));
            std::filesystem::remove(work + "/launches.log");
            if (n > 0)
                t.launches[step] = n;
        }
    }
    t.steps = step;
    std::filesystem::remove_all(work);
    return t;
}

// Order-insensitive keys come free with nlohmann's sorted objects; roles are compared as sets
// (Qt listed them in QHash order).
void sortRoles(Json &v)
{
    if (v.is_object()) {
        for (auto &[k, x] : v.items()) {
            if (k == "roles" && x.is_array())
                std::sort(x.begin(), x.end());
            else
                sortRoles(x);
        }
    } else if (v.is_array()) {
        for (Json &x : v)
            sortRoles(x);
    }
}

bool mentionsRoles(const std::string &line) { return line.find("\"roles\":") != std::string::npos; }

// Per (step, client): the normalized lines, sorted (models flushed together came in QSet order).
// A `state` identical to the one the client got before is dropped (DaemonServer2 doesn't repeat it).
std::map<std::pair<int, std::string>, std::vector<std::string>> normalize(const Transcript &t)
{
    std::map<std::pair<int, std::string>, std::vector<std::string>> out;
    std::map<std::string, std::string> lastState;
    for (const auto &[key, lines] : t.lines) {
        std::vector<std::string> norm;
        for (const std::string &l : lines) {
            Json j = parseJson(l);
            if (jstr(j, "event") == "state") {
                const std::string d = j.dump();
                if (lastState[key.second] == d)
                    continue;
                lastState[key.second] = d;
            }
            sortRoles(j);
            norm.push_back(j.dump());
        }
        std::sort(norm.begin(), norm.end());
        if (!norm.empty())
            out[key] = norm;
    }
    return out;
}

} // namespace

// ---- loomd2 as a process -------------------------------------------------------------------------

namespace {
// Only a loopback interface: inside netns-run.sh's private network namespace. /proc/self/net/dev is
// per network namespace (/sys/class/net shows whatever namespace mounted /sys, i.e. the host's).
bool privateNetwork()
{
    const auto dev = loom::base::readFile("/proc/self/net/dev");
    if (!dev)
        return false;
    int interfaces = 0;
    bool onlyLo = true;
    for (const std::string &line : loom::base::split(*dev, '\n')) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        ++interfaces;
        if (loom::base::trimmed(line.substr(0, colon)) != "lo")
            onlyLo = false;
    }
    return interfaces > 0 && onlyLo;
}
// Runs loomd2 with a private config/state/runtime dir and a session bus address that leads
// nowhere (so MPRIS can never reach the user's bus). Returns the pid, or the exit code via *code.
pid_t runLoomd2(const std::string &dir, const std::vector<std::string> &args, int *code = nullptr, std::string *out = nullptr)
{
    std::vector<std::string> env = {"XDG_CONFIG_HOME=" + dir + "/config", "XDG_STATE_HOME=" + dir + "/state",
                                    "XDG_DATA_HOME=" + dir + "/data", "XDG_RUNTIME_DIR=" + dir,
                                    "DBUS_SESSION_BUS_ADDRESS=unix:path=" + dir + "/no-bus", "HOME=" + dir, "PATH=/usr/bin"};
    int pipefd[2] = {-1, -1};
    if (out)
        (void)!pipe(pipefd);
    const pid_t pid = fork();
    if (pid == 0) {
        if (out) {
            dup2(pipefd[1], 1);
            close(pipefd[0]);
        }
        std::vector<char *> argv{const_cast<char *>(LOOMD2_PATH)};
        for (const std::string &a : args)
            argv.push_back(const_cast<char *>(a.c_str()));
        argv.push_back(nullptr);
        std::vector<char *> envp;
        for (const std::string &e : env)
            envp.push_back(const_cast<char *>(e.c_str()));
        envp.push_back(nullptr);
        execve(LOOMD2_PATH, argv.data(), envp.data());
        _exit(127);
    }
    if (code) {
        if (out) {
            close(pipefd[1]);
            char buf[4096];
            ssize_t n;
            while ((n = read(pipefd[0], buf, sizeof buf)) > 0)
                out->append(buf, size_t(n));
            close(pipefd[0]);
        }
        int status = 0;
        waitpid(pid, &status, 0);
        *code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }
    return pid;
}
bool waitExit(pid_t pid, int ms, int *code)
{
    const int64_t until = Loop::nowMs() + ms;
    while (Loop::nowMs() < until) {
        int status = 0;
        if (waitpid(pid, &status, WNOHANG) == pid) {
            *code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            return true;
        }
        spin(20);
    }
    return false;
}
} // namespace

TEST_CASE(loomd2Process)
{
    // loomd2 starts Roon discovery (SOOD multicast + broadcast): never on the host's network.
    if (!privateNetwork()) {
        // Under netns-run.sh the namespace must be private: a skip there would hide a broken setup.
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const std::string dir = scratchDir("proc");
    const std::string sock = dir + "/d.sock";
    int code = -1;
    std::string out;
    runLoomd2(dir, {"--version"}, &code, &out);
    CHECK_EQ(code, 0);
    CHECK(out.starts_with("Loom "));
    out.clear();
    runLoomd2(dir, {"--bogus"}, &code);
    CHECK_EQ(code, 1);

    const pid_t daemon = runLoomd2(dir, {"--socket", sock});
    for (int i = 0; i < 100 && !fileExists(sock); ++i)
        spin(20);
    REQUIRE(fileExists(sock));
    CHECK(fileExists(sock + ".lock"));

    // A second instance on the same socket leaves at once.
    runLoomd2(dir, {"--socket", sock}, &code);
    CHECK_EQ(code, 0);

    Client c;
    REQUIRE(c.open(sock));
    c.send(Json{{"v", 1}, {"cmd", "hello"}, {"client", "tst"}, {"role", "ui"}, {"subscribe", "full"}});
    for (int i = 0; i < 100 && c.lines.size() < 2; ++i)
        spin(20);
    const auto got = c.take();
    REQUIRE(got.size() >= 2);
    CHECK(got[0]["event"] == "hello");
    CHECK(got[0]["protocol"] == 1);
    CHECK(got[1]["event"] == "snapshot");
    CHECK(got[1]["props"]["mprisStatus"]["active"] == false);   // no bus here
    CHECK(got[1]["props"]["raatEndpoint"]["enabled"] == false);
    CHECK(got[1]["models"].contains("queue"));

    // loomd --quit stops it.
    runLoomd2(dir, {"--quit", "--socket", sock}, &code);
    CHECK_EQ(code, 0);
    int daemonCode = -1;
    const bool exited = waitExit(daemon, 3000, &daemonCode);
    CHECK(exited);
    if (!exited) {
        kill(daemon, SIGKILL);
        waitpid(daemon, nullptr, 0);
    }
    CHECK_EQ(daemonCode, 0);
    CHECK(!fileExists(sock + ".lock"));
    CHECK_EQ(IniSettings(dir + "/config/noa.codes/Loom.conf").stringValue("daemon/lastFrontend"), std::string("tst"));

    // SIGTERM quits too.
    const pid_t again = runLoomd2(dir, {"--socket", sock});
    for (int i = 0; i < 100 && !Client().open(sock); ++i)
        spin(20);
    kill(again, SIGTERM);
    CHECK(waitExit(again, 3000, &daemonCode));
    CHECK_EQ(daemonCode, 0);
    std::filesystem::remove_all(dir);
}

TEST_CASE(goldenTranscript)
{
    const char *fresh = std::getenv("LOOM_GOLDEN");
    const std::string goldenPath = fresh && *fresh ? fresh : std::string(LOOM_QTFREE_TEST_DATA) + "/ipc-golden.jsonl";
    const Transcript qt = loadTranscript(goldenPath);
    REQUIRE(qt.steps > 0);
    const std::vector<std::string> script = readLines(std::string(LOOM_QTFREE_TEST_DATA) + "/ipc-golden-script.jsonl");
    REQUIRE(int(script.size()) == qt.steps);
    Transcript mine = playScript(script, qt.initialProps);
    REQUIRE(mine.steps == qt.steps);
    // loomd2-only: the hello reply's apiLevel (base/ApiLevel.h). The frozen Qt server never sends it; the text is taken
    // out of loomd2's hello lines so the rest still compares byte for byte.
    for (auto &[key, lines] : mine.lines)
        for (std::string &l : lines)
            if (l.find("\"event\":\"hello\"") != std::string::npos)
                for (const std::string cut : {std::format(",\"apiLevel\":{}", loom::kApiLevel), std::format("\"apiLevel\":{},", loom::kApiLevel)})
                    if (const size_t at = l.find(cut); at != std::string::npos)
                        l.erase(at, cut.size());

    const auto a = normalize(qt), b = normalize(mine);
    int lineCount = 0, mismatches = 0;
    std::set<std::pair<int, std::string>> keys;
    for (const auto &[k, v] : a)
        keys.insert(k);
    for (const auto &[k, v] : b)
        keys.insert(k);
    for (const auto &k : keys) {
        const auto ia = a.find(k), ib = b.find(k);
        const std::vector<std::string> va = ia == a.end() ? std::vector<std::string>() : ia->second;
        const std::vector<std::string> vb = ib == b.end() ? std::vector<std::string>() : ib->second;
        lineCount += int(va.size());
        if (va != vb) {
            ++mismatches;
            std::string what = std::format("step {} client {}: lines differ\n", k.first, k.second);
            for (const auto &x : va)
                what += "      qt:  " + x.substr(0, 600) + "\n";
            for (const auto &x : vb)
                what += "      new: " + x.substr(0, 600) + "\n";
            CHECK_MSG(false, what);
        }
    }
    // Byte for byte: every line without a roles list is the same text, key order and number format
    // included (mini states once repeats are dropped, on both sides).
    int rawChecked = 0, repeatedStates = 0;
    std::map<std::string, std::string> lastQtState, lastNewState;
    auto rawLines = [](const std::vector<std::string> &lines, std::map<std::string, std::string> &last, const std::string &client,
                       int *dropped) {
        std::vector<std::string> out;
        for (const std::string &l : lines) {
            if (mentionsRoles(l))
                continue;
            if (jstr(parseJson(l), "event") == "state") {
                if (last[client] == l) {
                    if (dropped)
                        ++*dropped;
                    continue;
                }
                last[client] = l;
            }
            out.push_back(l);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    std::set<std::pair<int, std::string>> rawKeys;
    for (const auto &[k, v] : qt.lines)
        rawKeys.insert(k);
    for (const auto &[k, v] : mine.lines)
        rawKeys.insert(k);
    for (const auto &k : rawKeys) {
        const auto ia = qt.lines.find(k), ib = std::as_const(mine).lines.find(k);
        const auto ra = rawLines(ia == qt.lines.end() ? std::vector<std::string>() : ia->second, lastQtState, k.second, &repeatedStates);
        const auto rb = rawLines(ib == mine.lines.end() ? std::vector<std::string>() : ib->second, lastNewState, k.second, nullptr);
        rawChecked += int(ra.size());
        CHECK_MSG(ra == rb, std::format("step {} client {}: raw bytes differ", k.first, k.second));
    }
    std::fprintf(stderr, "    golden: %d mini states the Qt server repeated unchanged (not sent again by DaemonServer2)\n",
                 repeatedStates);
    for (int s = 1; s <= qt.steps; ++s) {
        const Json ca = qt.commands.contains(s) ? qt.commands.at(s) : Json::array();
        const Json cb = mine.commands.contains(s) ? mine.commands.at(s) : Json::array();
        CHECK_MSG(ca == cb, std::format("step {}: commands differ\n      qt:  {}\n      new: {}", s, ca.dump(), cb.dump()));
        const int la = qt.launches.contains(s) ? qt.launches.at(s) : 0;
        const int lb = mine.launches.contains(s) ? mine.launches.at(s) : 0;
        CHECK_MSG(la == lb, std::format("step {}: {} launches, expected {}", s, lb, la));
    }
    std::fprintf(stderr, "    golden: %d steps, %d client lines compared (%d byte for byte), %zu command steps, %d mismatching groups\n",
                 qt.steps, lineCount, rawChecked, qt.commands.size(), mismatches);
}

// A Qt frontend writing Loom.conf itself (QSettings: temp file renamed over it) reaches loomd2's
// props without a command, as the Qt loomd's re-read at every flush did.
TEST_CASE(settingsFileWatch)
{
    const std::string dir = scratchDir("settingswatch");
    const std::string file = dir + "/Loom.conf";
    writeFileAtomic(file, "[ui]\ntrackNumbers=false\n", mode_t(0600));
    DaemonState state(file);
    loom::daemon2::Controller ctl(state);
    CHECK(state.props.get("showTrackNumbers") == Json(false));
    {
        IniSettings other(file);
        other.setValue("ui/trackNumbers", true);
        CHECK(other.sync());
    }
    const uint64_t deadline = Loop::nowUsec() + 2'000'000;
    while (state.props.get("showTrackNumbers") != Json(true) && Loop::nowUsec() < deadline)
        Loop::instance().processEvents(100);
    CHECK(state.props.get("showTrackNumbers") == Json(true));
}

TEST_CASE(sortSurvivesSettingsWatch)
{
    const std::string dir = scratchDir("sortwatch");
    const std::string file = dir + "/Loom.conf";
    writeFileAtomic(file, "", mode_t(0600));
    DaemonState state(file);
    loom::daemon2::Controller ctl(state);
    ctl.chooseSort("albums", "title");
    CHECK_EQ(jstr(state.props.get("sorts")["albums"]["key"]), std::string("title"));
    std::fprintf(stderr, "    file after chooseSort: [%s]\n", std::string(*readFile(file)).c_str());
    const uint64_t deadline = Loop::nowUsec() + 500'000;
    while (Loop::nowUsec() < deadline)
        Loop::instance().processEvents(50);
    CHECK_EQ(jstr(state.props.get("sorts")["albums"]["key"]), std::string("title"));
}

// A compilation's play names who sings (Roon's track_performers_summary), not "Various Artists", with a link for each.
TEST_CASE(historyNamesThePerformers)
{
    using namespace loom::intern2;
    ObjectGraph g;
    const auto feed = [&g](const Bytes &bytes) {
        FrameParser p;
        for (const Frame &f : p.push(bytes))
            g.ingest(f);
    };
    const auto type = [&](int id, const std::string &name, const std::vector<std::pair<std::string, PropType>> &members) {
        BinaryWriter w;
        w.flexInt(id).string(name).flexInt(int64_t(members.size()));
        for (const auto &[member, kind] : members)
            w.string(name + "::" + member).flexInt(int(kind));
        feed(encodeRequest(SrvDefType, w.data(), std::nullopt));
    };
    const auto push = [&](const BinaryWriter &w) { feed(encodeRequest(SrvPushObj, w.data(), std::nullopt)); };
    const auto singer = [&](int oid, const std::string &name, bool various) {
        BinaryWriter w;
        w.flexLong(oid).flexInt(23).flexInt(1).flexLong(oid + 100).flexInt(2).string(name);
        if (various)
            w.flexInt(3).boolean(true);
        push(w.flexInt(0));
    };
    type(20, "HistoryPlay", {{"Track", PropType::Object}, {"SecondsPlayed", PropType::Int}});
    type(21, "TrackLite", {{"Title", PropType::String}, {"PerformedBy", PropType::String}, {"Album", PropType::Object}});
    type(22, "AlbumLite", {{"Title", PropType::String}, {"PerformedBy", PropType::String}, {"MainPerformers", PropType::Object}});
    type(23, "PerformerLite", {{"PerformerId", PropType::Long}, {"Name", PropType::String}, {"IsVariousArtists", PropType::Bool}});
    type(24, "Sooloos.Broker.Api.DataList<PerformerLite>", {});
    push(BinaryWriter().flexLong(3).flexInt(22).flexInt(1).string("Compilation").flexInt(2).string("[[111|Various Artists]]").flexInt(3).flexLong(4).flexInt(0));
    push(BinaryWriter().flexLong(2).flexInt(21).flexInt(1).string("A Song").flexInt(2).string("[[112|One]]").flexInt(3).flexLong(3).flexInt(0));
    push(BinaryWriter().flexLong(1).flexInt(20).flexInt(1).flexLong(2).flexInt(0));
    Json row = live::historyRow(g, *g.object(1));
    CHECK(jbool(row, "_incomplete"));   // the album's people aren't here yet
    push(BinaryWriter().flexLong(4).flexInt(24).integer(3).flexLong(11).flexLong(12).flexLong(13));
    singer(11, "Various Artists", true);
    singer(12, "One", false);
    singer(13, "Two", false);
    row = live::historyRow(g, *g.object(1));
    CHECK(!jbool(row, "_incomplete"));
    CHECK_EQ(jstr(row, "subtitle"), std::string("One, Two"));
    CHECK_EQ(jstr(row, "artist"), std::string("One, Two"));
    CHECK_EQ(jstr(row, "artistKey"), std::string("112"));
    CHECK_EQ(jget(row, "artists").dump(), std::string(R"([{"key":"112","name":"One"},{"name":", "},{"key":"113","name":"Two"}])"));
}

// The words of docs/ipc-protocol.md "Newer Core features".
TEST_CASE(featureTexts)
{
    using namespace features;
    const auto text = [](const char *json) { return plainLine(continueLine(Json::parse(json))); };
    CHECK_EQ(text(R"({"line":{"form":"with","names":["A","B"]}})"), std::string("With A, B"));
    CHECK_EQ(text(R"({"line":{"form":"withMore","names":["A"]}})"), std::string("With A and more"));
    CHECK_EQ(text(R"({"line":{"form":"radio","names":["A"]}})"), std::string("A Radio"));
    CHECK_EQ(text(R"({"lineArtists":["A","B","C"]})"), std::string("With A, B, and more"));
    CHECK_EQ(text("{}"), std::string());
    const auto count = [](const char *json) { return continueCount(Json::parse(json)); };
    CHECK_EQ(count(R"({"kind":"queue","trackIds":["1:1:1","1:1:2"],"playedCount":1})"), std::string("1 track left"));
    CHECK_EQ(count(R"({"kind":"radio","title":"Miles Davis"})"), std::string("Miles Davis Radio"));
    CHECK_EQ(count(R"({"kind":"radio","title":"X","radioSeed":{"type":"playArtist"},"trackIds":["1:1:1","1:1:2"]})"), std::string("2 tracks left"));
    CHECK(continueProgress(Json::parse(R"({"trackIds":["1:1:1"],"playedCount":4})")) == 1.0);
    CHECK(tinyId("50:9:1234") == std::optional<uint64_t>(1234));
    CHECK(!tinyId("50:1234") && !tinyId("50:9:x"));
    // Ticks: 1970-01-01 is 621355968000000000; the kind (UTC) sits in the top two bits.
    const uint64_t epoch = 621355968000000000ULL | (1ULL << 62);
    CHECK(dotnetBinaryOf("1970-01-01T00:00:00Z") == std::optional<uint64_t>(epoch));
    CHECK(dotnetBinaryOf("1970-01-01T00:00:01.0000001Z") == std::optional<uint64_t>(epoch + 10000001));
    CHECK(dotnetBinaryOf("1970-01-01T09:00:00.5+09:00") == std::optional<uint64_t>(epoch + 5000000));
    CHECK(!dotnetBinaryOf("yesterday"));
    CHECK_EQ(copiedEditsText({"IsLive", "OriginalReleaseDate", "IsLive"}), std::string("Edits copied: live, original release date"));
    CHECK(copiedEditsText({}).starts_with("There were no edits to copy"));
    StorageProblem p;
    p.key = "k";
    p.kind = 5;
    p.critical = true;
    CHECK_EQ(jstr(storageProblemRow(p), "title"), std::string("Internal storage is almost out of storage space"));
    CHECK(contains(jstr(storageProblemRow(p), "text"), "almost full"));
    p.kind = 6;
    p.fsType = "apfs";
    CHECK(contains(jstr(storageProblemRow(p), "text"), "(APFS)"));
}

HARNESS_MAIN()
