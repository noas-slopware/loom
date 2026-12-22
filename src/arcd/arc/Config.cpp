#include "Config.h"

#include "base/Strings.h"

#include "base/IniSettings.h"
#include "base/Log.h"
#include "base/System.h"

#include <cstdlib>
#include <unistd.h>

namespace arc {

using namespace loom::base;

namespace {

std::string xdg(const char *var, const char *fallback)
{
    const char *v = getenv(var);
    if (v && *v == '/')
        return v;
    const char *home = getenv("HOME");
    return std::string(home ? home : "") + "/" + fallback;
}

Bytes hexKey(const Json &j, const char *key)
{
    const std::string s = jstr(j, key);
    return s.empty() ? Bytes() : fromHex(s);
}

std::string trimSlash(std::string s)
{
    while (!s.empty() && s.back() == '/')
        s.pop_back();
    return s;
}

} // namespace

std::optional<Constants> loadConstants(const std::string &path, std::string *error)
{
    auto data = readFile(path);
    if (!data) {
        if (error)
            *error = "cannot read " + path;
        return std::nullopt;
    }
    bool ok = false;
    const Json j = parseJson(*data, &ok);
    if (!ok || !j.is_object()) {
        if (error)
            *error = path + " is not a JSON object";
        return std::nullopt;
    }
    Constants c;
    c.keyId = jstr(j, "keyId");
    c.signKey = hexKey(j, "signKey");
    c.serverKeypairA = hexKey(j, "serverKeypairA");
    c.serverKeypairB = hexKey(j, "serverKeypairB");
    c.entitlementKey = hexKey(j, "entitlementKey");
    if (!c.valid()) {
        if (error)
            *error = path + ": keyId, signKey, serverKeypairA, serverKeypairB and entitlementKey are required (32-byte hex)";
        return std::nullopt;
    }
    return c;
}

Config Config::load()
{
    Config c;
    const std::string configHome = xdg("XDG_CONFIG_HOME", ".config");
    c.configFile = configHome + "/arc/arcd.conf";
    c.stateDir = xdg("XDG_STATE_HOME", ".local/state") + "/arc";
    c.cacheDir = xdg("XDG_CACHE_HOME", ".cache") + "/arc";
    c.dataDir = xdg("XDG_DATA_HOME", ".local/share") + "/arc";

    IniSettings ini(c.configFile);
    c.constantsPath = ini.stringValue("constants");
    if (const char *e = getenv("ARC_CONSTANTS"); e && *e)
        c.constantsPath = e;
    if (!c.constantsPath.empty()) {
        if (auto k = loadConstants(c.constantsPath, &c.constantsError))
            c.constants = *k;
    }
    if (const std::string u = ini.stringValue("apkUrl"); !u.empty())
        c.apkUrl = u;
    if (const char *e = getenv("ARC_APK_URL"); e && *e)
        c.apkUrl = e;

    auto base = [&](const char *key, std::string &dst) {
        const std::string v = ini.stringValue(std::string("bases/") + key);
        if (!v.empty())
            dst = trimSlash(v);
    };
    base("sso", c.bases.sso);
    base("account", c.bases.account);
    base("accounts", c.bases.accounts);
    base("auth", c.bases.auth);
    base("roonservice", c.bases.roonservice);
    base("opra", c.bases.opra);
    if (const std::string d = ini.stringValue("dataDir"); !d.empty())
        c.dataDir = d;

    c.corePin = fromHex("4F7EB8535A33D65043D2671C93D4F07518E2EE70BBEFFD20EC23DA02BAD356A5");
    if (const std::string p = ini.stringValue("corePin"); !p.empty())
        c.corePin = fromHex(p);
    if (const std::string p = ini.stringValue("cloudPin"); !p.empty())
        c.cloudPin = fromHex(p);

    // "file:/x,speed=4" reads back as a QSettings string list: join it again.
    c.audioSink = "pipewire";
    if (const Json v = ini.value("audioSink"); v.is_array()) {
        std::string joined;
        for (const auto &part : v)
            joined += (joined.empty() ? "" : ",") + jstr(part);
        c.audioSink = joined;
    } else if (v.is_string() && !v.get<std::string>().empty()) {
        c.audioSink = v.get<std::string>();
    }
    if (const char *e = getenv("ARC_AUDIO_SINK"); e && *e)
        c.audioSink = e;
    if (const std::string b = ini.stringValue("downloadStorageBufferMiB"); !b.empty())
        if (auto v = parseInt64(b); v && *v >= 0)
            c.storageBufferMiB = *v;
    c.openBrowser = ini.boolValue("openBrowser", true);
    c.mpris = ini.boolValue("mpris", true);
    c.loopbackOnly = ini.boolValue("loopbackOnly", false);
    if (const char *e = getenv("ARC_LOOPBACK_ONLY"); e && *e && std::string(e) != "0")
        c.loopbackOnly = true;
    if (const char *e = getenv("ARC_NO_MPRIS"); e && *e && std::string(e) != "0")
        c.mpris = c.mprisAllowed = false;
    return c;
}

std::string defaultSocketPath()
{
    if (const char *e = getenv("ARC_DAEMON_SOCKET"); e && *e)
        return e;
    return "/tmp/codes.noa.Arcd-" + std::to_string(getuid());
}

} // namespace arc
