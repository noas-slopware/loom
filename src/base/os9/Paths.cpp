#include "../Paths.h"
#include "Syscalls.h"

#include <Carbon.h>

#include <cstdlib>

namespace loom::base::paths {

namespace {

void appendUtf8(std::string &out, const HFSUniStr255 &name)
{
    for (int i = 0; i < name.length; ++i) {
        uint32_t c = name.unicode[i];
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < name.length)
            c = 0x10000 + ((c - 0xd800) << 10) + (name.unicode[++i] - 0xdc00u);
        if (c == '/')
            c = ':';
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xc0 | c >> 6);
            out += char(0x80 | (c & 0x3f));
        } else if (c < 0x10000) {
            out += char(0xe0 | c >> 12);
            out += char(0x80 | (c >> 6 & 0x3f));
            out += char(0x80 | (c & 0x3f));
        } else {
            out += char(0xf0 | c >> 18);
            out += char(0x80 | (c >> 12 & 0x3f));
            out += char(0x80 | (c >> 6 & 0x3f));
            out += char(0x80 | (c & 0x3f));
        }
    }
}

} // namespace
} // namespace loom::base::paths

std::string loom::base::os9::pathOf(FSRef ref)
{
    std::string path;
    for (;;) {
        FSCatalogInfo info;
        HFSUniStr255 name;
        FSRef parent;
        if (FSGetCatalogInfo(&ref, kFSCatInfoNodeID, &info, &name, nullptr, &parent) != noErr)
            return {};
        std::string part = "/";
        paths::appendUtf8(part, name);
        path.insert(0, part);
        if (info.nodeID == fsRtDirID)
            return path;
        ref = parent;
    }
}

namespace loom::base::paths {
namespace {

// The Preferences folder of the running system, whatever language it is in.
std::string preferencesFolder()
{
    FSRef ref;
    return FSFindFolder(kOnSystemDisk, kPreferencesFolderType, kCreateFolder, &ref) == noErr ? os9::pathOf(ref) : std::string();
}

} // namespace

// One folder in Preferences holds everything. Tests point HOME elsewhere.
std::string home()
{
    if (const char *h = std::getenv("HOME"); h && *h == '/')
        return h;
    static const std::string dir = preferencesFolder() + "/Loom Legacy";
    return dir;
}

std::string configHome() { return home(); }
std::string stateHome() { return home(); }
std::string dataHome() { return home(); }
std::string cacheHome() { return home(); }
std::string tempDir() { return home() + "/Temporary Items"; }
std::string runtimeDir() { return tempDir(); }

std::string configFile() { return home() + "/Loom.conf"; }
std::string legacyConfigFile() { return home() + "/DuxRoon.conf"; }
std::string stateDir() { return home() + "/State"; }
std::string dataDir() { return home() + "/Data"; }
std::string cacheDir() { return home() + "/Cache"; }

} // namespace loom::base::paths
