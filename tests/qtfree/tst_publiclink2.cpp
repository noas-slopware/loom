// PublicLink2 against a fake Roon Core: a tiny WebSocket + MOO/1 server on 127.0.0.1 (never a real
// Core, never the network) that answers the registry, waits for "approval", serves
// transport:2/subscribe_zones and records every request the link sends.
#include "Harness.h"

#include "daemon2/DaemonState.h"
#include "daemon2/PublicLink2.h"

#include "roon2/moo/MooClient.h"

#include "base/JsonWriter.h"
#include "base/Loop.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/WebSocket.h"

#include <arpa/inet.h>
#include <sys/epoll.h>
#include <filesystem>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace loom::base;
using namespace loom::daemon2;
namespace moo2 = loom::moo2;

namespace {

void spinUntil(const std::function<bool()> &done, int ms = 3000)
{
    const int64_t until = Loop::nowMs() + ms;
    while (!done() && Loop::nowMs() < until)
        Loop::instance().processEvents(5);
}
void spin(int ms)
{
    spinUntil([] { return false; }, ms);
}

class FakeCore {
public:
    FakeCore()
    {
        m_listen = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        sockaddr_in a {};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::bind(m_listen, reinterpret_cast<sockaddr *>(&a), sizeof a);
        ::listen(m_listen, 4);
        socklen_t len = sizeof a;
        ::getsockname(m_listen, reinterpret_cast<sockaddr *>(&a), &len);
        port = ntohs(a.sin_port);
        m_listenWatch = std::make_unique<IoWatch>(m_listen, EPOLLIN, [this](uint32_t) { onAccept(); });
    }
    ~FakeCore()
    {
        dropClient();
        m_listenWatch.reset();
        ::close(m_listen);
    }

    uint16_t port = 0;
    bool approved = false;          // registry:1/register answers Registered at once
    std::string token = "tok-1";
    Json zones = Json::array();
    std::vector<moo2::Message> requests;   // everything the link asked
    std::vector<std::string> rawBodies;    // their JSON bodies as sent
    int connections = 0;
    int pendingRegister = -1;              // request id waiting for approval
    int zonesSubscription = -1;
    std::map<std::string, std::string> replies;   // request name -> COMPLETE name (default Success)

    void send(const std::string &verb, const std::string &name, int rid, const Json &body)
    {
        const Bytes msg = moo2::encode(verb, name, rid, &body);
        writeAll(ws::encodeFrame(ws::Binary, msg, std::nullopt));
    }
    void approve()
    {
        approved = true;
        if (pendingRegister >= 0)
            send("CONTINUE", "Registered", pendingRegister, Json{{"core_id", "core-1"}, {"token", token}, {"display_name", "Fake Core"}});
    }
    void dropClient()
    {
        m_clientWatch.reset();
        if (m_client >= 0)
            ::close(m_client);
        m_client = -1;
        m_in.clear();
        m_handshaken = false;
        m_decoder = ws::FrameDecoder();
    }
    bool connected() const { return m_client >= 0 && m_handshaken; }

private:
    void writeAll(std::string_view data)
    {
        while (!data.empty() && m_client >= 0) {
            const ssize_t n = ::send(m_client, data.data(), data.size(), MSG_NOSIGNAL);
            if (n <= 0)
                return;
            data.remove_prefix(size_t(n));
        }
    }
    void onAccept()
    {
        const int fd = ::accept4(m_listen, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0)
            return;
        dropClient();
        m_client = fd;
        ++connections;
        m_clientWatch = std::make_unique<IoWatch>(fd, EPOLLIN, [this](uint32_t) { onRead(); });
    }
    void onRead()
    {
        char buf[65536];
        const ssize_t n = ::recv(m_client, buf, sizeof buf, 0);
        if (n <= 0) {
            dropClient();
            return;
        }
        if (!m_handshaken) {
            m_in.append(buf, size_t(n));
            const size_t end = m_in.find("\r\n\r\n");
            if (end == std::string::npos)
                return;
            std::string key;
            for (const std::string &line : split(m_in.substr(0, end), "\r\n"))
                if (startsWithIgnoreCaseAscii(line, "Sec-WebSocket-Key:"))
                    key = trimmed(line.substr(18));
            writeAll("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                     ws::acceptKey(key) + "\r\n\r\n");
            m_handshaken = true;
            const std::string rest = m_in.substr(end + 4);
            m_in.clear();
            if (!rest.empty())
                onFrames(rest);
            return;
        }
        onFrames(std::string(buf, size_t(n)));
    }
    void onFrames(const std::string &bytes)
    {
        std::vector<ws::Frame> frames;
        m_decoder.push(bytes, frames);
        for (const ws::Frame &f : frames) {
            if (f.opcode == ws::Close) {
                dropClient();
                return;
            }
            if (f.opcode != ws::Binary && f.opcode != ws::Text)
                continue;
            const auto m = moo2::decode(f.payload);
            if (!m || m->verb != "REQUEST")
                continue;
            requests.push_back(*m);
            const size_t split = f.payload.find("\n\n");
            rawBodies.push_back(split == std::string::npos ? std::string() : f.payload.substr(split + 2));
            onRequest(*m);
        }
    }
    void onRequest(const moo2::Message &m)
    {
        if (m.name == "com.roonlabs.registry:1/info") {
            send("COMPLETE", "Success", m.requestId, Json{{"core_id", "core-1"}, {"display_name", "Fake Core"}, {"display_version", "2.75"}});
        } else if (m.name == "com.roonlabs.registry:1/register") {
            pendingRegister = m.requestId;
            if (approved || jstr(m.body, "token") == token)
                approve();
        } else if (m.name == "com.roonlabs.transport:2/subscribe_zones") {
            zonesSubscription = m.requestId;
            send("CONTINUE", "Subscribed", m.requestId, Json{{"zones", zones}});
        } else {
            const auto it = replies.find(m.name);
            send("COMPLETE", it == replies.end() ? "Success" : it->second, m.requestId, Json::object());
        }
    }

    int m_listen = -1;
    int m_client = -1;
    bool m_handshaken = false;
    std::string m_in;
    ws::FrameDecoder m_decoder;
    std::unique_ptr<IoWatch> m_listenWatch, m_clientWatch;
};

Json coreZone(const std::string &id, const std::string &state, double seek)
{
    return Json{
        {"zone_id", id},
        {"display_name", "Zone " + id},
        {"state", state},
        {"is_seek_allowed", true},
        {"is_next_allowed", true},
        {"is_previous_allowed", false},
        {"settings", Json{{"loop", "disabled"}, {"shuffle", false}, {"auto_radio", true}}},
        {"outputs", Json::array({Json{{"output_id", "out-" + id},
                                      {"display_name", "Out " + id},
                                      {"volume", Json{{"type", "number"}, {"min", 0}, {"max", 100}, {"value", 37}, {"step", 1}, {"is_muted", false}}}},
                                 Json{{"output_id", "fixed-" + id}, {"display_name", "Fixed"}}})},
        {"now_playing", Json{{"seek_position", seek},
                             {"length", 245},
                             {"image_key", "img-" + id},
                             {"three_line", Json{{"line1", "Title " + id}, {"line2", "Artist"}, {"line3", "Album"}}}}},
    };
}

} // namespace

TEST_CASE(toUiMatchesTheQtMapping)
{
    const Json ui = PublicLink2::toUi(coreZone("z1", "playing", 12.5));
    CHECK(ui == (Json{
                    {"id", "z1"}, {"name", "Zone z1"}, {"state", "playing"}, {"device", "speaker"}, {"loop", "disabled"},
                    {"shuffle", false}, {"radio", true}, {"canSeek", true}, {"canNext", true}, {"canPrevious", false},
                    {"outputs", Json::array({Json{{"id", "out-z1"}, {"name", "Out z1"}, {"hasVolume", true}, {"volumeType", "number"},
                                                  {"volume", 37.0}, {"min", 0.0}, {"max", 100.0}, {"step", 1.0}, {"muted", false}},
                                             Json{{"id", "fixed-z1"}, {"name", "Fixed"}, {"hasVolume", false}, {"volumeType", ""},
                                                  {"volume", 0.0}, {"min", 0.0}, {"max", 100.0}, {"step", 1.0}, {"muted", false}}})},
                    {"nowPlaying", Json{{"title", "Title z1"}, {"artist", "Artist"}, {"album", "Album"}, {"image", "api:img-z1"},
                                        {"length", 245}, {"position", 12.5}}},
                }));
    // QJsonValue conversions: a non-integral length is 0, strings are no numbers or bools.
    Json odd = coreZone("z2", "paused", 1);
    odd["now_playing"]["length"] = 245.5;
    odd["is_seek_allowed"] = "true";
    odd["outputs"][0]["volume"]["max"] = "100";
    const Json u = PublicLink2::toUi(odd);
    CHECK(u["nowPlaying"]["length"] == 0);
    CHECK(u["canSeek"] == false);
    CHECK(u["outputs"][0]["max"] == 100.0);
    // No now_playing: an empty map.
    odd.erase("now_playing");
    CHECK(PublicLink2::toUi(odd)["nowPlaying"] == Json::object());
}

TEST_CASE(extensionIdentity)
{
    ::unsetenv("LOOM_INSTANCE");
    const std::string id = PublicLink2::extensionId();
    CHECK(id.starts_with("codes.noa.loom"));
    for (const char c : id.substr(std::string("codes.noa.loom").size()))
        CHECK((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.');
    ::setenv("LOOM_INSTANCE", "Test Run!", 1);
    CHECK(PublicLink2::extensionId().ends_with(".test-run-"));
    CHECK(PublicLink2::displayName().ends_with(", Test Run!)"));
    ::unsetenv("LOOM_INSTANCE");
}

TEST_CASE(linkAgainstFakeCore)
{
    const std::string dir = "/tmp/loom2tst-link-" + std::to_string(getpid());
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    ::setenv("LOOM_INSTANCE", "tst", 1);

    FakeCore core;
    core.zones = Json::array({coreZone("z1", "playing", 10), coreZone("z2", "stopped", 0)});
    DaemonState state(dir + "/Loom.conf");
    state.applicationVersion = "0.1.0";
    std::vector<std::string> links;
    state.props.changed.connect([&](const std::string &n) {
        if (n == "publicLink")
            links.push_back(jstr(state.props.get("publicLink")));
    });
    std::vector<std::tuple<double, bool, bool>> playback;
    state.playbackUpdated.connect([&](double s, bool p, bool e) { playback.emplace_back(s, p, e); });
    std::vector<std::string> messages;
    state.message.connect([&](const std::string &t) { messages.push_back(t); });

    auto link = std::make_unique<PublicLink2>(state, dir + "/pairing.json");
    loom::roon2::CoreInfo info;
    info.uniqueId = "core-1";
    info.host = "127.0.0.1";
    info.httpPort = core.port;
    link->connectTo(info);

    // Not enabled in Roon yet: pairing.
    spinUntil([&] { return core.pendingRegister >= 0; });
    spin(30);
    CHECK(links == (std::vector<std::string>{"connecting", "pairing"}));
    REQUIRE(core.requests.size() >= 2);
    const Json reg = core.requests[1].body;
    CHECK_EQ(jstr(reg, "extension_id"), PublicLink2::extensionId());
    CHECK_EQ(jstr(reg, "display_version"), std::string("0.1.0"));
    CHECK_EQ(jstr(reg, "publisher"), std::string("noas-slopware"));
    CHECK(!reg.contains("token"));

    core.approve();
    spinUntil([&] { return core.zonesSubscription >= 0 && state.props.get("zones").size() == 2; });
    CHECK(links.back() == "connected");
    CHECK_EQ(std::string(*readFile(dir + "/pairing.json")), std::string("{\n    \"tokens\": {\n        \"core-1\": \"tok-1\"\n    }\n}\n"));
    CHECK(state.props.get("zones")[0] == PublicLink2::toUi(coreZone("z1", "playing", 10)));
    CHECK_EQ(state.currentZoneId(), std::string("z1"));
    REQUIRE(!playback.empty());
    CHECK(playback.back() == std::make_tuple(10.0, true, false));

    // Seek ticks of the current zone: position only, exact.
    playback.clear();
    core.send("CONTINUE", "Changed", core.zonesSubscription,
              Json{{"zones_seek_changed", Json::array({Json{{"zone_id", "z1"}, {"seek_position", 11}, {"queue_time_remaining", 300}}})}});
    spinUntil([&] { return !playback.empty(); });
    CHECK(playback == (std::vector<std::tuple<double, bool, bool>>{{11.0, true, true}}));
    // A changed zone without now_playing keeps the last one; removed zones go.
    Json changed = coreZone("z1", "paused", 0);
    changed.erase("now_playing");
    core.send("CONTINUE", "Changed", core.zonesSubscription,
              Json{{"zones_changed", Json::array({changed})}, {"zones_removed", Json::array({"z2"})}});
    spinUntil([&] { return state.props.get("zones").size() == 1; });
    CHECK(state.props.get("zones")[0]["state"] == "paused");
    CHECK(state.props.get("zones")[0]["nowPlaying"]["position"] == 11.0);

    // Commands from the bus -> transport:2 requests, bodies byte for byte as Qt wrote them.
    core.requests.clear();
    core.rawBodies.clear();
    core.replies["com.roonlabs.transport:2/transfer_zone"] = "Busy";
    state.command("playpause", Json::object());
    state.command("next", Json{{"zone", "z9"}});
    state.command("volume", Json{{"output", "out-z1"}, {"value", 42.0}});
    state.command("seek", Json{{"seconds", 61.5}});
    state.command("mute", Json{{"output", "out-z1"}});
    state.command("loop", Json{{"mode", "loop_one"}});
    state.command("shuffle", Json{{"on", true}});
    state.command("radio", Json{{"on", false}});
    state.command("group", Json{{"outputs", Json::array({"a", "b"})}});
    state.command("ungroup", Json::object());
    state.command("transfer", Json{{"to", "z2"}});
    state.command("somethingElse", Json::object());
    spinUntil([&] { return core.requests.size() >= 11 && !messages.empty(); });
    std::vector<std::string> sent;
    for (size_t i = 0; i < core.requests.size(); ++i)
        sent.push_back(core.requests[i].name + " " + core.rawBodies[i]);
    CHECK(sent == (std::vector<std::string>{
                      "com.roonlabs.transport:2/control {\"control\":\"playpause\",\"zone_or_output_id\":\"z1\"}",
                      "com.roonlabs.transport:2/control {\"control\":\"next\",\"zone_or_output_id\":\"z9\"}",
                      "com.roonlabs.transport:2/change_volume {\"how\":\"absolute\",\"output_id\":\"out-z1\",\"value\":42}",
                      "com.roonlabs.transport:2/seek {\"how\":\"absolute\",\"seconds\":62,\"zone_or_output_id\":\"z1\"}",
                      "com.roonlabs.transport:2/mute {\"how\":\"mute\",\"output_id\":\"out-z1\"}",
                      "com.roonlabs.transport:2/change_settings {\"loop\":\"loop_one\",\"zone_or_output_id\":\"z1\"}",
                      "com.roonlabs.transport:2/change_settings {\"shuffle\":true,\"zone_or_output_id\":\"z1\"}",
                      "com.roonlabs.transport:2/change_settings {\"auto_radio\":false,\"zone_or_output_id\":\"z1\"}",
                      "com.roonlabs.transport:2/group_outputs {\"output_ids\":[\"a\",\"b\"]}",
                      "com.roonlabs.transport:2/ungroup_outputs {\"output_ids\":[\"out-z1\",\"fixed-z1\"]}",
                      "com.roonlabs.transport:2/transfer_zone {\"from_zone_or_output_id\":\"z1\",\"to_zone_or_output_id\":\"z2\"}",
                  }));
    CHECK(messages == (std::vector<std::string>{"Roon refused the transfer (Busy)."}));

    // The Core goes away: offline, no zones, back after a second with the saved token.
    core.dropClient();
    spinUntil([&] { return links.back() == "offline"; });
    CHECK(state.props.get("zones").empty());
    spinUntil([&] { return links.back() == "connected"; }, 4000);
    CHECK_EQ(core.connections, 2);
    std::string sentToken;
    for (const auto &r : core.requests)
        if (r.name == "com.roonlabs.registry:1/register")
            sentToken = jstr(r.body, "token");
    CHECK_EQ(sentToken, std::string("tok-1"));

    // forgetPairing: the token goes, the link starts over (and waits for approval again).
    core.approved = false;
    core.token = "tok-2";
    link->forgetPairing();
    CHECK_EQ(std::string(*readFile(dir + "/pairing.json")), std::string("{\n    \"tokens\": {\n    }\n}\n"));
    spinUntil([&] { return links.back() == "pairing"; });
    CHECK(links.back() == "pairing");

    // Shut down: nothing reconnects.
    link->shutdown();
    core.dropClient();
    spin(1300);
    CHECK_EQ(core.connections, 3);
    link.reset();
    ::unsetenv("LOOM_INSTANCE");
    std::filesystem::remove_all(dir);
}

HARNESS_MAIN()
