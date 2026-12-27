// loom_base on its own: accessor semantics, string/number helpers, the QSettings-compatible INI
// codec (golden files written and read by Qt 6.12's QSettings, see data/qsettings-oracle.cpp.txt),
// the WebSocket codec and a loopback WsClient, the event loop, Unix sockets, paths, dates.
// Nothing here touches the network beyond 127.0.0.1 inside this process, or any Roon Core.
#include "Harness.h"

#include "base/Bytes.h"
#include "base/IniSettings.h"
#include "base/Job.h"
#include "base/JobSocket.h"
#include "base/Json.h"
#include "base/Locale.h"
#include "base/Loop.h"
#include "base/Paths.h"
#include "base/ReleaseCheck.h"
#include "base/Signal.h"
#include "base/Socket.h"
#include "base/ShareTargets.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"
#include "base/WebSocket.h"

#include <arpa/inet.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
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
    // Eight plain characters are taken in one go: what isn't plain has to be seen wherever it is.
    for (size_t n = 0; n < 20; ++n)
        for (size_t at = 0; at <= n; ++at) {
            std::string t(n, 'a');
            CHECK(isValidUtf8(t));
            t.insert(at, "\xed\x95\x9c");
            CHECK(isValidUtf8(t));
            t.erase(at + 2, 1);
            CHECK(!isValidUtf8(t));
        }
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
    CHECK_EQ(paths::stateDir(), home + "/.local/state/Loom");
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

TEST_CASE(spawnDetachedLeavesTheAppImageBehind)
{
    const std::string out = "/tmp/loom-tst-env-" + std::to_string(getpid());
    setenv("APPDIR", "/tmp/.mount_Loom", 1);
    setenv("LOOM_TST_ONLY", "/tmp/.mount_Loom/usr/lib:", 1);
    setenv("LOOM_TST_MIXED", "/tmp/.mount_Loom/usr/share:/usr/share:/tmp/.mount_Loomier", 1);
    pid_t pid = 0;
    REQUIRE(spawnDetached("sh", {"-c", "echo \"${LOOM_TST_ONLY-unset} $LOOM_TST_MIXED\" > " + out + ".new; mv " + out + ".new " + out}, &pid));
    std::string got;
    for (int i = 0; i < 200 && got.empty(); ++i) {
        usleep(10000);
        std::ifstream f(out);
        std::getline(f, got);
    }
    unlink(out.c_str());
    for (const char *v : {"APPDIR", "LOOM_TST_ONLY", "LOOM_TST_MIXED"})
        unsetenv(v);
    CHECK(got == "unset /usr/share:/tmp/.mount_Loomier");
}

// A bundled program (loomd starts its frontend) keeps the AppImage's paths, named or by its full path.
TEST_CASE(spawnDetachedKeepsTheAppImageForItsOwn)
{
    const std::string app = tempDir(), out = app + "/out";
    std::filesystem::create_directories(app + "/usr/bin");
    {
        std::ofstream f(app + "/usr/bin/loom-tst-own");
        f << "#!/bin/sh\necho \"$LOOM_TST_ONLY\" > " << out << ".new; mv " << out << ".new " << out << "\n";
    }
    std::filesystem::permissions(app + "/usr/bin/loom-tst-own", std::filesystem::perms::owner_all);
    const std::string path = std::getenv("PATH") ? std::getenv("PATH") : "";
    setenv("APPDIR", app.c_str(), 1);
    setenv("PATH", (app + "/usr/bin:" + path).c_str(), 1);
    setenv("LOOM_TST_ONLY", (app + "/usr/lib").c_str(), 1);
    for (const std::string &program : {std::string("loom-tst-own"), app + "/usr/bin/loom-tst-own"}) {
        std::filesystem::remove(out);
        REQUIRE(spawnDetached(program, {}));
        std::string got;
        for (int i = 0; i < 200 && got.empty(); ++i) {
            usleep(10000);
            std::ifstream f(out);
            std::getline(f, got);
        }
        CHECK(got == app + "/usr/lib");
    }
    setenv("PATH", path.c_str(), 1);
    unsetenv("APPDIR");
    unsetenv("LOOM_TST_ONLY");
    removeTree(app);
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
    CHECK(std::string_view(unicodeDataVersion()).starts_with("17."));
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

// ---- Qt-oracle cases (case mapping, NFD, en_US locale) --------------------------------------------
// Every expected value below was printed by Qt 6.12 (Unicode 17.0, QLocale() under LANG=en_US.UTF-8) from a
// throwaway oracle program; the same calls were also compared against loom_base for every code point
// (toLower / toUpper / toCaseFolded / NFD / first-letter mapping: 0 differences), and for several hundred
// thousand random strings and ~130k random dates, sizes and doubles under 12 time zones.

TEST_CASE(unicodeCaseMappingsMatchQt)
{
    // Every expectation below is what Qt 6.12 prints (QString::toLower / toUpper / toCaseFolded); the full
    // code point range was compared against Qt separately. No final sigma, no locale: Qt maps per code point.
    CHECK_EQ(toLowerUnicode("\u0130stanbul"), "i\u0307stanbul");
    CHECK_EQ(toLowerUnicode("ISTANBUL \u0131i"), "istanbul \u0131i");
    CHECK_EQ(toLowerUnicode("\u0391\u03A3 \u038C\u03A3\u039F\u03A3 \u0391\u03A3."), "\u03B1\u03C3 \u03CC\u03C3\u03BF\u03C3 \u03B1\u03C3.");
    CHECK_EQ(toLowerUnicode("\u01C5 \u01C8 \u01CB \u01F2"), "\u01C6 \u01C9 \u01CC \u01F3");
    CHECK_EQ(toLowerUnicode("\u1E9E \u00DF"), "\u00DF \u00DF");
    CHECK_EQ(toLowerUnicode("\u00C0\u00C9\u00CE\u00D5\u00DC \u00DCn\u00EFc\u00F6d\u00E9"), "\u00E0\u00E9\u00EE\u00F5\u00FC \u00FCn\u00EFc\u00F6d\u00E9");
    CHECK_EQ(toLowerUnicode("\uAB70 \u13A0 \u13B8 \u13F0"), "\uAB70 \uAB70 \uAB88 \u13F8");
    CHECK_EQ(toLowerUnicode("\U00010400\U00010427 \U00010400"), "\U00010428\U0001044F \U00010428");
    CHECK_EQ(toLowerUnicode("\U00010C80 \U00010C85"), "\U00010CC0 \U00010CC5");
    CHECK_EQ(toLowerUnicode("\U0001E900\U0001E921"), "\U0001E922\U0001E943");
    CHECK_EQ(toLowerUnicode("K \u03A9 \u00C5"), "k \u03C9 \u00E5");
    CHECK_EQ(toLowerUnicode("\U00016EA0\U00016EB8"), "\U00016EBB\U00016ED3");
    CHECK_EQ(toLowerUnicode("\uA7CE\uA7D2\uA7D4"), "\uA7CF\uA7D3\uA7D5");
    CHECK_EQ(toLowerUnicode("\u1F48\u0394\u03A5\u03A3\u03A3\u0395\u038E\u03A3"), "\u1F40\u03B4\u03C5\u03C3\u03C3\u03B5\u03CD\u03C3");
    CHECK_EQ(toLowerUnicode("\u01C4 \u01C5 \u01C6"), "\u01C6 \u01C6 \u01C6");
    CHECK_EQ(toLowerUnicode("\u1F88 \u1FBC \u1FFC"), "\u1F80 \u1FB3 \u1FF3");
    CHECK_EQ(toLowerUnicode("\uFB03 \u0149 \u01F0 \u0390"), "\uFB03 \u0149 \u01F0 \u0390");
    CHECK_EQ(toLowerUnicode("\uD55C\uAE00 \u30AB\u30BF\u30AB\u30CA \u6F22\u5B57"), "\uD55C\uAE00 \u30AB\u30BF\u30AB\u30CA \u6F22\u5B57");
    CHECK_EQ(toLowerUnicode("\U0001F600 X"), "\U0001F600 x");
    CHECK_EQ(toLowerUnicode("MIXED Case 123 _-."), "mixed case 123 _-.");
    CHECK_EQ(toUpperUnicode("stra\u00DFe"), "STRASSE");
    CHECK_EQ(toUpperUnicode("\u01C6 \u01C5 \u01C4"), "\u01C4 \u01C4 \u01C4");
    CHECK_EQ(toUpperUnicode("\u0149 \u01F0 \u0390 \u03B0 \u0587 \u1E96 \u1E97 \u1E98 \u1E99 \u1E9A \uFB00 \uFB01 \uFB02 \uFB03 \uFB04 \uFB05 \uFB06"), "\u02BCN J\u030C \u0399\u0308\u0301 \u03A5\u0308\u0301 \u0535\u0552 H\u0331 T\u0308 W\u030A Y\u030A A\u02BE FF FI FL FFI FFL ST ST");
    CHECK_EQ(toUpperUnicode("\u1F80 \u1F88 \u1FB3 \u1FBC \u1FC3 \u1FCC \u1FF3 \u1FFC \u1FB2 \u1FB4 \u1FC2 \u1FC4 \u1FF2 \u1FF4 \u1FB7 \u1FC7 \u1FF7"), "\u1F08\u0399 \u1F08\u0399 \u0391\u0399 \u0391\u0399 \u0397\u0399 \u0397\u0399 \u03A9\u0399 \u03A9\u0399 \u1FBA\u0399 \u0386\u0399 \u1FCA\u0399 \u0389\u0399 \u1FFA\u0399 \u038F\u0399 \u0391\u0342\u0399 \u0397\u0342\u0399 \u03A9\u0342\u0399");
    CHECK_EQ(toUpperUnicode("\u03C2 \u03C3"), "\u03A3 \u03A3");
    CHECK_EQ(toUpperUnicode("\uAB70 \u13A0 \u13F8"), "\u13A0 \u13A0 \u13F0");
    CHECK_EQ(toUpperUnicode("\U00010428\U0001044F"), "\U00010400\U00010427");
    CHECK_EQ(toUpperUnicode("\u00FF \u0131 \u017F \u00B5"), "\u0178 I S \u039C");
    CHECK_EQ(toUpperUnicode("\U0001E922"), "\U0001E900");
    CHECK_EQ(toUpperUnicode("\U00016EBB\U00016ED3"), "\U00016EA0\U00016EB8");
    CHECK_EQ(toUpperUnicode("\uA7CF\uA7D3"), "\uA7CE\uA7D2");
    CHECK_EQ(toUpperUnicode("\u01F0"), "J\u030C");
    CHECK_EQ(toUpperUnicode("i\u0307 \u0390"), "I\u0307 \u0399\u0308\u0301");
    CHECK_EQ(toUpperUnicode("\uD55C\uAE00 \u6F22\u5B57"), "\uD55C\uAE00 \u6F22\u5B57");
    CHECK_EQ(toUpperUnicode("\uFB03stra\u00DFe"), "FFISTRASSE");
    CHECK_EQ(toUpperUnicode("\u1FB3"), "\u0391\u0399");
    CHECK_EQ(toUpperUnicode("\u0149"), "\u02BCN");
    CHECK_EQ(caseFolded("Stra\u00DFe STRASSE"), "stra\u00DFe strasse");
    CHECK_EQ(caseFolded("\u1E9E \u00DF \u017F"), "\u00DF \u00DF s");
    CHECK_EQ(caseFolded("\u03A3 \u03C2 \u03C3 \u1F88"), "\u03C3 \u03C3 \u03C3 \u1F80");
    CHECK_EQ(caseFolded("\uAB70 \u13A0 \u13F8 \u13F0 \u13A0\u13A1"), "\u13A0 \u13A0 \u13F0 \u13F0 \u13A0\u13A1");
    CHECK_EQ(caseFolded("\u0130 \u0131 I i"), "\u0130 \u0131 i i");
    CHECK_EQ(caseFolded("\U00010400 \U00010428"), "\U00010428 \U00010428");
    CHECK_EQ(caseFolded("\u01C5 \u01C4 \u01C6"), "\u01C6 \u01C6 \u01C6");
    CHECK_EQ(caseFolded("\uFB03 \u0149"), "\uFB03 \u0149");
    CHECK_EQ(caseFolded("K K \u00C5 \u03A9 \u00B5"), "k k \u00E5 \u03C9 \u03BC");
    CHECK_EQ(caseFolded("\u03A9 \u1FBC \u1FFC \u1FB3"), "\u03C9 \u1FB3 \u1FF3 \u1FB3");
    CHECK_EQ(caseFolded("\U0001E900\U0001E922"), "\U0001E922\U0001E922");
    CHECK_EQ(caseFolded("\U00016EA0\U00016EBB"), "\U00016EBB\U00016EBB");
    CHECK_EQ(caseFolded("\uD55C\uAE00"), "\uD55C\uAE00");
    // ASCII, the empty string, and invalid UTF-8 (U+FFFD first, like QString::fromUtf8).
    CHECK_EQ(toLowerUnicode(""), "");
    CHECK_EQ(toUpperUnicode(""), "");
    CHECK_EQ(toLowerUnicode("ABC xyz 123"), "abc xyz 123");
    CHECK_EQ(toUpperUnicode("ABC xyz 123"), "ABC XYZ 123");
    CHECK_EQ(toLowerUnicode("A\xff\xc3Z"), "a\xef\xbf\xbd\xef\xbf\xbdz");
    CHECK_EQ(toUpperUnicode("\xef\xbb\xbf" "abc"), "ABC");   // QString::fromUtf8 drops a leading BOM
}

TEST_CASE(unicodeFirstLetterMappingMatchesQt)
{
    // s[0] = s.at(0).toUpper() / toLower(): one UTF-16 unit, simple mapping; a character outside the BMP,
    // or one whose full mapping is longer than one code point (U+00DF, U+0130), stays as it is.
    CHECK_EQ(upperFirst("\u00E9lan"), "\u00C9lan");
    CHECK_EQ(upperFirst("\u01C6x"), "\u01C4x");
    CHECK_EQ(upperFirst("\u00DFx"), "\u00DFx");
    CHECK_EQ(upperFirst("\u0149x"), "\u0149x");
    CHECK_EQ(upperFirst("\U00010428x"), "\U00010428x");
    CHECK_EQ(upperFirst("\u01C5a"), "\u01C4a");
    CHECK_EQ(upperFirst("\uAB70b"), "\u13A0b");
    CHECK_EQ(upperFirst("abc"), "Abc");
    CHECK_EQ(upperFirst(""), "");
    CHECK_EQ(upperFirst("\u1F00"), "\u1F08");
    CHECK_EQ(upperFirst("\u1F80x"), "\u1F80x");
    CHECK_EQ(upperFirst("\u00B5"), "\u039C");
    CHECK_EQ(upperFirst("\u00FF"), "\u0178");
    CHECK_EQ(lowerFirst("\u00C9lan"), "\u00E9lan");
    CHECK_EQ(lowerFirst("\u01C5a"), "\u01C6a");
    CHECK_EQ(lowerFirst("\u0130x"), "\u0130x");
    CHECK_EQ(lowerFirst("\u1E9Ex"), "\u00DFx");
    CHECK_EQ(lowerFirst("\U00010400x"), "\U00010400x");
    CHECK_EQ(lowerFirst("\u03A3\u0391"), "\u03C3\u0391");
    CHECK_EQ(lowerFirst("\u13A0b"), "\uAB70b");
    CHECK_EQ(lowerFirst("ABC"), "aBC");
    CHECK_EQ(lowerFirst(""), "");
    CHECK_EQ(lowerFirst("\u01C4"), "\u01C6");
    CHECK_EQ(lowerFirst("\u1F88x"), "\u1F80x");
    CHECK_EQ(lowerFirst("\u00C5"), "\u00E5");
}

TEST_CASE(unicodeNormalizeNfdMatchesQt)
{
    // QString::normalized(NormalizationForm_D): full canonical decomposition, canonical ordering, Hangul by
    // algorithm; compatibility characters (ﬁ, ①) untouched. Unicode 17: U+1ACF is a new combining mark (230).
    CHECK_EQ(normalizeNfd("\u00E9"), "e\u0301");
    CHECK_EQ(normalizeNfd("\u00C5"), "A\u030A");
    CHECK_EQ(normalizeNfd("\u1EAD"), "a\u0323\u0302");
    CHECK_EQ(normalizeNfd("\u1EAD"), "a\u0323\u0302");
    CHECK_EQ(normalizeNfd("\u01D6"), "u\u0308\u0304");
    CHECK_EQ(normalizeNfd("\u1EBF"), "e\u0302\u0301");
    CHECK_EQ(normalizeNfd("\uD55C"), "\u1112\u1161\u11AB");
    CHECK_EQ(normalizeNfd("\uAC00"), "\u1100\u1161");
    CHECK_EQ(normalizeNfd("\uAC01"), "\u1100\u1161\u11A8");
    CHECK_EQ(normalizeNfd("\uD55C\uAE00"), "\u1112\u1161\u11AB\u1100\u1173\u11AF");
    CHECK_EQ(normalizeNfd("\uFB01 \u2460 \u338F"), "\uFB01 \u2460 \u338F");
    CHECK_EQ(normalizeNfd("a\u0323\u0302"), "a\u0323\u0302");
    CHECK_EQ(normalizeNfd("a\u0302\u0323"), "a\u0323\u0302");
    CHECK_EQ(normalizeNfd("\u1E9B\u0323"), "\u017F\u0323\u0307");
    CHECK_EQ(normalizeNfd("a\u1ACF\u0323\u0300"), "a\u0323\u1ACF\u0300");
    CHECK_EQ(normalizeNfd("\uFB1D"), "\u05D9\u05B4");
    CHECK_EQ(normalizeNfd("\u0958"), "\u0915\u093C");
    CHECK_EQ(normalizeNfd("\U0001D15E"), "\U0001D157\U0001D165");
    CHECK_EQ(normalizeNfd("\U00016126"), "\U0001611E\U0001611E\U0001611F");
    CHECK_EQ(normalizeNfd("\U00016121\U0001611F"), "\U0001611E\U0001611E\U0001611F");
    CHECK_EQ(normalizeNfd("\u1F80"), "\u03B1\u0313\u0345");
    CHECK_EQ(normalizeNfd("\u0344"), "\u0308\u0301");
    CHECK_EQ(normalizeNfd("\u0F73"), "\u0F71\u0F72");
    CHECK_EQ(normalizeNfd("plain ASCII"), "plain ASCII");
    CHECK_EQ(normalizeNfd(""), "");
    CHECK_EQ(normalizeNfd("\u30E6\u30EB\u30E6\u30EA \u00E9"), "\u30E6\u30EB\u30E6\u30EA e\u0301");
    CHECK_EQ(normalizeNfd("a\xff"), "a\xef\xbf\xbd");   // invalid UTF-8 becomes U+FFFD
    CHECK_EQ(normalizeNfd("\xef\xbb\xbf" "e\xcc\x81"), "e\xcc\x81");   // a leading BOM is dropped
}

TEST_CASE(unicodeCaseInsensitiveSearchAndCompareMatchQt)
{
    const auto sgn = [](int v) { return v < 0 ? -1 : v > 0 ? 1 : 0; };
    // QString::contains(b, Qt::CaseInsensitive) and QString::compare(a, b, Qt::CaseInsensitive).
    CHECK_EQ(containsCaseInsensitive("Stra\u00DFe", "STRASSE"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("Stra\u00DFe", "STRASSE")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("STRASSE", "Stra\u00DFe")), -1);
    CHECK_EQ(containsCaseInsensitive("Stra\u00DFe", "STRA\u00DFE"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("Stra\u00DFe", "STRA\u00DFE")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("STRA\u00DFE", "Stra\u00DFe")), 0);
    CHECK_EQ(containsCaseInsensitive("\u00C9COLE normale", "\u00E9cole"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u00C9COLE normale", "\u00E9cole")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("\u00E9cole", "\u00C9COLE normale")), -1);
    CHECK_EQ(containsCaseInsensitive("\u01C4", "\u01C6"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u01C4", "\u01C6")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\u01C6", "\u01C4")), 0);
    CHECK_EQ(containsCaseInsensitive("\u01C5", "\u01C6"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u01C5", "\u01C6")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\u01C6", "\u01C5")), 0);
    CHECK_EQ(containsCaseInsensitive("\u03A3\u0391\u03A3", "\u03C3\u03B1\u03C2"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u03A3\u0391\u03A3", "\u03C3\u03B1\u03C2")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\u03C3\u03B1\u03C2", "\u03A3\u0391\u03A3")), 0);
    CHECK_EQ(containsCaseInsensitive("\u03A3\u0391\u03A3", "\u03C3\u03B1\u03C3"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u03A3\u0391\u03A3", "\u03C3\u03B1\u03C3")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\u03C3\u03B1\u03C3", "\u03A3\u0391\u03A3")), 0);
    CHECK_EQ(containsCaseInsensitive("abc", "ABC"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("abc", "ABC")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("ABC", "abc")), 0);
    CHECK_EQ(containsCaseInsensitive("abc", ""), true);
    CHECK_EQ(sgn(compareCaseInsensitive("abc", "")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("", "abc")), -1);
    CHECK_EQ(containsCaseInsensitive("", "a"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("", "a")), -1);
    CHECK_EQ(sgn(compareCaseInsensitive("a", "")), 1);
    CHECK_EQ(containsCaseInsensitive("", ""), true);
    CHECK_EQ(sgn(compareCaseInsensitive("", "")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("", "")), 0);
    CHECK_EQ(containsCaseInsensitive("\U00010400x", "\U00010428"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\U00010400x", "\U00010428")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("\U00010428", "\U00010400x")), -1);
    CHECK_EQ(containsCaseInsensitive("a\U00010400", "A\U00010428"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("a\U00010400", "A\U00010428")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("A\U00010428", "a\U00010400")), 0);
    CHECK_EQ(containsCaseInsensitive("\u13A0", "\uAB70"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u13A0", "\uAB70")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\uAB70", "\u13A0")), 0);
    CHECK_EQ(containsCaseInsensitive("\u13A0 \uAB70 \u13F8", "\u13F0"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u13A0 \uAB70 \u13F8", "\u13F0")), -1);
    CHECK_EQ(sgn(compareCaseInsensitive("\u13F0", "\u13A0 \uAB70 \u13F8")), 1);
    CHECK_EQ(containsCaseInsensitive("\u0131", "I"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("\u0131", "I")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("I", "\u0131")), -1);
    CHECK_EQ(containsCaseInsensitive("\u0130", "i"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("\u0130", "i")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("i", "\u0130")), -1);
    CHECK_EQ(containsCaseInsensitive("K", "k"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("K", "k")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("k", "K")), 0);
    CHECK_EQ(containsCaseInsensitive("\u00C5", "\u00E5"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\u00C5", "\u00E5")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\u00E5", "\u00C5")), 0);
    CHECK_EQ(containsCaseInsensitive("hello world", "WORLD"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("hello world", "WORLD")), -1);
    CHECK_EQ(sgn(compareCaseInsensitive("WORLD", "hello world")), 1);
    CHECK_EQ(containsCaseInsensitive("hello world", "WORLDS"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("hello world", "WORLDS")), -1);
    CHECK_EQ(sgn(compareCaseInsensitive("WORLDS", "hello world")), 1);
    CHECK_EQ(containsCaseInsensitive("hello", "o w"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("hello", "o w")), -1);
    CHECK_EQ(sgn(compareCaseInsensitive("o w", "hello")), 1);
    CHECK_EQ(containsCaseInsensitive("\u00DF", "ss"), false);
    CHECK_EQ(sgn(compareCaseInsensitive("\u00DF", "ss")), 1);
    CHECK_EQ(sgn(compareCaseInsensitive("ss", "\u00DF")), -1);
    CHECK_EQ(containsCaseInsensitive("\U00016EA0", "\U00016EBB"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\U00016EA0", "\U00016EBB")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\U00016EBB", "\U00016EA0")), 0);
    CHECK_EQ(containsCaseInsensitive("\uA7CE", "\uA7CF"), true);
    CHECK_EQ(sgn(compareCaseInsensitive("\uA7CE", "\uA7CF")), 0);
    CHECK_EQ(sgn(compareCaseInsensitive("\uA7CF", "\uA7CE")), 0);
    CHECK_EQ(containsCaseInsensitive(std::string(600, 'x') + "abcdefg", "ABCDEFG"), true);
    CHECK_EQ(containsCaseInsensitive(std::string(600, 'x') + "abc\U00010428def", "ABC\U00010400DEF"), false);
    CHECK_EQ(containsCaseInsensitive(std::string(600, 'x') + "abc\U0001F600def", "abc\U0001F600def"), false);
    CHECK_EQ(containsCaseInsensitive(std::string(600, 'x') + "abc\U00010428d", "ABC\U00010400D"), false);
    CHECK_EQ(containsCaseInsensitive(std::string(600, 'x') + "abc\U00010428def", "abc\U00010428"), true);
    CHECK_EQ(containsCaseInsensitive("abc\U00010428defxx" + std::string(100, 'x'), "ABC\U00010400DEF"), true);
    // Equal ints too, not only signs (Qt returns the difference of the first differing folded characters).
    CHECK_EQ(compareCaseInsensitive("a", "c"), -2);
    CHECK_EQ(compareCaseInsensitive("apple", "BANANA"), -1);
    CHECK_EQ(compareCaseInsensitive("ab", "a"), 1);
    CHECK_EQ(compareCaseInsensitive("a", "ab"), -1);
}

TEST_CASE(localeEnUsFormatsMatchQt)
{
    // en_US, as Qt 6.12 prints it (QLocale() under LANG=en_US.UTF-8).
    CHECK_EQ(localeDateShort(Date{2026, 12, 1}), "12/1/26");
    CHECK_EQ(localeDateShort(Date{2005, 3, 9}), "3/9/05");
    CHECK_EQ(localeDateShort(Date{1999, 3, 9}), "3/9/99");
    CHECK_EQ(localeDateShort(Date{2100, 3, 9}), "3/9/00");
    CHECK_EQ(localeDateShort(Date{2024, 2, 29}), "2/29/24");
    CHECK_EQ(localeDateShort(Date{1, 1, 1}), "1/1/01");
    CHECK_EQ(localeDateShort(Date{-5, 3, 9}), "3/9/-5");
    CHECK_EQ(localeDateShort(Date{12345, 3, 9}), "3/9/45");
    CHECK_EQ(localeDateShort(Date{2026, 2, 30}), "");
    CHECK_EQ(localeDateShort(Date{0, 1, 1}), "");
    // The short time has U+202F (narrow no-break space) before AM/PM.
    CHECK_EQ(localeTimeShort(13, 5), "1:05\u202FPM");
    CHECK_EQ(localeTimeShort(0, 5), "12:05\u202FAM");
    CHECK_EQ(localeTimeShort(12, 0), "12:00\u202FPM");
    CHECK_EQ(localeTimeShort(9, 59), "9:59\u202FAM");
    CHECK_EQ(localeTimeShort(23, 59), "11:59\u202FPM");
    CHECK_EQ(localeTimeShort(0, 0), "12:00\u202FAM");
    CHECK_EQ(localeTimeShort(24, 0), "");
    CHECK_EQ(localeTimeShort(5, 60), "");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "d MMMM yyyy"), "1 December 2026");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "dddd d MMMM"), "Tuesday 1 December");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "dddd d MMMM yyyy"), "Tuesday 1 December 2026");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "ddd, MMM d, yy"), "Tue, Dec 1, 26");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "dd/MM/yyyy"), "01/12/2026");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "d.M.yy"), "1.12.26");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "'on' dddd, d 'of' MMMM"), "on Tuesday, 1 of December");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "d''M"), "1'12");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "yyy ddddd MMMMM"), "26y Tuesday1 December12");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "h:mm a"), "h:mm a");
    CHECK_EQ(localeDateFormat(Date{2026, 12, 1}, "yyyy-MM-dd"), "2026-12-01");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "d MMMM yyyy"), "9 March 2026");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "dddd d MMMM"), "Monday 9 March");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "dddd d MMMM yyyy"), "Monday 9 March 2026");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "ddd, MMM d, yy"), "Mon, Mar 9, 26");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "dd/MM/yyyy"), "09/03/2026");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "d.M.yy"), "9.3.26");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "'on' dddd, d 'of' MMMM"), "on Monday, 9 of March");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "d''M"), "9'3");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "yyy ddddd MMMMM"), "26y Monday9 March3");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "h:mm a"), "h:mm a");
    CHECK_EQ(localeDateFormat(Date{2026, 3, 9}, "yyyy-MM-dd"), "2026-03-09");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "d MMMM yyyy"), "30 September 2025");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "dddd d MMMM"), "Tuesday 30 September");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "dddd d MMMM yyyy"), "Tuesday 30 September 2025");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "ddd, MMM d, yy"), "Tue, Sep 30, 25");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "dd/MM/yyyy"), "30/09/2025");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "d.M.yy"), "30.9.25");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "'on' dddd, d 'of' MMMM"), "on Tuesday, 30 of September");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "d''M"), "30'9");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "yyy ddddd MMMMM"), "25y Tuesday30 September9");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "h:mm a"), "h:mm a");
    CHECK_EQ(localeDateFormat(Date{2025, 9, 30}, "yyyy-MM-dd"), "2025-09-30");
    CHECK_EQ(localeDateFormat(Date{-5, 3, 9}, "yyyy yy"), "-0005 -5");
    CHECK_EQ(localeDateFormat(Date{12345, 3, 9}, "yyyy yy"), "+12345 45");
    CHECK_EQ(localeDateFormat(Date{2026, 2, 30}, "d"), "");   // an invalid date prints nothing
    CHECK_EQ(englishMonthName(0), "");
    CHECK_EQ(englishMonthName(1), "January");
    CHECK_EQ(englishMonthName(2), "February");
    CHECK_EQ(englishMonthName(3), "March");
    CHECK_EQ(englishMonthName(4), "April");
    CHECK_EQ(englishMonthName(5), "May");
    CHECK_EQ(englishMonthName(6), "June");
    CHECK_EQ(englishMonthName(7), "July");
    CHECK_EQ(englishMonthName(8), "August");
    CHECK_EQ(englishMonthName(9), "September");
    CHECK_EQ(englishMonthName(10), "October");
    CHECK_EQ(englishMonthName(11), "November");
    CHECK_EQ(englishMonthName(12), "December");
    CHECK_EQ(englishMonthName(13), "");
}

TEST_CASE(localeDataSizeAndDoublesMatchQt)
{
    CHECK_EQ(localeFormattedDataSize(0LL, 1), "0 bytes");
    CHECK_EQ(localeFormattedDataSize(0LL, 2), "0 bytes");
    CHECK_EQ(localeFormattedDataSize(1LL, 1), "1 bytes");
    CHECK_EQ(localeFormattedDataSize(1LL, 2), "1 bytes");
    CHECK_EQ(localeFormattedDataSize(512LL, 1), "512 bytes");
    CHECK_EQ(localeFormattedDataSize(512LL, 2), "512 bytes");
    CHECK_EQ(localeFormattedDataSize(1000LL, 1), "1,000 bytes");
    CHECK_EQ(localeFormattedDataSize(1000LL, 2), "1,000 bytes");
    CHECK_EQ(localeFormattedDataSize(1023LL, 1), "1,023 bytes");
    CHECK_EQ(localeFormattedDataSize(1023LL, 2), "1,023 bytes");
    CHECK_EQ(localeFormattedDataSize(1024LL, 1), "1.0 kB");
    CHECK_EQ(localeFormattedDataSize(1024LL, 2), "1.00 kB");
    CHECK_EQ(localeFormattedDataSize(1500LL, 0), "1 kB");
    CHECK_EQ(localeFormattedDataSize(1500LL, 1), "1.5 kB");
    CHECK_EQ(localeFormattedDataSize(1500LL, 2), "1.46 kB");
    CHECK_EQ(localeFormattedDataSize(1500LL, 3), "1.465 kB");
    CHECK_EQ(localeFormattedDataSize(2560LL, 0), "3 kB");
    CHECK_EQ(localeFormattedDataSize(2560LL, 1), "2.5 kB");
    CHECK_EQ(localeFormattedDataSize(2560LL, 2), "2.50 kB");
    CHECK_EQ(localeFormattedDataSize(2560LL, 3), "2.500 kB");
    CHECK_EQ(localeFormattedDataSize(1048575LL, 0), "1,024 kB");
    CHECK_EQ(localeFormattedDataSize(1048575LL, 1), "1,024.0 kB");
    CHECK_EQ(localeFormattedDataSize(1048575LL, 2), "1,024.00 kB");
    CHECK_EQ(localeFormattedDataSize(1048575LL, 3), "1,023.999 kB");
    CHECK_EQ(localeFormattedDataSize(1048576LL, 1), "1.0 MB");
    CHECK_EQ(localeFormattedDataSize(1048576LL, 2), "1.00 MB");
    CHECK_EQ(localeFormattedDataSize(1572864LL, 1), "1.5 MB");
    CHECK_EQ(localeFormattedDataSize(1572864LL, 2), "1.50 MB");
    CHECK_EQ(localeFormattedDataSize(12345678LL, 0), "12 MB");
    CHECK_EQ(localeFormattedDataSize(12345678LL, 1), "11.8 MB");
    CHECK_EQ(localeFormattedDataSize(12345678LL, 2), "11.77 MB");
    CHECK_EQ(localeFormattedDataSize(12345678LL, 3), "11.774 MB");
    CHECK_EQ(localeFormattedDataSize(158208LL, 0), "155 kB");
    CHECK_EQ(localeFormattedDataSize(158208LL, 1), "154.5 kB");
    CHECK_EQ(localeFormattedDataSize(158208LL, 2), "154.50 kB");
    CHECK_EQ(localeFormattedDataSize(158208LL, 3), "154.500 kB");
    CHECK_EQ(localeFormattedDataSize(1073741824LL, 1), "1.0 GB");
    CHECK_EQ(localeFormattedDataSize(1073741824LL, 2), "1.00 GB");
    CHECK_EQ(localeFormattedDataSize(5497558138880LL, 1), "5.0 TB");
    CHECK_EQ(localeFormattedDataSize(5497558138880LL, 2), "5.00 TB");
    CHECK_EQ(localeFormattedDataSize(5629499534213120LL, 1), "5.0 PB");
    CHECK_EQ(localeFormattedDataSize(5629499534213120LL, 2), "5.00 PB");
    CHECK_EQ(localeFormattedDataSize(9223372036854775807LL, 1), "8.0 EB");
    CHECK_EQ(localeFormattedDataSize(9223372036854775807LL, 2), "8.00 EB");
    CHECK_EQ(localeFormattedDataSize(-5LL, 1), "-5 bytes");
    CHECK_EQ(localeFormattedDataSize(-5LL, 2), "-5 bytes");
    CHECK_EQ(localeFormattedDataSize(-1536LL, 1), "-1.5 kB");
    CHECK_EQ(localeFormattedDataSize(-1536LL, 2), "-1.50 kB");
    CHECK_EQ(localeFormattedDataSize(-2560LL, 0), "-3 kB");
    CHECK_EQ(localeFormattedDataSize(-2560LL, 1), "-2.5 kB");
    CHECK_EQ(localeFormattedDataSize(-2560LL, 2), "-2.50 kB");
    CHECK_EQ(localeFormattedDataSize(-2560LL, 3), "-2.500 kB");
    CHECK_EQ(localeFormattedDataSize(1500), "1.46 kB");   // precision defaults to 2
    CHECK_EQ(localeFormattedDataSize((int64_t(5) << 50), 20), "5.000000000000000 PB");   // decimals are capped at 3 per power of 1024
    CHECK_EQ(cLocaleDoubleG(1234567.891, 6), "1.23457e+06");
    CHECK_EQ(cLocaleDoubleG(1234567.891, 3), "1.23e+06");
    CHECK_EQ(cLocaleDoubleG(1.2345e-05, 3), "1.23e-05");
    CHECK_EQ(cLocaleDoubleG(100.0, 3), "100");
    CHECK_EQ(cLocaleDoubleG(2.5, 0), "3");
    CHECK_EQ(cLocaleDoubleG(2.5, 1), "3");
    CHECK_EQ(cLocaleDoubleG(2.5, 2), "2.5");
    CHECK_EQ(cLocaleDoubleG(0.125, 2), "0.13");
    CHECK_EQ(cLocaleDoubleG(148892.5, 6), "148893");
    CHECK_EQ(cLocaleDoubleG(44.1, 4), "44.1");
    CHECK_EQ(cLocaleDoubleG(96.0, 4), "96");
    CHECK_EQ(cLocaleDoubleG(11.2896, 4), "11.29");
    CHECK_EQ(cLocaleDoubleG(352.8, 4), "352.8");
    CHECK_EQ(cLocaleDoubleG(-0.0, 3), "0");
    CHECK_EQ(cLocaleDoubleG(1e+100, 6), "1e+100");
    CHECK_EQ(cLocaleDoubleG(0.1, 17), "0.10000000000000001");
    CHECK_EQ(cLocaleDoubleG(99999.95, 5), "1e+05");
    CHECK_EQ(cLocaleDoubleG(999999.5, 6), "1e+06");
    CHECK_EQ(cLocaleDoubleG(5e-324, 3), "4.94e-324");
    CHECK_EQ(cLocaleDoubleG(-2.5, 1), "-3");
    CHECK_EQ(cLocaleDoubleG(123456789012.0, 4), "1.235e+11");
    CHECK_EQ(cLocaleDoubleG(std::numeric_limits<double>::infinity(), 6), "inf");
    CHECK_EQ(cLocaleDoubleG(-std::numeric_limits<double>::infinity(), 6), "-inf");
    CHECK_EQ(cLocaleDoubleG(std::numeric_limits<double>::quiet_NaN(), 6), "nan");
}

TEST_CASE(localeDateTimeMatchesQtUnderTz)
{
    // QDateTime::fromMSecsSinceEpoch(ms) in local time (the C library's TZ rules, as Qt uses) and the JSON
    // text of QVariant(QDateTime). `text` prints y-m-d h:m:s.ms, the UTC offset, the JSON string.
    const auto text = [](const DateTime &dt) {
        return std::format("{}-{}-{} {}:{}:{}.{} off={} json={}", dt.date.year, dt.date.month, dt.date.day, dt.hour, dt.minute, dt.second, dt.msec, dt.offsetSeconds, dateTimeToJsonString(dt));
    };
    const auto useTz = [](const char *tz) { setenv("TZ", tz, 1); tzset(); };
    useTz("Asia/Seoul");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-1 22:5:0.123 off=32400 json=2025-12-01T22:05:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(0LL)), "1970-1-1 9:0:0.0 off=32400 json=1970-01-01T09:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1970-1-1 8:59:59.999 off=32400 json=1970-01-01T08:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-31 9:59:59.999 off=32400 json=2024-03-31T09:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-31 10:0:0.0 off=32400 json=2024-03-31T10:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-29 9:59:59.999 off=32400 json=2023-10-29T09:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-29 10:0:0.0 off=32400 json=2023-10-29T10:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-62135596800000LL)), "1-1-1 8:27:52.0 off=30472 json=0001-01-01T08:27:52.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-62198755200000LL)), "-2-1-1 8:27:52.0 off=30472 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(253402300799999LL)), "10000-1-1 8:59:59.999 off=32400 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(253402300800000LL)), "10000-1-1 9:0:0.0 off=32400 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(400000000000000LL)), "14645-7-1 0:6:40.0 off=32400 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-2208988800000LL)), "1900-1-1 8:27:52.0 off=30472 json=1900-01-01T08:27:52.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1234567890123LL)), "1930-11-18 9:28:29.877 off=32400 json=1930-11-18T09:28:29.877");
    useTz("UTC");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-1 13:5:0.123 off=0 json=2025-12-01T13:05:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(0LL)), "1970-1-1 0:0:0.0 off=0 json=1970-01-01T00:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1969-12-31 23:59:59.999 off=0 json=1969-12-31T23:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-31 0:59:59.999 off=0 json=2024-03-31T00:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-31 1:0:0.0 off=0 json=2024-03-31T01:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-29 0:59:59.999 off=0 json=2023-10-29T00:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-29 1:0:0.0 off=0 json=2023-10-29T01:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-62135596800000LL)), "1-1-1 0:0:0.0 off=0 json=0001-01-01T00:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-62198755200000LL)), "-2-1-1 0:0:0.0 off=0 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(253402300799999LL)), "9999-12-31 23:59:59.999 off=0 json=9999-12-31T23:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(253402300800000LL)), "10000-1-1 0:0:0.0 off=0 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(400000000000000LL)), "14645-6-30 15:6:40.0 off=0 json=");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-2208988800000LL)), "1900-1-1 0:0:0.0 off=0 json=1900-01-01T00:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1234567890123LL)), "1930-11-18 0:28:29.877 off=0 json=1930-11-18T00:28:29.877");
    useTz("America/New_York");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-1 8:5:0.123 off=-18000 json=2025-12-01T08:05:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1969-12-31 18:59:59.999 off=-18000 json=1969-12-31T18:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-30 20:59:59.999 off=-14400 json=2024-03-30T20:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-30 21:0:0.0 off=-14400 json=2024-03-30T21:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-28 20:59:59.999 off=-14400 json=2023-10-28T20:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-28 21:0:0.0 off=-14400 json=2023-10-28T21:00:00.000");
    useTz("Europe/London");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-1 13:5:0.123 off=0 json=2025-12-01T13:05:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1970-1-1 0:59:59.999 off=3600 json=1970-01-01T00:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-31 0:59:59.999 off=0 json=2024-03-31T00:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-31 2:0:0.0 off=3600 json=2024-03-31T02:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-29 1:59:59.999 off=3600 json=2023-10-29T01:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-29 1:0:0.0 off=0 json=2023-10-29T01:00:00.000");
    useTz("Australia/Lord_Howe");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-2 0:5:0.123 off=39600 json=2025-12-02T00:05:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1970-1-1 9:59:59.999 off=36000 json=1970-01-01T09:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-31 11:59:59.999 off=39600 json=2024-03-31T11:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-31 12:0:0.0 off=39600 json=2024-03-31T12:00:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-29 11:59:59.999 off=39600 json=2023-10-29T11:59:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-29 12:0:0.0 off=39600 json=2023-10-29T12:00:00.000");
    useTz("Asia/Kolkata");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL)), "2025-12-1 18:35:0.123 off=19800 json=2025-12-01T18:35:00.123");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(-1LL)), "1970-1-1 5:29:59.999 off=19800 json=1970-01-01T05:29:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846799999LL)), "2024-3-31 6:29:59.999 off=19800 json=2024-03-31T06:29:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1711846800000LL)), "2024-3-31 6:30:0.0 off=19800 json=2024-03-31T06:30:00.000");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541199999LL)), "2023-10-29 6:29:59.999 off=19800 json=2023-10-29T06:29:59.999");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1698541200000LL)), "2023-10-29 6:30:0.0 off=19800 json=2023-10-29T06:30:00.000");
    useTz("Asia/Seoul");
    // daysTo compares the local dates; addSecs moves the instant (across a DST change under America/New_York).
    CHECK_EQ(DateTime::fromMSecsSinceEpoch(1764594300123LL).daysTo(DateTime::fromMSecsSinceEpoch(1764903500123LL)), 4);
    CHECK_EQ(DateTime::fromMSecsSinceEpoch(1764903500123LL).daysTo(DateTime::fromMSecsSinceEpoch(1764594300123LL)), -4);
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1764594300123LL).addSecs(-86400 * 40 + 7)), "2025-10-22 22:5:7.123 off=32400 json=2025-10-22T22:05:07.123");
    useTz("America/New_York");
    CHECK_EQ(text(DateTime::fromMSecsSinceEpoch(1710054000000LL).addSecs(86400)), "2024-3-11 3:0:0.0 off=-14400 json=2024-03-11T03:00:00.000");
    useTz("Asia/Seoul");
    // .NET ticks with the DateTimeKind bits on top.
    CHECK_EQ(text(fromDotnetTicks(638000000000000000LL)), "2022-9-29 7:13:20.0 off=32400 json=2022-09-29T07:13:20.000");
    CHECK_EQ(text(fromDotnetTicks(5249686018427387904LL)), "2022-9-29 7:13:20.0 off=32400 json=2022-09-29T07:13:20.000");
    CHECK_EQ(text(fromDotnetTicks(621355968000000000LL)), "1970-1-1 9:0:0.0 off=32400 json=1970-01-01T09:00:00.000");
    CHECK_EQ(text(fromDotnetTicks(0LL)), "1-1-1 8:27:52.0 off=30472 json=0001-01-01T08:27:52.000");
    CHECK_EQ(text(fromDotnetTicks(3155378975999999999LL)), "10000-1-1 8:59:59.999 off=32400 json=");
    CHECK_EQ(text(fromDotnetTicks(INT64_MIN | 638000000000000000LL)), "2022-9-29 7:13:20.0 off=32400 json=2022-09-29T07:13:20.000");
    CHECK(!DateTime().isValid());
    CHECK_EQ(dateTimeToJsonString(DateTime()), "");
}

TEST_CASE(jobs)
{
    // The other side: takes 3 MB, answers with 2 MB once the sender is done, closes.
    const int listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof addr;
    REQUIRE(::bind(listener, reinterpret_cast<sockaddr *>(&addr), len) == 0 && ::listen(listener, 1) == 0);
    ::getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len);
    const std::string port = std::to_string(ntohs(addr.sin_port));
    std::string up(3000000, '\0'), down(2000000, '\0'), taken;
    for (size_t i = 0; i < up.size(); ++i)
        up[i] = char(i * 7 + i / 251);
    for (size_t i = 0; i < down.size(); ++i)
        down[i] = char(i * 13 + i / 241);
    std::thread server([&] {
        const int fd = ::accept(listener, nullptr, nullptr);
        char block[8192];
        for (ssize_t n; (n = ::recv(fd, block, sizeof block, 0)) > 0;)
            taken.append(block, size_t(n));
        for (size_t at = 0; at < down.size();)
            at += size_t(std::max<ssize_t>(::send(fd, down.data() + at, down.size() - at, MSG_NOSIGNAL), 0));
        ::close(fd);
    });

    Loop &loop = Loop::instance();
    std::string got, why;
    bool sent = false, refused = false;
    int ended = 0;
    startJob([&] {
        JobSocket s;
        sent = s.connect("127.0.0.1", port) && s.send(up);
        s.finishSending();
        char block[5000];
        for (long n; (n = s.receive(block, sizeof block)) > 0;)
            got.append(block, size_t(n));
        ::close(listener);
        refused = !JobSocket().connect("127.0.0.1", port);
        loop.post([&] { ++ended; });
    }, [&](const std::string &) {});
    startJob([] { throw std::runtime_error("out of luck"); }, [&](const std::string &w) { loop.post([&, w] { why = w; ++ended; }); });
    for (int i = 0; i < 1000 && ended < 2; ++i)
        loop.processEvents(20);
    server.join();
    CHECK_EQ(ended, 2);
    CHECK(sent && refused);
    CHECK(taken == up);
    CHECK(got == down);
    CHECK_EQ(why, "out of luck");
}

TEST_CASE(newerRelease)
{
    // What `current` is told when GitHub answers these, and how often it was asked.
    int asked = 0;
    const auto told = [&asked](const std::string &current, int listStatus, const std::string &list, int tagStatus) {
        std::string out = "nothing";
        asked = 0;
        checkRelease(current, [&](const std::string &url, auto done) {
            ++asked;
            if (url == kNewestReleaseUrl)
                done(listStatus, list);
            else if (url == kReleaseByTagUrl + current)
                done(tagStatus, "{}");
        }, [&out](Json news) { out = dumpJson(news); });
        return out;
    };
    const std::string newest = R"([{"tag_name":"v1.0.0-beta.9","html_url":"https://example.com/x"}])";
    CHECK_EQ(told("v1.0.0-beta.7", 200, newest, 200),
             std::string(R"({"current":"v1.0.0-beta.7","newest":"v1.0.0-beta.9","url":"https://github.com/noas-slopware/loom/releases/tag/v1.0.0-beta.9"})"));
    CHECK_EQ(asked, 2);
    CHECK_EQ(told("v1.0.0-beta.9", 200, newest, 200), std::string(R"({"current":"v1.0.0-beta.9","newest":"","url":""})"));
    CHECK_EQ(asked, 1);
    CHECK_EQ(told("v0.0.1", 200, newest, 404), std::string(R"({"current":"v0.0.1","newest":"","url":""})"));   // never released
    CHECK_EQ(told("v1.0.0-beta.7", 200, newest, 403), std::string("nothing"));   // the rate limit
    CHECK_EQ(told("v1.0.0-beta.7", 403, R"({"message":"rate limit"})", 200), std::string("nothing"));
    CHECK_EQ(told("v1.0.0-beta.7", 200, "[]", 200), std::string("nothing"));
    CHECK_EQ(told("", 200, newest, 200), std::string("nothing"));
    CHECK_EQ(told("../../x", 200, newest, 200), std::string("nothing"));
    CHECK_EQ(asked, 0);
}

TEST_CASE(shareComposePages)
{
    CHECK_EQ(loom::share::composeUrl("bluesky", "A & B #1\nhttps://x/?a=1"), "https://bsky.app/intent/compose?text=A%20%26%20B%20%231%0Ahttps%3A%2F%2Fx%2F%3Fa%3D1");
    CHECK_EQ(loom::share::composeUrl("mastodon", "音"), "https://share.joinmastodon.org/#text=%E9%9F%B3");
    CHECK_EQ(loom::share::composeUrl("other", "x"), "");
}

HARNESS_MAIN()
