// loomd2 only: parity round 3, agent I (docs "Export to a folder", "Version mismatch, Roon OS and Roon Bridges") against the
// fake Core. Included by tst_live2.cpp after tst_live2_h.inc (its helpers: hTempDir, hWait, FakeBridge).
// Export writes files: temp directories only. Internet discovery goes to the fake Core (LOOM_DISCOVERY_URL), never out.

namespace {

std::string iReadAll(const std::string &p)
{
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

} // namespace

// ED-136: the preview and the export name the file the same way (the file's tags only: DISCNUMBER "1/2" gives "1-03"), and
// the cover is the album image at its original size: fetched as "<key>.original.jpg", its stated size taken from the
// Original-Size header over the Image's own, stretched to that aspect and saved as Roon's JPEG, embedded as Roon's writer
// embeds a picture (FLAC: type Other, no MIME type, sizes 0, right after STREAMINFO).
TEST_CASE(loomd2ExportNamingAndCover)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string dest = hTempDir("export-i");
    const std::string media = std::string(LOOM_QTFREE_TEST_DATA) + "/media/";
    const Bytes flac(iReadAll(media + "s.flac")), cover(iReadAll(media + "cover_rgba.png"));
    auto info = std::make_shared<InlineType>();
    auto gets = std::make_shared<std::vector<std::string>>();
    auto extend = [=](FakeCore &core) {
        core.simpleType(api + "ExpImage", {{"Url", PT::String}, {"OriginalWidth", PT::Int}, {"OriginalHeight", PT::Int}});
        core.simpleType(api + "ExpAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"PerformedBy", PT::String}, {"Version", PT::String},
                                               {"Image", PT::Object}});
        core.simpleType(api + "ExpTrackLite", {{"TrackId", PT::Long}, {"Title", PT::String}, {"Album", PT::Object}});
        info->members = {{"TrackId", PT::Sooid}, {"Track", PT::Object}, {"Format", PT::Enum}, {"FilePath", PT::String}, {"HttpPath", PT::String},
                         {"FileTags", PT::LengthPrefixed}};
        info->id = core.simpleType(api + "TrackExportInfo", info->members);
        auto answer = [=, &core](const FakeCore::Call &) {
            FakeCore::Reply r;
            // The Image says 40x30 (the bitmap's own aspect); the Original-Size header says 40x40 and wins.
            r.before += core.pushObject(9419, api + "ExpImage", {{"Url", "broker:///image/expcov.__ROON_IMAGE_SIZE__.jpg"}, {"OriginalWidth", 40},
                                                                {"OriginalHeight", 30}});
            r.before += core.pushObject(9420, api + "ExpAlbumLite", {{"AlbumId", Value(uint64_t(7420))}, {"Title", "Library Title"},
                                                                    {"PerformedBy", "Album Person"}, {"Version", ""}, {"Image", ObjRef{9419}}});
            r.before += core.pushObject(9421, api + "ExpTrackLite", {{"TrackId", Value(uint64_t(5421))}, {"Title", "Song One"}, {"Album", ObjRef{9420}}});
            BinaryWriter tags;
            const std::vector<std::pair<std::string, std::string>> kv{{"TITLE", "Song One"}, {"ALBUM", "The Album"}, {"ALBUMARTIST", "Album Person"},
                                                                      {"TRACKNUMBER", "3"}, {"DISCNUMBER", "1/2"}};
            tags.flexInt(int64_t(kv.size()));
            for (const auto &[k, v] : kv) {
                const Bytes one = BinaryWriter().string(k).string(v).data();
                tags.integer(int64_t(one.size())).raw(one);
            }
            BinaryWriter body;
            body.flexInt(1).raw(inlineValue(*info, {{"TrackId", Value(fromHex("0101aabbccee"))}, {"Track", ObjRef{9421}}, {"Format", 4},
                                                    {"HttpPath", "/export/track/5421.flac"},
                                                    {"FileTags", Value(BinaryWriter().integer(int64_t(tags.size())).raw(tags.data()).data())}}));
            r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
            r.after = FakeCore::flush();
            return r;
        };
        core.on("Library::GetTrackExportInfoForAlbums(", answer);
        core.on("Library::GetTrackExportInfoForTracks(", answer);
        core.onHttpGet = [flac, cover, gets](const std::string &target) -> std::optional<Bytes> {
            gets->push_back(target);
            if (target == "/export/track/5421.flac")
                return flac;
            if (target == "/image/expcov.original.jpg")
                return cover;
            return std::nullopt;
        };
        core.httpGetHeaders = [](const std::string &target) {
            return target.starts_with("/image/") ? std::string("Original-Size: 40x40\r\n") : std::string();
        };
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},                                                                                // 0
        {"export info", callArgs("itemExport", Json{{"kind", "album"}, {"oid", "1110"}})},                     // 1
        {"run", callArgs("exportRun", Json{{"dest", dest}})},                                                  // 2
        {"done", nullptr, [](FakeCore &, const View &v) {
             hWait([&] { const Json &r = jget(v.props, "exportRun"); return r.is_object() && r.contains("running") && !jbool(r, "running"); });
         }},                                                                                                   // 3
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto props = [&](size_t i) -> const Json & { return jget(jget(rec[i], "state"), "props"); };
    const std::string name = "Album Person/The Album/1-03 Song One.flac";
    // The preview shows the name the export writes.
    const Json &tracks = jget(jget(props(1), "exportInfo"), "tracks");
    REQUIRE(tracks.is_array() && tracks.size() == 1);
    CHECK_EQ(jstr(tracks[0], "outputPath"), name);
    CHECK_EQ(jint(tracks[0], "mediaNumber"), 1);
    const Json &run = jget(props(3), "exportRun");
    CHECK_EQ(jstr(run, "status"), std::string("Success"));
    REQUIRE(jget(run, "items").is_array() && jget(run, "items").size() == 1);
    CHECK_EQ(jstr(jget(run, "items")[0], "outputPath"), name);
    const std::string out = dest + "/" + name;
    REQUIRE(std::filesystem::exists(out));
    // The image went out at its original size.
    CHECK(std::find(gets->begin(), gets->end(), "/image/expcov.original.jpg") != gets->end());
    // The embedded picture: Roon's JPEG of the 40x30 PNG stretched to 40x40 (data/media/cover_rgba_40x40.jpg came from
    // Roon's own libimagescaler and libjpegdds), in a PICTURE block as Roon writes one.
    const std::string expected = iReadAll(media + "cover_rgba_40x40.jpg");
    const std::string file = iReadAll(out);
    REQUIRE(file.starts_with("fLaC"));
    const size_t second = 8 + ((size_t(uint8_t(file[5])) << 16) | (size_t(uint8_t(file[6])) << 8) | uint8_t(file[7]));
    REQUIRE(second + 4 < file.size());
    CHECK_EQ(uint8_t(file[second]) & 0x7f, 6);
    // METADATA_BLOCK_PICTURE: type, MIME length + MIME, description length + text, width, height, depth, colours, data length.
    size_t p = second + 4;
    auto be32at = [&](size_t at) { return (uint32_t(uint8_t(file[at])) << 24) | (uint32_t(uint8_t(file[at + 1])) << 16) | (uint32_t(uint8_t(file[at + 2])) << 8) | uint8_t(file[at + 3]); };
    CHECK_EQ(be32at(p), 0u);                // Other
    CHECK_EQ(be32at(p + 4), 0u);            // no MIME type
    CHECK_EQ(be32at(p + 8), 0u);            // no description
    for (size_t i = 0; i < 4; ++i)
        CHECK_EQ(be32at(p + 12 + 4 * i), 0u);   // width, height, depth, colours
    const uint32_t len = be32at(p + 28);
    CHECK_EQ(size_t(len), expected.size());
    CHECK(file.substr(p + 32, len) == expected);
    std::filesystem::remove_all(dest);
}
