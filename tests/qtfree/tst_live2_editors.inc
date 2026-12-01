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
        return f;
    };
    // IList<T> members as the Core sends them: LengthPrefixed (integer(len) + count + elements).
    auto list = [](const std::vector<Bytes> &els) { return Value(loom::intern2::calls::listMember(els)); };
    auto extend = [api, objects, list](FakeCore &core) {
        core.simpleType(api + "EdAlbumLite", {{"AlbumId", PT::Long}, {"Title", PT::String}, {"Source", PT::Int}});
        core.simpleType(api + "EdPerformerLite", {{"PerformerId", PT::Long}, {"Name", PT::String}, {"Source", PT::Int}});
        auto refStr = std::make_shared<InlineType>(), optEnum = std::make_shared<InlineType>(), strList = std::make_shared<InlineType>();
        auto creditList = std::make_shared<InlineType>(), credit = std::make_shared<InlineType>(), album = std::make_shared<InlineType>();
        auto performer = std::make_shared<InlineType>(), mapping = std::make_shared<InlineType>(), mappings = std::make_shared<InlineType>();
        refStr->members = {{"MetadataValue", PT::String}, {"EditValue", PT::String}, {"Value", PT::String}, {"HasMetadataLayer", PT::Bool},
                           {"HasLocalLayer", PT::Bool}};
        refStr->id = core.simpleType(api + "EditRequiredRefInfo<string>", refStr->members);
        optEnum->members = {{"Value", PT::NullableEnum}, {"MetadataValue", PT::NullableEnum}, {"HasMetadataLayer", PT::Bool}};
        optEnum->id = core.simpleType(api + "EditOptionalValInfo<Sooloos.Broker.Api.AlbumType>", optEnum->members);
        strList->members = {{"Values", PT::LengthPrefixed}, {"MetadataValues", PT::LengthPrefixed}, {"LocalValues", PT::LengthPrefixed},
                            {"HasMetadataLayer", PT::Bool}, {"HasLocalLayer", PT::Bool}};
        strList->id = core.simpleType(api + "EditListInfo<string>", strList->members);
        credit->members = {{"Role", PT::String}, {"Type", PT::Enum}, {"Performer", PT::Object}};
        credit->id = core.simpleType(api + "Credit", credit->members);
        creditList->members = {{"Values", PT::LengthPrefixed}, {"BaseValues", PT::LengthPrefixed}};
        creditList->id = core.simpleType(api + "EditListInfo<Sooloos.Broker.Api.Credit>", creditList->members);
        album->members = {{"Album", PT::Object}, {"Title", PT::Object}, {"Type", PT::Object}, {"Labels", PT::Object}, {"Credits", PT::Object}};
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
                {"Credits", Value(inlineValue(*creditList, {{"Values", list({cr})}, {"BaseValues", list({cr})}}))}}));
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
}
