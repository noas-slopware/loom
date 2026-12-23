// Which daemon a frontend talks to: loomd (Roon's own protocol), or arcd (ROON ARC's) when the frontend was started with
// --arc. The rules of docs/arc-ipc.md ("Hello and features", "Starting and stopping"), header-only and without
// dependencies beyond the C++ library and POSIX, so the Qt, GTK and Qt-free clients all follow the same ones.
#pragma once

#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace loom::backend {

enum class Kind { Loomd, Arcd };

inline constexpr const char *kArcOption = "--arc";

// Whether the command line asks for ARC mode. Read from argv, because the application's name (and with it the settings file)
// has to be right before an option parser or anything else can run. Options after "--" are not options.
inline bool arcRequested(int argc, char *const *argv)
{
    for (int i = 1; i < argc && argv[i]; ++i) {
        if (std::strcmp(argv[i], "--") == 0)
            return false;
        if (std::strcmp(argv[i], kArcOption) == 0)
            return true;
    }
    return false;
}

// Names the settings file: noa.codes/Loom.conf or noa.codes/LoomArc.conf, the one the daemon of that mode uses too.
inline const char *applicationName(Kind k) { return k == Kind::Arcd ? "LoomArc" : "Loom"; }
inline const char *displayName(Kind k) { return k == Kind::Arcd ? "Loom ARC" : "Loom"; }
inline const char *daemonName(Kind k) { return k == Kind::Arcd ? "arcd" : "loomd"; }

// The daemon's default socket: $LOOM_DAEMON_SOCKET or $ARC_DAEMON_SOCKET, else a name with the user's id. A name without '/'
// lives in /tmp.
inline std::string defaultSocket(Kind k)
{
    const char *env = std::getenv(k == Kind::Arcd ? "ARC_DAEMON_SOCKET" : "LOOM_DAEMON_SOCKET");
    std::string name = env ? env : "";
    const size_t a = name.find_first_not_of(" \t\n"), b = name.find_last_not_of(" \t\n");
    name = a == std::string::npos ? std::string() : name.substr(a, b - a + 1);
    if (name.empty())
        name = (k == Kind::Arcd ? "codes.noa.Arcd-" : "codes.noa.Loomd-") + std::to_string(getuid());
    return name.front() == '/' ? name : "/tmp/" + name;
}

// The daemon that sent this hello: one without `backend` is loomd.
inline bool matches(Kind k, std::string_view backend) { return (k == Kind::Arcd) == (backend == "arc"); }

inline std::string wrongDaemonText(Kind k)
{
    return k == Kind::Arcd ? "The daemon on this socket is loomd, not arcd. Loom ARC needs arcd."
                           : "The daemon on this socket is arcd, not loomd. Start Loom ARC to use it.";
}

// docs/arc-ipc.md, the two feature tables.
inline constexpr const char *kLoomFeatures[] = {
    "zones", "audioDevices", "zoneDsp", "coreAdmin", "loomUpdates", "profileEdit", "metadataEdit", "files", "smartPlaylists", "playlistTools",
    "bookmarks", "history", "listeningDetails", "liveRadioEdit", "discover", "essentials", "waveform", "queueParts", "shareCards",
    "coreMessages", "playUndo", "yearOnRecord"};
inline constexpr const char *kArcFeatures[] = {"arcAccount", "arcOffline", "arcStreaming", "arcMuse", "arcOutputs"};

// Every known feature with whether it is there. listed == nullptr: the daemon sent no list, so it has all of loomd's features
// and none of ARC's. With a list only what it names is there, names this frontend doesn't know included.
inline std::vector<std::pair<std::string, bool>> features(const std::vector<std::string> *listed)
{
    std::vector<std::pair<std::string, bool>> out;
    auto has = [listed](std::string_view f) {
        for (const std::string &l : *listed)
            if (l == f)
                return true;
        return false;
    };
    for (const char *f : kLoomFeatures)
        out.emplace_back(f, listed ? has(f) : true);
    for (const char *f : kArcFeatures)
        out.emplace_back(f, listed ? has(f) : false);
    return out;
}

// What to assume until the hello arrives, so a page doesn't show controls for a moment that its mode never has.
inline std::vector<std::pair<std::string, bool>> expectedFeatures(Kind k)
{
    if (k == Kind::Loomd)
        return features(nullptr);
    const std::vector<std::string> arc(std::begin(kArcFeatures), std::end(kArcFeatures));
    return features(&arc);
}

} // namespace loom::backend
