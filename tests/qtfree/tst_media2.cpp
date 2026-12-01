// Parity round 3, agent I (offline): export naming (ExportNaming2), the export cover (ExportCover2), DSF / DSDIFF /
// Wave64 facts and signatures against Roon's own libroonmedia (data/media/roon-tags.txt), the picture Roon's writer
// embeds, and the internet discovery answer (RoonDiscovery2).
#include "Harness.h"

#include "daemon2/live/ExportCover2.h"
#include "daemon2/live/ExportNaming2.h"
#include "daemon2/live/RoonDiscovery2.h"
#include "daemon2/live/RoonMedia2.h"

#include "base/Strings.h"

#include <taglib/attachedpictureframe.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/xiphcomment.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <unistd.h>

using namespace loom::daemon2::media;
using loom::base::Bytes;

namespace {

const std::string kMedia = std::string(LOOM_TEST_DATA) + "/media/";

Bytes readFile(const std::string &p)
{
    std::ifstream f(p, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

std::string tmpCopy(const std::string &name)
{
    const std::string dir = std::filesystem::temp_directory_path() / ("loom-media2-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const std::string to = dir + "/" + name;
    std::filesystem::copy_file(kMedia + name, to, std::filesystem::copy_options::overwrite_existing);
    return to;
}

} // namespace

// ExportTrack._ComputeOutputPath: only the file's own tags (as MusicTags reads them), the album's Version, MQA, the
// served path's extension. The preview (exportInfo) and the export (exportRun) both name files with this.
TEST_CASE(exportNameFromFileTags)
{
    const TagPairs tags{{"TITLE", "Song One"}, {"ALBUM", "The Album"}, {"ALBUMARTIST", "Album Person"}, {"ARTIST", "Some Artist"},
                        {"TRACKNUMBER", "3"}, {"DISCNUMBER", "1/2"}};
    const ExportName n = exportName(tags, "Deluxe", false, exportSourcePath("/export/track/5321.flac", ""));
    CHECK_EQ(n.dir, std::string("Album Person/The Album (Deluxe)"));
    CHECK_EQ(n.file, std::string("1-03 Song One.flac"));
    CHECK_EQ(exportJoin(n.dir, n.file), std::string("Album Person/The Album (Deluxe)/1-03 Song One.flac"));
    // No album artist: the artist; MQA; the HTTP path wins over the file path.
    const ExportName m = exportName({{"TITLE", "T"}, {"ARTIST", "A"}, {"TRACKNUMBER", "7/9"}}, "", true, exportSourcePath("/h/x.m4a", "/f/y.flac"));
    CHECK_EQ(exportJoin(m.dir, m.file), std::string("A/Unknown Album/07 T.mqa.m4a"));
    // Untagged: Roon's "Unknown" names, track 00 (not the library's names).
    const ExportName u = exportName({}, "", false, "/x/y.flac");
    CHECK_EQ(exportJoin(u.dir, u.file), std::string("Unknown Artist/Unknown Album/00 Unknown Title.flac"));
    CHECK(!u.title.has_value());
    // CleanPathComponent runs before the NFC step: an NFD combining accent is not a letter, so it becomes "_" like ":" and "?".
    const ExportName d = exportName({{"TITLE", "Café: Live?"}, {"ALBUMARTIST", "X/Y"}, {"ALBUM", "B"}, {"TRACKNUMBER", "1"}}, "", false, "/a.flac");
    CHECK_EQ(exportJoin(d.dir, d.file), std::string("X_Y/B/01 Cafe__ Live_.flac"));
}

// libimagescaler's scale() (Pillow-SIMD Lanczos on RGBA), byte for byte: what Roon's own library gave for this pattern.
TEST_CASE(resampleMatchesRoonScaler)
{
    Bitmap in;
    in.width = 6;
    in.height = 4;
    in.channels = 4;
    for (size_t i = 0; i < 6 * 4 * 4; ++i)
        in.px.push_back(uint8_t((i * 37 + 11) & 0xff));
    const Bitmap out = resampleRgba(in, 6, 7);
    std::string hex;
    for (uint8_t b : out.px)
        hex += std::format("{:02x}", b);
    CHECK_EQ(hex, std::string("011e4368b3d8fd0421466bb6dbff0024496eb9deff02274c235f84a96c91b6266287ac6f94b940658aaf7297bc43688d75a7ccf1193e6378aacff41c41"
                              "6688add2f71f44698bb0d5e46489ae53789de7678cb1567ba0456a8fb4597ea3486d92f621466b8db2d7f924496e90b5da02274c7193b8dd052a4f"
                              "a3698eb33a5f84a66c91b63d62874a6f94b940658a4d72975faacff400183d62add2f7001b408bb0d5fa001e438eb3d8"));
}

// ExportTrack.Spin's image block: untouched without a stated size or with the same aspect; stretched to the stated aspect
// and saved as Imagoo's JPEG otherwise (the expected files are what Roon's own libjpegdds + libimagescaler produced);
// no cover when the bytes don't decode.
TEST_CASE(exportCoverAsRoon)
{
    const Bytes rgba = readFile(kMedia + "cover_rgba.png"), rgb = readFile(kMedia + "cover_rgb.png");
    CHECK(exportCover(rgba, std::nullopt, std::nullopt) == std::optional<Bytes>(rgba));
    CHECK(exportCover(rgba, 400, 300) == std::optional<Bytes>(rgba));       // 4:3 like the 40x30 bitmap
    CHECK(exportCover(rgba, 4000, 3001) == std::optional<Bytes>(rgba));     // within 0.001
    const auto square = exportCover(rgba, 40, 40);                           // 40x30 RGBA stated square: 30x30, alpha 0 black
    REQUIRE(square.has_value());
    CHECK(*square == readFile(kMedia + "cover_rgba_40x40.jpg"));
    const auto tall = exportCover(rgb, 30, 40);                              // 40x30 RGB stated 3:4: 30x40
    REQUIRE(tall.has_value());
    CHECK(*tall == readFile(kMedia + "cover_rgb_30x40.jpg"));
    const auto dims = decodeImage(*tall);
    REQUIRE(dims.has_value());
    CHECK_EQ(dims->width, 30);
    CHECK_EQ(dims->height, 40);
    CHECK(!exportCover(Bytes("not an image"), 1, 2).has_value());
    CHECK(exportCover(Bytes("not an image"), std::nullopt, std::nullopt) == std::optional<Bytes>(Bytes("not an image")));
    // Decoders: GIF as RGB, PNG with alpha as RGBA, JPEG as RGB.
    CHECK_EQ(decodeImage(readFile(kMedia + "cover.gif"))->channels, 3);
    CHECK_EQ(decodeImage(rgba)->channels, 4);
    CHECK_EQ(decodeImage(readFile(kMedia + "cover.jpg"))->channels, 3);
    // Original-Size
    int w = 0, h = 0;
    CHECK(parseOriginalSize(" 1200x900 ", w, h));
    CHECK_EQ(w, 1200);
    CHECK_EQ(h, 900);
    CHECK(!parseOriginalSize("1200", w, h));
    CHECK(!parseOriginalSize("1x2x3", w, h));
}

// The picture soom_update_tags writes (checked against what Roon's writer put in files): FLAC: type Other, no MIME, no
// description, sizes 0; ID3: front cover, the sniffed MIME type, Latin-1, no description; an unknown image fails an
// ID3 write but not a FLAC one.
TEST_CASE(embeddedPictureAsRoonWrites)
{
    const Bytes gif = readFile(kMedia + "cover.gif");
    const std::string flac = tmpCopy("s.flac");
    REQUIRE(writeTags(flac, {{"TITLE", "x"}}, &gif));
    {
        TagLib::FLAC::File f(flac.c_str());
        REQUIRE(f.pictureList().size() == 1);
        const TagLib::FLAC::Picture *p = f.pictureList().front();
        CHECK_EQ(int(p->type()), int(TagLib::FLAC::Picture::Other));
        CHECK(p->mimeType().isEmpty());
        CHECK(p->description().isEmpty());
        CHECK_EQ(p->width(), 0);
        CHECK_EQ(p->height(), 0);
        CHECK_EQ(p->colorDepth(), 0);
        CHECK_EQ(p->numColors(), 0);
        CHECK_EQ(int(p->data().size()), int(gif.size()));
    }
    {
        // The block order Roon's writer leaves: STREAMINFO, PICTURE, then the rest.
        const Bytes raw = readFile(flac);
        REQUIRE(raw.size() > 50 && raw.starts_with("fLaC"));
        CHECK_EQ(uint8_t(raw[4]) & 0x7f, 0);
        const size_t second = 8 + ((size_t(uint8_t(raw[5])) << 16) | (size_t(uint8_t(raw[6])) << 8) | uint8_t(raw[7]));
        CHECK_EQ(uint8_t(raw[second]) & 0x7f, 6);
        TagLib::FLAC::File again(flac.c_str());
        CHECK(again.isValid());
        CHECK_EQ(again.xiphComment()->title().to8Bit(true), std::string("x"));
    }
    const Bytes junk("not an image");
    CHECK(writeTags(flac, {{"TITLE", "y"}}, &junk));
    const std::string mp3 = tmpCopy("s.mp3");
    REQUIRE(writeTags(mp3, {{"TITLE", "x"}}, &gif));
    {
        TagLib::MPEG::File f(mp3.c_str());
        const auto frames = f.ID3v2Tag()->frameListMap()["APIC"];
        REQUIRE(frames.size() == 1);
        const auto *p = dynamic_cast<const TagLib::ID3v2::AttachedPictureFrame *>(frames.front());
        REQUIRE(p != nullptr);
        CHECK_EQ(p->mimeType().to8Bit(), std::string("image/gif"));
        CHECK_EQ(int(p->type()), int(TagLib::ID3v2::AttachedPictureFrame::FrontCover));
        CHECK(p->description().isEmpty());
        CHECK_EQ(int(p->textEncoding()), int(TagLib::String::Latin1));
    }
    CHECK(!writeTags(mp3, {{"TITLE", "y"}}, &junk));
    std::filesystem::remove_all(std::filesystem::path(flac).parent_path());
}

// RoonDiscovery2: the query Roon's DiscoveryService proxy posts and the answer's shape (QueryResponse / Device / Service).
TEST_CASE(internetDiscoveryWire)
{
    using namespace loom::daemon2::discovery;
    CHECK_EQ(queryBody({"com.roonlabs.roonbridge.tcp"}, {"addr:__ADDR__"}),
             std::string(R"({"domains":["addr:__ADDR__"],"serviceIds":["com.roonlabs.roonbridge.tcp"]})"));
    ::unsetenv("LOOM_DISCOVERY_URL");
    CHECK_EQ(queryUrl(), std::string("https://discovery.roonlabs.net/1/query"));
    ::setenv("LOOM_DISCOVERY_URL", "http://127.0.0.1:9330/discovery/", 1);
    CHECK_EQ(queryUrl(), std::string("http://127.0.0.1:9330/discovery/query"));
    ::unsetenv("LOOM_DISCOVERY_URL");
    const auto d = parseResponse(R"({"devices":[{"deviceId":"roonos/ABC","expiration":"2026-12-03T00:00:00Z","domains":["addr:1.2.3.4"],)"
                                 R"("properties":{"model":"Nucleus","serialNumber":"ABC"},"services":[{"serviceId":"com.roonlabs.roonos.config.http",)"
                                 R"("localEndpoints":["http://192.168.1.20:80/"],"publicEndpoints":[],"properties":{}}]}]})");
    REQUIRE(d.has_value());
    REQUIRE(d->size() == 1);
    CHECK_EQ((*d)[0].deviceId, std::string("roonos/ABC"));
    CHECK_EQ(loom::base::jstr((*d)[0].properties, "serialNumber"), std::string("ABC"));
    REQUIRE((*d)[0].services.size() == 1);
    CHECK_EQ((*d)[0].services[0].localEndpoints.at(0), std::string("http://192.168.1.20:80/"));
    CHECK(!parseResponse("not json").has_value());
    CHECK(!parseResponse("{}").has_value());
    std::string host;
    int port = 0;
    CHECK(endpointHostPort("tcp://10.0.0.5:9200", host, port));
    CHECK_EQ(host, std::string("10.0.0.5"));
    CHECK_EQ(port, 9200);
    CHECK(endpointHostPort("http://10.0.0.6/", host, port));
    CHECK_EQ(port, 80);
    CHECK(endpointHostPort("http://[fe80::1]:81/", host, port));
    CHECK_EQ(host, std::string("fe80::1"));
    CHECK(!isIpv4(host));
    CHECK(isIpv4("10.0.0.6"));
    CHECK(!endpointHostPort("10.0.0.6:80", host, port));
    // The cache key: sorted ids and domains, SHA-1 in hex.
    CHECK_EQ(cacheId({"b", "a"}, {"d"}), cacheId({"a", "b"}, {"d"}));
    CHECK_EQ(cacheId({"a"}, {"d"}).size(), size_t(40));
}

HARNESS_MAIN()
