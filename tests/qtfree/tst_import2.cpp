// Parity round 2, agent H: the offline pieces of import / export and the version handshake.
//  - FSE messages (the ConnectRequest loomd replays, InvalidVersionResponse / UpdatesChangedResponse).
//  - Roon.Storage.MediaFile serialization and FileSignature.
//  - Tags as Roon's libroonmedia lists them: data/media/roon-tags.txt is what Roon's own extractor
//    (soom_dump_tags) returned for the files next to it; the w_* files were tagged by Roon's own writer.
//  - Writing Roon's tag names back (export) and reading them again.
#include "Harness.h"

#include "daemon2/live/LiveBookmarks2.h"
#include "daemon2/live/RoonMedia2.h"
#include "roon2/RnetJsonClient.h"
#include "roon2/SoodQuery.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/FseMessage.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/Wire.h"
#include "roon2/Sood.h"

#include "base/Loop.h"
#include "base/Strings.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <unistd.h>

using namespace loom::intern2;
using namespace loom::daemon2::media;
using loom::base::Bytes;
using loom::base::Json;

namespace {

const std::string kMedia = std::string(LOOM_TEST_DATA) + "/media/";

// roon-tags.txt: "== <file> detect=.. format=..", "dump=..", then "  [key] = [value]" lines.
std::map<std::string, TagPairs> roonTags()
{
    std::map<std::string, TagPairs> out;
    std::ifstream in(kMedia + "roon-tags.txt");
    std::string line, cur;
    while (std::getline(in, line)) {
        if (line.starts_with("== ")) {
            cur = line.substr(3, line.find(' ', 3) - 3);
            out[cur];
            continue;
        }
        if (!line.starts_with("  ["))
            continue;
        const size_t k1 = line.find("] = [");
        out[cur].emplace_back(line.substr(3, k1 - 3), line.substr(k1 + 5, line.size() - k1 - 6));
    }
    return out;
}

std::string dump(const TagPairs &t)
{
    std::string s;
    for (const auto &[k, v] : t)
        s += "[" + k + "]=[" + v + "]\n";
    return s;
}

std::string tmpCopy(const std::string &name)
{
    const std::string dir = std::filesystem::temp_directory_path() / ("loom-import2-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const std::string to = dir + "/" + name;
    std::filesystem::copy_file(kMedia + name, to, std::filesystem::copy_options::overwrite_existing);
    return to;
}

} // namespace

TEST_CASE(fseDecodesOurConnectRequest)
{
    const Json m = Connection::ourConnectRequest();
    CHECK_EQ(loom::base::jstr(m["_type"]), std::string("Sooloos.Msg.DistributedBroker.ConnectRequest"));
    CHECK_EQ(loom::base::jstr(m["ProtocolVersion"]), std::string("28"));
    CHECK_EQ(loom::base::jstr(m["ProtocolHash"]), std::string("aaedd22e2e6e452231e74dd309ffb9d27a9751ed"));
    CHECK_EQ(loom::base::jstr(m["ClientBranch"]), std::string("production"));
    CHECK_EQ(loom::base::jstr(m["ClientBrokerName"]), std::string("HQ-00452"));
    CHECK_EQ(loom::base::jstr(m["ClientBrokerId"]), std::string("00000000-0000-0000-0000-000000000000"));
}

TEST_CASE(fseRoundTripAndShapes)
{
    // A string-only message encodes as EncodeBinaryMessage does and decodes back.
    const Bytes b = encodeFseMessage("Sooloos.Msg.DistributedBroker.InvalidVersionResponse",
                                     {{"ProtocolVersion", "29"}, {"ProtocolHash", "ff"}, {"Reason", "IncompatibleBranch"}, {"ServerBranch", "earlyaccess"}});
    CHECK(loom::base::toHex(b).starts_with("00000001" "0001" "34"));   // header 1, list (length 0, type 1), name length 52
    CHECK(loom::base::toHex(b).ends_with("05030503"));
    const auto m = decodeFseMessage(b);
    REQUIRE(m.has_value());
    CHECK_EQ(loom::base::jstr((*m)["Reason"]), std::string("IncompatibleBranch"));
    CHECK_EQ(loom::base::jstr((*m)["ServerBranch"]), std::string("earlyaccess"));
    // The update requests have no fields: header, the type, two ends.
    CHECK_EQ(loom::base::toHex(encodeFseMessage("Sooloos.Msg.DistributedBroker.CheckForUpdatesRequest")),
             "00000001" "0001" "34" + loom::base::toHex("Sooloos.Msg.DistributedBroker.CheckForUpdatesRequest") + "05030503");
    // Booleans (134 true / 135 false, no payload), int32, a nested object (UpdatesChangedResponse's versions)
    // and a repeated name (the MRU index form).
    Bytes u = loom::base::fromHex("00000001");
    auto name = [&](const std::string &n) {
        u += char(n.size());
        u += n;
    };
    u += loom::base::fromHex("31");   // a length (ignored by the reader)
    u += char(1);
    name("Sooloos.Msg.DistributedBroker.UpdatesChangedResponse");
    u += loom::base::fromHex("1086");
    name("IsSupported");
    u += loom::base::fromHex("1081");
    name("Status");
    u += loom::base::fromHex("00000009");
    u += "Available";
    u += loom::base::fromHex("1082");
    name("Progress");
    u += loom::base::fromHex("0000002a");
    u += loom::base::fromHex("0001");
    name("CurrentVersion");
    u += loom::base::fromHex("1081");
    name("DisplayValue");
    u += loom::base::fromHex("00000004");
    u += "2.75";
    u += loom::base::fromHex("0503");
    u += loom::base::fromHex("0001");
    name("AvailableVersion");
    u += loom::base::fromHex("1081" "85");   // DisplayValue again: MRU index 5
    u += loom::base::fromHex("00000004");
    u += "2.76";
    u += loom::base::fromHex("0503" "0503" "0503");
    const auto j = decodeFseMessage(u);
    REQUIRE(j.has_value());
    CHECK_EQ(loom::base::jbool((*j)["IsSupported"]), true);
    CHECK_EQ(loom::base::jstr((*j)["Status"]), std::string("Available"));
    CHECK_EQ(loom::base::jint((*j)["Progress"]), 42);
    CHECK_EQ(loom::base::jstr((*j)["CurrentVersion"]["DisplayValue"]), std::string("2.75"));
    CHECK_EQ(loom::base::jstr((*j)["AvailableVersion"]["DisplayValue"]), std::string("2.76"));
    CHECK(!decodeFseMessage(Bytes("garbage")).has_value());
}

TEST_CASE(soodQueriesForBridgesAndRoonOs)
{
    const Bytes q = loom::roon2::SoodQuery::build({{"who_has_service_id", "ecb37afa-665f-4693-9fba-54823b6f1ff1"}});
    CHECK(q.starts_with(std::string("SOOD\x02Q", 6)));
    CHECK(loom::base::contains(q, std::string("\x12who_has_service_id\x00\x24", 21)));
    CHECK(loom::base::contains(q, "_tid"));
    // An rnet JSON request frame: total length, type 0x80000001, rid, JSON.
    const Bytes f = loom::roon2::RnetJsonClient::frame(0x80000001u, loom::base::fromHex("00000001") + Bytes("{}"));
    CHECK_EQ(loom::base::toHex(f), std::string("0000000e" "80000001" "00000001" "7b7d"));
}

TEST_CASE(mediaFileRoundTrip)
{
    MediaFile m;
    m.key = loom::base::fromHex("1502abcd");
    m.size = 12345;
    m.userVisiblePath = m.clumpingPath = m.targetPath = "host/imported at 2026-12-02T10-00 UTC+09:00/a/01 x.flac";
    m.creationTime = 638000000000000000LL;
    m.modificationTime = 638000000000000001LL;
    m.signature = loom::base::fromHex("00112233445566778899aabbccddeeff00112233");
    m.type = MediaFileType::Audio_Flac;
    m.tags = {{"title", "T"}, {"artist", "A"}, {"title", "T2"}};
    const Bytes b = serializeMediaFile(m);
    // Version 3, Sooid length 4, then the size as int64 LE.
    CHECK(loom::base::toHex(b).starts_with("03" "04000000" "1502abcd" "3930000000000000"));
    const auto back = parseMediaFile(b);
    REQUIRE(back.has_value());
    CHECK_EQ(back->targetPath, m.targetPath);
    CHECK_EQ(back->modificationTime, m.modificationTime);
    CHECK_EQ(back->creationTime, m.creationTime);
    CHECK_EQ(int(back->type), int(MediaFileType::Audio_Flac));
    // ValueCount 3, grouped by key at its first place: title, title, artist.
    REQUIRE(back->tags.size() == 3);
    CHECK_EQ(back->tags[0].second, std::string("T"));
    CHECK_EQ(back->tags[1].second, std::string("T2"));
    CHECK_EQ(back->tags[2].first, std::string("artist"));
    // A null signature is -1.
    MediaFile n;
    n.signature.reset();
    CHECK(loom::base::contains(loom::base::toHex(serializeMediaFile(n)), "ffffffff"));
}

TEST_CASE(fileSignatureMatchesRoon)
{
    // Roon's file_signature tag is FileSignature.Get of the file.
    const auto roon = roonTags();
    for (const char *f : {"s.flac", "s.mp3", "s.wav", "s.ogg", "s_alac.m4a"}) {
        const auto sig = fileSignature(kMedia + f);
        REQUIRE(sig.has_value());
        CHECK_EQ(loom::base::toHex(*sig), firstTag(roon.at(f), "file_signature").value_or("?"));
    }
}

TEST_CASE(tagsMatchRoonExtractor)
{
    const auto roon = roonTags();
    REQUIRE(roon.size() >= 20);
    for (const auto &[file, expected] : roon) {
        TagPairs mine;
        REQUIRE(readTags(kMedia + file, mine));
        // Same keys and values in the same order, except what TagLib computes differently from Roon's own
        // decoders: bitrate (Roon: the audio stream's own rate) and the Ogg length (Roon's Ogg reader gives 0). DSF, DSDIFF
        // and Wave64 facts are read the way Roon reads them, bitrate included.
        const bool own = file.ends_with(".dsf") || file.ends_with(".dff") || file.ends_with(".w64");
        auto keep = [&](const TagPairs &t) {
            TagPairs o;
            for (const auto &kv : t)
                if ((own || kv.first != "bitrate") && !(file.ends_with(".ogg") && (kv.first == "length" || kv.first == "lengthms")))
                    o.push_back(kv);
            return o;
        };
        if (dump(keep(mine)) != dump(keep(expected)))
            std::fprintf(stderr, "---- %s\nmine:\n%sroon:\n%s", file.c_str(), dump(keep(mine)).c_str(), dump(keep(expected)).c_str());
        CHECK_EQ(dump(keep(mine)), dump(keep(expected)));
    }
}

TEST_CASE(writeTagsRoundTrip)
{
    // What export writes (Roon's clean names), read back as Roon would list them.
    for (const char *f : {"s.flac", "s.mp3", "s_alac.m4a", "s.wav", "s.aiff"}) {
        const std::string path = tmpCopy(f);
        std::ifstream c(kMedia + "cover.jpg", std::ios::binary);
        const Bytes cover((std::istreambuf_iterator<char>(c)), std::istreambuf_iterator<char>());
        REQUIRE(writeTags(path,
                          {{"TITLE", "Written"}, {"ALBUMARTIST", "AP"}, {"TRACKNUMBER", "4/9"}, {"MEDIANUMBER", "2/3"}, {"COMMENT", "c"},
                           {"LABEL", "L"}, {"roonid", "0102"}, {"year", "2020"}, {"encoder", "X"}, {"WORK", "W"}, {"VERSION", "V"},
                           {"USERTAGS", "U"}, {"ISMUSIC", "1"}},
                          &cover));
        TagPairs t;
        REQUIRE(readTags(path, t));
        CHECK_EQ(firstTag(t, "title").value_or(""), std::string("Written"));
        CHECK_EQ(firstTag(t, "cover_size").value_or(""), std::to_string(cover.size()));
        CHECK_EQ(firstTag(t, "year").value_or(""), std::string("2020"));
        CHECK_EQ(firstTag(t, "roonid").value_or(firstTag(t, "ROONID").value_or("")), std::string("0102"));
        if (std::string(f) != "s.wav" && std::string(f) != "s.aiff")
            CHECK_EQ(firstTag(t, "artist").value_or(""), std::string("Some Artist"));   // untouched fields stay
        // The same names Roon's own writer produced on the w_* copy.
        const auto roon = roonTags();
        const TagPairs &w = roon.at(std::string("w_") + f);
        for (const char *k : {"TRCK", "TPOS", "TPE2", "TPUB", "TSID", "TVER", "TTAG", "TRACKNUMBER", "TRACKTOTAL", "DISCNUMBER", "DISCTOTAL",
                              "ORGANIZATION", "TAGS", "ROONID", "VERSION", "WORK", "media", "track", "album_artist", "label", "work",
                              "version", "usertags", "ISMUSIC"}) {
            if (firstTag(w, k))
                CHECK_EQ(firstTag(t, k).value_or("(missing " + std::string(k) + ")"), *firstTag(w, k));
        }
    }
}

TEST_CASE(imageFacts)
{
    const ImageFacts j = probeImage(kMedia + "cover.jpg");
    CHECK_EQ(j.format, std::string("Jpeg"));
    CHECK_EQ(j.width, 16);
    CHECK_EQ(j.height, 16);
    CHECK_EQ(j.bpp, 24);
    // The embedded-cover quirk: Roon probes the audio file itself for the cover's facts.
    const ImageFacts a = probeImage(kMedia + "s.flac");
    CHECK_EQ(a.format, std::string("Unknown"));
    CHECK_EQ(a.bpp, -1);
    CHECK(isFrontCoverImage("/x/Folder.jpg"));
    CHECK(isFrontCoverImage("/x/album front.png"));
    CHECK(!isFrontCoverImage("/x/back.png"));
    CHECK_EQ(int(fileTypeForPath("/a/b.FLAC")), int(MediaFileType::Audio_Flac));
    CHECK_EQ(int(mediaTypeForImport(fileTypeForPath("/a/b.m3u"))), int(MediaFileType::Unknown_File));
    CHECK_EQ(int(fileTypeForPath("/a/notes.txt")), int(MediaFileType::Unknown_File));
}

TEST_CASE(bookmarkData)
{
    using namespace loom::daemon2;
    // PersistentAlbumId.ToBinary: type 2, version 1, a broker Guid, a library Sooid, one external id.
    Bytes bin = loom::base::fromHex("0201" "01" "00112233445566778899aabbccddeeff" "04000000" "0502abcd" "01000000" "03000000" "070201");
    const auto id = parsePersistentId(bin);
    REQUIRE(id.has_value());
    CHECK_EQ(loom::base::jint((*id)["type"]), 2);
    CHECK_EQ(loom::base::jstr((*id)["libraryId"]), std::string("0502abcd"));
    CHECK_EQ(loom::base::jstr((*id)["externalIds"][0]), std::string("070201"));
    CHECK_EQ(loom::base::toHex(persistentIdBinary(*id)), loom::base::toHex(bin));
    // What albumdetails saves (album_id: Base64 of that) opens as an album page.
    // A folder's location is a Guid: its bytes, as the Core has them, are what openFolder takes.
    const Json folder = bookmarkTarget("folderbrowser", Json{{"location_id", "00112233-4455-6677-8899-aabbccddeeff"}, {"relative_path", "A/B"}});
    CHECK_EQ(loom::base::jstr(folder, "location"), std::string("33221100554477668899aabbccddeeff"));
    CHECK_EQ(loom::base::jstr(folder, "relativePath"), std::string("A/B"));
    const Json t = bookmarkTarget("albumdetails", Json{{"album_id", bookmarkBase64Encode(bin)}});
    CHECK_EQ(loom::base::jstr(t["page"]), std::string("album"));
    CHECK_EQ(loom::base::jstr(t["persistentId"]["brokerId"]), std::string("00112233445566778899aabbccddeeff"));
    CHECK_EQ(loom::base::jstr(bookmarkTarget("unifiedsearch", Json{{"terms", "miles"}})["terms"]), std::string("miles"));
    CHECK_EQ(loom::base::jstr(bookmarkTarget("genrebrowser", Json::object())["page"]), std::string("genres"));
    CHECK_EQ(loom::base::jstr(bookmarkTarget("genrebrowser", Json{{"genre", "Jazz"}})["genre"]), std::string("Jazz"));
    CHECK_EQ(loom::base::jstr(bookmarkTarget("composerdetails", Json::object())["page"]), std::string("artist"));
    CHECK_EQ(loom::base::jbool(bookmarkTarget("concerts", Json::object())["restorable"]), false);
    CHECK_EQ(loom::base::jstr(bookmarkTarget("albumbrowser", Json::object())["page"]), std::string("albums"));
    // Sooid text: "<type>:<datatype>:<data>" with a Guid, a string and base64 binary.
    const auto g = sooidFromText("12:1:00112233-4455-6677-8899-aabbccddeeff");
    REQUIRE(g.has_value());
    CHECK_EQ(loom::base::toHex(*g), std::string("0c01" "33221100554477668899aabbccddeeff"));
    CHECK_EQ(sooidText(*g), std::string("12:1:00112233-4455-6677-8899-aabbccddeeff"));
    CHECK_EQ(sooidText(*sooidFromText("3:0:abc")), std::string("3:0:abc"));
    CHECK_EQ(sooidText(*sooidFromText("5:2:AQID")), std::string("5:2:AQID"));
    const Json pl = bookmarkTarget("playlistdetails", Json{{"playlist_id", "12:1:00112233-4455-6677-8899-aabbccddeeff"}});
    CHECK_EQ(loom::base::jstr(pl["sooid"]), std::string("0c01" "33221100554477668899aabbccddeeff"));
}

// The new calls' wire signatures, as Roon's catalog (Roon.Broker.Api) names them, and the argument shapes the generated
// proxies write (Roon_Broker_Api_RemoteImport_Proxy: WriteGuid; WriteGuid + WriteByteArray; the persistent id adapters).
TEST_CASE(newCallSignatures)
{
    CHECK_EQ(methodSignature("Library", "FindImportDuplicates", {"IEnumerable<ImportCandidate>", "ResultCallback<IList<ImportCandidateStatus>>"}),
             std::string("Sooloos.Broker.Api.Library::FindImportDuplicates(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.ImportCandidate>, "
                         "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.ImportCandidateStatus>>)"));
    CHECK_EQ(methodSignature("RemoteImport", "Begin", {"Guid", "ResultCallback<Guid>"}),
             std::string("Sooloos.Broker.Api.RemoteImport::Begin(System.Guid, Base.ResultCallback<System.Guid>)"));
    CHECK_EQ(methodSignature("RemoteImport", "AddFile", {"Guid", "byte[]"}), std::string("Sooloos.Broker.Api.RemoteImport::AddFile(System.Guid, System.Byte[])"));
    CHECK_EQ(methodSignature("RemoteImport", "Commit", {"Guid", "ResultCallback"}), std::string("Sooloos.Broker.Api.RemoteImport::Commit(System.Guid, Base.ResultCallback)"));
    CHECK_EQ(methodSignature("RemoteImport", "Cancel", {"Guid"}), std::string("Sooloos.Broker.Api.RemoteImport::Cancel(System.Guid)"));
    CHECK_EQ(methodSignature("Library", "GetAlbumIdsForTrackIds", {"IEnumerable<Sooid>", "ResultCallback<IList<Tuple<Sooid, long>>>"}),
             std::string("Sooloos.Broker.Api.Library::GetAlbumIdsForTrackIds(System.Collections.Generic.IEnumerable<System.Sooid>, "
                         "Base.ResultCallback<System.Collections.Generic.IList<System.Tuple<System.Sooid, long>>>)"));
    CHECK_EQ(methodSignature("Library", "GetAlbumLite", {"PersistentAlbumId", "ResultCallback<AlbumLite>"}),
             std::string("Sooloos.Broker.Api.Library::GetAlbumLite(Sooloos.Broker.Api.PersistentAlbumId, Base.ResultCallback<Sooloos.Broker.Api.AlbumLite>)"));
    CHECK_EQ(methodSignature("Library", "GetPersistentAlbumId", {"AlbumBase", "ResultCallback<PersistentAlbumId>"}),
             std::string("Sooloos.Broker.Api.Library::GetPersistentAlbumId(Sooloos.Broker.Api.AlbumBase, Base.ResultCallback<Sooloos.Broker.Api.PersistentAlbumId>)"));
    // AddFile's arguments: the Guid's 16 bytes, then the byte[] (its length, then the bytes).
    const Bytes tx = loom::base::fromHex("00112233445566778899aabbccddeeff");
    const Bytes args = Args().guid(tx).bytes(Bytes("abc")).data();
    CHECK(loom::base::toHex(args).starts_with("00112233445566778899aabbccddeeff"));
    CHECK(loom::base::toHex(args).ends_with(loom::base::toHex("abc")));
    // A persistent id as the struct GetAlbumLite takes: an inline struct with BrokerId, LibraryAlbumId and the
    // length-prefixed (count, sooids) external ids.
    Connection idle;
    Remoting rem(idle);
    const Json id{{"type", 2}, {"brokerId", "00112233445566778899aabbccddeeff"}, {"libraryId", "0502abcd"}, {"externalIds", Json::array({"070201"})}};
    const Bytes s = loom::daemon2::persistentStructArg(rem, id);
    CHECK_EQ(s.at(0), char(1));   // an inline value struct
    CHECK(loom::base::contains(loom::base::toHex(s), "0502abcd"));
    CHECK(loom::base::contains(loom::base::toHex(s), "070201"));
}

// A call the Core never answers says so: that is not the same as a refusal or a lost connection.
TEST_CASE(unansweredCall)
{
    Connection idle;
    Remoting rem(idle);
    CallResult got;
    bool done = false;
    rem.call(7, "Sooloos.Broker.Api.AudioDeviceSetup::SetResyncDelay(double, Base.ResultCallback)", {}, [&](const CallResult &r) {
        got = r;
        done = true;
    }, 10);
    const int64_t end = loom::base::Loop::nowMs() + 3000;
    while (!done && loom::base::Loop::nowMs() < end)
        loom::base::Loop::instance().processEvents(50);
    REQUIRE(done);
    CHECK(got.unanswered && !got.success);
    CHECK(!CallResult{}.unanswered);
}

HARNESS_MAIN()
