// Another profile is picked: Home, the playlists and every page that is open follow at once (Roon's home_reload runs on a profile
// change), and nothing of the old profile's Home stays.
TEST_CASE(loomd2ProfileSwitch)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    const std::string second = "01a1a2a3a4a5a6a7a8a9b0b1b2b3b4b5b6";   // the scenario's "Second Profile"
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    // An album page whose row is gone (the library's query ran again) asks for the album by its id.
    auto extend = [](FakeCore &core) {
        core.on("Library::GetAlbumLite(", [&core](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(9801, "Sooloos.Broker.Api.AlbumLite", {{"AlbumId", Value(uint64_t(7001))}, {"Title", "Blue Train"},
                                                                              {"PerformedBy", "[[11|John Coltrane]]"}}) + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(9801).data();
            return r;
        });
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"home", callArgs("loadHome", Json::object())},
        {"albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"album", callArgs("openAlbum", Json{{"key", "7001"}})},
        {"genre", callArgs("openGenre", Json{{"name", "Jazz"}})},
        {"genre's albums", callArgs("genreAlbums", Json{{"name", "Jazz"}})},
        {"tags", callArgs("loadList", Json{{"name", "tags"}})},
        {"listen later", callArgs("loadList", Json{{"name", "listenlater"}})},
        {"discover", callArgs("discoverLoad", Json::object())},
        {"discover left", callArgs("discoverClear", Json::object())},
        {"switch", callArgs("profile", Json{{"id", second}})},
        {"the same again", callArgs("profile", Json{{"id", second}})},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto props = [&](size_t i) -> const Json & { return jget(jget(rec[i], "state"), "props"); };
    const size_t last = steps.size() - 2;

    CHECK(!jget(jget(props(last - 1), "home"), "recentArtists").empty());
    CHECK_EQ(jstr(jget(props(last - 1), "album"), "status"), std::string("Loaded"));
    CHECK_EQ(jstr(jget(props(last - 1), "home"), "greeting"), std::string("Hi, Test"));
    CHECK_EQ(jstr(props(last), "profileId"), second);
    CHECK_EQ(jstr(jget(props(last), "home"), "greeting"), std::string("Hi, Second"));
    // The second profile has no recent artists: the first one's don't stay on its Home.
    const Json &artists = jget(jget(props(last), "home"), "recentArtists");
    CHECK(artists.is_null() || artists.empty());

    // Without a word from the frontend, everything is asked for again, as the second profile.
    std::vector<std::string> asked;
    for (const Json &c : jget(jget(rec[last], "state"), "calls"))
        asked.push_back(c.is_string() ? c.get<std::string>() : c.dump());
    auto count = [&](const std::string &what, const std::string &with = {}) {
        return std::ranges::count_if(asked, [&](const std::string &c) { return contains(c, what) && contains(c, with); });
    };
    const std::string id = second;
    CHECK_EQ(count("Library::GetDailyPicks("), 1);
    CHECK_EQ(count("Library::GetOneBoxTopPerformers(", id), 1);
    CHECK_EQ(count("Library::VirtualAlbumQuery("), 2);              // My Albums and the genre's album grid
    CHECK_EQ(count("Library::GetGenre("), 1);                       // the open genre
    CHECK_EQ(count("Library::GetAlbum("), 1);                       // the open album: its heart is the profile's
    CHECK_EQ(count("Library::TagQuery("), 1);                       // the Tags page
    CHECK_EQ(count("Library::GetListenLater("), 1);                 // the Listen Later page
    CHECK_EQ(count("Library::GetDiscoverData("), 0);                // Discover was left
    if (std::getenv("LOOM_DEBUG_CALLS"))
        for (const std::string &c : asked)
            std::fprintf(stderr, "%s\n", c.substr(0, 170).c_str());
    // Picking the profile in use asks for nothing and leaves Home as it is.
    CHECK(jget(jget(rec[last + 1], "state"), "calls").empty());
    CHECK_EQ(jstr(jget(props(last + 1), "home"), "greeting"), std::string("Hi, Second"));
    CHECK_EQ(jstr(jget(props(last), "album"), "key"), std::string("7001"));
    CHECK_EQ(jstr(jget(props(last), "album"), "status"), std::string("Loaded"));
}

// The Core goes away and comes back: the pages that are open are asked for again, for what they showed was named by the objects of
// the connection that is gone. The Core numbers its objects anew, so not one of the old numbers may be sent to it.
TEST_CASE(loomd2ReconnectPages)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    // The library's first page is long gone from the new connection: the album is asked for by its id.
    auto extend = [](FakeCore &core) {
        core.on("Library::GetAlbumLite(", [&core](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(9801, "Sooloos.Broker.Api.AlbumLite", {{"AlbumId", Value(uint64_t(7001))}, {"Title", "Blue Train"},
                                                                              {"PerformedBy", "[[11|John Coltrane]]"}}) + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(9801).data();
            return r;
        });
        // Home's playlists: the same one under another number on each connection.
        core.onFirst("Library::GetRoonEditorialPlaylists(", [&core, oid = uint64_t(9900)](const FakeCore::Call &) mutable {
            const std::string api = "Sooloos.Broker.Api.";
            FakeCore::Reply r;
            r.before = core.pushObject(oid, api + "Playlist", {{"Name", "Rain"}, {"PlaylistId", Value(Bytes(17, '\x01'))}, {"TrackCount", 3}})
                + core.pushList(oid + 50, api + "DataList<" + api + "Playlist>", {oid}) + FakeCore::flush();
            r.payload = BinaryWriter().flexLong(oid + 50).data();
            ++oid;
            return r;
        });
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"album", callArgs("openAlbum", Json{{"key", "7001"}})},
        {"artist", callArgs("openArtist", Json{{"key", "11"}})},
        {"genre", callArgs("openGenre", Json{{"name", "Jazz"}})},
        {"playlist", callArgs("openPlaylist", Json{{"oid", "9900"}})},
        {"tags", callArgs("loadList", Json{{"name", "tags"}})},
        {"listen later", callArgs("loadList", Json{{"name", "listenlater"}})},
        {"reconnect", Json{{"fake", "dropBroker"}}},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    const size_t last = steps.size() - 1;
    std::vector<std::string> asked;
    for (const Json &c : jget(jget(rec[last], "state"), "calls"))
        asked.push_back(c.is_string() ? c.get<std::string>() : c.dump());
    if (std::getenv("LOOM_DEBUG_CALLS"))
        for (const std::string &c : asked)
            std::fprintf(stderr, "%s\n", c.substr(0, 170).c_str());
    auto count = [&](const std::string &what) { return std::ranges::count_if(asked, [&](const std::string &c) { return contains(c, what); }); };
    CHECK_EQ(count("Library::GetAlbum("), 1);
    CHECK_EQ(count("Library::GetPerformerLite("), 1);
    CHECK_EQ(count("Library::GetGenre("), 1);
    CHECK_EQ(jstr(jget(jget(jget(rec[4], "state"), "props"), "playlistInfo"), "title"), std::string("Rain"));
    CHECK_EQ(count("Playlist::GetItems("), 1);
    CHECK_EQ(count("Library::TagQuery("), 1);
    CHECK_EQ(count("Library::GetListenLater("), 1);
    const Json &props = jget(jget(rec[last], "state"), "props");
    CHECK_EQ(jstr(jget(props, "album"), "status"), std::string("Loaded"));
    CHECK_EQ(jstr(jget(props, "playlistInfo"), "oid"), std::string("9901"));
    CHECK_EQ(jstr(jget(props, "playlistInfo"), "was"), std::string("9900"));
}
