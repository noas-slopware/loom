// loom_base on its own: accessor semantics, string/number helpers, the QSettings-compatible INI
// codec (golden files written and read by Qt 6.12's QSettings, see data/qsettings-oracle.cpp.txt),
// the WebSocket codec and a loopback WsClient, the event loop, Unix sockets, paths, dates.
// Nothing here touches the network beyond 127.0.0.1 inside this process, or any Roon Core.
#include "Harness.h"

#include "base/Bytes.h"
#include "base/IniSettings.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Paths.h"
#include "base/Signal.h"
#include "base/Socket.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"
#include "base/WebSocket.h"

#include <arpa/inet.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <csignal>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

using namespace loom::base;

namespace {

std::string tempDir()
{
    std::string t = "/tmp/lbt-XXXXXX";   // short: Unix socket paths must fit in sun_path
    return mkdtemp(t.data()) ? t : std::string();
}

void removeTree(const std::string &dir)
{
    if (dir.size() < 9 || !dir.starts_with("/tmp/lbt-"))
        return;   // only ever our own mkdtemp directories
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

// Run the loop until done() or the deadline.
bool spin(const std::function<bool()> &done, int timeoutMs = 3000)
{
    const int64_t end = Loop::nowMs() + timeoutMs;
    while (!done()) {
        if (Loop::nowMs() > end)
            return false;
        Loop::instance().processEvents(50);
    }
    return true;
}

std::map<std::string, std::string> readExpected(const std::string &path)
{
    std::map<std::string, std::string> out;
    const auto data = readFile(path);
    if (!data)
        return out;
    for (const std::string &line : split(*data, '\n', true)) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos)
            continue;
        out[line.substr(0, tab)] = line.substr(tab + 1);
    }
    return out;
}

std::map<std::string, std::string> describe(const IniSettings::Map &m)
{
    std::map<std::string, std::string> out;
    for (const auto &[k, v] : m) {
        if (v.kind == IniValue::Kind::Raw)
            continue;   // @Variant / @Rect: Qt decodes them, we keep them raw on purpose
        std::string val;
        if (v.kind == IniValue::Kind::StringList)
            val = toHex(join(v.toStringList(), "|"));
        else
            val = toHex(v.toBytes());
        out["K " + fromUtf16(k)] = val;
    }
    return out;
}

} // namespace

// ---- accessors -----------------------------------------------------------------------------------

TEST_CASE(jsonAccessorsFollowQVariant)
{
    const Json o{{"n", 14675}, {"s", "14675"}, {"d", 3.7}, {"neg", -2}, {"f", "3.7"}, {"t", true}, {"fs", "false"},
                 {"zero", "0"}, {"empty", ""}, {"ws", " 42 "}, {"big", "5000000000"}, {"arr", Json::array({"a", 1})},
                 {"obj", Json::object()}, {"null", nullptr}, {"u", 18446744073709551615ull}};
    CHECK_EQ(jint(o, "n"), 14675);
    CHECK_EQ(jint(o, "s"), 14675);                  // "14675" asked as a number
    CHECK_EQ(jint(o, "d"), 4);                      // QVariant rounds doubles
    CHECK_EQ(jint(o, "f"), 0);                      // QString("3.7").toInt() fails
    CHECK_EQ(jint(o, "ws"), 42);
    CHECK_EQ(jint(o, "big"), 0);                    // overflows int: 0 like QString::toInt
    CHECK_EQ(jint64(o, "big"), int64_t(5000000000));
    CHECK_EQ(jint(o, "missing"), 0);
    CHECK_EQ(jint(o, "arr"), 0);
    CHECK_EQ(jdouble(o, "f"), 3.7);
    CHECK_EQ(jstr(o, "n"), "14675");                // numbers -> string
    CHECK_EQ(jstr(o, "d"), "3.7");
    CHECK_EQ(jstr(o, "t"), "true");
    CHECK_EQ(jstr(o, "null"), "");
    CHECK_EQ(jstr(o, "arr"), "");
    CHECK_EQ(jstr(o, "u"), "18446744073709551615");
    CHECK_EQ(juint64(o, "neg"), uint64_t(-2));      // wraps like QVariant(-2).toULongLong()
    CHECK_EQ(juint64(Json{{"x", "-1"}}, "x"), uint64_t(0));
    CHECK(jbool(o, "t"));
    CHECK(!jbool(o, "fs"));
    CHECK(!jbool(o, "zero"));
    CHECK(!jbool(o, "empty"));
    CHECK(jbool(o, "s"));
    CHECK(jbool(Json{{"x", "no"}}, "x"));          // any other text is true
    CHECK(!jbool(o, "missing"));
    CHECK(jstringList(o["arr"]) == (std::vector<std::string>{"a", "1"}));
    CHECK(jstringList(Json("one")) == (std::vector<std::string>{"one"}));
    CHECK_EQ(jstrOr(o, "missing", "dflt"), "dflt");
    CHECK_EQ(jstrOr(o, "null", "dflt"), "");        // present: the value, not the default
    CHECK_EQ(jstrictStr(o, "n", "dflt"), "dflt");   // QJsonValue::toString(default): strings only
    // Never throws on a non-object, an out-of-range index or invalid UTF-8.
    CHECK(jget(Json(5), "x").is_null());
    CHECK(jat(Json::array(), 3).is_null());
    CHECK_EQ(dumpJson(Json("a\xff" "b")), "\"a\xef\xbf\xbd" "b\"");
    bool ok = true;
    CHECK(parseJson("{nope", &ok).is_null());
    CHECK(!ok);
    CHECK(parseJsonObject("[1]").empty());
    CHECK_EQ(dumpJsonIndented(Json{{"tokens", Json{{"a", "b"}}}}), "{\n    \"tokens\": {\n        \"a\": \"b\"\n    }\n}\n");
}

// ---- strings and numbers -------------------------------------------------------------------------

TEST_CASE(formatDoubleMatchesQString)
{
    // Every right-hand side is QVariant(double).toString() from Qt 6.12 (scratch oracle).
    CHECK_EQ(formatDouble(1e15), "1e+15");
    CHECK_EQ(formatDouble(1e16), "1e+16");
    CHECK_EQ(formatDouble(123456789012.0), "123456789012");
    CHECK_EQ(formatDouble(0.0001), "1e-04");
    CHECK_EQ(formatDouble(0.00001), "1e-05");
    CHECK_EQ(formatDouble(1.0 / 3), "0.3333333333333333");
    CHECK_EQ(formatDouble(-0.0), "0");
    CHECK_EQ(formatDouble(12345678901234567890.0), "12345678901234567000");
    CHECK_EQ(formatDouble(1e100), "1e+100");
    CHECK_EQ(formatDouble(5e-324), "5e-324");
    CHECK_EQ(formatDouble(0.1), "0.1");
    CHECK_EQ(formatDouble(2.5e15), "2.5e+15");
    CHECK_EQ(formatDouble(1234567.0), "1234567");
    CHECK_EQ(formatDouble(100.0), "100");
    CHECK_EQ(formatDouble(1e21), "1e+21");
    CHECK_EQ(formatDouble(1.5e-7), "1.5e-07");
    CHECK_EQ(formatDouble(123456.789), "123456.789");
    CHECK_EQ(formatDouble(double(0.1f)), "0.10000000149011612");
    CHECK_EQ(formatDoubleG(44100 / 1000.0, 6), "44.1");
    CHECK_EQ(formatDoubleG(352800 / 1000.0, 6), "352.8");
}

TEST_CASE(stringHelpers)
{
    CHECK_EQ(trimmed("　 夜  \t"), "夜");   // QString::trimmed strips Unicode spaces too
    CHECK_EQ(simplified("  a \n\t b  "), "a b");
    CHECK(split("a,,b", ',') == (std::vector<std::string>{"a", "", "b"}));
    CHECK(split("a,,b", ',', true) == (std::vector<std::string>{"a", "b"}));
    CHECK_EQ(join({"a", "b"}, ", "), "a, b");
    CHECK_EQ(replaceAll("a-b-c", "-", ""), "abc");
    CHECK(equalsIgnoreCaseAscii("ReallyAvoid", "reallyavoid"));
    CHECK_EQ(toLowerAscii("AbÇ"), "abÇ");
    CHECK_EQ(parseInt64(" -12 ").value_or(0), -12);
    CHECK(!parseInt64("12x"));
    CHECK(!parseUInt64("-1"));
    CHECK(!parseInt32("2147483648"));
    CHECK_EQ(parseDouble("1e3").value_or(0), 1000.0);
    // UTF-8 / UTF-16 helpers: "a😀b" is 3 code points, 4 UTF-16 units.
    const std::string s = "a\xf0\x9f\x98\x80" "b";
    CHECK_EQ(codePointLength(s), size_t(3));
    CHECK_EQ(utf16Length(s), size_t(4));
    CHECK_EQ(utf16Left(s, 2), "a");             // never splits the surrogate pair
    CHECK_EQ(utf16Left(s, 3), "a\xf0\x9f\x98\x80");
    CHECK_EQ(codePointMid(s, 1, 1), "\xf0\x9f\x98\x80");
    CHECK_EQ(utf8Sanitized("a\xc3"), "a\xef\xbf\xbd");
    CHECK(isValidUtf8("한국어"));
    CHECK(compareUtf16("\xef\xbc\xa1", "\xf0\x9f\x98\x80") > 0);   // U+FF21 sorts after U+1F600 in UTF-16
    CHECK(compareUtf16("a", "b") < 0);
}

TEST_CASE(hexAndBase64)
{
    CHECK_EQ(toHex(Bytes("\x01\xab", 2)), "01ab");
    CHECK_EQ(fromHex("01ab"), Bytes("\x01\xab", 2));
    CHECK_EQ(toHex(fromHex("abc")), "0abc");       // QByteArray::fromHex pairs from the end
    CHECK_EQ(toHex(fromHex("0a-0b zz")), "0a0b");  // non-digits skipped
    CHECK_EQ(base64Encode("hello"), "aGVsbG8=");
    CHECK_EQ(base64Encode("\xfb\xff", true, false), "-_8");
    CHECK_EQ(base64Decode("aGVsbG8="), Bytes("hello"));
    CHECK_EQ(base64Decode("-_8"), Bytes("\xfb\xff"));
    const std::string u = uuidV4();
    CHECK_EQ(u.size(), size_t(36));
    CHECK_EQ(u[14], '4');
    CHECK(u[19] == '8' || u[19] == '9' || u[19] == 'a' || u[19] == 'b');
}

TEST_CASE(timeAndDates)
{
    // .NET DateTime.ToBinary (Kind Utc) <-> ms since the epoch.
    const int64_t ms = 1764547200000;   // 2025-12-01T00:00:00Z
    const uint64_t bin = msSinceEpochToDotnetBinary(ms);
    CHECK_EQ(bin >> 62, uint64_t(1));
    CHECK_EQ(dotnetBinaryToMsSinceEpoch(bin), ms);
    CHECK_EQ(dotnetBinaryToMsSinceEpoch(0), int64_t(0));
    CHECK(currentMSecsSinceEpoch() > ms);
    const Date d = Date::fromIsoString("2024-02-29");
    CHECK(d.isValid());
    CHECK_EQ(d.addYears(1).toIsoString(), "2025-02-28");
    CHECK_EQ(d.addDays(1).toIsoString(), "2024-03-01");
    CHECK(!Date::fromIsoString("2023-02-29").isValid());
    CHECK(Date::fromIsoString("2023-02-28T10:00").isValid());
    CHECK(!Date::fromIsoString("2023-02-281").isValid());
    CHECK((Date{2020, 1, 1} < Date{2020, 1, 2}));
    CHECK(Date::currentDate().isValid());
}

TEST_CASE(pathsFollowXdgAndQtNames)
{
    const std::string home = envString("HOME");
    setenv("XDG_CONFIG_HOME", "/x/cfg", 1);
    setenv("XDG_STATE_HOME", "relative/ignored", 1);   // Qt 6 ignores non-absolute values
    CHECK_EQ(paths::configFile(), "/x/cfg/noa.codes/Loom.conf");
    CHECK_EQ(paths::pairingFile(), home + "/.local/state/Loom/pairing.json");
    unsetenv("XDG_CONFIG_HOME");
    unsetenv("XDG_STATE_HOME");
    unsetenv("XDG_DATA_HOME");
    unsetenv("XDG_CACHE_HOME");
    CHECK_EQ(paths::configFile(), home + "/.config/noa.codes/Loom.conf");
    CHECK_EQ(paths::stateDir(), home + "/.local/state/Loom");
    CHECK_EQ(paths::dataDir(), home + "/.local/share/loom");
    CHECK_EQ(paths::cacheDir(), home + "/.cache/Loom");
}

// ---- IniSettings ---------------------------------------------------------------------------------

TEST_CASE(iniReadsWhatQtWrote)
{
    const auto data = readFile(LOOM_QTFREE_TEST_DATA "/qt-written.ini");
    REQUIRE(data);
    bool ok = false;
    const IniSettings::Map m = IniSettings::parse(*data, &ok);
    CHECK(ok);
    // Every value as Qt's own QSettings read it back (data/qt-written.expected).
    const auto expected = readExpected(LOOM_QTFREE_TEST_DATA "/qt-written.expected");
    const auto got = describe(m);
    for (const auto &[k, v] : got) {
        const auto it = expected.find(k);
        CHECK_MSG(it != expected.end() && it->second == v, k + " = " + v);
    }
    CHECK_EQ(got.size() + 2, expected.size());   // all but the two raw values (@Rect, @Variant)
    // Writing it again reproduces Qt's bytes exactly.
    CHECK_EQ(IniSettings::serialize(m), *data);
}

TEST_CASE(iniEdgeCasesReadLikeQt)
{
    // Comments, CRLF, a line continuation, octal and hex escapes, quoted lists, [%General],
    // a header without ']', percent-escaped keys: data/tricky.expected is Qt's reading.
    const auto data = readFile(LOOM_QTFREE_TEST_DATA "/tricky.ini");
    REQUIRE(data);
    const IniSettings::Map m = IniSettings::parse(*data);
    const auto expected = readExpected(LOOM_QTFREE_TEST_DATA "/tricky.expected");
    CHECK(describe(m) == expected);
    // Parse -> write -> parse keeps every value.
    CHECK(IniSettings::parse(IniSettings::serialize(m)) == m);
}

TEST_CASE(iniWritesLikeQt)
{
    // The same setValue calls the oracle made with QSettings, through the Json API: the file must
    // come out byte for byte as Qt wrote it.
    const std::string dir = tempDir();
    REQUIRE(!dir.empty());
    const auto golden = readFile(LOOM_QTFREE_TEST_DATA "/qt-written.ini");
    REQUIRE(golden);
    const IniSettings::Map goldenMap = IniSettings::parse(*golden);
    {
        IniSettings s(dir + "/out.ini");
        s.setValue("hexafter", "a\x01" "1b\x7f" "c");
        s.setValue("nulafter", std::string("x\0" "7", 3));
        s.setBytes("bytesnul", std::string_view("ab\0" "1\x80\xff" "z", 7));
        s.setValue("atstart", "@foo");
        s.setValue("atat", "@@bar");
        s.setValue("lead", " lead");
        s.setValue("trail", "trail ");
        s.setValue("semi", "a;b");
        s.setValue("comma", "a,b");
        s.setValue("eq", "a=b");
        s.setValue("empty", "");
        s.setValue("emptylist", Json::array());
        s.setValue("onelist", Json::array({"one"}));
        s.setValue("list", Json::array({"a", "b,c", " d", ""}));
        s.setValue("quote", "say \"hi\" \\ back\ttab\nnl");
        s.setValue("utf", "한국어 日本語 😀");
        s.setValue("key with space/and:colon", 1);
        s.setValue("grp/키", 2);
        s.setValue("grp/é", 3);
        s.setValue("toplevel", true);
        s.setValue("General/x", 5);
        s.setValue("Zed/y", 6);
        s.setValue("alpha/z", 7);
        s.setValue("num/double", 0.25);
        s.setValue("num/double100", 100.0);
        s.setValue("num/doublebig", 1e21);
        s.setValue("num/doublesmall", 1.5e-7);
        s.setValue("num/doublefrac", 123456.789);
        s.setValue("num/float", double(0.1f));
        s.setValue("num/i64", int64_t(-9000000000LL));
        s.setValue("num/u64", uint64_t(18446744073709551615ULL));
        s.setValue("num/neg", -5);
        s.setValue("num/bfalse", false);
        s.setValue("inv", nullptr);
        s.setRawValue("rect", goldenMap.at(u"rect"));
        s.setValue("varlist", Json::array({1, "two", true}));
        s.setRawValue("varlist1", goldenMap.at(u"varlist1"));
        s.setValue("sort/albums/asc", true);
        s.setValue("ctl", "\a\b\f\v\r");
        s.setValue("hexdig", "\x7f" "F");
        s.setBytes("bytesplain", "[{\"a\":\"\xed\x95\x9c\"}]");
        s.setBytes("bytesempty", "");
        CHECK(s.sync());
        CHECK_EQ(s.boolValue("toplevel"), true);
        CHECK_EQ(s.intValue("num/neg"), int64_t(-5));
    }
    CHECK_EQ(IniSettings(dir + "/out.ini").value("onelist"), Json("one"));   // a one-item list reads back as a string, like Qt
    const auto written = readFile(dir + "/out.ini");
    REQUIRE(written);
    CHECK_EQ(*written, *golden);
    CHECK(!fileExists(dir + "/out.ini.lock"));
    removeTree(dir);
}

TEST_CASE(iniHerLoomConf)
{
    // Her real file, copied (never touched): parse -> write must reproduce it byte for byte.
    const std::string real = paths::configFile();
    const auto data = readFile(real);
    if (!data) {
        std::printf("    (skipped: %s not found)\n", real.c_str());
        return;
    }
    const std::string dir = tempDir();
    REQUIRE(!dir.empty());
    REQUIRE(writeFileAtomic(dir + "/Loom.conf", *data, mode_t(0600)));
    const IniSettings::Map m = IniSettings::parse(*data);
    CHECK(!m.empty());
    CHECK_EQ(IniSettings::serialize(m), *data);
    CHECK(IniSettings::parse(IniSettings::serialize(m)) == m);
    {
        IniSettings s(dir + "/Loom.conf");
        CHECK(s.contains("ui/sort/albums/asc"));   // "sort\albums\asc" is a three-level key
        CHECK(!s.childGroups("ui").empty());
        // A bool written by Qt comes back as the text "true"; the accessor makes it a bool.
        for (const std::string &k : s.childKeys("prefs")) {
            const std::string v = s.stringValue("prefs/" + k);
            if (v == "true" || v == "false")
                CHECK_EQ(s.boolValue("prefs/" + k), v == "true");
        }
        // Writing an unchanged copy back reproduces it.
        s.setValue("daemon/lastFrontend", s.value("daemon/lastFrontend"));
        CHECK(s.sync());
    }
    const auto after = readFile(dir + "/Loom.conf");
    REQUIRE(after);
    CHECK_EQ(*after, *data);
    struct stat st {};
    CHECK(::stat((dir + "/Loom.conf").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);   // mode kept
    removeTree(dir);
}

TEST_CASE(iniKeepsSymlinksAndUnreadableFiles)
{
    const std::string dir = tempDir();
    REQUIRE(!dir.empty());
    // Qt's QSettings keeps a symlinked conf a symlink and writes its target (checked with the oracle).
    REQUIRE(writeFileAtomic(dir + "/real.ini", "[General]\nb=2\n", mode_t(0644)));
    REQUIRE(::symlink("real.ini", (dir + "/link.ini").c_str()) == 0);
    {
        IniSettings s(dir + "/link.ini");
        s.setValue("a", 1);
        CHECK(s.sync());
    }
    struct stat st {};
    CHECK(::lstat((dir + "/link.ini").c_str(), &st) == 0 && S_ISLNK(st.st_mode));
    CHECK_EQ(readFile(dir + "/real.ini").value_or(Bytes()), Bytes("[General]\na=1\nb=2\n"));
    // A file that exists but can't be read is never rewritten from what little we know.
    if (geteuid() != 0) {
        const std::string path = dir + "/locked.ini";
        REQUIRE(writeFileAtomic(path, "[a]\nx=1\n", mode_t(0644)));
        REQUIRE(::chmod(path.c_str(), 0) == 0);
        IniSettings s(path);
        s.setValue("a/y", 2);
        CHECK(!s.sync());
        CHECK(s.hasPendingChanges());
        CHECK(!s.errorString().empty());
        REQUIRE(::chmod(path.c_str(), 0644) == 0);
        CHECK_EQ(readFile(path).value_or(Bytes()), Bytes("[a]\nx=1\n"));
        CHECK(s.sync());   // readable again: the pending change goes out, merged
        CHECK_EQ(readFile(path).value_or(Bytes()), Bytes("[a]\nx=1\ny=2\n"));
    }
    removeTree(dir);
}

TEST_CASE(iniMergesOtherWriters)
{
    const std::string dir = tempDir();
    REQUIRE(!dir.empty());
    const std::string path = dir + "/shared.conf";
    REQUIRE(writeFileAtomic(path, "[a]\nkeep=1\nold=2\n[b]\nx=1\ny=2\n", mode_t(0644)));
    IniSettings s(path);
    // Another process (a Qt frontend) writes after we read.
    REQUIRE(writeFileAtomic(path, "[a]\nkeep=1\nold=2\nnew=3\n[b]\nx=1\ny=2\n"));
    s.setValue("a/mine", "v");
    s.remove("b");   // the whole group, as QSettings::remove does
    CHECK(!s.contains("b/x"));
    CHECK(s.childGroups().size() == 1);
    REQUIRE(s.sync());
    const auto data = readFile(path);
    REQUIRE(data);
    CHECK_EQ(*data, "[a]\nkeep=1\nmine=v\nnew=3\nold=2\n");   // their new key survived, our edits applied
    CHECK(s.childKeys("a") == (std::vector<std::string>{"keep", "mine", "new", "old"}));
    struct stat st {};
    CHECK(::stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0644);
    removeTree(dir);
}

// ---- WebSocket ---------------------------------------------------------------------------------

TEST_CASE(sha1AndAcceptKey)
{
    // Vectors computed with sha1sum / the RFC 6455 example.
    const auto d = sha1("abc");
    CHECK_EQ(toHex(std::string_view(reinterpret_cast<const char *>(d.data()), d.size())), "a9993e364706816aba3e25717850c26c9cd0d89d");
    const auto e = sha1("");
    CHECK_EQ(toHex(std::string_view(reinterpret_cast<const char *>(e.data()), e.size())), "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK_EQ(ws::acceptKey("dGhlIHNhbXBsZSBub25jZQ=="), "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
}

TEST_CASE(wsFrameCodec)
{
    const std::array<uint8_t, 4> mask{0x37, 0xfa, 0x21, 0x3d};
    // RFC 6455 5.7: a masked "Hello".
    CHECK_EQ(toHex(ws::encodeFrame(ws::Text, "Hello", mask)), "818537fa213d7f9f4d5158");
    CHECK_EQ(toHex(ws::encodeFrame(ws::Text, "Hello", std::nullopt)), "810548656c6c6f");
    // 16- and 64-bit lengths, split and coalesced input.
    const std::string mid(300, 'm'), big(70000, 'b');
    const Bytes all = ws::encodeFrame(ws::Binary, mid, mask) + ws::encodeFrame(ws::Binary, big, std::nullopt)
                    + ws::encodeFrame(ws::Ping, "p", mask);
    CHECK_EQ(toHex(all.substr(0, 4)), "82fe012c");
    ws::FrameDecoder dec;
    std::vector<ws::Frame> frames;
    for (size_t i = 0; i < all.size(); i += 777)
        REQUIRE(dec.push(std::string_view(all).substr(i, 777), frames));
    REQUIRE(frames.size() == 3);
    CHECK(frames[0].payload == mid);
    CHECK(frames[1].payload == big);
    CHECK_EQ(frames[2].opcode, uint8_t(ws::Ping));
    // Fragmented text with a ping in the middle, then a close with a reason.
    std::vector<ws::Frame> parts;
    REQUIRE(dec.push(ws::encodeFrame(ws::Text, "Hel", std::nullopt, false) + ws::encodeFrame(ws::Ping, "x", std::nullopt)
                         + ws::encodeFrame(ws::Continuation, "lo", std::nullopt, true)
                         + ws::encodeFrame(ws::Close, std::string("\x03\xe8" "bye", 5), std::nullopt),
                     parts));
    ws::MessageAssembler as;
    const auto events = as.feed(parts);
    REQUIRE(events.size() == 3);
    CHECK(events[0].kind == ws::MessageAssembler::Event::Ping);
    CHECK(events[1].kind == ws::MessageAssembler::Event::TextMessage);
    CHECK_EQ(events[1].data, Bytes("Hello"));
    CHECK(events[2].kind == ws::MessageAssembler::Event::Close);
    CHECK_EQ(events[2].closeCode, uint16_t(1000));
    CHECK_EQ(events[2].reason, "bye");
    // A control frame over 125 bytes is a protocol error.
    ws::FrameDecoder bad;
    std::vector<ws::Frame> none;
    CHECK(!bad.push(Bytes("\x89\x7e\x00\x80", 4), none));
}

TEST_CASE(wsClientLoopback)
{
    // A tiny server on 127.0.0.1 inside this process: handshake, a text frame, a ping, then the
    // client's binary frame comes back, then the server closes.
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

    std::string serverGot;
    std::thread server([&] {
        const int c = ::accept(lfd, nullptr, nullptr);
        if (c < 0)
            return;
        std::string req;
        char buf[4096];
        while (req.find("\r\n\r\n") == std::string::npos) {
            const ssize_t n = ::recv(c, buf, sizeof buf, 0);
            if (n <= 0)
                break;
            req.append(buf, size_t(n));
        }
        std::string key;
        for (const std::string &line : split(req, "\r\n"))
            if (startsWithIgnoreCaseAscii(line, "Sec-WebSocket-Key:"))
                key = std::string(trimmedAscii(std::string_view(line).substr(18)));
        const std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
                               + ws::acceptKey(key) + "\r\n\r\n";
        const Bytes frames = ws::encodeFrame(ws::Text, "hello", std::nullopt) + ws::encodeFrame(ws::Ping, "pi", std::nullopt);
        ::send(c, (resp + frames).data(), resp.size() + frames.size(), MSG_NOSIGNAL);
        // Expect the pong and then the client's binary message.
        ws::FrameDecoder dec;
        std::vector<ws::Frame> got;
        while (got.size() < 2) {
            const ssize_t n = ::recv(c, buf, sizeof buf, 0);
            if (n <= 0 || !dec.push(std::string_view(buf, size_t(n)), got))
                break;
        }
        for (const auto &f : got)
            serverGot += std::format("{}:{};", int(f.opcode), std::string(f.payload));
        const Bytes close = ws::encodeFrame(ws::Close, std::string("\x03\xe8" "done", 6), std::nullopt);
        ::send(c, close.data(), close.size(), MSG_NOSIGNAL);
        while (::recv(c, buf, sizeof buf, 0) > 0) {
        }
        ::close(c);
    });

    WsClient client;
    std::string text;
    bool connected = false, disconnected = false;
    client.onConnected = [&] { connected = true; };
    client.onTextMessage = [&](const std::string &t) {
        text = t;
        client.sendBinary("bin");
    };
    client.onDisconnected = [&] { disconnected = true; };
    CHECK(client.open(std::format("ws://127.0.0.1:{}/api", port)));
    CHECK(spin([&] { return disconnected; }, 5000));
    server.join();
    ::close(lfd);
    CHECK(connected);
    CHECK_EQ(text, "hello");
    // Our binary frame (sent from the text handler, which runs first) and the pong echoing the ping.
    CHECK_EQ(serverGot, "2:bin;10:pi;");
    CHECK_EQ(client.closeCode(), uint16_t(1000));
    CHECK_EQ(client.closeReason(), "done");
    CHECK(!client.open("http://nope"));
}

// ---- loop, timers, signals ----------------------------------------------------------------------

TEST_CASE(timersAndDeferredCalls)
{
    Loop &loop = Loop::instance();
    int single = 0, repeat = 0;
    std::vector<std::string> order;
    Timer once([&] { ++single; });
    once.setSingleShot(true);
    once.start(10);
    CHECK(once.isActive());
    CHECK(once.remainingTime() <= 10);
    Timer rep([&] { ++repeat; });
    rep.start(5);
    loop.invokeLater([&] { order.push_back("later1"); });
    loop.invokeLater([&] { order.push_back("later2"); });
    std::thread([&loop, &order] { loop.post([&order] { order.push_back("posted"); }); }).join();
    CHECK(spin([&] { return single == 1 && repeat >= 3 && order.size() == 3; }));
    CHECK(!once.isActive());
    rep.stop();
    const int after = repeat;
    CHECK(!spin([&] { return repeat > after; }, 60));
    CHECK_EQ(order[0], "later1");
    CHECK_EQ(order[1], "later2");

    // A timer destroyed from inside its own callback.
    auto t = std::make_unique<Timer>();
    bool fired = false;
    t->setCallback([&] {
        fired = true;
        t.reset();
    });
    t->setSingleShot(true);
    t->start(1);
    CHECK(spin([&] { return fired; }));
    CHECK(!t);

    // Guarded deferred calls are skipped once their owner is gone.
    bool ran = false;
    {
        Lifetime life;
        loop.invokeLater([&] { ran = true; }, life.guard());
        Timer::singleShot(1, [&] { ran = true; }, life.guard());
    }
    spin([] { return false; }, 30);
    CHECK(!ran);
}

TEST_CASE(signalsSurviveDisconnectAndDeath)
{
    Signal<int> s;
    std::vector<std::string> log;
    uint64_t second = 0;
    s.connect([&](int v) {
        log.push_back(std::format("a{}", v));
        s.disconnect(second);   // disconnect a later slot while emitting: it must not run
    });
    second = s.connect([&](int v) { log.push_back(std::format("b{}", v)); });
    {
        ScopedConnection sc = s.scoped([&](int v) { log.push_back(std::format("c{}", v)); });
        s.emit(1);
    }
    s.emit(2);
    CHECK(log == (std::vector<std::string>{"a1", "c1", "a2"}));

    // The emitter dies in a slot: emit stops there.
    auto owned = std::make_unique<Signal<>>();
    int calls = 0;
    owned->connect([&] {
        ++calls;
        owned.reset();
    });
    owned->connect([&] { ++calls; });
    owned->emit();
    CHECK_EQ(calls, 1);

    // connect(lifetime, fn): skipped once the receiver is gone.
    Signal<> t;
    int hits = 0;
    {
        Lifetime receiver;
        t.connect(receiver, [&] { ++hits; });
        t.emit();
    }
    t.emit();
    CHECK_EQ(hits, 1);
}

TEST_CASE(unixServerAndConnection)
{
    const std::string dir = tempDir();
    REQUIRE(!dir.empty());
    const std::string path = dir + "/s";
    // A stale socket file from a dead server: bound, never accepted on, left behind.
    {
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
        REQUIRE(::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr) == 0);
        ::close(fd);
    }
    UnixServer server;
    std::unique_ptr<UnixConnection> peer;
    std::string serverGot;
    server.onNewConnection = [&](std::unique_ptr<UnixConnection> c) {
        peer = std::move(c);
        peer->onData = [&](const Bytes &b) {
            serverGot += b;
            peer->write("pong");
        };
    };
    REQUIRE(server.listen(path));
    struct stat st {};
    CHECK(::stat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0700);   // UserAccessOption
    // A second server on a live socket must fail and leave the first alone.
    UnixServer second;
    CHECK(!second.listen(path));
    CHECK(fileExists(path));

    UnixConnection client;
    std::string clientGot;
    bool gone = false;
    client.onData = [&](const Bytes &b) { clientGot += b; };
    client.onDisconnected = [&] { gone = true; };
    REQUIRE(client.connectToPath(path));
    client.write("ping");
    CHECK(spin([&] { return clientGot == "pong"; }));
    CHECK_EQ(serverGot, "ping");
    CHECK(peer && peer->peerUid() == int(getuid()));
    peer->close();
    CHECK(spin([&] { return gone; }));
    server.close();
    CHECK(!fileExists(path));
    // Never truncate an overlong path into another socket's name.
    UnixServer longOne;
    CHECK(!longOne.listen(dir + "/" + std::string(200, 'x')));
    removeTree(dir);
}

TEST_CASE(spawnDetachedReaps)
{
    pid_t pid = 0;
    REQUIRE(spawnDetached("true", {}, &pid));
    CHECK(pid > 0);
    // Reaped through the pidfd watch: the pid stops existing as a zombie.
    CHECK(spin([&] { return ::kill(pid, 0) < 0; }));
    CHECK(!spawnDetached("/nonexistent/loom-test-binary", {}));
    CHECK(!findExecutable("sh").empty());
}

// Unicode.h: the tables are Python's unicodedata (16.0). Expected NFC strings below were computed with
// unicodedata.normalize('NFC', ...) while writing the test; the whole code point range was also compared
// offline against unicodedata (classes, combining classes, NFC of every code point, 2M mixed sequences).
TEST_CASE(unicodeLetterAndDigitClasses)
{
    CHECK(std::string_view(unicodeDataVersion()).starts_with("16."));
    // Letters: Lu Ll Lt Lm Lo.
    for (const char32_t cp : {U'A', U'z', char32_t(0xE9), char32_t(0x1C5) /*Lt*/, char32_t(0x2B0) /*Lm*/, char32_t(0xAA) /*Lo*/,
                              char32_t(0x3042) /*hiragana*/, char32_t(0x30A2) /*katakana*/, char32_t(0x4E00) /*CJK*/, char32_t(0xAC00) /*Hangul syllable*/,
                              char32_t(0x1100) /*jamo*/, char32_t(0xFF21) /*fullwidth A*/, char32_t(0x20BB7) /*non-BMP CJK*/, char32_t(0x10400) /*Deseret*/})
        CHECK_MSG(isLetter(cp) && isLetterOrNumber(cp) && !isDigit(cp), std::format("U+{:04X}", uint32_t(cp)));
    // Not letters: combining marks, digits, punctuation, spaces, symbols, surrogates, out of range.
    for (const char32_t cp : {char32_t(0x0301), char32_t(0x3099), U'5', U'_', U' ', U'-', U'.', char32_t(0x3000), char32_t(0x2167), char32_t(0xB2),
                              char32_t(0x1F600), char32_t(0xD800), char32_t(0xDFFF), char32_t(0x110000), char32_t(0xFFFFFFFF)})
        CHECK_MSG(!isLetter(cp), std::format("U+{:04X}", uint32_t(cp)));
    // Digits: Nd only.
    for (const char32_t cp : {U'0', U'9', char32_t(0x661) /*Arabic-Indic*/, char32_t(0xFF11) /*fullwidth*/, char32_t(0x1D7CE) /*math bold, non-BMP*/})
        CHECK_MSG(isDigit(cp) && isLetterOrNumber(cp) && !isLetter(cp), std::format("U+{:04X}", uint32_t(cp)));
    for (const char32_t cp : {U'a', char32_t(0xB2) /*No*/, char32_t(0xBD) /*No*/, char32_t(0x2167) /*Nl*/, char32_t(0x0301)})
        CHECK_MSG(!isDigit(cp), std::format("U+{:04X}", uint32_t(cp)));
    // Letters or numbers adds Nl and No.
    for (const char32_t cp : {char32_t(0xB2), char32_t(0xBD), char32_t(0x2167), char32_t(0x3007) /*ideographic zero, Nl*/})
        CHECK_MSG(isLetterOrNumber(cp) && !isLetter(cp) && !isDigit(cp), std::format("U+{:04X}", uint32_t(cp)));
    for (const char32_t cp : {char32_t(0x0301), U'-', U' ', char32_t(0x1F600), char32_t(0xD800)})
        CHECK_MSG(!isLetterOrNumber(cp), std::format("U+{:04X}", uint32_t(cp)));
    // The edges of the table: the last assigned letters, and nothing past U+10FFFF.
    CHECK(isLetter(0x323AF));
    CHECK(!isLetter(0x10FFFF) && !isLetterOrNumber(0x10FFFF));
    // Combining classes: starters 0, below 220, above 230, kana voicing mark 8.
    CHECK_EQ(combiningClass(U'A'), 0);
    CHECK_EQ(combiningClass(0x0301), 230);
    CHECK_EQ(combiningClass(0x0323), 220);
    CHECK_EQ(combiningClass(0x3099), 8);
    CHECK_EQ(combiningClass(0x1D165), 216);
}

TEST_CASE(unicodeNormalizeNfc)
{
    // Already NFC (ASCII, precomposed, Hangul syllables, kana) stays byte for byte.
    CHECK_EQ(normalizeNfc(""), "");
    CHECK_EQ(normalizeNfc("plain ASCII"), "plain ASCII");
    CHECK_EQ(normalizeNfc("é각ぱガ"), "é각ぱガ");
    // Composition: e + acute, A + ring above, kana + (han)dakuten.
    CHECK_EQ(normalizeNfc("é"), "é");
    CHECK_EQ(normalizeNfc("Å"), "Å");
    CHECK_EQ(normalizeNfc("ぱ"), "ぱ");
    CHECK_EQ(normalizeNfc("ガ"), "ガ");
    // Singletons: the Angstrom and Ohm signs become the letters.
    CHECK_EQ(normalizeNfc("Å"), "Å");
    CHECK_EQ(normalizeNfc("Ω"), "Ω");
    // Hangul, algorithmically: L + V, LV + T, L + V + T.
    CHECK_EQ(normalizeNfc("가"), "가");
    CHECK_EQ(normalizeNfc("각"), "각");
    CHECK_EQ(normalizeNfc("한"), "한");
    CHECK_EQ(normalizeNfc("한가"), "한가");
    // Canonical ordering: dot below (220) goes before circumflex (230) whichever way they come.
    CHECK_EQ(normalizeNfc("ậ"), "ậ");
    CHECK_EQ(normalizeNfc("ậ"), "ậ");
    CHECK_EQ(normalizeNfc("ḍ̇"), "ḍ̇");
    // Blocked: the second acute can't reach the letter; a leading mark has nothing to compose with.
    CHECK_EQ(normalizeNfc("á́"), "á́");
    CHECK_EQ(normalizeNfc("ạ̈̄"), "ạ̈̄");
    CHECK_EQ(normalizeNfc("́a"), "́a");
    // A precomposed letter with another mark decomposes and recomposes: e-acute + dot below -> e-dot-below + acute.
    CHECK_EQ(normalizeNfc("ẹ́"), "ẹ́");
    // Composition exclusions and non-starter decompositions stay decomposed.
    CHECK_EQ(normalizeNfc("क़"), "क़");
    CHECK_EQ(normalizeNfc("̈́"), "̈́");
    CHECK_EQ(normalizeNfc("ཱི"), "ཱི");
    CHECK_EQ(normalizeNfc("⫝̸"), "⫝̸");
    CHECK_EQ(normalizeNfc("יִ"), "יִ");
    // Outside the BMP: musical symbols are an exclusion, the Gurung Khema vowel sign composes (Unicode 16).
    CHECK_EQ(normalizeNfc("\U0001d15e"), "\U0001d157\U0001d165");
    CHECK_EQ(normalizeNfc("\U00016121\U0001611f"), "\U00016126");
    // Text around it is untouched; invalid UTF-8 becomes U+FFFD first.
    CHECK_EQ(normalizeNfc("ユル é ユリ"), "ユル é ユリ");
    CHECK_EQ(normalizeNfc("a\xff"), "a\xef\xbf\xbd");
}

HARNESS_MAIN()
