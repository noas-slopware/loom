// loomd2 only: parity round 2, agent H (docs "Version mismatch, Roon OS and Roon Bridges", "Import", "Export to a folder")
// against the fake Core. Included by tst_live2.cpp (its helpers: record, Step, View, InlineType, inlineValue, privateNetwork).
// Import and export write files: temp directories only.

#include "roon2/RnetJsonClient.h"
#include "roon2/intern/FseMessage.h"

#include <arpa/inet.h>
#include <filesystem>
#include <fstream>
#include <sys/epoll.h>
#include <sys/socket.h>

namespace {

std::string hTempDir(const std::string &what)
{
    const std::string d = std::filesystem::temp_directory_path() / std::format("loom-h-{}-{}", what, ::getpid());
    std::filesystem::remove_all(d);
    std::filesystem::create_directories(d);
    return d;
}

// Spin the loop until `done` (or 15 s).
void hWait(const std::function<bool()> &done)
{
    for (const int64_t until = Loop::nowMs() + 15000; Loop::nowMs() < until && !done();)
        Loop::instance().processEvents(10);
}

// A one-connection rnet JSON server (a Roon Bridge): answers updates_subscribe with an `updates` object, records
// every request.
struct FakeBridge {
    int listenFd = -1, fd = -1;
    uint16_t port = 0;
    std::unique_ptr<IoWatch> listenWatch, watch;
    std::string in;
    std::vector<Json> requests;
    bool start()
    {
        listenFd = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        ::inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        if (::bind(listenFd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || ::listen(listenFd, 4) != 0)
            return false;
        socklen_t len = sizeof a;
        ::getsockname(listenFd, reinterpret_cast<sockaddr *>(&a), &len);
        port = ntohs(a.sin_port);
        listenWatch = std::make_unique<IoWatch>(listenFd, EPOLLIN, [this](uint32_t) {
            fd = ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (fd >= 0)
                watch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) { onData(); });
        });
        return true;
    }
    void onData()
    {
        char buf[4096];
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n <= 0) {
            watch.reset();
            ::close(fd);
            fd = -1;
            return;
        }
        in.append(buf, size_t(n));
        while (in.size() >= 8) {
            const uint32_t len = (uint32_t(uint8_t(in[0])) << 24) | (uint32_t(uint8_t(in[1])) << 16) | (uint32_t(uint8_t(in[2])) << 8) | uint8_t(in[3]);
            if (in.size() < len)
                return;
            const std::string body = in.substr(8, len - 8);
            in.erase(0, len);
            const Json req = parseJson(body.substr(4));
            requests.push_back(req);
            if (jstr(req, "request") != "updates_subscribe")
                continue;
            const Json answer{{"updates", Json{{"is_supported", true}, {"status", "Available"}, {"progress", 0}, {"update_mode", "Automatic"},
                                               {"current_version", Json{{"machine_value", 100}, {"display_value", "1.8 (build 100)"}, {"branch", "stable"}}},
                                               {"available_version", Json{{"machine_value", 200}, {"display_value", "1.8 (build 200)"}, {"branch", "stable"}}}}}};
            Bytes resp = Bytes(body.substr(0, 4));   // the request id
            resp += char(0);                         // not final: a subscription
            resp += dumpJson(answer);
            const Bytes frame = loom::roon2::RnetJsonClient::frame(0x80000002u, resp);
            (void)!::write(fd, frame.data(), frame.size());
        }
    }
    ~FakeBridge()
    {
        watch.reset();
        listenWatch.reset();
        if (fd >= 0)
            ::close(fd);
        if (listenFd >= 0)
            ::close(listenFd);
    }
};

} // namespace

// SH-75: the Core answers our ConnectRequest with InvalidVersionResponse + UpdatesChangedResponse and never serves the
// root service. loomd2 keeps the link, publishes coreVersionMismatch with Roon's flags, and sends the update requests.
TEST_CASE(loomd2VersionMismatch)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    auto sent = std::make_shared<std::vector<Bytes>>();
    auto extend = [](FakeCore &core) {
        core.answerGetSvc = false;
        core.onConnectRequest = [](uint32_t rid) {
            const Bytes refused = loom::intern2::encodeFseMessage("Sooloos.Msg.DistributedBroker.InvalidVersionResponse",
                                                                  {{"ProtocolVersion", "29"}, {"ProtocolHash", "beef"},
                                                                   {"Reason", "IncompatibleProtocol"}, {"ServerBranch", "production"}});
            // UpdatesChangedResponse{IsSupported, Status "Available", CurrentVersion{DisplayValue}} by hand.
            Bytes u = fromHex("00000001");
            auto name = [&](const std::string &n) {
                u += char(n.size());
                u += n;
            };
            u += fromHex("0001");
            name("Sooloos.Msg.DistributedBroker.UpdatesChangedResponse");
            u += fromHex("1086");
            name("IsSupported");
            u += fromHex("1081");
            name("Status");
            u += fromHex("00000009");
            u += "Available";
            u += fromHex("0001");
            name("CurrentVersion");
            u += fromHex("1081");
            name("DisplayValue");
            u += fromHex("0000000e");
            u += "2.70 (build 1)";
            u += fromHex("0503" "0503" "0503");
            return loom::intern2::encodeResponse(rid, refused, false) + loom::intern2::encodeResponse(rid, u, false);
        };
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    const std::vector<Step> steps = {
        {"refused", nullptr, [](FakeCore &, const View &v) { hWait([&] { return jbool(jget(v.props, "coreVersionMismatch"), "active"); }); }},   // 0
        {"check", callArgs("coreVersionCheck", Json::object())},                                                                                 // 1
        {"update", callArgs("coreVersionUpdate", Json::object())},                                                                               // 2
        {"collect", nullptr, [sent](FakeCore &core, const View &) { *sent = core.messages; }},                                                   // 3
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    const Json &m = jget(jget(jget(rec[0], "state"), "props"), "coreVersionMismatch");
    CHECK_EQ(jstr(m, "reason"), std::string("incompatibleProtocol"));
    CHECK_EQ(jstr(m, "serverBranch"), std::string("production"));
    CHECK_EQ(jstr(m, "serverProtocolVersion"), std::string("29"));
    CHECK_EQ(jstr(m, "localProtocolVersion"), std::string("28"));
    CHECK_EQ(jstr(m, "screen"), std::string("softwareUpdateNeeded"));
    CHECK_EQ(jbool(m, "updateNowVisible"), true);
    CHECK_EQ(jstr(jget(m, "serverUpdates"), "status"), std::string("available"));
    CHECK_EQ(jstr(jget(jget(m, "serverUpdates"), "currentVersion"), "displayValue"), std::string("2.70 (build 1)"));
    CHECK(jstr(jget(jget(rec[0], "state"), "props"), "internalLink") != "connected");
    // The update requests went out as SENDMSGs on the refused link (after the ConnectRequest itself).
    std::vector<std::string> types;
    for (const Bytes &b : *sent)
        if (const auto msg = loom::intern2::decodeFseMessage(b))
            types.push_back(jstr(*msg, "_type"));
    REQUIRE(types.size() >= 3);
    CHECK_EQ(types[types.size() - 2], std::string("Sooloos.Msg.DistributedBroker.CheckForUpdatesRequest"));
    CHECK_EQ(types.back(), std::string("Sooloos.Msg.DistributedBroker.DownloadAndInstallRequest"));
}

// SH-84 / SH-85 / ST-64: import by copy. Two files from a temp folder; the Core calls one a duplicate; the other is
// uploaded with its embedded cover, then AddFile x2 (the track, then its cover) and Commit. ST-81 / ST-204 ride along:
// a Roon OS device and a Roon Bridge answer SOOD.
TEST_CASE(loomd2ImportAndDevices)
{
    if (!privateNetwork()) {
        CHECK(!std::getenv("LOOM_NETNS"));
        std::printf("    (skipped: not in a private network namespace; run through tests/qtfree/netns-run.sh)\n");
        return;
    }
    using PT = PropType;
    const std::string api = "Sooloos.Broker.Api.";
    const std::string dir = hTempDir("import");
    const std::string media = std::string(LOOM_QTFREE_TEST_DATA) + "/media/";
    std::filesystem::create_directories(dir + "/Album");
    std::filesystem::copy_file(media + "s.flac", dir + "/Album/01 one.flac");
    std::filesystem::copy_file(media + "s.mp3", dir + "/Album/02 two.mp3");
    auto bridge = std::make_shared<FakeBridge>();
    REQUIRE(bridge->start());
    auto status = std::make_shared<InlineType>();
    auto uploads = std::make_shared<std::vector<FakeCore::Upload>>();
    auto extend = [=](FakeCore &core) {
        status->members = {{"LocalFilePath", PT::String}, {"DuplicateOf", PT::Object}};
        status->id = core.simpleType(api + "ImportCandidateStatus", status->members);
        core.simpleType(api + "RemoteImport", {});
        core.initial(core.pushObject(8400, api + "RemoteImport", {}));
        core.on("Library::FindImportDuplicates(", [=, &core](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.before = core.pushObject(8401, api + "TrackLite", {{"Title", "Two (existing)"}, {"TrackId", Value(uint64_t(9901))}});
            BinaryWriter body;
            body.flexInt(2);
            body.raw(inlineValue(*status, {{"LocalFilePath", dir + "/Album/01 one.flac"}}));
            body.raw(inlineValue(*status, {{"LocalFilePath", dir + "/Album/02 two.mp3"}, {"DuplicateOf", ObjRef{8401}}}));
            r.payload = BinaryWriter().flexInt(int64_t(body.size())).raw(body.data()).data();
            r.after = FakeCore::flush();
            return r;
        });
        core.on("RemoteImport::Begin(", [](const FakeCore::Call &) {
            FakeCore::Reply r;
            r.payload = fromHex("33221100554477668899aabbccddeeff");
            return r;
        });
        core.on("RemoteImport::Commit(", [](const FakeCore::Call &) { return FakeCore::Reply{}; });
        core.onUpload = [uploads](const FakeCore::Upload &u) {
            uploads->push_back(u);
            return "1502" + toHex(std::to_string(uploads->size()));
        };
        core.onOtherSood = [bridge](const Json &q) -> std::vector<std::vector<std::pair<std::string, std::string>>> {
            if (jstr(q, "who_has_service_id") == "ecb37afa-665f-4693-9fba-54823b6f1ff1")
                return {{{"service_id", "ECB37AFA-665F-4693-9FBA-54823B6F1FF1"}, {"http_port", "80"}, {"display_version", "2.0 (build 300)"},
                         {"device_vendor", "Roon Labs"}, {"device_model", "Nucleus"}, {"serial_number", "NU-TEST-1"}}};
            if (jstr(q, "service_id") == "5a955bb8-9673-4f8d-9437-4c6b7b18fba8")
                return {{{"service_id", "5a955bb8-9673-4f8d-9437-4c6b7b18fba8"}, {"unique_id", "bridge-1"}, {"machine_name", "kitchen-pi"},
                         {"machine_id", "11111111-2222-3333-4444-555555555555"}, {"os_version", "Linux 6.1"},
                         {"tcp_port", std::to_string(bridge->port)}, {"protocol_version", "1"}}};
            return {};
        };
    };
    auto callArgs = [](const std::string &method, Json args) { return Json{{"cmd", "call"}, {"method", method}, {"args", std::move(args)}}; };
    auto waitFor = [](std::function<bool(const View &)> cond) {
        return [cond](FakeCore &, const View &v) { hWait([&] { return cond(v); }); };
    };
    const std::vector<Step> steps = {
        {"connected", nullptr},                                                                                                    // 0
        {"import", callArgs("importFiles", Json{{"paths", Json::array({dir + "/Album"})}, {"location", "2012"}})},                    // 1
        {"imported", nullptr, waitFor([](const View &v) {
             const Json &s = jget(v.props, "importStatus");
             return !jbool(s, "inProgress") && !jget(s, "duplicates").empty();
         })},                                                                                                                      // 2
        {"roon os", callArgs("roonOsScan", Json::object())},                                                                        // 3
        {"bridges", callArgs("roonBridgesRefresh", Json::object())},                                                                // 4
        {"bridge up", nullptr, waitFor([](const View &v) { return !jget(jget(v.props, "roonBridges"), "items").empty(); })},          // 5
        {"bridge install", callArgs("roonBridgeUpdate", Json{{"uniqueId", "bridge-1"}, {"action", "install"}})},                     // 6
    };
    std::string log;
    const Json rec = record(LOOMD2_PATH, &log, steps, extend);
    if (rec.is_null())
        std::fprintf(stderr, "%s\n", log.c_str());
    REQUIRE(rec.is_array());
    REQUIRE(rec.size() >= steps.size());
    auto props = [&](size_t i) -> const Json & { return jget(jget(rec[i], "state"), "props"); };
    std::string calls;
    for (size_t i = 1; i <= 2; ++i)
        calls += jget(jget(rec[i], "state"), "calls").dump();
    if (std::getenv("LOOM_DEBUG_H"))
        std::fprintf(stderr, "calls %s\nimport %s\n", calls.c_str(), jget(props(2), "importStatus").dump().c_str());

    // FindImportDuplicates with both candidates (path + FileSignature), Begin on the location, the uploads, AddFile, Commit.
    CHECK(contains(calls, "Library::FindImportDuplicates(System.Collections.Generic.IEnumerable<Sooloos.Broker.Api.ImportCandidate>, "
                          "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.ImportCandidateStatus>>)"));
    CHECK(contains(calls, "RemoteImport::Begin(System.Guid, Base.ResultCallback<System.Guid>)"));
    CHECK(contains(calls, "RemoteImport::AddFile(System.Guid, System.Byte[])"));
    CHECK(contains(calls, "RemoteImport::Commit(System.Guid, Base.ResultCallback)"));
    REQUIRE(uploads->size() == 2);   // the FLAC, then its embedded cover
    CHECK(contains((*uploads)[0].target, "/import/upload?transaction_id=00112233-4455-6677-8899-aabbccddeeff&extension=.flac&is_backpatch=false&length="));
    CHECK(contains((*uploads)[1].target, "&extension=.jpg&"));
    {
        std::ifstream f(media + "s.flac", std::ios::binary);
        const Bytes original((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK((*uploads)[0].body == original);
    }
    // The duplicate is offered with the existing track.
    const Json &st = jget(props(2), "importStatus");
    REQUIRE(jget(st, "duplicates").size() == 1);
    CHECK_EQ(jstr(jget(st, "duplicates")[0], "fileName"), std::string("02 two.mp3"));
    CHECK_EQ(jstr(jget(jget(st, "duplicates")[0], "existingTrack"), "title"), std::string("Two (existing)"));
    CHECK_EQ(jstr(st, "duplicatesText"), std::string("Duplicate files were found while importing."));

    // Roon OS: the device's row and its web page.
    const Json &os = jget(props(3), "roonOs");
    REQUIRE(jget(os, "items").size() == 1);
    CHECK_EQ(jstr(jget(os, "items")[0], "model"), std::string("Nucleus"));
    CHECK_EQ(jstr(jget(os, "items")[0], "url"), std::string("http://127.0.0.1:80/"));
    // Roon Bridge: connected, its updates, Roon's install request.
    const Json &br = jget(props(5), "roonBridges");
    REQUIRE(jget(br, "items").size() == 1);
    const Json &b0 = jget(br, "items")[0];
    CHECK_EQ(jstr(b0, "machineName"), std::string("kitchen-pi"));
    CHECK_EQ(jstr(jget(b0, "updates"), "status"), std::string("available"));
    CHECK_EQ(jbool(jget(b0, "updates"), "installVisible"), true);
    CHECK_EQ(jstr(jget(jget(b0, "updates"), "currentVersion"), "displayValue"), std::string("1.8 (build 100)"));
    REQUIRE(bridge->requests.size() >= 2);
    CHECK_EQ(jstr(bridge->requests.front(), "request"), std::string("updates_subscribe"));
    CHECK_EQ(jstr(bridge->requests.back(), "request"), std::string("updates_download_and_install_and_relaunch"));
    std::filesystem::remove_all(dir);
}
