// What the Core gained up to 2.76 (docs/ipc-protocol.md "Newer Core features"; LiveFeatures2.cpp and its neighbours): Continue
// Listening, copying an album's edits, plain disc headers, Library maintenance's lists and their spreadsheet, storage problems,
// a document's preview, a profile's play count. First a Core without any of it, then one with everything.
TEST_CASE(loomd2NewerFeatures)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    using loom::intern2::Args;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string saveDir = makeDir();
    const Bytes profile = fromHex("0104f8f025da53d0498315a4c56ec489e8");
    // Two artists of the session; it started 2026-12-29 21:04:05.1234567 UTC.
    const std::string session = R"({"zoneId":"arc:phone","zoneName":"Test phone","startedAt":"2026-12-29T21:04:05.1234567Z","state":"paused",
        "kind":"queue","title":"Continue","playedCount":1,"trackIds":["50:1:8801","50:1:8802","50:1:8803","50:1:8804"],
        "artists":[{"name":"Ines Varga"},{"name":"Orla Penn"}],"line":{"form":"withMore","names":["Ines Varga","Orla Penn"]}})";
    const uint64_t startedAt = ((uint64_t(1798578245) * 10000000ULL + 621355968000000000ULL) + 1234567ULL) | (1ULL << 62);

    struct Types {
        InlineType issue, info, album, book;
    };
    auto t = std::make_shared<Types>();
    auto lp = [](const std::vector<Bytes> &els) { return Value(loom::intern2::calls::listMember(els)); };
    auto refsReply = [](Bytes before, const std::vector<uint64_t> &oids) {
        BinaryWriter body;
        body.flexInt(int64_t(oids.size()));
        for (uint64_t o : oids)
            body.flexLong(o);
        FakeCore::Reply r;
        r.before = std::move(before);
        r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
        r.after = FakeCore::flush();
        return r;
    };
    auto document = [api](FakeCore &core, bool drawn) {
        const loom::fake::SceneFields f{{"AuxFileId", Value(uint64_t(61))}, {"Type", "document"}, {"PathName", "/music/Booklet.pdf"},
                                        {"Title", "Booklet"}, {"PreviewImage", drawn ? Value(ObjRef{9752}) : Value()}};
        return drawn ? core.pushObject(9752, api + "Image", {{"Url", "broker:///image/booklet.__ROON_IMAGE_SIZE__.jpg"}}) + core.updateObject(9750, api + "AuxFile", f)
                     : core.pushObject(9750, api + "AuxFile", f) + core.pushList(9751, api + "DataList<" + api + "AuxFile>", {9750});
    };
    auto extend = [=](FakeCore &core) {
        core.simpleType(api + "ClTrackLite", {{"TrackId", PT::Long}, {"Title", PT::String}, {"Album", PT::Object}});
        core.simpleType(api + "ClAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"Image", PT::Object}, {"MainPerformers", PT::Object}});
        core.simpleType(api + "AuxFile", {{"AuxFileId", PT::Long}, {"Type", PT::String}, {"PathName", PT::String}, {"Title", PT::String},
                                          {"PreviewImage", PT::Object}});
        core.dataListType(api + "AuxFile");
        t->issue.members = {{"IssueKey", PT::String}, {"Kind", PT::Enum}, {"Tier", PT::Enum}, {"Label", PT::String}, {"ReadOnlyReason", PT::Enum},
                            {"IsSnoozed", PT::Bool}};
        t->issue.id = core.simpleType(api + "StorageIssue", t->issue.members);
        t->album.members = {{"Category", PT::Enum}, {"AlbumTitle", PT::String}, {"AlbumArtist", PT::String}, {"TrackCount", PT::Int},
                            {"TrackTitles", PT::LengthPrefixed}};
        t->album.id = core.simpleType(api + "LibraryMaintenanceAlbum", t->album.members);
        t->info.members = {{"AvailableTrackCount", PT::Int}, {"DeletedTrackCount", PT::Int}, {"DisabledStorageTrackCount", PT::Int},
                           {"DeletedOtherFileCount", PT::NullableInt}, {"Albums", PT::LengthPrefixed}, {"AlbumsTruncated", PT::Bool},
                           {"AlbumsListLimit", PT::NullableInt}};
        t->info.id = core.simpleType(api + "LibraryMaintenanceInfo", t->info.members);
        t->book.members = {{"Data", PT::ByteArray}, {"FileExtension", PT::String}};
        t->book.id = core.simpleType(api + "DumpToExcelResult", t->book.members);

        core.initial(document(core, false));
        core.albumExtra = {{"AssociatedDocuments", ObjRef{9751}}};
        core.onHttpGet = [](const std::string &target) -> std::optional<Bytes> {
            return target.starts_with("/auxfile/61") ? std::optional<Bytes>("%PDF-1.4 a booklet") : std::nullopt;
        };
        auto dismissed = std::make_shared<bool>(false);
        core.on("Transport::GetContinueListening(", [=](const FakeCore::Call &) {
            return FakeCore::Reply{"", BinaryWriter().string(*dismissed ? std::string() : session).data(), {}, {}};
        });
        core.on("Transport::DismissContinueListening(", [=](const FakeCore::Call &) {
            *dismissed = true;
            return FakeCore::Reply{};
        });
        core.on("Transport::PlayContinueListening(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.on("Library::GetTrackLites(", [=, &core](const FakeCore::Call &) {
            Bytes f;
            f += core.pushObject(9741, api + "Image", {{"Url", "broker:///image/ines.__ROON_IMAGE_SIZE__.jpg"}});
            f += core.pushObject(9742, api + "PerformerLite", {{"PerformerId", Value(uint64_t(81))}, {"Name", "Ines Varga"}, {"Avatar", ObjRef{9741}}, {"AvatarCount", 1}});
            f += core.pushObject(9743, api + "PerformerLite", {{"PerformerId", Value(uint64_t(82))}, {"Name", "Orla Penn"}});
            f += core.pushObject(9744, api + "PerformerLite", {{"PerformerId", Value(uint64_t(83))}, {"Name", "Somebody Else"}});
            f += core.pushList(9745, api + "DataList<" + api + "PerformerLite>", {9744, 9743});
            f += core.pushList(9746, api + "DataList<" + api + "PerformerLite>", {9742});
            f += core.pushObject(9747, api + "ClAlbumLite", {{"AlbumId", Value(uint64_t(71))}, {"Title", "One"}, {"MainPerformers", ObjRef{9745}}});
            f += core.pushObject(9748, api + "ClAlbumLite", {{"AlbumId", Value(uint64_t(72))}, {"Title", "Two"}, {"MainPerformers", ObjRef{9746}}});
            f += core.pushObject(9749, api + "ClTrackLite", {{"TrackId", Value(uint64_t(8801))}, {"Title", "First"}, {"Album", ObjRef{9747}}});
            f += core.pushObject(9740, api + "ClTrackLite", {{"TrackId", Value(uint64_t(8802))}, {"Title", "Second"}, {"Album", ObjRef{9748}}});
            return refsReply(f, {9749, 9740});
        });
        core.on("Library::CopyAlbumEdits(", [](const FakeCore::Call &) {
            BinaryWriter body;
            body.flexInt(3).string("PerformedBy").string("Credits").string("Genres");
            return FakeCore::Reply{"", BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data(), {}, {}};
        });
        core.on("Library::SetProfilePlayCount(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.on("Library::GetMaintenanceInfo(", [=](const FakeCore::Call &) {
            const Bytes one = inlineValue(t->album, {{"Category", 1}, {"AlbumTitle", "Harbor Lights"}, {"AlbumArtist", "Ines Varga"}, {"TrackCount", 3},
                                                     {"TrackTitles", lp({BinaryWriter().string("First").data(), BinaryWriter().string("Second").data()})}});
            const Bytes two = inlineValue(t->album, {{"Category", 3}, {"TrackCount", 0}});
            return FakeCore::Reply{"", inlineValue(t->info, {{"AvailableTrackCount", 90}, {"DeletedTrackCount", 5}, {"DisabledStorageTrackCount", 1},
                                                             {"DeletedOtherFileCount", 2}, {"Albums", lp({one, two})}, {"AlbumsTruncated", true},
                                                             {"AlbumsListLimit", 500}}), {}, {}};
        });
        core.on("Library::ExportMaintenanceAlbums(", [=](const FakeCore::Call &) {
            return FakeCore::Reply{"", inlineValue(t->book, {{"Data", Value(Bytes("PK workbook"))}, {"FileExtension", ".xlsx"}}), {}, {}};
        });
        core.on("Library::SetAuxFilePreview(", [=, &core](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.after = document(core, true) + FakeCore::flush();
            return r;
        });
    };
    auto call = [](const std::string &method, Json args = Json::object()) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto update = [api](uint64_t oid, const std::string &type, const loom::fake::SceneFields &f) {
        return [=](FakeCore &core, const View &) { core.send(core.updateObject(oid, api + type, f) + FakeCore::flush()); };
    };
    auto issue = [=](bool snoozed) {
        return [=](FakeCore &core, const View &v) {
            update(2010, "Locations", {{"StorageIssues", lp({inlineValue(t->issue, {{"IssueKey", "disk-1"}, {"Kind", 4}, {"Tier", 0}, {"Label", "Music"},
                                                                                    {"ReadOnlyReason", 1}, {"IsSnoozed", snoozed}})})}})(core, v);
        };
    };
    const auto changed = [api](FakeCore &core, const View &) {
        core.send(core.event(11, api + "Transport::ContinueListeningChanged", BinaryWriter().flexLong(11).data()) + FakeCore::flush());
    };
    const Json trackMenu = call("itemMenu", Json{{"kind", "track"}, {"oid", "5210"}});
    const Json all{{"batch", Json::array({call("continueListeningPlay"), call("continueListeningDismiss"), call("continueListeningSet", Json{{"on", true}}),
                                          call("albumCopyEdits", Json{{"from", "5200"}, {"to", "5272"}}), call("trackPlayCount", Json{{"oid", "5210"}, {"count", 5}}),
                                          call("maintenanceExport", Json{{"dir", saveDir}}), call("documentOpened", Json{{"id", "9750"}})})}};
    const std::vector<Step> steps = {
        {"connected", nullptr},
        {"albums", Json{{"cmd", "fetchRows"}, {"id", "albums"}, {"start", 0}, {"count", 50}}},
        {"album", call("openAlbum", Json{{"key", "7001"}})},
        {"old menu", trackMenu},
        {"old Core", all},
        {"old event", nullptr, changed},
        {"library", nullptr, update(10, "Library", {{"AlbumCount", 1}, {"SupportsCopyAlbumEdits", true}, {"SupportsDisplayDiscMetadata", true},
                                                    {"SupportsMaintenanceExport", true}, {"SupportsSetAuxFilePreview", true}, {"SupportsSetProfilePlayCount", true}})},
        {"continue", nullptr, update(2030, "Settings", {{"MachineNameBase", "Test Core"}, {"ContinueListeningSupported", true}, {"ContinueListeningEnabled", true}})},
        {"again", nullptr, changed},
        {"play", call("continueListeningPlay")},
        {"dismiss", call("continueListeningDismiss")},
        {"switch off", call("continueListeningSet", Json{{"on", false}})},
        {"off", nullptr, update(2030, "Settings", {{"MachineNameBase", "Test Core"}, {"ContinueListeningSupported", true}})},
        {"off event", nullptr, changed},
        {"copy edits", call("albumCopyEdits", Json{{"from", "5200"}, {"to", "5272"}})},
        {"copy to itself", call("albumCopyEdits", Json{{"from", "5200"}, {"to", "5200"}})},
        {"menu", trackMenu},
        {"plays", call("trackPlayCount", Json{{"oid", "5210"}, {"count", 5}})},
        {"recorded plays", call("trackPlayCount", Json{{"oid", "5210"}, {"count", nullptr}})},
        {"no plays", call("trackPlayCount", Json{{"oid", "5210"}, {"count", -1}})},
        {"maintenance", call("maintenanceLoad")},
        {"export", call("maintenanceExport", Json{{"dir", saveDir}})},
        {"import settings", call("importSettingsSet", Json{{"changes", Json{{"DisplayDiscMetadata", false}}}})},
        {"storage", nullptr, issue(false)},
        {"snooze", call("storageIssueSnooze", Json{{"keys", Json::array({"disk-1"})}})},
        {"snoozed", nullptr, issue(true)},
        {"preview", call("documentOpened", Json{{"id", "9750"}})},
        {"preview again", call("documentOpened", Json{{"id", "9750"}})},
        {"plain discs", nullptr, [=](FakeCore &core, const View &v) {
             core.albumExtra.push_back({"HidesDiscMetadata", true});
             update(5200, "Album", {{"AlbumId", Value(uint64_t(7001))}, {"Title", "Blue Train"}, {"HidesDiscMetadata", true}})(core, v);
         }},
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto state = [&](const std::string &label) -> const Json & {
        for (size_t i = 0; i < steps.size(); ++i)
            if (steps[i].label == label)
                return jget(rec[i], "state");
        static const Json none;
        return none;
    };
    auto prop = [&](const std::string &label, const char *p) -> const Json & { return jget(jget(state(label), "props"), p); };
    auto calls = [&](const std::string &label) { return jget(state(label), "calls").dump(); };
    if (std::getenv("LOOM_DEBUG_FEATURES"))
        for (const Step &s : steps)
            std::fprintf(stderr, "%s\n  %s\n  %s\n", s.label.c_str(), calls(s.label).c_str(), prop(s.label, "continueListening").dump().c_str());

    // A Core without any of it: nothing offered, nothing sent.
    for (const auto &[name, on] : prop("old menu", "coreFeatures").items())
        CHECK_EQ(name + (jbool(prop("old menu", "coreFeatures"), name) ? " on" : " off"), name + " off");
    CHECK_EQ(int(prop("old menu", "coreFeatures").size()), 6);
    CHECK(!contains(jget(prop("old menu", "trackMenu"), "menu").dump(), "setPlayCount"));
    CHECK_EQ(calls("old Core"), std::string("[]"));
    CHECK_EQ(calls("old event"), std::string("[]"));
    CHECK(prop("old Core", "continueListening") == Json({{"supported", false}, {"enabled", false}, {"session", nullptr}}));
    CHECK_EQ(calls("library"), std::string("[]"));
    CHECK(jbool(prop("library", "coreFeatures"), "copyAlbumEdits") && jbool(prop("library", "coreFeatures"), "profilePlayCount"));
    CHECK(!jbool(prop("library", "coreFeatures"), "continueListening"));

    // Continue Listening: asked for this profile and zone, the artists found among the tracks' own.
    CHECK(contains(calls("continue"), "Transport::GetContinueListening(System.Sooid, string, Base.ResultCallback<string>) " + toHex(Args().sooid(profile).data())));
    const Json &shown = jget(prop("continue", "continueListening"), "session");
    CHECK_EQ(jstr(shown, "text"), std::string("With Ines Varga, Orla Penn, and more"));
    CHECK_EQ(jstr(shown, "countText"), std::string("3 tracks left"));
    CHECK(jget(shown, "progress") == Json(0.25));
    CHECK(jbool(shown, "arc") && !jbool(shown, "radio"));
    CHECK_EQ(jstr(shown, "zoneName"), std::string("Test phone"));
    const Json &faces = jget(shown, "portraits");
    REQUIRE(faces.is_array() && faces.size() == 2);
    CHECK_EQ(jstr(faces[0], "name") + ", " + jstr(faces[1], "name"), std::string("Ines Varga, Orla Penn"));
    CHECK(contains(jstr(faces[0], "image"), "ines"));
    CHECK(contains(calls("again"), "Transport::GetContinueListening("));
    CHECK(contains(calls("play"), "Transport::PlayContinueListening(Sooloos.Broker.Api.Zone, System.Sooid, string, Base.ResultCallback) "
                                      + toHex(Args().ref(20).sooid(profile).str("arc:phone").data())));
    CHECK(contains(calls("dismiss"), "Transport::DismissContinueListening(System.Sooid, string, System.DateTime, Base.ResultCallback) "
                                         + toHex(Args().sooid(profile).str("arc:phone").int64(startedAt).data())));
    CHECK(jget(prop("dismiss", "continueListening"), "session").is_null());
    CHECK(contains(calls("switch off"), "Settings::SetContinueListeningEnabled(bool) 00"));
    CHECK(prop("off", "continueListening") == Json({{"supported", true}, {"enabled", false}, {"session", nullptr}}));
    CHECK_EQ(calls("off event"), std::string("[]"));

    // Copy edits.
    CHECK(contains(calls("copy edits"), "Library::CopyAlbumEdits(Sooloos.Broker.Api.AlbumBase, Sooloos.Broker.Api.AlbumBase, "
                                        "Base.ResultCallback<System.Collections.Generic.IList<string>>) " + toHex(Args().ref(5200).ref(5272).data())));
    CHECK(jbool(prop("copy edits", "callResult"), "ok"));
    CHECK_EQ(jstr(prop("copy edits", "callResult"), "text"), std::string("Edits copied: artist, credits, genres"));
    CHECK_EQ(calls("copy to itself"), std::string("[]"));
    CHECK(!jbool(prop("copy to itself", "callResult"), "ok"));

    // Play count.
    CHECK(contains(jget(prop("menu", "trackMenu"), "menu").dump(), "setPlayCount"));
    const std::string setPlays = "Library::SetProfilePlayCount(System.Sooid, Sooloos.Broker.Api.TrackBase, int?, Base.ResultCallback) ";
    CHECK(contains(calls("plays"), setPlays + toHex(Args().sooid(profile).ref(5210).data()) + "0105"));
    CHECK(contains(calls("recorded plays"), setPlays + toHex(Args().sooid(profile).ref(5210).data()) + "00"));
    CHECK_EQ(calls("no plays"), std::string("[]"));
    CHECK_EQ(jstr(prop("no plays", "callResult"), "text"), std::string("Please enter a whole number of plays."));

    // Library maintenance.
    const Json &clean = jget(prop("maintenance", "libraryMaintenance"), "cleanUp");
    REQUIRE(jget(clean, "rows").size() == 3 && jget(clean, "albums").size() == 2);
    CHECK_EQ(jstr(jget(clean, "rows")[0], "label"), std::string("Clean up 5 deleted files"));
    CHECK_EQ(jstr(jget(clean, "rows")[0], "split"), std::string("3 tracks, 2 images or PDFs"));
    CHECK_EQ(jstr(jget(clean, "rows")[2], "label"), std::string("Clean up 1 file that is associated with disabled storage locations"));
    CHECK_EQ(jstr(jget(clean, "albums")[0], "text"), std::string("deleted · 3 tracks"));
    CHECK_EQ(jget(jget(clean, "albums")[0], "tracks").dump() + jstr(jget(clean, "albums")[0], "more"), std::string(R"(["First","Second"]and 1 more)"));
    CHECK_EQ(jstr(jget(clean, "albums")[1], "title"), std::string("Unknown album"));
    CHECK(contains(jstr(clean, "note"), "Up to 500 albums"));
    const Json &saved = jget(prop("export", "libraryMaintenance"), "export");
    CHECK_EQ(jstr(saved, "state"), std::string("saved"));
    CHECK(jstr(saved, "path").starts_with(saveDir + "/LibraryMaintenance-") && jstr(saved, "path").ends_with(".xlsx"));
    CHECK_EQ(std::string(readFile(jstr(saved, "path")).value_or(Bytes())), std::string("PK workbook"));

    // "Display disc metadata" for the whole library: LibrarySettingsEdit's 14th member, bool? false.
    CHECK(contains(calls("import settings"), "Library::EditSettings(Sooloos.Broker.Api.LibrarySettingsEdit, Base.ResultCallback)"));
    CHECK(contains(calls("import settings"), "030e0000"));

    // Storage problems.
    const Json &issues = jget(prop("storage", "storage"), "issues");
    REQUIRE(issues.is_array() && issues.size() == 1);
    CHECK_EQ(jstr(issues[0], "kind") + " " + jstr(issues[0], "severity") + " " + jstr(issues[0], "drive"), std::string("driveReadOnly warning Music"));
    CHECK(contains(jstr(issues[0], "text"), "without ejecting"));
    CHECK(contains(jstr(prop("storage", "storage"), "issuesUrl"), "/#storage"));
    CHECK(contains(jget(prop("storage", "alerts"), "items").dump(), "storage-problems"));
    CHECK(contains(jget(prop("storage", "alerts"), "items").dump(), R"("args":{"keys":["disk-1"]})"));
    CHECK(contains(calls("snooze"), "Locations::SnoozeStorageIssue(string) " + toHex(Args().str("disk-1").data())));
    CHECK(jbool(jget(prop("snoozed", "storage"), "issues")[0], "snoozed"));
    CHECK(!contains(jget(prop("snoozed", "alerts"), "items").dump(), "storage-problems"));

    // A document's preview, stored once.
    CHECK_EQ(jstr(jget(prop("album", "album"), "documents")[0], "preview"), std::string());
    CHECK(contains(calls("preview"), "Library::SetAuxFilePreview(Sooloos.Broker.Api.AuxFile, System.Byte[], Base.ResultCallback) "
                                         + toHex(Args().ref(9750).bytes(Bytes("a page")).data())));
    CHECK(contains(jstr(jget(prop("preview", "album"), "documents")[0], "preview"), "booklet"));
    CHECK_EQ(calls("preview again"), std::string("[]"));

    // Plain disc headers.
    CHECK(!jbool(prop("album", "album"), "hidesDiscMetadata"));
    CHECK(contains(jget(prop("album", "album"), "discHeaders").dump(), "Side A"));
    CHECK(jbool(prop("plain discs", "album"), "hidesDiscMetadata"));
    CHECK(!contains(jget(prop("plain discs", "album"), "discHeaders").dump(), "Side A"));
    CHECK_EQ(int(jget(prop("plain discs", "album"), "tracks").size()), 3);

    std::error_code ec;
    if (!saveDir.empty())
        std::filesystem::remove_all(saveDir, ec);
}
