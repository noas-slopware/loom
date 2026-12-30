#include "roon2/intern/EditCalls.h"

// loomd2 only: the editors of batch 8 (docs/roon-parity.md) against the fake Core. Included by tst_live2.cpp (its helpers:
// record, Step, InlineType, inlineValue, privateNetwork).

TEST_CASE(loomd2Editors)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto objects = [api](FakeCore &core) {
        Bytes f;
        f += core.pushObject(9801, api + "EdAlbumLite", {{"AlbumId", Value(uint64_t(7801))}, {"Title", "Harbor Lights"}, {"Source", 1}});
        f += core.pushObject(9821, api + "EdPerformerLite", {{"PerformerId", Value(uint64_t(81))}, {"Name", "Ines Varga"}, {"Source", 1}});
        f += core.pushObject(9822, api + "EdPerformerLite", {{"PerformerId", Value(uint64_t(82))}, {"Name", "Orla Penn"}, {"Source", 1}});
        f += core.pushObject(9803, api + "EdAlbumLite", {{"AlbumId", Value(uint64_t(7803))}, {"Title", "Slow Tide"}, {"Source", 1}});
        return f;
    };
    // IList<T> members as the Core sends them: LengthPrefixed (integer(len) + count + elements).
    auto list = [](const std::vector<Bytes> &els) { return Value(loom::intern2::calls::listMember(els)); };
    auto extend = [api, objects, list](FakeCore &core) {
        core.simpleType(api + "EdAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"Source", PT::Int}});
        core.simpleType(api + "EdPerformerLite", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"Source", PT::Int}});
        auto refStr = std::make_shared<InlineType>(), optEnum = std::make_shared<InlineType>(), strList = std::make_shared<InlineType>(),
             optBool = std::make_shared<InlineType>();
        auto creditList = std::make_shared<InlineType>(), credit = std::make_shared<InlineType>(), album = std::make_shared<InlineType>();
        auto performer = std::make_shared<InlineType>(), mapping = std::make_shared<InlineType>(), mappings = std::make_shared<InlineType>();
        refStr->members = {{"MetadataValue", PT::String}, {"EditValue", PT::String}, {"Value", PT::String}, {"HasMetadataLayer", PT::Bool},
                           {"HasLocalLayer", PT::Bool}};
        refStr->id = core.simpleType(api + "EditRequiredRefInfo<string>", refStr->members);
        optEnum->members = {{"Value", PT::NullableEnum}, {"MetadataValue", PT::NullableEnum}, {"HasMetadataLayer", PT::Bool}};
        optEnum->id = core.simpleType(api + "EditOptionalValInfo<Sooloos.Broker.Api.AlbumType>", optEnum->members);
        optBool->members = {{"Value", PT::NullableBool}, {"EditValue", PT::NullableBool}, {"HasEditLayer", PT::Bool}};
        optBool->id = core.simpleType(api + "EditOptionalValInfo<bool>", optBool->members);
        strList->members = {{"Values", PT::LengthPrefixed}, {"MetadataValues", PT::LengthPrefixed}, {"LocalValues", PT::LengthPrefixed},
                            {"HasMetadataLayer", PT::Bool}, {"HasLocalLayer", PT::Bool}};
        strList->id = core.simpleType(api + "EditListInfo<string>", strList->members);
        credit->members = {{"Role", PT::String}, {"Type", PT::Enum}, {"Performer", PT::Object}};
        credit->id = core.simpleType(api + "Credit", credit->members);
        creditList->members = {{"Values", PT::LengthPrefixed}, {"BaseValues", PT::LengthPrefixed}};
        creditList->id = core.simpleType(api + "EditListInfo<Sooloos.Broker.Api.Credit>", creditList->members);
        album->members = {{"Album", PT::Object}, {"Title", PT::Object}, {"Type", PT::Object}, {"Labels", PT::Object}, {"Credits", PT::Object},
                          {"DisplayDiscMetadata", PT::Object}};
        album->id = core.simpleType(api + "AlbumEditInfo", album->members);
        performer->members = {{"Performer", PT::Object}, {"Name", PT::Object}};
        performer->id = core.simpleType(api + "PerformerEditInfo", performer->members);
        mapping->members = {{"SourcePerformer", PT::Object}, {"TargetPerformer", PT::Object}};
        mapping->id = core.simpleType(api + "PerformerMappingInfo", mapping->members);
        mappings->members = {{"Mappings", PT::LengthPrefixed}};
        mappings->id = core.simpleType(api + "PerformerMappingEditInfo", mappings->members);
        auto reply = [&core, objects](Bytes payload) {
            FakeCore::Reply r;
            r.before = objects(core);
            r.payload = std::move(payload);
            r.after = FakeCore::flush();
            return r;
        };
        core.on("Library::GetAlbumEditInfo(Sooloos.Broker.Api.AlbumBase", [=](const FakeCore::Call &) {
            const Bytes cr = inlineValue(*credit, {{"Role", "Producer"}, {"Type", 3}, {"Performer", ObjRef{9821}}});
            return reply(inlineValue(*album, {
                {"Album", ObjRef{9801}},
                {"Title", Value(inlineValue(*refStr, {{"MetadataValue", "Harbor Lights"}, {"Value", "Harbor Lights"}, {"HasMetadataLayer", true}}))},
                {"Type", Value(inlineValue(*optEnum, {{"Value", 5}, {"MetadataValue", 5}, {"HasMetadataLayer", true}}))},
                {"Labels", Value(inlineValue(*strList, {{"Values", list({BinaryWriter().string("Blue Note").data()})},
                                                        {"MetadataValues", list({BinaryWriter().string("Blue Note").data()})},
                                                        {"HasMetadataLayer", true}}))},
                {"DisplayDiscMetadata", Value(inlineValue(*optBool, {{"Value", false}, {"EditValue", false}, {"HasEditLayer", true}}))},
                {"Credits", Value(inlineValue(*creditList, {{"Values", list({cr})}, {"BaseValues", list({cr})}}))}}));
        });
        // The multi editor's read: two AlbumEditInfo (credits only).
        core.on("Library::GetAlbumEditInfo(System.Collections.Generic.IEnumerable", [=](const FakeCore::Call &) {
            const Bytes cr = inlineValue(*credit, {{"Role", "Producer"}, {"Type", 3}, {"Performer", ObjRef{9821}}});
            BinaryWriter body;
            body.flexInt(2);
            for (uint64_t a : {9801, 9803})
                body.raw(inlineValue(*album, {{"Album", ObjRef{a}}, {"Credits", Value(inlineValue(*creditList, {{"Values", list({cr})}}))}}));
            return reply(BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data());
        });
        core.on("Library::GetPerformerEditInfo(Sooloos.Broker.Api.PerformerBase", [=](const FakeCore::Call &) {
            return reply(inlineValue(*performer, {{"Performer", ObjRef{9821}},
                                                  {"Name", Value(inlineValue(*refStr, {{"Value", "Ines Varga"}, {"MetadataValue", "Ines Varga"},
                                                                                       {"HasMetadataLayer", true}}))}}));
        });
        core.on("Library::GetPerformerMappingEditInfo(", [=](const FakeCore::Call &) {
            return reply(inlineValue(*mappings, {{"Mappings", list({inlineValue(*mapping, {{"SourcePerformer", ObjRef{9822}},
                                                                                            {"TargetPerformer", ObjRef{9821}}})})}}));
        });
        for (const char *m : {"Library::Edit(", "Library::EditPerformerMappings(", "Library::EditGenreMappings("})
            core.on(m, [](const FakeCore::Call &) { return FakeCore::Reply{}; });
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto push = [objects](const std::string &label) {
        return Step{label, nullptr, [objects](FakeCore &core, const View &) { core.send(objects(core) + FakeCore::flush()); }};
    };
    const auto discs = [](const char *how) {   // the multi editor with "Set preference for the discs of" alone
        return Json{{"kind", "album"}, {"oids", Json::array({"9801", "9803"})}, {"fields", Json::object()}, {"prefs", Json{{"displayDiscMetadata", how}}}};
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        push("objects"),                                                                                                       // 1
        {"album editor", callArgs("editLoad", Json{{"kind", "album"}, {"oid", "9801"}})},                                      // 2
        {"album save", callArgs("editSave", Json{{"kind", "album"}, {"oid", "9801"},
                                                 {"fields", Json{{"title", Json{{"pref", "edit"}, {"value", "Harbor Lights (Live)"}}},
                                                                 {"type", Json{{"pref", "edit"}, {"value", "Single"}}},
                                                                 {"labels", Json{{"pref", "meta"}, {"values", Json::array({"Impulse!"})}}},
                                                                 {"credits", Json{{"values", Json::array({Json{{"performer", Json{{"name", "Mara Quill"}}},
                                                                                                               {"role", "Engineer"}}})}}}}}})}, // 3
        {"album revert", callArgs("editRevert", Json{{"kind", "album"}, {"oids", Json::array({"9801"})},
                                                     {"fields", Json::array({"title", "labels"})}})},                           // 4
        {"artist editor", callArgs("editLoad", Json{{"kind", "artist"}, {"oid", "9821"}})},                                     // 5
        {"unmerge list", callArgs("libraryMappingsLoad", Json{{"what", "artists"}})},                                          // 6
        {"unmerge", callArgs("unmerge", Json{{"kind", "artist"}, {"sources", Json::array({"9822"})}})},                        // 7
        {"hide genre", callArgs("genreMappingHide", Json{{"fileGenre", "Rock"}})},                                             // 8
        {"multi editor", callArgs("editLoad", Json{{"kind", "album"}, {"oids", Json::array({"9801", "9803"})}})},              // 9
        {"multi save", callArgs("editSave", Json{{"kind", "album"}, {"oids", Json::array({"9801", "9803"})},
                                                 {"fields", Json{{"credits", Json{{"adds", Json::array({Json{{"performer", Json{{"name", "Mara Quill"}}},
                                                                                                        {"role", "Mixer"}}})},
                                                                                  {"removes", Json::array()}}}}},
                                                 {"prefs", Json{{"mainImage", "base"}, {"trackImportDate", "creation"}, {"displayDiscMetadata", "hide"}}}})},  // 10
        {"artist picker", callArgs("artistPicker", Json{{"filter", "zzzz"}})},                                            // 11
        push("objects again"),                                                                                                 // 12
        {"multi editor 2", callArgs("editLoad", Json{{"kind", "album"}, {"oids", Json::array({"9801", "9803"})}})},            // 13
        {"multi save, old Core", callArgs("editSave", discs("hide"))},                                                    // 14
        {"disc metadata", nullptr, [api, objects](FakeCore &core, const View &) {
             core.send(objects(core) + core.updateObject(10, api + "Library", {{"SupportsDisplayDiscMetadata", true}}) + FakeCore::flush()); }},   // 15
        {"multi editor 3", callArgs("editLoad", Json{{"kind", "album"}, {"oids", Json::array({"9801", "9803"})}})},            // 16
        {"multi save discs", callArgs("editSave", discs("hide"))},                                                        // 17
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
    if (std::getenv("LOOM_DEBUG_EDITORS"))
        for (size_t i = 0; i < steps.size(); ++i)
            std::fprintf(stderr, "%zu %s\n%s\n%s\n%s\n", i, steps[i].label.c_str(), calls(i).c_str(), jget(state(i), "messages").dump().c_str(),
                         jget(props(i), "editInfo").dump().c_str());

    // The album editor: every field the Core sent, Roon's labels, where each comes from, the revert rows.
    const Json &ei = jget(props(2), "editInfo");
    CHECK(contains(calls(2), "Library::GetAlbumEditInfo(Sooloos.Broker.Api.AlbumBase, Base.ResultCallback<Sooloos.Broker.Api.AlbumEditInfo>)"));
    CHECK_EQ(jstr(ei, "kind"), std::string("album"));
    CHECK_EQ(jstr(jget(ei, "title"), "value"), std::string("Harbor Lights"));
    CHECK_EQ(jstr(jget(ei, "title"), "preference"), std::string("meta"));
    CHECK_EQ(jstr(jget(ei, "type"), "value"), std::string("ExtendedPlay"));
    CHECK_EQ(jstr(jget(ei, "type"), "label"), std::string("Album type"));
    CHECK_EQ(jget(jget(ei, "labels"), "meta").dump(), std::string("[\"Blue Note\"]"));
    CHECK_EQ(jstr(jget(jget(jget(ei, "credits"), "base")[0], "performer"), "name"), std::string("Ines Varga"));
    CHECK_EQ(jstr(jget(jget(ei, "credits"), "base")[0], "role"), std::string("Producer"));
    CHECK_EQ(jstr(jget(ei, "revert")[0], "label"), std::string("Title"));
    CHECK_EQ(jstr(jget(ei, "displayDiscMetadata"), "label"), std::string("Disc metadata"));
    CHECK(jget(jget(ei, "displayDiscMetadata"), "value") == Json(false));
    CHECK_EQ(jstr(jget(ei, "displayDiscMetadata"), "preference"), std::string("edit"));
    // The multi editor's preference: one Library::Edit, and nothing for a Core without the member.
    // (AlbumEdit{AlbumId 7801, DisplayDiscMetadata (24): EditOptionalVal{EditValue false}}).
    CHECK(jbool(jget(props(17), "coreFeatures"), "displayDiscMetadata") && !jbool(jget(props(14), "coreFeatures"), "displayDiscMetadata"));
    CHECK(!contains(calls(14), "Library::Edit("));
    // A Core without the feature, a save that does go out (step 10): the rest is sent, the disc preference is left out.
    CHECK(contains(calls(10), "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(!contains(calls(10), "01bc7918"));
    CHECK(contains(calls(17), "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(contains(calls(17), "01bc7918"));

    // The save: one Library::Edit with the new artist's PerformerEdit (Name "Mara Quill") and the AlbumEdit (AlbumId 7801).
    const std::string c3 = calls(3);
    CHECK(contains(c3, "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(contains(c3, toHex(Bytes("Mara Quill"))));
    CHECK(contains(c3, toHex(Bytes("Engineer"))));
    CHECK(contains(c3, toHex(Bytes("Impulse!"))));
    CHECK(contains(c3, toHex(Bytes("Blue Note"))));   // removed from the metadata layer
    CHECK(contains(c3, "01bc79"));                    // AlbumId 7801
    CHECK(contains(c3, "Library::GetAlbumEditInfo("));   // the editor again
    CHECK(!contains(jget(state(3), "messages").dump(), "couldn't"));

    // Revert: ClearEdits on the title and the labels.
    CHECK(contains(calls(4), "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));

    // The artist editor.
    const Json &ai = jget(props(5), "editInfo");
    CHECK(contains(calls(5), "Library::GetPerformerEditInfo(Sooloos.Broker.Api.PerformerBase"));
    CHECK_EQ(jstr(ai, "kind"), std::string("artist"));
    CHECK_EQ(jstr(jget(ai, "name"), "value"), std::string("Ines Varga"));
    CHECK_EQ(jstr(jget(ai, "name"), "label"), std::string("Name"));
    CHECK_EQ(jstr(ai, "performerId"), std::string("81"));

    // Un-merge artists: the list, then RemoveMappings = the source.
    const Json &lm = jget(props(6), "libraryMappings");
    REQUIRE(jget(lm, "artists").is_array() && jget(lm, "artists").size() == 1);
    CHECK_EQ(jstr(jget(jget(lm, "artists")[0], "source"), "name"), std::string("Orla Penn"));
    CHECK_EQ(jstr(jget(jget(lm, "artists")[0], "target"), "name"), std::string("Ines Varga"));
    CHECK(jget(jget(lm, "supported"), "performers").is_boolean());
    CHECK(contains(calls(7), "Library::EditPerformerMappings(Sooloos.Broker.Api.PerformerMappingEdit, Base.ResultCallback)"));
    CHECK(contains(calls(7), "cc5e"));   // the source: a ref to 9822
    CHECK(contains(calls(8), "Library::EditGenreMappings(Sooloos.Broker.Api.GenreMappingEdit, Base.ResultCallback)"));
    CHECK(contains(calls(8), toHex(Bytes("Rock"))));

    // The multi editor: the credits of both albums (once), then a credit added with a new artist (its PerformerEdit in the
    // same Library::Edit), and ManyAlbumEdit's preferences: artwork "Prefer best" (MainImage.ClearPreferLocalValue) and the
    // tracks' import date from the file creation time as TrackEdit{TracksFromAlbumId: 7801, SetImportDateToFileCreationTime}.
    const Json &mf = jget(jget(props(9), "editInfo"), "fields");
    REQUIRE(jget(jget(mf, "credits"), "values").is_array());
    CHECK_EQ(jget(jget(mf, "credits"), "values").size(), size_t(1));
    const std::string c10 = calls(10);
    CHECK(contains(c10, "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(contains(c10, toHex(Bytes("Mara Quill"))));
    CHECK(contains(c10, toHex(Bytes("Mixer"))));
    CHECK(contains(c10, "0101bc79"));   // TracksFromAlbumId 7801 (long?), no TrackId
    CHECK(contains(c10, "1401"));       // SetImportDateToFileCreationTime
    CHECK(contains(c10, "040100"));     // MainImage: ClearPreferLocalValue, the end of the unit

    // The artist picker: Roon's people browser with what was typed, as rows the editors can take as a performer {id, name}.
    CHECK(contains(calls(11), "Library::VirtualPerformerQuery("));
    CHECK(contains(calls(11), toHex(Bytes("zzzz"))));   // (the record has the bytes sorted)
    const Json &matches = jget(props(11), "artistPicker"), &found = jget(matches, "rows");
    CHECK_EQ(jstr(matches, "filter"), std::string("zzzz"));
    CHECK(!jbool(matches, "loading"));
    REQUIRE(found.is_array() && !found.empty());
    CHECK_EQ(jint(matches, "total"), int(found.size()));
    CHECK(!jstr(found[0], "name").empty() && !jstr(found[0], "key").empty());
}

// The track grouping editor and the metadata wizard's first step against the fake Core: two files of one album with the
// same disc and track number (Roon asks to organize them), the save as one Library::Edit with a new album's temporary id.
TEST_CASE(loomd2Albumizer)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    auto tagsOf = [](const std::vector<std::pair<std::string, std::string>> &kv) {
        BinaryWriter body;
        body.flexInt(int64_t(kv.size()));
        for (const auto &[k, v] : kv) {
            const Bytes one = BinaryWriter().string(k).string(v).data();
            body.integer(int64_t(one.size())).raw(one);
        }
        return Value(BinaryWriter().integer(int64_t(body.size())).raw(body.data()).data());
    };
    auto objects = [api, tagsOf](FakeCore &core) {
        Bytes f;
        f += core.pushObject(9801, api + "EdAlbumLite", {{"AlbumId", Value(uint64_t(7801))}, {"Title", "Harbor Lights"}, {"Source", 1}});
        f += core.pushObject(9811, api + "EdTrackLite", {{"TrackId", Value(uint64_t(8811))}, {"Title", "One"}, {"MediaNumber", 1}, {"TrackNumber", 1}});
        f += core.pushObject(9812, api + "EdTrackLite", {{"TrackId", Value(uint64_t(8812))}, {"Title", "Two"}, {"MediaNumber", 1}, {"TrackNumber", 1}});
        f += core.pushObject(9802, api + "EdAlbumLite", {{"AlbumId", Value(uint64_t(7802))}, {"Title", "Harbor Lights (Deluxe)"}, {"Source", 0}});
        f += core.pushObject(9813, api + "EdTrackLite", {{"TrackId", Value(uint64_t(8813))}, {"Title", "One"}, {"MediaNumber", 1}, {"TrackNumber", 1}});
        f += core.pushObject(9814, api + "EdTrackLite", {{"TrackId", Value(uint64_t(8814))}, {"Title", "Two"}, {"MediaNumber", 1}, {"TrackNumber", 2}});
        f += core.pushObject(9851, api + "EdExtendedTrackInfo",
                             {{"Track", ObjRef{9811}}, {"ContentSource", 1}, {"UserVisiblePath", "/music/A/01 One.flac"},
                              {"FileTagsMulti", tagsOf({{"title", "One"}, {"album", "Harbor Lights"}, {"tracknumber", "1/2"}, {"length", "200"}})}});
        f += core.pushObject(9852, api + "EdExtendedTrackInfo",
                             {{"Track", ObjRef{9812}}, {"ContentSource", 1}, {"UserVisiblePath", "/music/B/01 Two.flac"},
                              {"FileTagsMulti", tagsOf({{"TITLE", "Two"}, {"ALBUM", "Harbor Lights"}, {"TRACKNUMBER", "1"}})}});
        return f;
    };
    auto refList = [](const std::vector<uint64_t> &oids) {
        BinaryWriter body;
        body.flexInt(int64_t(oids.size()));
        for (uint64_t o : oids)
            body.flexLong(o);
        return BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
    };
    auto extend = [api, objects, refList](FakeCore &core) {
        core.simpleType(api + "EdAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"Source", PT::Int}});
        core.simpleType(api + "EdTrackLite", {{"TrackId", PT::Long}, {"Title", PT::String}, {"MediaNumber", PT::Int}, {"TrackNumber", PT::Int}});
        core.simpleType(api + "EdExtendedTrackInfo", {{"Track", PT::Object}, {"ContentSource", PT::Int}, {"UserVisiblePath", PT::String},
                                                       {"FileTagsMulti", PT::LengthPrefixed}});
        auto reply = [&core, objects](Bytes payload) {
            FakeCore::Reply r;
            r.before = objects(core);
            r.payload = std::move(payload);
            r.after = FakeCore::flush();
            return r;
        };
        for (const char *m : {"Library::GetAlbumTrackLitesIncludingHidden(", "Library::GetAlbumTrackLites("})
            core.on(m, [=](const FakeCore::Call &) { return reply(refList({9811, 9812})); });
        core.on("Library::GetExtendedTrackInfo(System.Collections.Generic.IEnumerable", [=](const FakeCore::Call &) {
            return reply(refList({9851, 9852}));
        });
        core.on("Library::Edit(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        // The Metadata service: one candidate album (9802) with two tracks; one edition of it.
        auto result = std::make_shared<InlineType>(), edition = std::make_shared<InlineType>();
        result->members = {{"Albums", PT::LengthPrefixed}};
        result->id = core.simpleType(api + "MetadataSearchResult", result->members);
        edition->members = {{"AlbumEditionId", PT::NullableLong}, {"Album", PT::Object}, {"Tracks", PT::LengthPrefixed}, {"Confidence", PT::Int},
                            {"ReleaseTitle", PT::String}};
        edition->id = core.simpleType(api + "MatchingEdition", edition->members);
        auto refsValue = [](std::vector<uint64_t> oids) {
            std::vector<Bytes> els;
            for (uint64_t o : oids)
                els.push_back(BinaryWriter().flexLong(o).data());
            return Value(loom::intern2::calls::listMember(els));
        };
        core.on("Metadata::AutomaticSearch(", [=](const FakeCore::Call &) { return reply(inlineValue(*result, {{"Albums", refsValue({9802})}})); });
        core.on("Metadata::GetMatchingEditions(", [=](const FakeCore::Call &) {
            BinaryWriter body;
            body.flexInt(1);
            body.raw(inlineValue(*edition, {{"Album", ObjRef{9802}}, {"Tracks", refsValue({9813, 9814})}, {"Confidence", 90},
                                            {"ReleaseTitle", "Harbor Lights"}}));
            return reply(BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data());
        });
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto push = [objects](const std::string &label) {
        return Step{label, nullptr, [objects](FakeCore &core, const View &) { core.send(objects(core) + FakeCore::flush()); }};
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},
        push("objects"),                                                                                                   // 1
        {"group tracks", callArgs("albumizerStart", Json{{"albums", Json::array({"9801"})}})},                            // 2
        {"organize", callArgs("albumizerOrganize", Json::object())},                                                      // 3
        {"save", callArgs("albumizerSave", Json::object())},                                                              // 4
        {"identify", callArgs("identifyStart", Json{{"oid", "9801"}})},                                                    // 5
        {"choose", callArgs("identifyChoose", Json{{"oid", "9802"}})},                                                     // 6
        {"identify save", callArgs("identifySave", Json::object())},                                                       // 7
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
    if (std::getenv("LOOM_DEBUG_EDITORS"))
        for (size_t i = 0; i < steps.size(); ++i)
            std::fprintf(stderr, "%zu %s\n%s\n%s\n%s\n%s\n", i, steps[i].label.c_str(), calls(i).c_str(), jget(state(i), "messages").dump().c_str(),
                         jget(props(i), "albumizer").dump().c_str(), jget(props(i), "identify").dump().c_str());

    // Loaded: one disc, both tracks 1-1, the duplicate warning and Roon's "Organize discs" question; the files are in two
    // folders under /music/.
    CHECK(contains(calls(2), "Library::GetAlbumTrackLitesIncludingHidden(Sooloos.Broker.Api.AlbumBase"));
    CHECK(contains(calls(2), "Library::GetExtendedTrackInfo(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.TrackBase>, "
                             "Sooloos.Broker.Api.ExtendedTrackInfoIntent"));
    const Json &a2 = jget(props(2), "albumizer");
    CHECK_EQ(jstr(a2, "title"), std::string("Edit track grouping"));
    CHECK(jbool(a2, "hasDuplicates"));
    CHECK(jget(a2, "confirmFixDuplicates").is_object());
    CHECK_EQ(jstr(a2, "summary"), std::string("All tracks are located in /music/"));
    CHECK_EQ(jstr(a2, "saveLabel"), std::string("Create album (1 disc, 2 tracks)"));
    // Organize: the second folder's track goes to disc 2.
    const Json &a3 = jget(props(3), "albumizer");
    CHECK(!jbool(a3, "hasDuplicates"));
    CHECK_EQ(jget(a3, "discs").size(), size_t(2));
    CHECK_EQ(jstr(a3, "saveLabel"), std::string("Create album (2 discs, 2 tracks)"));
    // Save: one Library::Edit, both TrackEdits on the new album's temporary id ((1 << 8) | 0x1E = 0x11E: flexLong 821e).
    CHECK(contains(calls(4), "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(contains(calls(4), "821e"));
    CHECK(jbool(jget(props(4), "albumizer"), "saved"));
    // The wizard reads the files the same way and asks the Metadata service with their clean tags.
    CHECK(contains(calls(5), "Library::GetAlbumTrackLites(Sooloos.Broker.Api.AlbumBase"));
    CHECK(contains(calls(5), "Library::GetExtendedTrackInfo(System.Collections.Generic.IEnumerable<long>"));
    CHECK(contains(calls(5), "Metadata::AutomaticSearch("));
    CHECK(contains(calls(5), toHex(Bytes("TRACKNUMBER"))));
    const Json &id5 = jget(props(5), "identify");
    CHECK_EQ(jstr(id5, "mode"), std::string("autofind"));
    REQUIRE(jget(id5, "list").is_array() && jget(id5, "list").size() == 1);
    CHECK_EQ(jstr(jget(id5, "list")[0], "title"), std::string("Harbor Lights (Deluxe)"));
    // Choose it: GetMatchingEditions with its AlbumId (7802) and the files; the rows pair "One" with track 1 (the same numbers)
    // and "Two" with track 2 (by title).
    CHECK(contains(calls(6), "Metadata::GetMatchingEditions(long, "));
    CHECK(contains(calls(6), "bc7a"));
    const Json &id6 = jget(props(6), "identify");
    CHECK_EQ(jstr(id6, "mode"), std::string("reorder"));
    CHECK_EQ(jstr(id6, "header"), std::string("We found 1 different edition of This album"));
    REQUIRE(jget(id6, "rows").is_array() && jget(id6, "rows").size() == 2);
    CHECK_EQ(jstr(jget(jget(id6, "rows")[1], "file"), "title"), std::string("Two"));
    CHECK_EQ(jstr(jget(jget(id6, "rows")[1], "track"), "trackId"), std::string("8814"));
    CHECK_EQ(jstr(id6, "mismatchText"), std::string());
    // Save (ConfirmationAlbum.method_commit): AlbumEdit{AlbumId 7801, MetadataAlbumId{ClearBaseValue false, EditValue 7802},
    // ClearMetadataEdits (32)}, TrackEdit{TrackId, MetadataTrackId{EditValue 8813 / 8814}, ClearMetadataEdits (18)}.
    const std::string c7 = calls(7);
    CHECK(contains(c7, "Library::Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)"));
    CHECK(contains(c7, "0100" "0501bc7a"));
    CHECK(contains(c7, "2001"));
    CHECK(contains(c7, "0501c46d"));
    CHECK(contains(c7, "0501c46e"));
    CHECK(contains(c7, "1201"));
    CHECK(jbool(jget(props(7), "identify"), "saved"));
}
