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
    const std::string api = "Sooloos.Broker.Api.";
    // Two interesting people as the playing album's main performers (the scenario's PerformerLite type has no
    // Is*Interesting members): both get Roon's biography text from the scenario's GetLocalizedEntityText.
    auto extend = [api](FakeCore &core) {
        using PT = PropType;
        core.simpleType(api + "GPerson", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"IsPerformerInteresting", PT::Bool},
                                          {"IsComposerInteresting", PT::Bool}});
    };
    auto people = [api](FakeCore &core, const View &) {
        core.send(core.pushObject(9851, api + "GPerson", {{"PerformerId", Value(uint64_t(21))}, {"Name", "Ana Reed"}, {"IsPerformerInteresting", true}})
                  + core.pushObject(9852, api + "GPerson", {{"PerformerId", Value(uint64_t(22))}, {"Name", "Ben Cole"}, {"IsComposerInteresting", true}})
                  + core.pushList(9853, api + "DataList<" + api + "PerformerLite>", {9851, 9852})
                  + core.updateObject(5620, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7600))}, {"Title", "Blue Train"},
                                                                {"PerformedBy", "[[11|John Coltrane]]"}, {"Image", ObjRef{5622}},
                                                                {"AlbumFormat", ObjRef{5621}}, {"MainPerformers", ObjRef{9853}}, {"Source", 1}})
                  + FakeCore::flush());
    };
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
        {"drops create", callArgs("dropsCreateLoad", Json{{"dark", true}})},                                                     // 8
        {"two people", nullptr, people},                                                                                          // 9
        {"np details", callArgs("nowPlayingDetails", Json{{"on", true}})},                                                       // 10
        {"wait", nullptr},                                                                                                        // 11
        {"pick the second", callArgs("nowPlayingBioIndex", Json{{"index", 1}})},                                                 // 12
        {"wait", nullptr},                                                                                                        // 13
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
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

    // The Drops create page: its URL on the Core and the launch state (no Drops for this artist: no tracks).
    const Json &dc = jget(props(8), "dropsCreate");
    CHECK(jstr(dc, "url").ends_with("/webui/dropscreate/v1/"));
    CHECK_EQ(jstr(dc, "integration"), std::string("dropscreate"));
    CHECK_EQ(jstr(dc, "contract"), std::string("1.0.0"));
    CHECK(jbool(jget(dc, "state"), "isDark"));
    CHECK(!jbool(jget(dc, "state"), "hasTracks"));

    // np.bioperformers: both interesting people (Roon has a biography for each), the first one shown; picking the second
    // keeps it by performer and points nowPlayingArtist at it.
    std::string all;
    for (size_t i = 9; i <= 13; ++i)
        all += calls(i);
    CHECK(contains(all, "Library::GetPerformer(Sooloos.Broker.Api.PerformerBase"));
    const Json &bio = jget(props(11), "nowPlayingBio");
    REQUIRE(jget(bio, "performers").is_array());
    CHECK_EQ(jget(bio, "performers").size(), size_t(2));
    CHECK_EQ(jstr(jget(bio, "performers")[0], "name"), std::string("Ana Reed"));
    CHECK_EQ(jint(bio, "index"), 0);
    CHECK_EQ(jstr(jget(props(11), "nowPlayingArtist"), "key"), std::string("21"));
    CHECK_EQ(jint(jget(props(13), "nowPlayingBio"), "index"), 1);
    CHECK_EQ(jstr(jget(props(13), "nowPlayingArtist"), "key"), std::string("22"));
}
