// arcd: the Roon ARC client daemon. Frontends talk to it as they do to loomd (docs/arc-ipc.md).
//
//   arcd [--socket <path>]          run the daemon (one per socket and per state directory)
//   arcd --replace                  the same, after asking the one that runs to quit
//   arcd --quit                     ask the running one to quit
//   arcd --callback <roonarc-url>    hand a login callback URL to the running daemon (the
//                                    x-scheme-handler/roonarc desktop entry runs this)
#include "arc/Config.h"
#include "arc/Crypto.h"
#include "arc/Downloads.h"
#include "arc/Environment.h"
#include "arc/Muse.h"
#include "arc/Http.h"
#include "arc/Images.h"
#include "arc/Library.h"
#include "arc/Session.h"
#include "arc/Store.h"
#include "arc/Sync.h"
#include "base/IniSettings.h"
#include "base/Json.h"
#include "base/Log.h"
#include "loom/Account.h"
#include "loom/AlbumPage.h"
#include "loom/ArtistPage.h"
#include "loom/WorkPage.h"
#include "loom/Browsers.h"
#include "loom/Focus.h"
#include "loom/Folders.h"
#include "loom/Home.h"
#include "loom/ImageServer.h"
#include "loom/Lists.h"
#include "loom/LoomApi.h"
#include "loom/Markers.h"
#include "loom/Edits.h"
#include "loom/Items.h"
#include "loom/Menus.h"
#include "loom/Play.h"
#include "loom/NowPlaying.h"
#include "loom/Playback.h"
#include "loom/Radio.h"
#include "loom/Search.h"
#include "loom/Shelves.h"

#include "base/Loop.h"
#include "base/Paths.h"
#include "base/Socket.h"
#include "base/System.h"
#include "daemon2/Controller.h"
#include "daemon2/DaemonState.h"
#include "daemon2/Instance.h"
#include "ipc/Models.h"
#include "ipc/PropStore.h"
#include "ipc/Server.h"
#include "player/Mpris.h"
#include "player/Player.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef ARCD_VERSION
#define ARCD_VERSION "0.1.0"
#endif

using namespace arc;
using namespace loom::base;

namespace {

std::string socketPathFor(std::string s)
{
    if (s.find('/') == std::string::npos)
        s = "/tmp/" + s;
    return s;
}

// One-shot client: send hello + call loginCallback, wait (blocking, with a deadline) for the result.
int sendCallback(const std::string &socketPath, const std::string &url)
{
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un sa {};
    sa.sun_family = AF_UNIX;
    std::strncpy(sa.sun_path, socketPath.c_str(), sizeof sa.sun_path - 1);
    if (fd < 0 || ::connect(fd, reinterpret_cast<sockaddr *>(&sa), sizeof sa) < 0) {
        std::fprintf(stderr, "arcd: no daemon on %s\n", socketPath.c_str());
        return 2;
    }
    const std::string msg = dumpJson(Json {{"v", 1}, {"cmd", "hello"}, {"client", "arcd-callback"}, {"role", "cli"},
                                           {"subscribe", "none"}}) + "\n"
        + dumpJson(Json {{"cmd", "call"}, {"method", "arc:loginCallback"}, {"id", 1}, {"args", {{"url", url}}}}) + "\n";
    if (::write(fd, msg.data(), msg.size()) != ssize_t(msg.size())) {
        ::close(fd);
        return 2;
    }
    std::string buf;
    for (;;) {
        pollfd p {fd, POLLIN, 0};
        if (::poll(&p, 1, 120000) <= 0) {
            std::fprintf(stderr, "arcd: no answer from the daemon\n");
            ::close(fd);
            return 3;
        }
        char tmp[65536];
        const ssize_t n = ::read(fd, tmp, sizeof tmp);
        if (n <= 0)
            break;
        buf.append(tmp, size_t(n));
        size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            const Json j = parseJsonObject(buf.substr(0, nl));
            buf.erase(0, nl + 1);
            if (jstr(j, "event") == "result" && jint(j, "id") == 1) {
                ::close(fd);
                if (jbool(j, "ok")) {
                    std::printf("Signed in.\n");
                    return 0;
                }
                std::fprintf(stderr, "arcd: login failed: %s\n", jstr(j, "error").c_str());
                return 1;
            }
        }
    }
    ::close(fd);
    return 3;
}

} // namespace

int main(int argc, char **argv)
{
    std::string socketPath = defaultSocketPath();
    std::string callback;
    bool quit = false, replace = false;
    bool callbackMode = false;   // --callback never starts a daemon, even with an empty URL
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--socket" && i + 1 < argc)
            socketPath = argv[++i];
        else if (a == "--quit")
            quit = true;
        else if (a == "--replace")
            replace = true;
        else if (a == "--callback") {
            callbackMode = true;
            if (i + 1 < argc)
                callback = argv[++i];
        }
        else if (a == "--version") {
            std::printf("arcd %s\n", ARCD_VERSION);
            return 0;
        } else if (a.starts_with("roonarc:")) {
            callbackMode = true;
            callback = a;
        } else {
            std::fprintf(stderr, "usage: arcd [--socket <path>] [--replace | --quit] | --callback <roonarc-url> | --version\n");
            return 64;
        }
    }
    socketPath = socketPathFor(socketPath);
    if (callbackMode) {
        if (!callback.starts_with("roonarc:")) {
            std::fprintf(stderr, "arcd: --callback needs a roonarc:// URL\n");
            return 64;
        }
        return sendCallback(socketPath, callback);
    }

    std::signal(SIGPIPE, SIG_IGN);
    Loop &loop = Loop::instance();
    loom::daemon2::InstanceLock instanceLock(socketPath + ".lock");
    if (!loom::daemon2::claimSocket(loop, socketPath, instanceLock, quit, replace))
        return 0;
    Loop::blockSignals({SIGTERM, SIGINT});   // the audio threads start below, before quitOnSignals
    if (!crypto::init()) {
        logError("arcd: libsodium failed to initialise");
        return 1;
    }
    Config config = Config::load();
    http::Client::instance().setLoopbackOnly(config.loopbackOnly);
    if (config.loopbackOnly)
        logInfo("arcd: loopback-only mode");
    if (!config.constantsPath.empty() && !config.hasConstants())
        logWarning("arcd: {}", config.constantsError);

    // The state directory holds the sign-in and the edits not sent yet: only one arcd may write it.
    mkpath(config.stateDir, 0700);
    loom::daemon2::InstanceLock stateLock(config.stateDir + "/arcd.lock");
    if (!stateLock.tryLock()) {
        logError("arcd: another arcd already runs with {}", config.stateDir);
        return 1;
    }
    Store store(config.stateDir);
    // loomd's half: its props and models, and the settings every Loom frontend has, in a file of ARC mode's own.
    loom::daemon2::DaemonState state(paths::configHome() + "/noa.codes/LoomArc.conf", loop);
    state.applicationVersion = ARCD_VERSION;
    loom::daemon2::Controller controller(state);
    // arcd's half ("arc:" on the socket).
    ipc::PropStore props(loop);
    ipc::ModelStore models(ipc::ModelStore::Fixed::None);
    ipc::Server server(state, controller, props, models);
    Session session(config, store, props);
    Library library(session, store, props, models, server);
    SyncManager sync(session, store, props, models);
    Images images(session, config);
    Environment env(props);
    Muse muse(config, store, session, props);
    Downloads downloads(config, store, session, library, sync, images, env, props, models);
    library.offlinePage = [&downloads](const std::string &kind, const Json &args) { return downloads.cachedPage(kind, args); };
    library.offlineObjects = [&downloads](const std::string &kind) { return downloads.offlineObjects(kind); };
    library.pageCacheDir = config.cacheDir + "/pages";
    library.trackDownloaded = [&downloads](const std::string &id) { return !downloads.localTrack(id).is_null(); };
    sync.fetchObjects = [&library](const std::vector<std::string> &ids, std::function<void(bool, const Json &)> done) {
        library.fetchObjects(ids, std::move(done));
    };
    player::Player player(config, store, session, library, sync, images, props, models, server);
    player::Outputs outputs(config.audioSink, store, props);
    player.attach(&muse, &downloads, &env, &outputs);
    outputs.onDevice = [&muse](const std::string &id, const std::string &name, const std::string &icon) { muse.setOutput(id, name, icon); };
    std::unique_ptr<player::Mpris> mpris;
    const auto setMpris = [&](bool enabled) {
        mpris.reset();
        if (enabled && config.mprisAllowed) {
            mpris = std::make_unique<player::Mpris>(player);
            if (!mpris->start())
                mpris.reset();
        }
        state.setMprisStatus({{"enabled", enabled}, {"active", mpris != nullptr}, {"dmsDetected", false}, {"autoDisabled", false},
                              {"serviceName", "org.mpris.MediaPlayer2.Arc"}});
        props.set("daemon", {{"version", ARCD_VERSION}, {"socket", socketPath}, {"stateDir", config.stateDir},
                             {"cacheDir", config.cacheDir}, {"mpris", mpris != nullptr}});
    };
    setMpris(IniSettings(state.settingsFile()).boolValue("mpris/enabled", config.mpris));

    session.registerCalls(server);
    library.registerCalls(server);
    sync.registerCalls(server);
    images.registerCalls(server);
    player.registerCalls(server);
    outputs.registerCalls(server);
    muse.registerCalls(server);
    downloads.registerCalls(server);
    loomapi::LoomApi loomApi(server, state, controller, props, models);
    loomapi::ImageServer imageServer(images);
    if (imageServer.start())
        controller.setArtBase(imageServer.base());
    else
        logError("arcd: no artwork for the frontends: {}", imageServer.errorString());
    loomapi::Account loomAccount(loomApi);
    loomapi::Markers loomMarkers(loomApi);
    loomapi::Browsers loomBrowsers(loomApi, library, loomMarkers);
    loomapi::Focus loomFocus(loomApi, loomBrowsers);
    loomapi::AlbumPage loomAlbum(loomApi, library, loomMarkers);
    loomapi::ArtistPage loomArtist(loomApi, library, loomMarkers);
    loomapi::WorkPage loomWork(loomApi, library, loomMarkers);
    loomapi::Lists loomLists(loomApi, library, loomMarkers);
    loomapi::Folders loomFolders(loomApi, loomLists, loomMarkers);
    loomapi::Radio loomRadio(loomApi, loomLists);
    loomapi::Home loomHome(loomApi, library, loomMarkers, loomBrowsers);
    loomapi::Shelves loomShelves(loomApi, library, loomMarkers);
    loomapi::Search loomSearch(loomApi, library, loomMarkers);
    loomapi::Play loomPlay(loomApi, loomFolders);
    loomapi::Items loomItems(loomApi, library, loomBrowsers);
    loomapi::Menus loomMenus(loomApi, loomItems, loomMarkers);
    loomapi::Edits loomEdits(loomApi, loomItems, loomLists, loomMarkers, loomPlay);
    loomapi::Playback loomPlayback(loomApi);
    loomPlayback.marked = [&loomMarkers](const std::string &marker, const std::string &type, const std::string &id) {
        return loomMarkers.has(marker, type, id);
    };
    loomapi::NowPlaying loomNowPlaying(loomApi, library, loomAlbum, loomArtist, loomPlayback);
    loomMarkers.changed.connect([&loomPlayback] { loomPlayback.publish(); });
    loomPlayback.publish();
    loomApi.on("setMprisEnabled", [&](const Json &args, ipc::Reply reply) {
        const bool enabled = jboolOr(args, "enabled", true);
        IniSettings(state.settingsFile()).setValue("mpris/enabled", enabled);
        setMpris(enabled);
        reply(true, Json::object());
    });
    server.setPropHandler([&](const std::string &name, const Json &value) { return session.setProp(name, value); });
    server.quitRequested().connect([&] { loop.quit(0); });

    if (!server.listen(socketPath)) {
        logError("arcd: cannot listen on {}: {}", socketPath, std::strerror(errno));
        return 1;
    }
    logInfo("arcd {} listening on {}", ARCD_VERSION, socketPath);
    loop.quitOnSignals({SIGTERM, SIGINT});
    env.start();
    session.start();
    muse.start();
    outputs.start();
    downloads.start();
    const int rc = loop.run();
    player.stop();
    return rc;
}
