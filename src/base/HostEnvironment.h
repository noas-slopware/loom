// The environment for a program of the host started from inside our AppImage. AppRun puts the bundled libraries and plugins
// on search paths (LD_LIBRARY_PATH and more); the browser behind xdg-open must not load those. Header-only: the Qt
// frontend uses it without the rest of src/base.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace loom::base {

// The AppImage's folder, "" outside an AppImage.
inline std::string appImageDir()
{
    const char *dir = std::getenv("APPDIR");
    return dir ? dir : "";
}

// The release this AppImage is ("v1.0.0-beta.8"), "" outside one and in builds that are no release.
inline std::string appImageRelease()
{
    const std::string dir = appImageDir();
    std::string tag;
    if (std::ifstream in(dir + "/usr/share/loom/release"); !dir.empty() && in)
        std::getline(in, tag);
    return tag;
}

// Our own environment without the entries of `appDir`, as "NAME=value".
inline std::vector<std::string> hostEnvironment(const std::string &appDir)
{
    std::vector<std::string> out;
    for (char **e = environ; e && *e; ++e) {
        const std::string var = *e;
        const size_t eq = var.find('=');
        if (eq == std::string::npos || var.find(appDir, eq + 1) == std::string::npos || var.compare(0, eq, "APPDIR") == 0) {
            out.push_back(var);
            continue;
        }
        std::string kept;
        for (size_t at = eq + 1; at <= var.size();) {
            const size_t end = std::min(var.find(':', at), var.size());
            const std::string entry = var.substr(at, end - at);
            if (!entry.empty() && entry != appDir && entry.rfind(appDir + "/", 0) != 0)
                kept += (kept.empty() ? "" : ":") + entry;
            at = end + 1;
        }
        if (!kept.empty())
            out.push_back(var.substr(0, eq + 1) + kept);
    }
    return out;
}

} // namespace loom::base
