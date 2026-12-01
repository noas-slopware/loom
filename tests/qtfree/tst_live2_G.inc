// loomd2 only: parity round 2, agent G (Now Playing, Home, menus, Essentials) against the fake Core. Included by tst_live2.cpp
// (its helpers: record, Step, privateNetwork, contains).

TEST_CASE(loomd2RoundG)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"radio card", callArgs("radioRecommendation", Json{{"on", true}})},                                                     // 1
        {"reload suggestions", callArgs("radioPickAnother", Json{{"ids", Json::array({"2611", "2610"})}})},                       // 2
        {"listen later bar", callArgs("selectionBar", Json{{"surface", "listenLater"}, {"kind", "album"},
                                                           {"oids", Json::array({"5401", "5403"})}})},                            // 3
        {"artist picker", callArgs("editPicker", Json{{"kind", "artists"}, {"filter", "dana"}})},                                // 4
        {"deck listen later", callArgs("essentialsListenLater", Json{{"index", 0}})},                                            // 5
        {"rotate art", callArgs("setSetting", Json{{"key", "prefs.nowPlayingRotateArt"}, {"value", true}})},                    // 6
        {"bio index", callArgs("nowPlayingBioIndex", Json{{"index", 3}})},                                                       // 7
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };
    if (std::getenv("LOOM_DEBUG_ROUNDG"))
        for (size_t i = 0; i < steps.size(); ++i)
            std::fprintf(stderr, "%zu %s\n%s\n%s\n", i, steps[i].label.c_str(), calls(i).c_str(), jget(state(i), "messages").dump().c_str());

    // Be the DJ: the first two upcoming items next to the card's one, and whether "Reload suggestions" shows.
    const Json &rr = jget(props(1), "radioRecommendation");
    CHECK(contains(calls(1), "Swim::UpcomingItemsQuery("));
    CHECK(jget(rr, "items").is_array());
    CHECK(jget(rr, "reloadable").is_boolean());
    // Reload suggestions: one Swim::PickAnother with both items, the second card first (queue.broo:1406).
    CHECK(contains(calls(2), "Swim::PickAnother(System.Collections.Generic.IList<Sooloos.Broker.Api.TransportItem>, Base.ResultCallback)"));
    CHECK(contains(calls(2), "02" "9433" "9432"));   // two refs: 2611 then 2610

    // The Listen Later page's selection bar: one kind, no Select all, count, play and ⋯.
    const Json &bar = jget(props(3), "selectionBar");
    CHECK_EQ(jstr(bar, "surface"), std::string("listenLater"));
    CHECK_EQ(jint(bar, "count"), 2);
    CHECK(!jbool(bar, "selectAll"));
    CHECK(jbool(bar, "more"));
    CHECK_EQ(jstr(bar, "countText"), std::string("2 selected"));

    // The editors' artist picker pages through the people browser: VirtualPerformerQuery, model library:editPickerArtists.
    CHECK(contains(calls(4), "Library::VirtualPerformerQuery("));
    CHECK(!contains(calls(4), "Library::PerformerQuery("));
    CHECK_EQ(jstr(jget(props(4), "editPicker"), "model"), std::string("library:editPickerArtists"));
    CHECK_EQ(jstr(jget(props(4), "editPicker"), "kind"), std::string("artists"));

    // No deck loaded: the toggle does nothing and says so (Roon's done("none", "none")).
    const Json &oc = jget(jget(props(5), "essentialsDeck"), "outcome");
    CHECK_EQ(jstr(oc, "target"), std::string("none"));
    CHECK_EQ(jstr(oc, "change"), std::string("none"));
    CHECK(!contains(calls(5), "SetListenLaterState"));

    // "Album art: Cycle through gallery" and its interval (Roon's default 22000 ms).
    CHECK(jbool(jget(props(6), "prefs"), "nowPlayingRotateArt"));
    CHECK_EQ(jstr(jget(props(6), "prefs"), "nowPlayingRotateArtSpeed"), std::string("22000"));

    // The bio selector's index stays in range (no performer with a biography yet: 0).
    CHECK_EQ(jint(jget(props(7), "nowPlayingBio"), "index"), 0);
}
