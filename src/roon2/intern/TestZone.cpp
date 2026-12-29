#include "TestZone.h"

#include <algorithm>
#include <set>

namespace loom::intern2 {

namespace {

const RoonObject *onlyEndpoint(const ObjectGraph &g, const RoonObject &zone)
{
    const std::vector<const RoonObject *> eps = g.resolveItems(g.object(zone.ref("Endpoints")));
    return eps.size() == 1 ? eps.front() : nullptr;
}

std::string shortType(const RoonObject &o)
{
    const std::string t = o.typeName.str();
    return t.substr(t.find_last_of('.') + 1);
}

// Settings of one filter. Names, addresses, uploads and saved presets are the Core's, not the zone's.
bool filterMethod(const std::string &m)
{
    static const std::set<std::string> more{"AddFilter", "RemoveFilters", "ReorderFilters", "CreateRule", "RemoveRules", "ResetToDefault", "LoadPreset"};
    return more.contains(m) || (m.starts_with("Set") && m != "SetCustomUrl" && m != "SetName");
}

} // namespace

uint64_t TestZone::zone(const ObjectGraph &g) const
{
    if (name.empty())
        return 0;
    uint64_t found = 0;
    for (const RoonObject *z : g.byType("Zone")) {
        const RoonObject *ep = onlyEndpoint(g, *z);
        const std::string custom = z->str("Name");
        if (custom != name && !(custom.empty() && ep && ep->str("Name") == name))
            continue;
        if (found || !ep)
            return 0;
        found = z->oid;
    }
    return found;
}

uint64_t TestZone::device(const ObjectGraph &g) const
{
    const RoonObject *z = g.object(zone(g));
    const RoonObject *ep = z ? onlyEndpoint(g, *z) : nullptr;
    return ep ? ep->ref("Device") : 0;
}

uint64_t TestZone::deviceConfig(const ObjectGraph &g) const
{
    const RoonObject *d = g.object(device(g));
    return d ? d->ref("CommonConfig") : 0;
}

bool TestZone::allows(const ObjectGraph &g, const Bytes &profile, uint64_t oid, const std::string &service, const std::string &method,
                      const std::vector<std::string> &types, const Bytes &args) const
{
    const uint64_t zoneOid = zone(g);
    const RoonObject *z = g.object(zoneOid);
    if (!z || !oid)
        return false;
    if (service == "Zone") {
        static const std::set<std::string> ok{"PlayPause", "Pause", "Next", "Previous", "Suspend", "SetLoop", "SetShuffle", "Seek", "Skip", "Undo",
                                              "Clear", "SetCrossFade", "SetVolumeLeveling", "SetVolumeLevelingTargetLevel",
                                              "SetVolumeLevelingDefaultAdjustment", "SetSleepTimer"};
        // Roon Radio picks from the streaming services, and those may play in one place at a time: it can only be turned off.
        return oid == zoneOid && (ok.contains(method) || (method == "SetAutoSwim" && args == BinaryWriter().boolean(false).data()));
    }
    if (service == "Endpoint")
        return oid == onlyEndpoint(g, *z)->oid && (method == "SetVolumeDouble" || method == "IncrementVolumeDouble" || method == "SetMute");
    if (service == "Queue") {
        static const std::set<std::string> ok{"Play", "PlayFromHere", "MoveItems", "RemoveItems", "RemoveAll"};
        return oid == z->ref("Queue") && ok.contains(method);
    }
    if (service == "Swim")
        return oid == z->ref("Swim") && method == "Clear";
    if (service == "Transport") {
        if (!method.starts_with("Play") || method == "PlaySwim" || types.empty() || types.front() != "Zone" || std::ranges::count(types, "Zone") != 1)
            return false;
        BinaryReader r(args);
        if (r.flexLong() != zoneOid || !r.ok())
            return false;
        const std::vector<const RoonObject *> all = g.byType("Profile");
        return !profile.empty() && std::ranges::any_of(all, [&](const RoonObject *p) {
            return p->field("ProfileId").toByteArray() == profile && p->str("Name").starts_with("Loom ");
        });
    }
    // Its device's settings: the Core makes a copy, which is changed and then saved or thrown away. What product it is stays closed.
    if (method == "BeginSetup")
        return oid == device(g);
    if (service == "AudioDeviceSetup")
        return oid == setup && (method == "Abort" || method == "Commit" || method == "RestoreDefaults"
                                || (method.starts_with("Set") && method != "SetProduct" && method != "SetBridgedProduct"));
    if (!dspConfig || !dspDevice || dspDevice != deviceConfig(g))
        return false;
    if (service == "DspConfig") {
        static const std::set<std::string> ok{"SetEnabled", "SetAutoApply", "Apply", "BypassFilters", "RestoreFilters", "ResetToDefault",
                                              "RevertToActivePreset", "LoadPreset", "AddItem", "RemoveItems", "ReorderItems"};
        return oid == dspConfig && ok.contains(method);
    }
    const RoonObject *o = g.object(oid);
    if (!o || shortType(*o) != service || !filterMethod(method))
        return false;
    if (!service.ends_with("Item") && !service.ends_with("Config") && service != "PEQFilter" && service != "PEQRemix" && service != "PEQRemixRule"
        && !service.starts_with("PEQ") && service != "SpeakerSetupRule")
        return false;
    return g.reachableFrom({dspConfig}, [&](const RoonObject &x) {
        const std::string t = shortType(x);
        return x.oid != dspConfig && (t.find("OHD") != std::string::npos || t.find("Preset") != std::string::npos || t.find("Device") != std::string::npos
                                      || t == "Zone" || t == "Endpoint" || t == "DspConfig");
    }).contains(oid);
}

} // namespace loom::intern2
