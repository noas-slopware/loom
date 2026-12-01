// XDG directories, and the exact places the Qt daemon uses today (QCoreApplication with
// applicationName "Loom", organizationDomain "noa.codes", no organizationName):
//   QSettings()                                     -> ~/.config/noa.codes/Loom.conf
//       (QSettings falls back to the organization domain when the name is unset)
//   QStandardPaths::StateLocation (+ /pairing.json) -> ~/.local/state/Loom
//       (QStandardPaths appends organizationName (empty) / applicationName)
//   GenericDataLocation + "/loom" (RaatEndpointManager) -> ~/.local/share/loom
//   QStandardPaths::CacheLocation                   -> ~/.cache/Loom
// Each *Home() honours its XDG_*_HOME variable when it holds an absolute path, like Qt 6.
#pragma once

#include <string>

namespace loom::base::paths {

std::string home();
std::string configHome();    // $XDG_CONFIG_HOME or ~/.config
std::string stateHome();     // $XDG_STATE_HOME or ~/.local/state
std::string dataHome();      // $XDG_DATA_HOME or ~/.local/share
std::string cacheHome();     // $XDG_CACHE_HOME or ~/.cache
std::string runtimeDir();    // $XDG_RUNTIME_DIR, else tempDir()
std::string tempDir();       // QDir::tempPath(): $TMPDIR or /tmp

std::string configFile();    // configHome()/noa.codes/Loom.conf
std::string legacyConfigFile();   // configHome()/noa.codes/DuxRoon.conf (migrateFromDuxRoon)
std::string stateDir();      // stateHome()/Loom
std::string pairingFile();   // stateDir()/pairing.json
std::string dataDir();       // dataHome()/loom
std::string cacheDir();      // cacheHome()/Loom

} // namespace loom::base::paths
