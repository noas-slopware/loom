// Signing in and the first run (LiveAccount2.cpp): the Roon account, a license on another server, the wizard's steps, a service
// through the browser and one with a password. All against the fake Core; the web is out of reach in here.
TEST_CASE(loomd2AccountAndServices)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    using Fields = loom::fake::SceneFields;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string password = "not-a-real-password";
    auto text = [](const std::string &s) { return BinaryWriter().string(s).data(); };
    auto extend = [api, text](FakeCore &core) {
        core.simpleType(api + "OauthTransactionFinisher", {{"LoginUrl", PT::String}, {"CreateUrl", PT::String}});
        core.dataListType(api + "BumpMachine");
        core.simpleType(api + "BumpMachine", {{"MachineName", PT::String}, {"MachineId", PT::String}});
        core.on("Accounts::LoginSSOGenerateUrl(", [text](const FakeCore::Call &) { return FakeCore::Reply{"", text("https://example.com/login?id=x"), {}, {}}; });
        core.on("Accounts::BumpMachine(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.on("Tidal::StartOauth(", [&core, api](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(9700, api + "OauthTransactionFinisher", {{"LoginUrl", "https://example.com/tidal"}, {"CreateUrl", "https://example.com/new"}});
            r.payload = BinaryWriter().flexLong(9700).data();
            r.after = FakeCore::flush();
            return r;
        });
        core.on("Qobuz::Login(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.on("Dropbox::GetAuthenticationUrl(", [text](const FakeCore::Call &) { return FakeCore::Reply{"", text("https://example.com/dropbox"), {}, {}}; });
        core.on("Dropbox::Authenticate(", [](const FakeCore::Call &) { return FakeCore::Reply{"Unauthorized", {}, {}, {}}; });
    };
    auto account = [api](Fields f) {
        f.push_back({"IsSSOSupported", true});
        f.push_back({"Account", ObjRef{2033}});
        return [api, f](FakeCore &core, const View &) { core.send(core.updateObject(2032, api + "Accounts", f) + FakeCore::flush()); };
    };
    auto service = [api](uint64_t oid, const std::string &type, int status) {
        return [=](FakeCore &core, const View &) {
            core.send(core.updateObject(oid, api + type, {{"LoginStatus", status}, {"Username", "listener@example.com"}}) + FakeCore::flush());
        };
    };
    auto done = [api, text](const std::string &result) {
        return [=](FakeCore &core, const View &) {
            core.send(core.event(9700, api + "OauthTransactionFinisher::Done", BinaryWriter().flexLong(9700).raw(text(result)).data()) + FakeCore::flush());
        };
    };
    auto call = [](const std::string &method, Json args = Json::object()) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto seen = std::make_shared<std::map<std::string, View>>();
    std::vector<Step> steps;
    auto step = [&](const std::string &name, Json request, std::function<void(FakeCore &, const View &)> fake = {}) {
        steps.push_back({name, std::move(request), std::move(fake)});
        steps.push_back({"keep " + name, nullptr, [seen, name](FakeCore &, const View &v) { (*seen)[name] = v; }});
    };
    step("connected", nullptr);
    step("signed out", nullptr, account({{"AccountStatus", 0}, {"MachineStatus", 1}}));
    step("start", call("accountSignIn"));
    step("no code", call("accountSignInCode", Json{{"url", "roon://login"}}));
    step("code", Json{{"cmd", "open"}, {"shareLink", "roon://login?code=ab%2Fc&state=1"}});
    step("pending", nullptr, account({{"AccountStatus", 5}, {"MachineStatus", 1}}));
    step("refused", nullptr, account({{"AccountStatus", 0}, {"MachineStatus", 1}}));
    step("license", nullptr, [api, account](FakeCore &core, const View &v) {
        core.send(core.pushObject(9710, api + "BumpMachine", {{"MachineName", "Old server"}, {"MachineId", "m-1"}})
                  + core.pushList(9711, api + "DataList<" + api + "BumpMachine>", {9710}));
        account({{"AccountStatus", 1}, {"MachineStatus", 4}, {"BumpMachines", ObjRef{9711}}})(core, v);
    });
    step("use", call("accountUseMachine", Json{{"id", "m-1"}}));
    step("licensed", nullptr, account({{"AccountStatus", 1}, {"MachineStatus", 0}}));
    step("next", call("onboardingNext"));
    step("audio", call("onboardingNext"));
    step("back", call("onboardingBack"));
    step("skip", call("onboardingSkip"));
    // TIDAL, whose last try ran out: that old status says nothing about this one.
    step("tidal expired", nullptr, service(2100, "Tidal", 8));
    step("tidal start", call("serviceSignIn", Json{{"id", "tidal"}}));
    step("tidal attempting", nullptr, service(2100, "Tidal", 3));
    step("tidal accepted", nullptr, done("Success"));
    step("tidal no plan", nullptr, service(2100, "Tidal", 6));
    step("tidal again", call("serviceSignIn", Json{{"id", "tidal"}}));
    step("tidal attempting 2", nullptr, service(2100, "Tidal", 3));
    step("tidal signed in", nullptr, service(2100, "Tidal", 4));
    step("qobuz empty", call("serviceLogin", Json{{"id", "qobuz"}, {"username", "listener@example.com"}, {"password", ""}}));
    step("qobuz login", call("serviceLogin", Json{{"id", "qobuz"}, {"username", "listener@example.com"}, {"password", password}}));
    step("qobuz signed in", nullptr, service(2101, "Qobuz", 4));
    step("tidal out", call("serviceSignOut", Json{{"id", "tidal"}}));
    step("tidal gone", nullptr, service(2100, "Tidal", 2));
    step("tidal third", call("serviceSignIn", Json{{"id", "tidal"}}));
    step("tidal cancel", call("serviceSignInCancel"));
    step("dropbox there", nullptr, service(2104, "Dropbox", 2));
    step("dropbox start", call("serviceSignIn", Json{{"id", "dropbox"}}));
    step("dropbox code", call("serviceLogin", Json{{"id", "dropbox"}, {"code", "wrong"}}));
    step("scrobbler out", call("serviceSignOut", Json{{"id", "listenbrainz"}}));

    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto prop = [&](const std::string &name, const char *p) { return jget((*seen)[name].props, p); };
    auto onboarding = [&](const std::string &name) { return prop(name, "onboarding"); };
    auto signIn = [&](const std::string &name) { return prop(name, "signIn"); };
    auto calls = [&](const std::string &name) {
        for (size_t i = 0; i < steps.size(); ++i)
            if (steps[i].label == name)
                return jget(jget(rec[i], "state"), "calls").dump();
        return std::string();
    };
    CHECK_EQ(jstr(onboarding("connected"), "step"), std::string());
    CHECK_EQ(jstr(onboarding("signed out"), "step"), std::string("login"));
    CHECK_EQ(jstr(jget(onboarding("signed out"), "login"), "state"), std::string("idle"));
    CHECK_EQ(jstr(jget(onboarding("start"), "login"), "state"), std::string("waiting"));
    CHECK_EQ(jstr(jget(onboarding("start"), "login"), "url"), std::string("https://example.com/login?id=x"));
    CHECK(!jstr(jget(onboarding("no code"), "login"), "error").empty());
    CHECK(contains(calls("code"), "Accounts::LoginSSOConfirm(string) " + toHex(text("ab/c"))));
    CHECK_EQ(jstr(jget(onboarding("code"), "login"), "state"), std::string("checking"));
    CHECK_EQ(jstr(jget(onboarding("pending"), "login"), "state"), std::string("checking"));
    CHECK_EQ(jstr(jget(onboarding("refused"), "login"), "state"), std::string("failed"));
    CHECK_EQ(jstr(onboarding("license"), "step"), std::string("license"));
    const Json license = jget(onboarding("license"), "license");
    CHECK_EQ(jstr(license, "kind"), std::string("move"));
    CHECK_EQ(jget(license, "machines").dump(), std::string(R"([{"id":"m-1","name":"Old server"}])"));
    CHECK(contains(calls("use"), "Accounts::BumpMachine(string, Base.ResultCallback) " + toHex(text("m-1"))));
    CHECK_EQ(jstr(onboarding("licensed"), "step"), std::string("folders"));
    CHECK_EQ(jstr(onboarding("next"), "step"), std::string("services"));
    CHECK_EQ(jstr(onboarding("audio"), "step"), std::string("audio"));
    CHECK_EQ(jstr(onboarding("back"), "step"), std::string("services"));
    CHECK_EQ(jstr(onboarding("skip"), "step"), std::string());

    CHECK_EQ(jstr(signIn("tidal start"), "state"), std::string("waiting"));
    CHECK_EQ(jstr(signIn("tidal start"), "url"), std::string("https://example.com/tidal"));
    CHECK_EQ(jstr(signIn("tidal accepted"), "state"), std::string("checking"));
    CHECK_EQ(jstr(signIn("tidal no plan"), "state"), std::string("failed"));
    CHECK(contains(jstr(signIn("tidal no plan"), "error"), "paid account"));
    CHECK(contains(jget(prop("tidal no plan", "alerts"), "items").dump(), "Upgrade your TIDAL account"));
    CHECK(!contains(jget(prop("tidal signed in", "alerts"), "items").dump(), "Upgrade your TIDAL account"));
    CHECK_EQ(jstr(signIn("tidal again"), "state"), std::string("waiting"));
    CHECK_EQ(jstr(signIn("tidal signed in"), "state"), std::string("done"));
    CHECK_EQ(jstr(signIn("qobuz empty"), "state"), std::string("failed"));
    CHECK(!contains(calls("qobuz empty"), "Qobuz::Login"));
    CHECK(contains(calls("qobuz login"), "Qobuz::Login("));
    CHECK_EQ(jstr(signIn("qobuz signed in"), "state"), std::string("done"));
    CHECK(contains(calls("tidal out"), "Tidal::ClearLogin()"));
    CHECK(contains(calls("tidal cancel"), "Tidal::ClearLogin()"));
    CHECK(signIn("tidal cancel").empty());
    CHECK_EQ(jstr(signIn("dropbox start"), "url"), std::string("https://example.com/dropbox"));
    CHECK_EQ(jstr(signIn("dropbox code"), "state"), std::string("failed"));
    CHECK(contains(calls("scrobbler out"), "Profile::Edit("));
    bool dropboxRow = false;
    for (const Json &row : prop("dropbox there", "serviceLogins"))
        dropboxRow = dropboxRow || (jstr(row, "id") == "dropbox" && jbool(row, "canSignIn") && jstr(row, "signInHow") == "code");
    CHECK(dropboxRow);
    // A password goes to the Core and nowhere else.
    CHECK(!contains(log, password));
    for (const auto &[name, v] : *seen)
        CHECK_MSG(!contains(v.props.dump(), password), name);
}
