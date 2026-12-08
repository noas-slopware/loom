// MprisService2 on a private D-Bus: CTest runs this under dbus-run-session, and the test refuses to
// run on anything that looks like the user's session bus. A second connection plays the MPRIS
// client (playerctl, a shell's media widget) and the DMS Roon extension (owning
// org.mpris.MediaPlayer2.roon). Everything runs on one sd-event loop: client calls are async.
#include "Harness.h"

#include "daemon2/DaemonState.h"
#include "daemon2/MprisService2.h"

#include "base/IniSettings.h"
#include "base/Loop.h"
#include "base/Strings.h"

#include <systemd/sd-bus.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <unistd.h>

using namespace loom::base;
using namespace loom::daemon2;

namespace {

std::string busAddress()
{
    const char *a = std::getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!a || !*a)
        return {};
    const std::string addr = a;
    // dbus-run-session's bus lives in /tmp; the user's session bus is /run/user/<uid>/bus.
    if (addr.find("/run/user/") != std::string::npos || addr.find("/bus,") != std::string::npos || addr.ends_with("/bus"))
        return {};
    return addr;
}

void spin(int ms)
{
    const int64_t until = Loop::nowMs() + ms;
    while (Loop::nowMs() < until)
        Loop::instance().processEvents(5);
}

// A message body (from the current read position) as JSON: a{sv} -> object, arrays -> arrays,
// variants -> their content, o/s/g -> strings.
Json readValue(sd_bus_message *m);
Json readAll(sd_bus_message *m)
{
    Json out = Json::array();
    while (sd_bus_message_at_end(m, 0) == 0)
        out.push_back(readValue(m));
    return out;
}
Json readValue(sd_bus_message *m)
{
    char type = 0;
    const char *contents = nullptr;
    if (sd_bus_message_peek_type(m, &type, &contents) <= 0)
        return nullptr;
    switch (type) {
    case 's':
    case 'o':
    case 'g': {
        const char *s = nullptr;
        sd_bus_message_read_basic(m, type, &s);
        return std::string(s ? s : "");
    }
    case 'b': {
        int b = 0;
        sd_bus_message_read_basic(m, type, &b);
        return b != 0;
    }
    case 'x': {
        int64_t x = 0;
        sd_bus_message_read_basic(m, type, &x);
        return x;
    }
    case 'd': {
        double d = 0;
        sd_bus_message_read_basic(m, type, &d);
        return d;
    }
    case 'v': {
        sd_bus_message_enter_container(m, 'v', contents);
        Json v = readValue(m);
        sd_bus_message_exit_container(m);
        return v;
    }
    case 'a': {
        sd_bus_message_enter_container(m, 'a', contents);
        const bool dict = contents && contents[0] == '{';
        Json out = dict ? Json::object() : Json::array();
        while (sd_bus_message_at_end(m, 0) == 0) {
            if (dict) {
                sd_bus_message_enter_container(m, 'e', std::string(contents + 1, std::strlen(contents) - 2).c_str());
                const Json k = readValue(m);
                out[jstr(k)] = readValue(m);
                sd_bus_message_exit_container(m);
            } else {
                out.push_back(readValue(m));
            }
        }
        sd_bus_message_exit_container(m);
        return out;
    }
    default:
        sd_bus_message_skip(m, nullptr);
        return nullptr;
    }
}

struct ClientBus {
    sd_bus *bus = nullptr;
    std::vector<Json> signals;   // [member, args...]
    sd_bus_slot *match = nullptr;

    explicit ClientBus(const std::string &addr)
    {
        sd_bus_new(&bus);
        sd_bus_set_address(bus, addr.c_str());
        sd_bus_set_bus_client(bus, 1);
        sd_bus_start(bus);
        sd_bus_attach_event(bus, Loop::instance().event(), 0);
        sd_bus_add_match(bus, &match, "type='signal',path='/org/mpris/MediaPlayer2'", &ClientBus::onSignal, this);
    }
    ~ClientBus()
    {
        sd_bus_slot_unref(match);
        sd_bus_detach_event(bus);
        sd_bus_flush_close_unref(bus);
    }
    static int onSignal(sd_bus_message *m, void *ud, sd_bus_error *)
    {
        Json s = Json::array({std::string(sd_bus_message_get_member(m))});
        for (const Json &a : readAll(m))
            s.push_back(a);
        static_cast<ClientBus *>(ud)->signals.push_back(s);
        return 0;
    }

    // An async call, waited for on the shared loop. Returns the reply's arguments, or {"error": name}.
    template <typename... A>
    Json call(const char *dest, const char *path, const char *iface, const char *member, const char *types, A... args)
    {
        sd_bus_message *msg = nullptr;
        sd_bus_message_new_method_call(bus, &msg, dest, path, iface, member);
        if (types && *types)
            sd_bus_message_append(msg, types, args...);
        struct Wait {
            bool done = false;
            Json result;
        } w;
        sd_bus_slot *slot = nullptr;
        sd_bus_call_async(
            bus, &slot, msg,
            [](sd_bus_message *reply, void *ud, sd_bus_error *) -> int {
                auto *w = static_cast<Wait *>(ud);
                const sd_bus_error *e = sd_bus_message_get_error(reply);
                w->result = e ? Json{{"error", std::string(e->name)}} : readAll(reply);
                w->done = true;
                return 0;
            },
            &w, 0);
        sd_bus_message_unref(msg);
        const int64_t until = Loop::nowMs() + 3000;
        while (!w.done && Loop::nowMs() < until)
            Loop::instance().processEvents(5);
        sd_bus_slot_unref(slot);
        return w.result;
    }
    Json getAll(const char *iface)
    {
        const Json r = call(MprisService2::kServiceName, MprisService2::kObjectPath, "org.freedesktop.DBus.Properties", "GetAll", "s", iface);
        return r.is_array() && !r.empty() ? r[0] : r;
    }
    Json player(const char *member, const char *types = "", auto... args)
    {
        return call(MprisService2::kServiceName, MprisService2::kObjectPath, "org.mpris.MediaPlayer2.Player", member, types, args...);
    }
    bool hasOwner(const char *name)
    {
        const Json r = call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "s", name);
        return r.is_array() && !r.empty() && r[0] == true;
    }
};

Json zonesWith(const std::string &title, const std::string &loop, bool shuffle)
{
    return Json::array({Json{{"id", "z1"},
                             {"name", "Kitchen"},
                             {"state", "paused"},
                             {"loop", loop},
                             {"shuffle", shuffle},
                             {"outputs", Json::array({Json{{"id", "o1"}, {"hasVolume", true}, {"volume", 50.0}, {"min", 0.0}, {"max", 100.0}}})},
                             {"nowPlaying", Json{{"title", title}, {"artist", "Nanamori"}, {"album", "Gorakubu"}, {"image", "api:abc"}, {"length", 200}}}}});
}

} // namespace

TEST_CASE(mprisOnPrivateBus)
{
    const std::string addr = busAddress();
    if (addr.empty()) {
        std::fprintf(stderr, "    SKIP: no private bus (run under dbus-run-session; the session bus is never used)\n");
        return;
    }
    ::unsetenv("LOOM_DRY_RUN");
    const std::string dir = "/tmp/loom2tst-mpris-" + std::to_string(getpid());
    std::filesystem::create_directories(dir);
    DaemonState state(dir + "/Loom.conf");
    state.setArtBase("http://core:9330");
    state.props.set("nowPlayingInfo", Json{{"oid", "901"}});
    state.setZones(zonesWith("Yuru Yuri", "disabled", false));
    std::vector<std::pair<std::string, Json>> cmds;
    state.commandRequested.connect([&](const std::string &n, const Json &a) { cmds.push_back({n, a}); });

    ClientBus client(addr);
    auto mpris = std::make_unique<MprisService2>(state, addr);
    spin(50);
    CHECK(mpris->isActive());
    CHECK(client.hasOwner(MprisService2::kServiceName));
    CHECK(state.props.get("mprisStatus") == (Json{{"enabled", true}, {"active", true}, {"dmsDetected", false}, {"autoDisabled", false},
                                                  {"serviceName", "org.mpris.MediaPlayer2.loom"}}));

    const Json root = client.getAll("org.mpris.MediaPlayer2");
    CHECK(root == (Json{{"CanQuit", false}, {"CanRaise", false}, {"HasTrackList", false}, {"Identity", "Loom"},
                        {"DesktopEntry", "codes.noa.Loom"}, {"SupportedUriSchemes", Json::array()}, {"SupportedMimeTypes", Json::array()}}));
    const Json p = client.getAll("org.mpris.MediaPlayer2.Player");
    CHECK_EQ(jstr(p, "PlaybackStatus"), std::string("Paused"));
    CHECK_EQ(jstr(p, "LoopStatus"), std::string("None"));
    CHECK(p["Shuffle"] == false);
    CHECK(p["Volume"] == 0.5);   // flat output volume 50 of 0..100
    CHECK(p["Rate"] == 1.0);
    CHECK(p["CanControl"] == true);
    CHECK(p["Position"] == 0);
    CHECK(p["Metadata"] == (Json{{"mpris:trackid", "/codes/noa/Loom/track/901"},
                                 {"mpris:length", 200000000},
                                 {"mpris:artUrl", "http://core:9330/api/image/abc?scale=fit&width=600&height=600"},
                                 {"xesam:title", "Yuru Yuri"},
                                 {"xesam:artist", Json::array({"Nanamori"})},
                                 {"xesam:album", "Gorakubu"}}));

    // nowPlayingInfo arriving later brings Roon's names in the user's name language: every main performer, the
    // album title; the extension API's romanized strings step aside.
    state.props.set("nowPlayingInfo", Json{{"oid", "901"},
                                           {"mainPerformers", Json::array({Json{{"name", "高木さん"}, {"key", "a1"}},
                                                                           Json{{"name", "高橋李依"}, {"key", "a2"}}})},
                                           {"albumTitle", "からかい上手の高木さん"}});
    spin(50);
    const Json loc = client.getAll("org.mpris.MediaPlayer2.Player")["Metadata"];
    CHECK(loc["xesam:artist"] == Json::array({"高木さん", "高橋李依"}));
    CHECK_EQ(jstr(loc, "xesam:album"), std::string("からかい上手の高木さん"));
    CHECK_EQ(jstr(loc, "xesam:title"), std::string("Yuru Yuri"));
    state.props.set("nowPlayingInfo", Json{{"oid", "901"}});
    spin(50);

    // Methods -> the command bus, as RoonController's transport methods.
    client.player("PlayPause");
    client.player("Play");          // not playing: playpause
    client.player("Pause");         // not playing: nothing
    client.player("Next");
    client.player("Previous");
    client.player("Stop");
    client.player("OpenUri", "s", "file:///x");
    state.setPlayback(10, false);
    client.player("Seek", "x", int64_t(5'000'000));
    client.player("SetPosition", "ox", "/codes/noa/Loom/track/901", int64_t(61'500'000));
    client.call(MprisService2::kServiceName, MprisService2::kObjectPath, "org.freedesktop.DBus.Properties", "Set", "ssv",
                "org.mpris.MediaPlayer2.Player", "LoopStatus", "s", "Track");
    client.call(MprisService2::kServiceName, MprisService2::kObjectPath, "org.freedesktop.DBus.Properties", "Set", "ssv",
                "org.mpris.MediaPlayer2.Player", "Shuffle", "b", 1);
    client.call(MprisService2::kServiceName, MprisService2::kObjectPath, "org.freedesktop.DBus.Properties", "Set", "ssv",
                "org.mpris.MediaPlayer2.Player", "Volume", "d", 0.3);   // -> volume {output o1, value 30}
    CHECK(cmds == (std::vector<std::pair<std::string, Json>>{
                      {"playpause", Json::object()},
                      {"playpause", Json::object()},
                      {"next", Json::object()},
                      {"previous", Json::object()},
                      {"stop", Json::object()},
                      {"seek", Json{{"seconds", 15.0}}},
                      {"seek", Json{{"seconds", 61.5}}},
                      {"loop", Json{{"mode", "loop_one"}}},
                      {"shuffle", Json{{"on", true}}},
                      {"volume", Json{{"output", "o1"}, {"value", 30}}},
                  }));

    // No oid: the id comes from the title; non-ASCII stays a valid object path.
    state.props.set("nowPlayingInfo", Json::object());
    state.setZones(zonesWith("ゆる-Yuri 🎵", "disabled", false));
    CHECK(client.getAll("org.mpris.MediaPlayer2.Player")["Metadata"]["mpris:trackid"] ==
          "/codes/noa/Loom/track/_u3086_u308b_Yuri__ud83c_udfb5");
    state.props.set("nowPlayingInfo", Json{{"oid", "901"}});
    state.setZones(zonesWith("Yuru Yuri", "disabled", false));
    spin(30);

    // PropertiesChanged: only what changed, in QVariantMap order; Seeked on every position update.
    client.signals.clear();
    state.setZones(zonesWith("Yuru Yuri 2", "loop", true));
    spin(50);
    REQUIRE(!client.signals.empty());
    const Json pc = client.signals.front();
    CHECK_EQ(jstr(pc[0]), std::string("PropertiesChanged"));
    CHECK_EQ(jstr(pc[1]), std::string("org.mpris.MediaPlayer2.Player"));
    CHECK(pc[2]["LoopStatus"] == "Playlist");
    CHECK(pc[2]["Shuffle"] == true);
    CHECK(pc[2]["Metadata"]["xesam:title"] == "Yuru Yuri 2");
    CHECK(!pc[2].contains("PlaybackStatus") && !pc[2].contains("Volume"));
    CHECK(pc[3] == Json::array());
    client.signals.clear();
    state.setPlayback(42.5, false);
    spin(50);
    CHECK(client.signals == (std::vector<Json>{Json::array({"Seeked", 42500000})}));

    // The DMS Roon extension appears: loom steps aside; it goes: loom comes back.
    REQUIRE(sd_bus_request_name(client.bus, MprisService2::kDmsRoonService, 0) >= 0);
    spin(100);
    CHECK(!mpris->isActive());
    CHECK(!client.hasOwner(MprisService2::kServiceName));
    CHECK(state.props.get("mprisStatus")["autoDisabled"] == true);
    CHECK(state.props.get("mprisStatus")["dmsDetected"] == true);
    REQUIRE(sd_bus_release_name(client.bus, MprisService2::kDmsRoonService) >= 0);
    spin(100);
    CHECK(mpris->isActive());
    CHECK(client.hasOwner(MprisService2::kServiceName));

    // setMprisEnabled: persisted, unregistered.
    state.command("setMprisEnabled", Json{{"enabled", false}});
    spin(50);
    CHECK(!mpris->isActive());
    CHECK(!client.hasOwner(MprisService2::kServiceName));
    CHECK_EQ(IniSettings(dir + "/Loom.conf").boolValue("mpris/enabled", true), false);
    state.command("setMprisEnabled", Json::object());   // default: enabled
    spin(50);
    CHECK(mpris->isActive());
    mpris.reset();
    spin(50);
    CHECK(!client.hasOwner(MprisService2::kServiceName));

    // Started while the DMS extension runs: never registers. --dry-run: never registers.
    REQUIRE(sd_bus_request_name(client.bus, MprisService2::kDmsRoonService, 0) >= 0);
    spin(50);
    {
        MprisService2 again(state, addr);
        CHECK(again.isDmsDetected() && !again.isActive());
    }
    sd_bus_release_name(client.bus, MprisService2::kDmsRoonService);
    ::setenv("LOOM_DRY_RUN", "1", 1);
    {
        MprisService2 dry(state, addr);
        spin(50);
        CHECK(!dry.isActive());
        CHECK(!client.hasOwner(MprisService2::kServiceName));
    }
    ::unsetenv("LOOM_DRY_RUN");
    std::filesystem::remove_all(dir);
}

HARNESS_MAIN()
