// arcd's configuration and on-disk places.
//
//   $XDG_CONFIG_HOME/arc/arcd.conf   INI, written by the user (see docs/ipc.md "Configuration")
//   $XDG_STATE_HOME/arc/             0700: state.json (tokens, keys, ids; 0600)
//   $XDG_CACHE_HOME/arc/images/      fetched artwork
//   $XDG_DATA_HOME/arc/downloads/    downloaded tracks, their playback info and cached album pages
//
// App constants (keyId, signKey, serverKeypairA/B, entitlementKey) come from Roon's public ARC APK (AppConstants,
// docs/arc-protocol.md 14), fetched from `apkUrl`. A file named by `constants=` or $ARC_CONSTANTS overrides that.
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"

#include <optional>
#include <string>

namespace arc {

struct Constants {
    std::string keyId;
    loom::base::Bytes signKey, serverKeypairA, serverKeypairB, entitlementKey;   // raw 32 bytes
    bool valid() const
    {
        return !keyId.empty() && signKey.size() == 32 && serverKeypairA.size() == 32 && serverKeypairB.size() == 32
            && entitlementKey.size() == 32;
    }
};

struct Bases {
    std::string sso = "https://go.roonlabs.com/Roon/account-login";
    std::string account = "https://account.roon.app";
    std::string accounts = "https://accounts5.roonlabs.com";
    std::string auth = "https://auth.roonlabs.net";
    std::string roonservice = "https://roonservice.roonlabs.net";
    std::string opra = "https://opra.roonlabs.net";   // the headphone EQ database (docs/arc-protocol.md 19.5), no trailing slash
};

struct Config {
    std::string configFile;
    std::string stateDir;
    std::string cacheDir;
    std::string dataDir;         // $XDG_DATA_HOME/arc: downloads (docs/arc-protocol.md 16.4)
    std::string constantsPath;
    Constants constants;
    std::string constantsError;
    Bases bases;
    loom::base::Bytes corePin;    // SHA-256 of the Core's leaf certificate
    loom::base::Bytes cloudPin;   // tests only: pin the cloud (and CDN) hosts instead of CA checks
    std::string apkUrl = "https://download.roonlabs.net/builds/RoonARC.apk";   // where the app constants come from
    std::string audioSink;       // "pipewire" (default), "file:<path>", "null"
    bool openBrowser = true;     // false: only publish the SSO URL in the loginUrl prop
    bool mpris = true;          // the default of the switch in Settings
    bool mprisAllowed = true;   // false: never on the bus (ARC_NO_MPRIS)
    bool loopbackOnly = false;
    // roonmobile.download_manager.out_of_storage_threshold (MiB): free space kept for the device (docs/arc-protocol.md 16.6, 17.4).
    int64_t storageBufferMiB = 5120;

    static Config load();
    bool hasConstants() const { return constants.valid(); }
};

std::optional<Constants> loadConstants(const std::string &path, std::string *error = nullptr);

// The default IPC socket: $ARC_DAEMON_SOCKET, else /tmp/codes.noa.Arcd-<uid>.
std::string defaultSocketPath();

} // namespace arc
