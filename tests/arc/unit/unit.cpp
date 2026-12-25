// arc-unit: unit checks for arcd's protocol pieces.
//   arc-unit all                                   pure tests (seal/open, HLS, ranges, multipart framing)
//   arc-unit sign <constants> <method> <ctype> <date> <path> <bodyfile>
//                                                  prints the Authorization header arcd would send
//   arc-unit multipart <file> <pk-hex> <sk-hex>   parses mock multipart bytes (fed in odd chunk sizes)
#include "arc/ArtistNames.h"
#include "arc/Config.h"
#include "arc/Downloads.h"
#include "loom/Rows.h"
#include "player/Alsa.h"
#include "player/Dsp.h"
#include "arc/Crypto.h"
#include "arc/History.h"
#include "arc/Hls.h"
#include "arc/Http.h"
#include "arc/Multipart.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/System.h"

#include <alsa/asoundlib.h>
#include <bs2b/bs2b.h>

#include <cmath>
#include <complex>
#include <cstdio>
#include <string>

using namespace arc;
using namespace loom::base;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                       \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }

// A CLOCK_BOOTTIME timer (keypair and grant renewals) fires and reports its remaining time on that clock.
static void testBoottimeTimer()
{
    Loop &loop = Loop::instance();
    Timer t;
    t.setClock(CLOCK_BOOTTIME);
    t.setSingleShot(true);
    int fired = 0;
    t.setCallback([&] {
        ++fired;
        loop.quit();
    });
    t.start(20);
    const int left = t.remainingTime();
    CHECK(left > 0 && left <= 20);
    Timer guard([&] { loop.quit(1); });
    guard.setSingleShot(true);
    guard.start(2000);
    CHECK(loop.run() == 0);
    CHECK(fired == 1);
    CHECK(!t.isActive());
}

static void testCrypto()
{
    auto kp = crypto::boxKeypair();
    const std::string msg = R"({"coreId":"x","ü":"ok"})";
    const Bytes sealed = crypto::seal(msg, kp.pk);
    CHECK(sealed.size() == msg.size() + 48);
    auto opened = crypto::sealOpen(sealed, kp.pk, kp.sk);
    CHECK(opened && *opened == msg);
    auto other = crypto::boxKeypair();
    CHECK(!crypto::sealOpen(sealed, other.pk, other.sk));
    Bytes tampered = sealed;
    tampered[60] ^= 1;
    CHECK(!crypto::sealOpen(tampered, kp.pk, kp.sk));

    // Keypair fields: box(m, pk=cli_pk, sk=srv_sk); the client holds A=srv_pk and B=cli_sk and must
    // find the order that opens (docs/arc-protocol.md 3.1).
    auto srv = crypto::boxKeypair(), cli = crypto::boxKeypair();
    const Bytes field = crypto::boxEasy("0123456789abcdef0123456789abcdef", cli.pk, srv.sk);
    CHECK(crypto::boxOpenEasy(field, srv.pk, cli.sk).has_value());
    CHECK(!crypto::boxOpenEasy(field, cli.sk, srv.pk).has_value());

    CHECK(toHex(crypto::sha1("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    // URL-safe, no padding.
    const std::string ch = crypto::pkceChallenge("2b1a6a8e-6c44-4a64-9d0c-1f1f3c8b3f11");
    CHECK(ch.find('=') == std::string::npos && ch.find('+') == std::string::npos && ch.find('/') == std::string::npos);
    CHECK(ch.size() == 43);
    CHECK(crypto::httpDate(1796977907) == "Fri, 11 Dec 2026 08:31:47 GMT");
    const std::string s = crypto::signingString("GET", "", "", "Fri, 11 Dec 2026 08:31:47 GMT", "/2/arc/discover?refresh=true");
    CHECK(s == "GET\nda39a3ee5e6b4b0d3255bfef95601890afd80709\n\nFri, 11 Dec 2026 08:31:47 GMT\n/2/arc/discover?refresh=true");
    auto z = crypto::gunzip(crypto::gzip("hello hello hello"));
    CHECK(z && *z == "hello hello hello");
}

static void testHls()
{
    const std::string text = "#EXTM3U\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-TARGETDURATION:9.960\n#EXT-X-VERSION:4\n"
                             "#EXT-X-MEDIA-SEQUENCE:0\n#EXT-X-ROONLABS-CACHE-MAX-AGE:3600\n#EXT-X-ROON-MEDIA-FORMAT:ogg/opus\n"
                             "#EXTINF:9.960,\n__PLAYBACK_URI__/abc/00000.opus\n#EXTINF:9.960,\n__PLAYBACK_URI__/abc/00001.opus\n"
                             "#EXTINF:2.500,\n__PLAYBACK_URI__/abc/00002.opus\n#EXT-X-ENDLIST\n";
    const HlsPlaylist pl = parseHls(text, "https://h:1/mobile/1/api/playback/kp/ff");
    CHECK(pl.segments.size() == 3);
    CHECK(pl.mediaFormat == "ogg/opus");
    CHECK(pl.endList);
    CHECK(pl.segments[1].uri == "https://h:1/mobile/1/api/playback/kp/ff/abc/00001.opus");
    CHECK(near(pl.segments[2].start, 19.92));
    CHECK(near(pl.totalDuration(), 22.42));
    CHECK(pl.segmentAt(0) == 0 && pl.segmentAt(9.95) == 0 && pl.segmentAt(9.96) == 1 && pl.segmentAt(21) == 2);
    CHECK(pl.segmentAt(999) == 2);
    CHECK(substitutePlaybackUri("a__PLAYBACK_URI__b__PLAYBACK_URI__", "X") == "aXbX");
    // CRLF and no trailing newline
    const HlsPlaylist p2 = parseHls("#EXTM3U\r\n#EXTINF:10.000,\r\n__PLAYBACK_URI__/t/00000.ogg", "u");
    CHECK(p2.segments.size() == 1 && p2.segments[0].uri == "u/t/00000.ogg" && near(p2.segments[0].duration, 10));
}

static void testRanges()
{
    PlayRanges r;
    for (double t = 0; t <= 38.75; t += 0.25)
        r.playedTo(t);
    r.jumpTo(283.606);
    r.playedTo(288.606);
    auto v = r.ranges();
    CHECK(v.size() == 2);
    CHECK(near(v[0].start, 0) && near(v[0].end, 38.75));
    CHECK(near(v[1].start, 283.606) && near(v[1].end, 288.606));
    CHECK(near(r.playedSeconds(), 43.75));
    const Json j = r.toJson();
    CHECK(j.size() == 2 && near(j[1]["start"].get<double>(), 283.606));

    // Seeking back over heard audio does not count it twice.
    PlayRanges b;
    b.playedTo(0);
    b.playedTo(20);
    b.jumpTo(10);
    b.playedTo(30);
    CHECK(near(b.playedSeconds(), 30));
    CHECK(b.ranges().size() == 1);

    // A jump with nothing heard in between leaves no empty range.
    PlayRanges c;
    c.jumpTo(5);
    c.jumpTo(50);
    c.playedTo(60);
    CHECK(c.ranges().size() == 1 && near(c.playedSeconds(), 10));

    CHECK(countsAsPlay(31, 600));
    CHECK(countsAsPlay(5, 12));
    CHECK(!countsAsPlay(30, 600));
    CHECK(!countsAsPlay(3, 12));
}

static void testMultipartFraming()
{
    const std::string b = "0123456789abcdef0123456789abcdef";
    std::string bytes = "--" + b;
    auto part = [&](const std::string &type, const std::string &id, const std::string &body) {
        bytes += "\r\nX-Roonlabs-Fragment-Type: " + type;
        if (!id.empty())
            bytes += "\r\nX-Roonlabs-Fragment-Id: " + id;
        bytes += "\r\nContent-Encoding: gzip\r\n\r\n" + body + "\r\n--" + b;
    };
    part("object.album", "47:9:1", std::string("\x00\r\n-\r\n--0123", 12));   // binary, near-boundary bytes
    part("Empty", "", "");
    part("page.album.info", "", "{}");
    bytes += "--";
    for (size_t chunk : {size_t(1), size_t(3), size_t(7), size_t(64), bytes.size()}) {
        MultipartParser p(MultipartParser::boundaryFrom("Multipart/Related; boundary=" + b));
        std::vector<MultipartPart> parts;
        p.onPart = [&](MultipartPart &x) { parts.push_back(x); };
        for (size_t i = 0; i < bytes.size(); i += chunk)
            CHECK(p.feed(std::string_view(bytes).substr(i, chunk)));
        CHECK(p.done());   // no chunk terminator, no close: the closing boundary alone ends it
        CHECK(parts.size() == 3);
        if (parts.size() == 3) {
            CHECK(parts[0].header("x-roonlabs-fragment-type") == "object.album");
            CHECK(parts[0].header("x-roonlabs-fragment-id") == "47:9:1");
            CHECK(parts[0].body == std::string("\x00\r\n-\r\n--0123", 12));
            CHECK(parts[1].header("x-roonlabs-fragment-type") == "Empty" && parts[1].body.empty());
            CHECK(parts[2].body == "{}");
        }
    }
    // Empty page: "--b--".
    MultipartParser e(b);
    int n = 0;
    e.onPart = [&](MultipartPart &) { ++n; };
    CHECK(e.feed("--" + b + "--") && e.done() && n == 0);
    // Not multipart at all.
    MultipartParser bad(b);
    CHECK(!bad.feed("HTTP garbage that is long enough to hold a boundary"));
    CHECK(http::normalizeEndpoint("https://[[::1]]:50000/mobile/1/api") == "https://[::1]:50000/mobile/1/api");
    CHECK(http::normalizeEndpoint("https://fe80::1:50000/mobile/1/api") == "https://[fe80::1]:50000/mobile/1/api");
    CHECK(http::normalizeEndpoint("https://10.0.0.2:50000/mobile/1/api/") == "https://10.0.0.2:50000/mobile/1/api");
    CHECK(http::pathAndQuery("https://h:1/2/arc/x?refresh=true") == "/2/arc/x?refresh=true");
}

// ETDP framing (docs/arc-protocol.md 16.3): fed in odd pieces; protocol errors are refused.
static void testEtdp()
{
    auto pkt = [](const char *type, const std::string &payload) {
        std::string p(type, 4);
        const uint32_t n = uint32_t(payload.size());
        p += char(n >> 24);
        p += char(n >> 16);
        p += char(n >> 8);
        p += char(n);
        return p + payload;
    };
    const std::string meta = R"({"track_id":1,"quality":"Original","file_extension":".flac"})";
    std::string data1(1048576, 'a'), data2(12345, 'b');
    const std::string stream = pkt("meta", meta) + pkt("data", data1) + pkt("data", data2) + pkt("end ", "");
    for (size_t step : {1u, 7u, 4096u, 1u << 20, 3u << 20}) {
        EtdpParser p;
        std::string gotMeta, gotData;
        int ends = 0;
        bool ok = true;
        for (size_t i = 0; i < stream.size() && ok; i += step)
            ok = p.feed(std::string_view(stream).substr(i, step), [&](EtdpParser::Kind k, std::string_view pl) {
                if (k == EtdpParser::Kind::Meta)
                    gotMeta = pl;
                else if (k == EtdpParser::Kind::Data)
                    gotData += pl;
                else
                    ++ends;
                return true;
            });
        CHECK(ok && p.ended() && ends == 1 && gotMeta == meta && gotData == data1 + data2);
    }
    auto refuses = [](const std::string &bytes) {
        EtdpParser p;
        return !p.feed(bytes, [](EtdpParser::Kind, std::string_view) { return true; });
    };
    CHECK(refuses(pkt("data", "x")));                              // data before meta
    CHECK(refuses(pkt("meta", "{}") + pkt("meta", "{}")));        // a second meta
    CHECK(refuses(pkt("meta", "{}") + pkt("junk", "")));          // unknown type
    CHECK(refuses(pkt("meta", "{}") + pkt("end ", "") + "x"));   // bytes after end
    EtdpParser cut;   // a stream that stops without "end ": incomplete
    CHECK(cut.feed(pkt("meta", "{}") + pkt("data", "abc"), [](EtdpParser::Kind, std::string_view) { return true; }) && !cut.ended());
}

// |H(e^jw)| in dB of a cascade at frequency f.
static double responseDb(const std::vector<player::BiquadCoef> &secs, double f, double fs)
{
    const std::complex<double> z = std::polar(1.0, -2 * M_PI * f / fs);
    std::complex<double> h = 1;
    for (const auto &c : secs)
        h *= (c.b0 + c.b1 * z + c.b2 * z * z) / (1.0 + c.a1 * z + c.a2 * z * z);
    return 20 * std::log10(std::abs(h));
}

// MUSE maths (docs/arc-protocol.md 19.3): filters at the stream rate, headroom, volume leveling, the chain itself.
static void testDsp()
{
    using namespace arc::player;
    auto band = [](const char *t, double f, double g, double q, int slope = 6) {
        return Json {{"type", t}, {"is_enabled", true}, {"frequency", f}, {"gain_db", g}, {"q", q}, {"slope", slope}};
    };
    for (double fs : {44100.0, 96000.0}) {
        CHECK(std::fabs(responseDb(designBand(band("peak_dip", 1000, 6, 1), fs), 1000, fs) - 6) < 1e-9);
        CHECK(std::fabs(responseDb(designBand(band("peak_dip", 1000, -9, 2), fs), 1000, fs) + 9) < 1e-9);
        CHECK(std::fabs(responseDb(designBand(band("low_shelf", 100, 5, 0.71), fs), 1, fs) - 5) < 0.01);
        CHECK(std::fabs(responseDb(designBand(band("high_shelf", 6000, -4, 0.71), fs), fs / 2 - 1, fs) + 4) < 0.05);
        CHECK(responseDb(designBand(band("band_stop", 6000, 0, 8), fs), 6000, fs) < -100);
        CHECK(std::fabs(responseDb(designBand(band("band_pass", 1000, 0, 0.5), fs), 1000, fs)) < 1e-9);
        for (int slope : {6, 12, 18, 24, 36}) {
            const auto lp = designBand(band("low_pass", 2000, 0, 1, slope), fs);
            const auto hp = designBand(band("high_pass", 2000, 0, 1, slope), fs);
            CHECK(int(lp.size()) == (slope / 6 + 1) / 2);
            CHECK(std::fabs(responseDb(lp, 2000, fs) + 3.0103) < 0.01);   // Butterworth: -3 dB at the corner
            CHECK(std::fabs(responseDb(hp, 2000, fs) + 3.0103) < 0.01);
            CHECK(std::fabs(responseDb(lp, 20, fs)) < 0.01);
        }
    }
    CHECK(designBand(Json {{"type", "peak_dip"}, {"is_enabled", false}, {"frequency", 1000}}, 44100).empty());

    Json s = dspDefaults();
    CHECK(!dspAnyEnabled(s) && headroomFor(s) == 0);
    s["parametric_eq"]["is_enabled"] = true;
    s["parametric_eq"]["bands"][2]["gain_db"] = 5.0;
    s["parametric_eq"]["gain_db"] = -2.0;
    CHECK(near(headroomFor(s), 3.0));   // max(3, 5 - 2)
    s["parametric_eq"]["bands"][2]["gain_db"] = 8.0;
    CHECK(near(headroomFor(s), 6.0));
    Json x = dspDefaults();
    x["crossfeed"]["is_enabled"] = true;
    CHECK(near(headroomFor(x), 0.5));
    x["headroom_management"] = {{"mode", "manual"}, {"manual_gain_db", -6.0}};
    CHECK(near(headroomFor(x), 6.0));
    x["headroom_management"]["mode"] = "off";
    CHECK(headroomFor(x) == 0);
    // null values are the block's defaults (what the cloud sends for unset fields)
    Json n = dspWithDefaults(Json {{"crossfeed", {{"is_enabled", true}, {"frequency", nullptr}}}, {"volume_leveling", nullptr}});
    CHECK(near(jdouble(n["crossfeed"], "frequency"), 700) && jbool(n["crossfeed"], "is_enabled") && jstr(n["volume_leveling"], "mode") == "auto");

    Json vl = dspDefaults();
    vl["volume_leveling"]["is_enabled"] = true;
    bool unknown = true;
    CHECK(near(levelingGain(vl, Json {{"trackGainDb", -6.0}, {"trackPeakDb", -1.0}}, false, &unknown), 1.0) && !unknown);   // +3 limited by the peak
    CHECK(near(levelingGain(vl, Json {{"trackGainDb", -12.0}, {"trackPeakDb", -1.0}}, false, nullptr), -3.0));
    CHECK(near(levelingGain(vl, Json {{"trackGainDb", -12.0}, {"albumGainDb", -10.0}, {"albumPeakDb", -0.5}}, true, nullptr), -1.0));
    CHECK(near(levelingGain(vl, Json::object(), false, &unknown), -5.0) && unknown);

    // The chain: nothing on is no chain at all (bit-perfect); crossfeed equals libbs2b on the same doubles.
    DspPlan off;
    off.settings = dspDefaults();
    CHECK(!DspChain::create(off, {44100, 2}, "flac", 16));
    DspPlan xf;
    xf.settings = dspDefaults();
    xf.settings["crossfeed"]["is_enabled"] = true;
    xf.active = true;
    xf.headroomDb = 0.5;
    auto chain = DspChain::create(xf, {44100, 2}, "flac", 16);
    CHECK(chain && chain->outFormat() == (PcmFormat {44100, 2}));
    std::vector<float> in(2 * 4410), out;
    for (size_t i = 0; i < 4410; ++i) {
        in[2 * i] = float(0.5 * std::sin(i * 0.05));
        in[2 * i + 1] = float(0.25 * std::sin(i * 0.013));
    }
    chain->process(in, out);
    std::vector<double> ref(in.begin(), in.end());
    const double g = std::pow(10.0, -0.5 / 20);
    for (auto &v : ref)
        v *= g;
    t_bs2bdp b = bs2b_open();
    bs2b_set_srate(b, 44100);
    bs2b_set_level_fcut(b, 700);
    bs2b_set_level_feed(b, 60);
    bs2b_cross_feed_d(b, ref.data(), 4410);
    bs2b_close(b);
    double worst = 0;
    for (size_t i = 0; i < out.size(); ++i)
        worst = std::max(worst, std::fabs(double(out[i]) - double(float(ref[i]))));
    CHECK(out.size() == in.size() && worst == 0);
    // Balance (attenuation) and mono.
    DspPlan bal;
    bal.settings = dspDefaults();
    bal.settings["balance"] = {{"is_enabled", true}, {"channel_gain_db", {-6.0, 0.0}}, {"mono_mode", false}};
    bal.active = true;
    auto bc = DspChain::create(bal, {44100, 2}, "flac", 16);
    bc->process(in, out);
    CHECK(std::fabs(out[2] - float(in[2] * std::pow(10.0, -6.0 / 20))) < 1e-7 && out[3] == in[3]);
    bal.settings["balance"]["mono_mode"] = true;
    auto mc = DspChain::create(bal, {44100, 2}, "flac", 16);
    mc->process(in, out);
    // the mono mix on both outputs, the left one still 6 dB down (balance applies to the duplicated mix)
    CHECK(out.size() == in.size() && std::fabs(out[10] - out[11] * std::pow(10.0, -6.0 / 20)) < 1e-7);
    bal.settings["balance"]["channel_gain_db"] = {0.0, 0.0};
    auto mc2 = DspChain::create(bal, {44100, 2}, "flac", 16);
    mc2->process(in, out);
    CHECK(out[10] == out[11] && std::fabs(out[10] - float((double(in[10]) + double(in[11])) / 2)) < 1e-7);
    // Sample rate conversion: fixed 48 kHz.
    DspPlan src;
    src.settings = dspDefaults();
    src.settings["sample_rate_conversion"] = {{"mode", "fixed_rate"}, {"sample_rate", 48000}, {"filter", "linear_phase_smooth"}};
    src.active = true;
    auto sc = DspChain::create(src, {44100, 2}, "flac", 16);
    CHECK(sc && sc->outFormat().rate == 48000);
    size_t frames = 0;
    for (int i = 0; i < 10; ++i) {
        sc->process(in, out);
        frames += out.size() / 2;
    }
    sc->drain(out);
    frames += out.size() / 2;
    CHECK(std::llabs(int64_t(frames) - int64_t(44100 * 48000 / 44100)) <= 2);
    // A DXD source with compatibility mode and a 192 kHz output: down to 176.4 kHz.
    auto dxd = DspChain::create(off, {352800, 2}, "flac", 24);
    CHECK(dxd && dxd->outFormat().rate == 176400);
}

static int cmdSign(int argc, char **argv)
{
    if (argc < 8)
        return 64;
    auto c = loadConstants(argv[2]);
    if (!c)
        return 2;
    const auto body = readFile(argv[7]);
    const std::string toSign = crypto::signingString(argv[3], body ? *body : "", argv[4], argv[5], argv[6]);
    std::printf("%s\n", crypto::authorization(c->keyId, "", c->signKey, toSign).c_str());
    return 0;
}

static int cmdMultipart(int argc, char **argv)
{
    if (argc < 5)
        return 64;
    const auto data = readFile(argv[2]);
    const Bytes pk = fromHex(argv[3]), sk = fromHex(argv[4]);
    if (!data)
        return 2;
    // File layout: boundary line, then the raw stream.
    const size_t nl = data->find('\n');
    const std::string boundary = data->substr(0, nl);
    const std::string stream = data->substr(nl + 1);
    int parts = 0, json = 0;
    MultipartParser p(boundary);
    p.onPart = [&](MultipartPart &x) {
        ++parts;
        if (x.header("content-type").starts_with("application/json") && !x.body.empty()) {
            auto o = crypto::sealOpen(x.body, pk, sk);
            CHECK(o.has_value());
            auto z = o ? crypto::gunzip(*o) : std::nullopt;
            CHECK(z.has_value());
            bool ok = false;
            if (z)
                parseJson(*z, &ok);
            CHECK(ok);
            json += ok ? 1 : 0;
        }
    };
    size_t i = 0, step = 1;
    while (i < stream.size()) {
        CHECK(p.feed(std::string_view(stream).substr(i, step)));
        i += step;
        step = step * 3 % 4093 + 1;
    }
    CHECK(p.done());
    std::printf("%d %d\n", parts, json);
    return g_failures ? 1 : 0;
}

// What Loom's frontends get for the Core's image URIs, links and dates.
static void testAlsa()
{
    using namespace arc::player;
    using enum AlsaFormat;
    // Integers: every bit arrives, in the device's own layout, and one channel plays on both.
    const PcmFormat s16 {44100, 2, Sample::Int, 16}, s24 {96000, 2, Sample::Int, 24}, mono {48000, 1, Sample::Int, 24};
    const int32_t in[2] = {int32_t(0x81234500), 0x7fffff00};
    AlsaConverter conv;
    const auto bytes = [&](const void *src, const PcmFormat &f, AlsaFormat to, int channels = 2) {
        std::vector<uint8_t> out(size_t(channels * alsaBytes(to)));
        conv.run(src, 1, f, to, alsaChannels(f.channels, channels, {}), out.data());
        return out;
    };
    CHECK((bytes(in, s24, S24in3) == std::vector<uint8_t> {0x45, 0x23, 0x81, 0xff, 0xff, 0x7f}));
    CHECK((bytes(in, s24, S32) == std::vector<uint8_t> {0, 0x45, 0x23, 0x81, 0, 0xff, 0xff, 0x7f}));
    CHECK((bytes(in, s24, S24in4) == std::vector<uint8_t> {0x45, 0x23, 0x81, 0xff, 0xff, 0xff, 0x7f, 0}));
    CHECK((bytes(in, s24, S24in3, 4) == std::vector<uint8_t> {0x45, 0x23, 0x81, 0xff, 0xff, 0x7f, 0, 0, 0, 0, 0, 0}));
    CHECK((bytes(in, mono, S24in3) == std::vector<uint8_t> {0x45, 0x23, 0x81, 0x45, 0x23, 0x81}));
    const int32_t cd[2] = {int32_t(0x80010000), 0x12340000};
    CHECK((bytes(cd, s16, S16) == std::vector<uint8_t> {0x01, 0x80, 0x34, 0x12}));
    CHECK((bytes(cd, s16, S24in3) == std::vector<uint8_t> {0, 0x01, 0x80, 0, 0x34, 0x12}));
    // The device's own order of channels, when it tells one.
    const std::vector<unsigned> alsa51 {SND_CHMAP_FL, SND_CHMAP_FR, SND_CHMAP_RL, SND_CHMAP_RR, SND_CHMAP_FC, SND_CHMAP_LFE};
    CHECK((alsaChannels(6, 6, alsa51) == std::vector<int> {0, 1, 4, 5, 2, 3}));
    CHECK((alsaChannels(6, 6, {}) == std::vector<int> {0, 1, 2, 3, 4, 5}));
    CHECK((alsaChannels(1, 4, {}) == std::vector<int> {0, 0, -1, -1}) && alsaChannels(1, 1, {}) == std::vector<int> {0});
    // Float: 24 bits exactly, full scale doesn't wrap.
    const float fl[2] = {1.0f, float(-1.0 + 1.0 / 8388608.0)};
    CHECK((bytes(fl, {96000, 2}, S24in3) == std::vector<uint8_t> {0xff, 0xff, 0x7f, 0x01, 0, 0x80}));
    CHECK((bytes(fl, {96000, 2}, S32) == std::vector<uint8_t> {0xff, 0xff, 0xff, 0x7f, 0, 0x01, 0, 0x80}));
    // Cut to 16 bits: dithered, so a level between two steps comes out as their mix.
    const float between[2] = {1000.25f / 32768.0f, 0};
    double sum = 0;
    for (int i = 0; i < 20000; ++i) {
        const auto b = bytes(between, {48000, 2}, S16);
        sum += int16_t(b[0] | b[1] << 8);
    }
    CHECK(std::fabs(sum / 20000 - 1000.25) < 0.05);
    CHECK(alsaFormatsFor(s16).front() == S16 && alsaFormatsFor(s24).front() == S24in3 && alsaFormatsFor(s24).back() == S16);
    CHECK((alsaFormatsFor({44100, 2, Sample::Int, 32}).front() == S32 && alsaFormatsFor({44100, 2}).front() == S32));
    // The slider of a hardware control: its ends, there and back, and finer at the top than plain dB.
    for (const auto &[min, max] : {std::pair {-6400L, 0L}, std::pair {-12750L, 0L}, std::pair {-2000L, 400L}, std::pair {-9999999L, 0L}}) {
        CHECK(near(AlsaMixer::sliderOf(min, min, max), 0) && near(AlsaMixer::sliderOf(max, min, max), 1));
        CHECK(AlsaMixer::dbOf(0, min, max) == min && AlsaMixer::dbOf(1, min, max) == max);
        for (int p = 5; p <= 100; p += 5)
            CHECK(std::lround(AlsaMixer::sliderOf(AlsaMixer::dbOf(p / 100.0, min, max), min, max) * 100) == p);
    }
    CHECK(AlsaMixer::dbOf(0.5, -6400, 0) > -3200);
}

static void testLoomRows()
{
    using namespace arc::loomapi;
    const Json nulls = {{"a", nullptr}, {"b", ""}, {"c", "x"}};
    CHECK(textOr(nulls, "a", "d") == "d" && textOr(nulls, "b", "d") == "d" && textOr(nulls, "c", "d") == "x" && textOr(nulls, "e", "d") == "d");
    const std::string key = imageKey("api:image/umlaaaaa.__ROON_IMAGE_SIZE__.jpg");
    CHECK(imageUriOf(key) == "api:image/umlaaaaa.__ROON_IMAGE_SIZE__.jpg");
    CHECK(imageKey("https://192.0.2.7:9330/mobile/1/api/image/umlaaaaa.__ROON_IMAGE_SIZE__.jpg") == key);   // away from home
    CHECK(imageKey("https://example.org/a.jpg") == "https://example.org/a.jpg");
    CHECK(imageKey("http://example.org/a.jpg") == "https://example.org/a.jpg" && imageKey("file:///a.jpg").empty() && imageKey(Json()).empty());
    CHECK(imageUriOf("not a key").empty() && imageUriOf("").empty());

    const std::string line = "[[94:9:1014|Mina Alder]] feat. [[122:9:565363|Juno]] & [[x|y]]";
    CHECK(withoutLinks(line) == "Mina Alder feat. Juno & [[x|y]]");
    CHECK(markdownLinks(line) == "[Mina Alder](94:9:1014) feat. [Juno](122:9:565363) & [[x|y]]");
    CHECK(linkParts(line) == Json::parse(R"([{"key":"94:9:1014","oid":"94:9:1014","name":"Mina Alder"},{"name":" feat. "},
                                             {"key":"122:9:565363","oid":"122:9:565363","name":"Juno"},{"name":" & [[x|y]]"}])"));
    CHECK(linkParts("Various Artists") == Json::parse(R"([{"name":"Various Artists"}])"));
    CHECK(withoutLinks("[[94:9:1014|open") == "[[94:9:1014|open");
    const std::string text = "[[94:9:1|A]] wrote [[116:9:2|B]] on [[47:9:3|C]], says [[94:9:1|A]].";
    CHECK(mentions(text, false) == Json::parse(R"([{"kind":"artist","key":"94:9:1","name":"A"},{"kind":"album","key":"47:9:3","name":"C"}])"));
    CHECK(mentions(text, true).size() == 3);

    CHECK(dateWords("20260909") == "9 September 2026" && dateWords("202609") == "September 2026" && dateWords("2026") == "2026");
    CHECK(dateWords(Json()).empty() && dateWords("20260000") == "2026" && dateWords("20261399") == "2026");
}

static void testArtistNames()
{
    using N = ArtistNames::Names;
    const N nana{"山田花子", {"Hanako Yamada", "야마다 하나코"}}, cam{"鈴木太郎", {"Taro Suzuki"}}, jiro{"佐藤次郎", {"Jiro Sato"}};
    CHECK(ArtistNames::rename("Taro Suzuki / Hanako Yamada", {cam, nana}) == "鈴木太郎 / 山田花子");
    CHECK(ArtistNames::rename("야마다 하나코", {nana}) == "山田花子");
    CHECK(ArtistNames::rename("Mori(Hanako Yamada)", {nana}) == "Mori(山田花子)");
    CHECK(ArtistNames::rename("The Gardeners", {nana}) == "The Gardeners");                          // a unit's own name
    CHECK(ArtistNames::rename("Duo feat. Sato Jiro", {jiro}) == "Duo feat. Sato Jiro");
    CHECK(ArtistNames::rename("Hanako Yamadas", {nana}) == "Hanako Yamadas" && ArtistNames::rename("xHanako Yamada", {nana}) == "xHanako Yamada");
    CHECK(ArtistNames::rename("山田花子 (Hanako Yamada)", {nana}) == "山田花子 (Hanako Yamada)");
    CHECK(ArtistNames::rename("Ann & Ann Lee", {N{"안", {"Ann"}}, N{"안리", {"Ann Lee"}}}) == "안 & 안리");
    CHECK(ArtistNames::rename("Rin", {N{"凛", {"Rin"}}, N{"鈴", {"Rin"}}}) == "Rin");       // two of that name: no guess

    ArtistNames names;
    const std::vector<std::string> on = {"en", "ja"};
    Json v = Json::parse(R"({"items":[{"albumArtist":"Hanako Yamada","mainArtists":[{"artistId":"94:9:1","name":"山田花子"}]},
                                      {"albumArtist":"Juno","mainArtists":[{"artistId":"94:9:2","name":"Juno"}]}],
                             "albumArtistWithLinks":"[[94:9:1|Hanako Yamada]] & [[94:9:3|Hanako Yamada]]"})");
    CHECK((names.unknown(v, on) == std::set<std::string>{"94:9:1", "94:9:3"}));
    names.learn(on, "94:9:1", nana);
    names.learn(on, "94:9:3", {});
    CHECK(names.unknown(v, on).empty() && !names.unknown(v, {"ja", "en"}).empty());
    names.apply(v, on);
    CHECK(v["items"][0]["albumArtist"] == "山田花子" && v["items"][1]["albumArtist"] == "Juno");
    CHECK(v["albumArtistWithLinks"] == "[[94:9:1|山田花子]] & [[94:9:3|Hanako Yamada]]");
}

int main(int argc, char **argv)
{
    if (!crypto::init())
        return 1;
    const std::string cmd = argc > 1 ? argv[1] : "all";
    if (cmd == "sign")
        return cmdSign(argc, argv);
    if (cmd == "multipart")
        return cmdMultipart(argc, argv);
    testCrypto();
    testHls();
    testRanges();
    testMultipartFraming();
    testBoottimeTimer();
    testEtdp();
    testDsp();
    testAlsa();
    testLoomRows();
    testArtistNames();
    if (g_failures) {
        std::fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("arc-unit: all passed\n");
    return 0;
}
