// loomd2 only: parity round 2, agent F (docs/roon-parity.md DT-29, DT-32, DT-41, DT-67, DT-68, DT-69, DT-131): the artist
// page's Discography views with Roon's sort, filter and Focus, the recordings view, nugs shows and the album page's nugs
// boxes, the versions' facts and the disc versions dialog, against the fake Core. Included at the end of tst_live2.cpp (its
// helpers: record, Step, InlineType, inlineValue, objectFrame, listMember, privateNetwork). Shapes from TypeDirectory.cs.

namespace {

struct AgentFTypes {
    InlineType histString, histSource, credit, partial, library, genreBox;
    int histStringList = 0, histSourceList = 0, creditList = 0, genreBoxList = 0;
};

// A DataList whose items are inline values (the HistogramItem<T> / Credit lists).
Bytes inlineDataList(uint64_t oid, int listType, const std::vector<Bytes> &items)
{
    BinaryWriter w;
    w.flexLong(oid).flexInt(listType).integer(int64_t(items.size()));
    for (const Bytes &x : items)
        w.raw(x);
    return loom::intern2::encodeRequest(loom::intern2::SrvPushObj, w.data(), std::nullopt);
}

void extendForAgentF(FakeCore &core, const std::shared_ptr<AgentFTypes> &t)
{
    core.versionsLate = true;
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    core.simpleType(api + "PerformerTracksBrowser", {{"Groups", PT::Object}, {"FilterInfo", PT::Object}});
    core.simpleType(api + "PerformerTracksGroup", {{"IsCompletePerformance", PT::Bool}, {"Items", PT::Object}});
    core.simpleType(api + "TrackBrowserItem", {{"Track", PT::Object}});
    core.dataListType(api + "PerformerTracksGroup");
    core.dataListType(api + "TrackBrowserItem");
    core.simpleType(api + "TrackBrowserFilterInfo", {{"Qualities", PT::Object}, {"Sources", PT::Object}, {"Performers", PT::Object},
                                                     {"Works", PT::Object}, {"IsCompletePerformanceCount", PT::Int},
                                                     {"IsNotCompletePerformanceCount", PT::Int}});
    t->histString.members = {{"Value", PT::String}, {"Count", PT::Int}, {"IsPriority", PT::Bool}};
    t->histString.id = core.simpleType(api + "HistogramItem<string>", t->histString.members);
    t->histStringList = core.dataListType(api + "HistogramItem<string>");
    t->histSource.members = {{"Value", PT::Enum}, {"Count", PT::Int}, {"IsPriority", PT::Bool}};
    t->histSource.id = core.simpleType(api + "HistogramItem<" + api + "MediaSource>", t->histSource.members);
    t->histSourceList = core.dataListType(api + "HistogramItem<" + api + "MediaSource>");
    core.simpleType(api + "PerformerHistogramBrowser", {{"Items", PT::Object}});
    core.simpleType(api + "WorkHistogramBrowser", {{"Items", PT::Object}});
    core.simpleType(api + "HistogramBrowserItem<" + api + "PerformerLite>", {{"Value", PT::Object}, {"Count", PT::Int}});
    core.simpleType(api + "HistogramBrowserItem<" + api + "WorkLite>", {{"Value", PT::Object}, {"Count", PT::Int}});
    core.dataListType(api + "HistogramBrowserItem<" + api + "PerformerLite>");
    core.dataListType(api + "HistogramBrowserItem<" + api + "WorkLite>");
    t->credit.members = {{"Role", PT::String}, {"Type", PT::Enum}, {"Performer", PT::Object}};
    t->credit.id = core.simpleType(api + "Credit", t->credit.members);
    t->creditList = core.dataListType(api + "Credit");
    t->partial.members = {{"Items", PT::LengthPrefixed}, {"Offset", PT::Int}, {"TotalCount", PT::Int}};
    t->partial.id = core.simpleType(api + "PartialList<" + api + "AlbumLite>", t->partial.members);
    // The Library again, as a Core that has more_from_genre (Library.SupportsOneBoxMoreFromGenre).
    t->library.members = {{"SupportsOneBoxMoreFromGenre", PT::Bool}};
    t->library.id = core.simpleType(api + "Library", t->library.members);
    t->genreBox.members = {{"Genre", PT::String}, {"StartYear", PT::NullableInt}, {"EndYear", PT::NullableInt}, {"Albums", PT::Object}};
    t->genreBox.id = core.simpleType(api + "OneBox_MoreFromGenre", t->genreBox.members);
    t->genreBoxList = core.dataListType(api + "OneBox_MoreFromGenre");

    // nugs that can stream (the scenario's account can't), and the Library with more_from_genre.
    core.initial(core.pushObject(2103, api + "Nugs", {{"LoginStatus", 4}, {"Username", "nugs-user@example.com"}, {"IsStreamingCapable", true},
                                                      {"HasValidSubscription", true}}));
    core.initial(objectFrame(loom::intern2::SrvPushObj, 10, t->library, {{"SupportsOneBoxMoreFromGenre", true}}));

    // The recordings view: one complete performance of a work, with a Focus panel (formats, sources, performers, works).
    // Asked again: none is known to be complete; then some are, and this one isn't.
    core.on("Library::BrowsePerformerTracks(", [&core, t, api, asked = std::make_shared<int>(0)](const FakeCore::Call &) {
        const int time = (*asked)++;
        Bytes o;
        o += core.pushObject(8609, api + "PerformerLite", {{"PerformerId", Value(uint64_t(61))}, {"Name", "Ines Varga"}});
        o += core.pushObject(8608, api + "PerformerLite", {{"PerformerId", Value(uint64_t(62))}, {"Name", "Orla Penn"}});
        o += core.pushList(8644, api + "DataList<" + api + "PerformerLite>", {8609});
        o += core.pushObject(8643, api + "WorkLite", {{"Title", "Suite for Quiet Rooms"}, {"WorkId", Value(uint64_t(9201))}, {"Composers", ObjRef{8644}}});
        o += core.pushObject(8607, api + "PerformanceLite", {{"Work", ObjRef{8643}}});
        o += core.pushObject(8606, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7601))}, {"Title", "Rooms"}, {"PerformedBy", "[[11|John Coltrane]]"},
                                                       {"Source", 1}});
        o += inlineDataList(8610, t->creditList, {inlineValue(t->credit, {{"Role", "Conductor"}, {"Type", 2}, {"Performer", ObjRef{8608}}})});
        o += core.pushObject(8605, api + "Track", {{"Title", "I. Andante"}, {"TrackId", Value(uint64_t(9611))}, {"LengthSeconds", 300},
                                                   {"Album", ObjRef{8606}}, {"Performance", ObjRef{8607}}, {"Credits", ObjRef{8610}},
                                                   {"PerformedBy", "John Coltrane"}, {"Source", 1}});
        o += core.pushObject(8604, api + "TrackBrowserItem", {{"Track", ObjRef{8605}}});
        o += core.pushList(8603, api + "DataList<" + api + "TrackBrowserItem>", {8604});
        o += core.pushObject(8602, api + "PerformerTracksGroup", {{"IsCompletePerformance", time == 0}, {"Items", ObjRef{8603}}});
        o += core.pushList(8601, api + "DataList<" + api + "PerformerTracksGroup>", {8602});
        // FilterInfo: Qualities, Sources, and the performer / work histogram browsers.
        o += inlineDataList(8621, t->histStringList, {inlineValue(t->histString, {{"Value", "high"}, {"Count", 5}}),
                                                       inlineValue(t->histString, {{"Value", "cd"}, {"Count", 2}})});
        o += inlineDataList(8622, t->histSourceList, {inlineValue(t->histSource, {{"Value", 0x80}, {"Count", 4}})});
        o += core.pushObject(8632, api + "HistogramBrowserItem<" + api + "PerformerLite>", {{"Value", ObjRef{8609}}, {"Count", 3}});
        o += core.pushList(8631, api + "DataList<" + api + "HistogramBrowserItem<" + api + "PerformerLite>>", {8632});
        o += core.pushObject(8630, api + "PerformerHistogramBrowser", {{"Items", ObjRef{8631}}});
        o += core.pushObject(8642, api + "HistogramBrowserItem<" + api + "WorkLite>", {{"Value", ObjRef{8643}}, {"Count", 2}});
        o += core.pushList(8641, api + "DataList<" + api + "HistogramBrowserItem<" + api + "WorkLite>>", {8642});
        o += core.pushObject(8640, api + "WorkHistogramBrowser", {{"Items", ObjRef{8641}}});
        o += core.pushObject(8620, api + "TrackBrowserFilterInfo", {{"Qualities", ObjRef{8621}}, {"Sources", ObjRef{8622}},
                                                                    {"Performers", ObjRef{8630}}, {"Works", ObjRef{8640}},
                                                                    {"IsCompletePerformanceCount", time == 1 ? 0 : 4}, {"IsNotCompletePerformanceCount", 1}});
        o += core.pushObject(8600, api + "PerformerTracksBrowser", {{"Groups", ObjRef{8601}}, {"FilterInfo", ObjRef{8620}}});
        FakeCore::Reply r;
        r.before = o;
        r.payload = BinaryWriter().flexLong(8600).data();
        r.after = FakeCore::flush();
        return r;
    });
    for (const char *m : {"PerformerTracksGroup::Load(", "PerformerHistogramBrowser::Load(", "WorkHistogramBrowser::Load("})
        core.on(m, [](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.after = FakeCore::flush();
            return r;
        });
    // The discography view: an album that is there, one the Core couldn't load and one that comes after the answer to Load.
    core.onFirst("Library::BrowsePerformerAlbums(", [&core, api](const FakeCore::Call &) {
        Bytes o;
        o += core.pushObject(8671, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7301))}, {"Title", "Giant Steps"}, {"PerformedBy", "[[11|John Coltrane]]"}});
        o += core.pushObject(8672, api + "AlbumBrowserItem", {{"Album", ObjRef{8671}}, {"LoadState", 2}});
        o += core.pushObject(8673, api + "AlbumBrowserItem", {{"LoadState", 3}});
        o += core.pushObject(8674, api + "AlbumBrowserItem", {});
        o += core.pushList(8675, api + "DataList<" + api + "AlbumBrowserItem>", {8672, 8673, 8674});
        o += core.pushObject(8676, api + "PerformerAlbumsGroup", {{"Type", "MainAlbums"}, {"Items", ObjRef{8675}}});
        o += core.pushList(8677, api + "DataList<" + api + "PerformerAlbumsGroup>", {8676});
        o += core.pushObject(8670, api + "PerformerAlbumsBrowser", {{"Groups", ObjRef{8677}}});
        FakeCore::Reply r;
        r.before = o;
        r.payload = BinaryWriter().flexLong(8670).data();
        r.after = FakeCore::flush();
        return r;
    });
    core.onFirst("PerformerAlbumsGroup::Load(", [&core, api](const FakeCore::Call &) {
        FakeCore::Reply r;
        r.after = FakeCore::flush();
        r.after += core.pushObject(8678, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7303))}, {"Title", "Crescent"}, {"PerformedBy", "[[11|John Coltrane]]"}});
        r.after += core.pushObject(8674, api + "AlbumBrowserItem", {{"Album", ObjRef{8678}}, {"LoadState", 2}});
        r.after += FakeCore::flush();
        return r;
    });
    // nugs: every artist / similar release list answers two shows.
    auto shows = [&core, t, api](const FakeCore::Call &) {
        Bytes o;
        o += core.pushObject(8651, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7651))}, {"Title", "1977-05-08 Barton Hall"}, {"Source", 0x1000}});
        o += core.pushObject(8652, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7652))}, {"Title", "1972-05-26 Lyceum"}, {"Source", 0x1000}});
        BinaryWriter items;
        items.flexInt(2).flexLong(8651).flexLong(8652);
        const Bytes list = BinaryWriter().integer(int64_t(items.size())).raw(items.data()).data();
        FakeCore::Reply r;
        r.before = o;
        r.payload = inlineValue(t->partial, {{"Items", Value(list)}, {"Offset", 0}, {"TotalCount", 2}});
        r.after = FakeCore::flush();
        return r;
    };
    for (const char *m : {"Nugs::GetArtistReleases(", "Nugs::GetArtistRecentReleases(", "Nugs::GetPopularArtistReleases(", "Nugs::GetSimilarReleases("})
        core.on(m, shows);
    core.on("Library::GetOneBoxMoreFromGenre(", [&core, t, api](const FakeCore::Call &) {
        Bytes o;
        o += core.pushObject(8661, api + "AlbumLite", {{"AlbumId", Value(uint64_t(7661))}, {"Title", "Mode for Joe"}, {"Source", 1}});
        o += core.pushList(8662, api + "DataList<" + api + "AlbumLite>", {8661});
        o += inlineDataList(8660, t->genreBoxList, {inlineValue(t->genreBox, {{"Genre", "Hard Bop"}, {"StartYear", 1960}, {"EndYear", 1969},
                                                                               {"Albums", ObjRef{8662}}})});
        FakeCore::Reply r;
        r.before = o;
        r.payload = BinaryWriter().flexLong(8660).data();
        r.after = FakeCore::flush();
        return r;
    });
}

} // namespace

TEST_CASE(loomd2AgentF)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto types = std::make_shared<AgentFTypes>();
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"connected", nullptr},                                                                                              // 0
        {"open artist", callArgs("openArtist", Json{{"key", "11"}})},                                                        // 1
        {"discography view", callArgs("artistDiscographyView",
                                      Json{{"view", Json{{"sort", "Date"}, {"text", " Giant "}, {"library", true},
                                                         {"focus", Json::array({Json{{"column", "performers"}, {"id", "8609"}},
                                                                                Json{{"column", "source"}, {"id", "128"}, {"exclude", true}}})},
                                                         {"modes", Json{{"performers", "any"}}}}}})},                        // 2
        {"recordings view", callArgs("artistRecordingsView",
                                     Json{{"view", Json{{"sort", "ReleaseDate"},
                                                        {"focus", Json::array({Json{{"column", "works"}, {"id", "8643"}}})}}}})},  // 3
        {"open album", callArgs("openAlbum", Json{{"key", "7301"}})},   // 4: Giant Steps, a discography row (GetAlbum answers Blue Train)
        {"disc versions", callArgs("discVersions", Json{{"disc", 2}, {"key", "7211"}})},                                     // 5
        {"recordings, none complete", callArgs("artistRecordingsView", Json{{"view", Json{{"sort", "Title"}}}})},            // 6
        {"recordings, others complete", callArgs("artistRecordingsView", Json{{"view", Json{{"sort", "Date"}}}})},           // 7
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, [types](FakeCore &core) { extendForAgentF(core, types); });
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](size_t i) -> const Json & { return jget(rec[i], "state"); };
    auto props = [&](size_t i) -> const Json & { return jget(state(i), "props"); };
    auto calls = [&](size_t i) { return jget(state(i), "calls").dump(); };
    auto hexStr = [](const std::string &s) { return toHex(BinaryWriter().string(s).data()); };

    // The Discography: Roon's group header and "view all" title; the scenario's artist is a classical composer only, so
    // the View menu has no Recordings.
    const Json &artist1 = jget(props(1), "artist");
    CHECK(!jstr(artist1, "oid").empty());   // Focus, bookmarks and share cards ask for it
    const Json &groups = jget(artist1, "discography");
    REQUIRE(groups.is_array() && !groups.empty());
    CHECK_EQ(jstr(groups[0], "title"), std::string("Main albums"));
    CHECK_EQ(jstr(groups[0], "viewAllTitle"), std::string("All Main albums"));
    CHECK_EQ(jstr(jget(artist1, "discographyStatus")), std::string("Loaded"));
    CHECK(!jbool(artist1, "discographyLoading"));
    REQUIRE(jget(groups[0], "albums").size() == 2);
    CHECK_EQ(jstr(jget(groups[0], "albums")[1], "title"), std::string("Crescent"));
    CHECK_EQ(jint(groups[0], "total"), 2);
    CHECK(!jbool(groups[0], "more"));
    CHECK(jbool(artist1, "classicalComposerOnly"));
    CHECK_EQ(jget(artist1, "discographyViews").dump(), std::string("[\"albums\"]"));
    // nugs can stream: the Shows tab's first page and the strip.
    const Json &shows = jget(artist1, "shows");
    CHECK_EQ(jget(shows, "rows").size(), size_t(2));
    CHECK_EQ(jstr(shows, "empty"), std::string("No nugs releases found"));
    CHECK(!jbool(shows, "more"));
    CHECK(contains(calls(1), "Nugs::GetArtistReleases(Sooloos.Broker.Api.PerformerLite, int, int, "));
    CHECK_EQ(jstr(jget(artist1, "nugsRecent"), "title"), std::string("Shows"));
    CHECK_EQ(jget(jget(artist1, "nugsRecent"), "popular").size(), size_t(2));

    // The albums view again with Roon's spec: "Date" -> OriginalReleaseDate ascending, the trimmed text filter, In library, a
    // performer required in Match any (PerformersMode Or) and TIDAL excluded (ExcludeSources [0x80]).
    const std::string disco = calls(2);
    CHECK(contains(disco, "Library::BrowsePerformerAlbums("));
    CHECK(contains(disco, hexStr("OriginalReleaseDate")));
    CHECK(contains(disco, hexStr("Giant")));
    CHECK(!contains(disco, hexStr(" Giant ")));
    CHECK_EQ(jstr(jget(jget(props(2), "artist"), "discographyView"), "sort"), std::string("Date"));

    // The recordings view: the work's title, its composer, the conductor credit, "Appears on"; the Focus panel from the
    // FilterInfo (Hi-Res, TIDAL, the performer and work histograms after their Load), the applied work selected.
    const Json &artist3 = jget(props(3), "artist");
    CHECK(contains(calls(3), "Library::BrowsePerformerTracks(Sooloos.Broker.Api.Profile, Sooloos.Broker.Api.PerformerLite, "
                             "Sooloos.Broker.Api.TrackBrowserSpec, Base.ResultCallback<Sooloos.Broker.Api.PerformerTracksBrowser>)"));
    CHECK(contains(calls(3), hexStr("Performance")));   // Grouping
    CHECK(contains(calls(3), "PerformerHistogramBrowser::Load(int, int, Base.ResultCallback)"));
    const Json &recs = jget(artist3, "recordings");
    REQUIRE(recs.is_array() && recs.size() == 1);
    CHECK_EQ(jstr(recs[0], "title"), std::string("Suite for Quiet Rooms"));
    CHECK_EQ(jstr(jat(jget(recs[0], "composedBy"), 0), "name"), std::string("Ines Varga"));
    CHECK_EQ(jstr(jat(jget(recs[0], "conductedBy"), 0), "name"), std::string("Orla Penn"));
    CHECK_EQ(jstr(recs[0], "appearsOn"), std::string("Rooms"));
    CHECK_EQ(jint(artist3, "recordingsTotal"), 1);
    std::map<std::string, Json> cols;
    for (const Json &c : jget(artist3, "recordingsFocus"))
        cols[jstr(c, "id")] = c;
    CHECK_EQ(jstr(jat(jget(cols["format"], "values"), 0), "text"), std::string("Hi-Res"));
    CHECK_EQ(jint(jat(jget(cols["format"], "values"), 0), "count"), 5);
    CHECK_EQ(jstr(jat(jget(cols["source"], "values"), 0), "text"), std::string("TIDAL"));
    CHECK_EQ(jstr(jat(jget(cols["performers"], "values"), 0), "text"), std::string("Ines Varga"));
    CHECK_EQ(jstr(cols["works"], "title"), std::string("Compositions"));
    CHECK(jbool(jat(jget(cols["works"], "values"), 0), "selected"));
    CHECK_EQ(jint(jget(artist3, "recordingsFocusCounts"), "complete"), 4);
    // Partial is said only where the Core knows of complete ones.
    CHECK(jbool(recs[0], "complete"));
    for (const auto &[at, complete] : {std::pair{6, true}, {7, false}}) {
        const Json &rows = jget(jget(props(size_t(at)), "artist"), "recordings");
        REQUIRE(rows.is_array() && rows.size() == 1);
        CHECK_EQ(jbool(rows[0], "complete"), complete);
    }

    // The album page: the nugs boxes (a show's performer) and more_from_genre's call on a Core that has it.
    const Json &album4 = jget(props(4), "album");
    CHECK_EQ(jstr(jget(album4, "nugsLiveShows"), "title"), std::string("More shows from John Coltrane"));
    CHECK_EQ(jget(jget(album4, "nugsFansAlsoListenedTo"), "albums").size(), size_t(2));
    CHECK(contains(calls(4), "Library::GetOneBoxMoreFromGenre(Sooloos.Broker.Api.AlbumLite, System.Sooid, "));
    const Json &genreBox = jat(jget(album4, "moreFromGenre"), 0);
    CHECK_EQ(jstr(genreBox, "header"), std::string("Explore"));
    CHECK_EQ(jstr(genreBox, "title"), std::string("Hard Bop"));
    CHECK_EQ(jstr(genreBox, "subheader"), std::string("1960-1969"));
    CHECK_EQ(jstr(jat(jget(genreBox, "albums"), 0), "title"), std::string("Mode for Joe"));
    // The Versions tab's facts: the streaming copy can be added to the library, the library ones can't.
    bool sawStreaming = false;
    for (const Json &v : jget(album4, "versions")) {
        CHECK(jhas(v, "tracksText"));
        if (jstr(v, "key") == "7212") {
            sawStreaming = true;
            CHECK(jbool(v, "canAddToLibrary"));
            CHECK(jbool(v, "onTidal"));
        } else {
            CHECK(!jbool(v, "canAddToLibrary"));
        }
        if (jstr(v, "key") == "7211") {   // the scenario's version with Formats, ContentSources, ContentLocations
            CHECK_EQ(jstr(v, "version"), std::string("Remaster"));
            CHECK_EQ(jstr(v, "formatText"), std::string("Mixed track formats"));
            CHECK_EQ(jstr(v, "tracksText"), std::string("4 tracks"));
            CHECK(jbool(v, "onTidal"));
            CHECK_EQ(jget(v, "storageLocations").dump(), std::string("[\"Jazz/Coltrane/Blue Train (Remaster)\"]"));
        }
    }
    CHECK(sawStreaming);

    // The disc versions dialog: the member album by id (GetAlbum(long)) and its versions by quality.
    CHECK(contains(calls(5), "Library::GetAlbum(long, Base.ResultCallback<Sooloos.Broker.Api.Album>)"));
    const Json &dv = jget(jget(props(5), "album"), "discVersions");
    CHECK_EQ(jstr(dv, "title"), std::string("Other versions"));
    CHECK_EQ(jstr(dv, "status"), std::string("loaded"));
    CHECK_EQ(jget(dv, "rows").size(), size_t(3));
    CHECK_EQ(jstr(jat(jget(dv, "rows"), 0), "tracksText"), std::string("3 tracks"));
    CHECK_EQ(jstr(jat(jget(dv, "rows"), 1), "formatText"), std::string("Mixed track formats"));
}
