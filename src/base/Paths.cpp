#include "Paths.h"

#include <cstdlib>
#include <pwd.h>
#include <unistd.h>

namespace loom::base::paths {

namespace {
std::string absoluteEnv(const char *name)
{
    const char *v = std::getenv(name);
    if (!v || v[0] != '/')
        return {};
    std::string s(v);
    while (s.size() > 1 && s.back() == '/')
        s.pop_back();
    return s;
}
} // namespace

std::string home()
{
    const char *h = std::getenv("HOME");
    if (h && *h)
        return h;
    if (const passwd *pw = getpwuid(getuid()); pw && pw->pw_dir)
        return pw->pw_dir;
    return "/";
}

std::string configHome()
{
    const std::string e = absoluteEnv("XDG_CONFIG_HOME");
    return e.empty() ? home() + "/.config" : e;
}

std::string stateHome()
{
    const std::string e = absoluteEnv("XDG_STATE_HOME");
    return e.empty() ? home() + "/.local/state" : e;
}

std::string dataHome()
{
    const std::string e = absoluteEnv("XDG_DATA_HOME");
    return e.empty() ? home() + "/.local/share" : e;
}

std::string cacheHome()
{
    const std::string e = absoluteEnv("XDG_CACHE_HOME");
    return e.empty() ? home() + "/.cache" : e;
}

std::string tempDir()
{
    const std::string e = absoluteEnv("TMPDIR");
    return e.empty() ? "/tmp" : e;
}

std::string runtimeDir()
{
    const std::string e = absoluteEnv("XDG_RUNTIME_DIR");
    return e.empty() ? tempDir() : e;
}

std::string configFile() { return configHome() + "/noa.codes/Loom.conf"; }
std::string legacyConfigFile() { return configHome() + "/noa.codes/DuxRoon.conf"; }
std::string stateDir() { return stateHome() + "/Loom"; }
std::string pairingFile() { return stateDir() + "/pairing.json"; }
std::string dataDir() { return dataHome() + "/loom"; }
std::string cacheDir() { return cacheHome() + "/Loom"; }

} // namespace loom::base::paths
