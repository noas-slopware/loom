// Zones: the zone list, grouping, transfer, zone settings and the setup transactions (auto standby,
// volume limits, device setup), the audio device list and displays.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }

std::string outputName(const Json &o) { return !s(o, "endpointName").empty() ? s(o, "endpointName") : !s(o, "name").empty() ? s(o, "name") : std::string("Unnamed"); }

// A pick-one over a list of labelled values (Roon's drop-downs).
}

// --- zone list -----------------------------------------------------------------------------------------------------

void App::openZoneList()
{
    auto ids = std::make_shared<std::vector<std::string>>();   // zone id of each row ("" for the others)
    pushPanel("Zones", [this, ids](std::vector<PRow> &rows) {
        ids->clear();
        const Json &zones = m_store.prop("zones");
        if (!zones.is_array() || zones.empty()) {
            rows.push_back(pText("No audio devices found", true));   // NP-03: with a button "Audio" to the devices
            rows.push_back(pItem("Audio", "", [this] { openAudioDevices(); }));
            return;
        }
        const std::string cur = m_store.propStr("currentZoneId");
        auto mark = [&](const std::string &id) {
            ids->resize(rows.size());
            if (!rows.empty())
                (*ids)[rows.size() - 1] = id;
        };
        for (const auto &z : zones) {
            const Json zone = z;
            const std::string id = jstr(z, "id");
            const Json &np = jget(z, "nowPlaying");
            std::string what = s(np, "title");
            if (!jstr(np, "artist").empty())
                what += " - " + s(np, "artist");
            const std::string state = jstr(z, "state");
            rows.push_back(pItem((id == cur ? "● " : "  ") + s(z, "name"), (state == "playing" ? "▶ " : state == "paused" ? "❚❚ " : "") + what, [this, id] {
                m_ipc.setProp("currentZoneId", id);
                popPanel();
            }, [this, zone] { openZoneMenu(zone); }));
            mark(id);
            for (const auto &o : jget(z, "outputs")) {
                std::string line = "    " + outputName(o);
                if (!s(o, "device").empty())
                    line += " · " + s(o, "device");
                if (!s(o, "deviceInfo").empty())
                    line += " · " + s(o, "deviceInfo");
                rows.push_back(pText(line, true));
                mark("");
                if (!jbool(o, "available")) {
                    rows.push_back(pText("      Zone is not available"));
                    rows.back().err = true;
                    mark("");
                }
                if (jbool(o, "isPrivate")) {
                    rows.push_back(pText("      Private audio output", true));
                    mark("");
                }
            }
        }
        rows.push_back(pItem("Pause all", "", [this] { m_ipc.call("pauseAllZones"); }));
        mark("");
        if (jbool(zone(), "canGroup")) {
            rows.push_back(pItem("Group...", s(zone(), "name"), [this] { openGroup(jstr(zone(), "id")); }));
            mark("");
        }
    }, "Enter: select zone   Space: play / pause   M: zone menu   Esc: close", nullptr, [this, ids](const InputEvent &e, Panel &p) {
        if (e.key == ' ' && p.st.sel >= 0 && p.st.sel < int(ids->size()) && !(*ids)[size_t(p.st.sel)].empty()) {
            m_ipc.call("playpause", Json{{"zone", (*ids)[size_t(p.st.sel)]}});
            return true;
        }
        return false;
    });
}

void App::openZoneMenu(const Json &z)
{
    const std::string id = jstr(z, "id");
    std::vector<MenuItem> items;
    auto onZone = [this, id](std::function<void()> fn) {
        return [this, id, fn] {
            if (m_store.propStr("currentZoneId") != id)
                m_ipc.setProp("currentZoneId", id);
            fn();
        };
    };
    items.push_back({"Transfer zone", 0, onZone([this] { openTransfer(); })});
    items.push_back({"Zone settings", 0, onZone([this] { openZoneSettings(); })});
    items.push_back({"Device setup", 0, onZone([this] { openDeviceSetupFor(""); })});
    items.push_back({"MUSE", 0, onZone([this] { go(View::Muse); })});
    if (jbool(z, "canGroup"))
        items.push_back({"Group...", 0, [this, id] { openGroup(id); }});
    items.push_back({"Zone info", 0, [this, z] { openZoneInfo(z); }});
    openMenu(s(z, "name"), std::move(items));
}

void App::openZoneInfo(const Json &z)
{
    const Json zone = z;
    pushPanel("Zone info", [zone](std::vector<PRow> &rows) {
        rows.push_back(pHead(s(zone, "name")));
        for (const auto &o : jget(zone, "outputs")) {
            rows.push_back(pHead(outputName(o)));
            auto fact = [&](const char *label, const std::string &v) {
                if (!v.empty())
                    rows.push_back(pField(label, v, nullptr));
            };
            fact("Type", s(o, "typeText"));
            fact("Device", s(o, "device"));
            fact("Address", s(o, "deviceInfo"));
            if (jbool(o, "isPrivate"))
                rows.push_back(pText("Private audio output", true));
            if (!jbool(o, "available")) {
                rows.push_back(pText("Zone is not available"));
                rows.back().err = true;
            }
        }
    });
}

// --- group ---------------------------------------------------------------------------------------------------------

void App::openGroup(const std::string &zoneId)
{
    auto want = std::make_shared<std::set<std::string>>();
    auto init = std::make_shared<bool>(false);
    pushPanel("Group", [this, zoneId, want, init](std::vector<PRow> &rows) {
        const Json &zones = m_store.prop("zones");
        Json zone;
        for (const auto &z : zones)
            if (jstr(z, "id") == zoneId)
                zone = z;
        const Json &outs = jget(zone, "outputs");
        if (!outs.is_array() || outs.empty()) {
            rows.push_back(pText("This zone is not available.", true));
            return;
        }
        if (!*init) {
            for (const auto &o : outs)
                want->insert(jstr(o, "id"));
            *init = true;
        }
        const Json &op = m_store.prop("zoneOp");
        if (jstr(op, "op") == "link" && !jstr(op, "state").empty() && jstr(op, "state") != "done") {
            rows.push_back(pText(jstr(op, "state") == "failed" ? s(op, "error") : s(op, "text"), jstr(op, "state") != "failed"));
            if (jstr(op, "state") == "failed")
                rows.back().err = true;
        }
        rows.push_back(pHead("Currently in zone"));
        std::set<std::string> inZone;
        for (const auto &o : outs) {
            const std::string oid = jstr(o, "id");
            inZone.insert(oid);
            PRow r = pToggle(outputName(o), want->count(oid) > 0, [want, oid] {
                if (!want->erase(oid))
                    want->insert(oid);
            });
            r.enabled = oid != jstr(outs[0], "id");   // the zone keeps its first output
            if (!r.enabled)
                r.dim = true;
            rows.push_back(r);
        }
        std::set<std::string> cands;
        for (const auto &c : jget(outs[0], "linkCandidates"))
            cands.insert(jstr(c, "output"));
        rows.push_back(pHead("Add to zone"));
        int cannot = 0;
        bool any = false;
        for (const auto &z : zones)
            for (const auto &o : jget(z, "outputs")) {
                const std::string oid = jstr(o, "id");
                if (inZone.count(oid))
                    continue;
                if (cands.count(oid)) {
                    any = true;
                    rows.push_back(pToggle(outputName(o) + "  (" + s(z, "name") + ")", want->count(oid) > 0, [want, oid] {
                        if (!want->erase(oid))
                            want->insert(oid);
                    }));
                } else {
                    ++cannot;
                }
            }
        if (!any)
            rows.push_back(pText("Nothing to add.", true));
        if (cannot) {
            rows.push_back(pText(std::to_string(cannot) + (cannot == 1 ? " zone can't be grouped here." : " zones can't be grouped here."), true));
            rows.push_back(pItem("Why?", "", [this] {
                showMessage("It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay).", 9000);
            }));
        }
        if (outs.size() > 1)
            rows.push_back(pItem("Ungroup", "", [this, zoneId] {
                m_ipc.call("ungroup", Json{{"zone", zoneId}});
                popPanel();
            }));
        rows.push_back(pItem("Save", "", [this, zoneId, want] {
            Json os = Json::array();
            for (const auto &o : *want)
                os.push_back(o);
            m_ipc.call("group", Json{{"zone", zoneId}, {"outputs", os}});
            popPanel();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter / Space: choose   Esc: cancel");
}

// --- transfer --------------------------------------------------------------------------------------------------------

void App::openTransfer()
{
    pushPanel("Transfer zone", [this](std::vector<PRow> &rows) {
        const Json &zones = m_store.prop("zones");
        const std::string cur = m_store.propStr("currentZoneId");
        rows.push_back(pText("Transfer the queue and playback of " + s(zone(), "name") + " to:", true));
        const Json &op = m_store.prop("zoneOp");
        if (jstr(op, "op") == "transfer" && !jstr(op, "state").empty() && jstr(op, "state") != "done") {
            rows.push_back(pText(jstr(op, "state") == "failed" ? "The transfer failed. " + s(op, "error") : s(op, "text")));
            if (jstr(op, "state") == "failed")
                rows.back().err = true;
        }
        int n = 0;
        for (const auto &z : zones) {
            const std::string id = jstr(z, "id");
            if (id == cur)
                continue;
            ++n;
            rows.push_back(pItem(s(z, "name"), s(jget(z, "nowPlaying"), "title"), [this, id] {
                m_ipc.call("transfer", Json{{"to", id}});
                popPanel();
            }));
        }
        if (!n)
            rows.push_back(pText("No other zones.", true));
    });
}

// --- zone settings -------------------------------------------------------------------------------------------------------

void App::openZoneSettings()
{
    auto pick = [this](const std::string &title, std::vector<std::pair<std::string, Json>> opts, const std::string &key) {
        std::vector<MenuItem> items;
        for (auto &[label, v] : opts) {
            const Json val = v;
            items.push_back({label, 0, [this, key, val] { m_ipc.call("zoneSetting", Json{{"key", key}, {"value", val}}); }});
        }
        openMenu(title, std::move(items));
    };
    pushPanel("Zone settings", [this, pick](std::vector<PRow> &rows) {
        const Json &zs = m_store.prop("zoneSettings");
        const Json &z = zone();
        const bool grouped = jget(z, "outputs").size() > 1;
        rows.push_back(pField(grouped ? "Grouped zone name" : "Zone name", s(zs, "name").empty() ? s(z, "name") : s(zs, "name"), [this, n = jstr(zs, "name")] {
            openPrompt("Zone name (empty: the default)", n, [this](const std::string &v) { m_ipc.call("zoneSetting", Json{{"key", "name"}, {"value", base::trimmed(v)}}); });
        }));
        rows.push_back(pHead("Zone options"));
        if (jbool(zs, "analysisSupported")) {
            const int cf = jint(zs, "crossfade");
            rows.push_back(pField("Crossfade time", std::to_string(cf) + (cf == 1 ? " second" : " seconds"), [pick] {
                std::vector<std::pair<std::string, Json>> o;
                for (int i = 0; i <= 10; ++i)
                    o.push_back({std::to_string(i) + (i == 1 ? " second" : " seconds"), i});
                pick("Crossfade time", o, "crossfade");
            }));
            const int lv = jint(zs, "leveling");
            rows.push_back(pField("Volume leveling", lv == 3 ? "Auto" : lv == 1 ? "Track" : lv == 2 ? "Album" : "Off", [pick] {
                pick("Volume leveling", {{"Off", 0}, {"Auto", 3}, {"Track", 1}, {"Album", 2}}, "leveling");
            }));
        }
        if (jbool(zs, "supportsLevelingTarget") || jbool(z, "supportsLevelingTarget")) {
            const int t = int(std::lround(jbool(zs, "supportsLevelingTarget") ? jdouble(zs, "levelingTarget") : jdouble(z, "levelingTarget")));
            rows.push_back(pField("Target volume level", std::to_string(t) + "LUFS" + (t == -14 ? " (Default)" : ""), [pick] {
                std::vector<std::pair<std::string, Json>> o;
                for (int i = 14; i <= 25; ++i)
                    o.push_back({"-" + std::to_string(i) + "LUFS" + (i == 14 ? " (Default)" : ""), -i});
                pick("Target volume level", o, "levelingTarget");
            }));
        }
        if (jbool(zs, "supportsLevelingDefault") || jbool(z, "supportsLevelingDefault")) {
            const int d = int(std::lround(jbool(zs, "supportsLevelingDefault") ? jdouble(zs, "levelingDefault") : jdouble(z, "levelingDefault")));
            rows.push_back(pField("Volume adjustment when loudness is unknown", d == 0 ? "No Adjustment" : std::to_string(d) + "dB", [pick] {
                std::vector<std::pair<std::string, Json>> o = {{"No Adjustment", 0}};
                for (int i = 1; i <= 24; ++i)
                    o.push_back({"-" + std::to_string(i) + "dB", -i});
                pick("Volume adjustment when loudness is unknown", o, "levelingDefault");
            }));
        }
        rows.push_back(pHead(jget(z, "outputs").size() > 1 ? "Audio devices in group" : "Audio device"));
        for (const auto &ep : jget(m_store.prop("zoneSetup"), "endpoints")) {
            const std::string oid = jstr(ep, "oid");
            rows.push_back(pItem(s(ep, "name"), "DEVICE INFO", [this, oid] { openDeviceSetupFor(oid); }));
            if (jbool(ep, "supportsAutoSleep"))
                rows.push_back(pItem("    Auto Standby", jbool(ep, "autoSleepEnabled") ? "on" : "Never", [this, oid] { openZoneSetup("autoStandby", oid); }));
            if (jbool(ep, "supportsVolumeLimits"))
                rows.push_back(pItem("    Volume Limits", "", [this, oid] { openZoneSetup("volumeLimits", oid); }));
            rows.push_back(pItem("    Device Setup", "", [this, oid] { openZoneSetup("device", oid); }));
        }
    }, "Enter: change   Esc: close");
}

void App::openDeviceSetupFor(const std::string &endpoint)
{
    std::string ep = endpoint;
    if (ep.empty()) {
        const Json &eps = jget(m_store.prop("zoneSetup"), "endpoints");
        if (eps.is_array() && !eps.empty())
            ep = jstr(eps[0], "oid");
    }
    if (ep.empty()) {
        showMessage("No device to set up.");
        return;
    }
    openZoneSetup("device", ep);
}

void App::openZoneSetup(const std::string &kind, const std::string &endpoint)
{
    m_ipc.call("zoneSetupBegin", Json{{"endpoint", endpoint}, {"kind", kind}});
    auto saved = std::make_shared<bool>(false);
    auto advanced = std::make_shared<bool>(false);
    const std::string title = kind == "autoStandby" ? "Auto standby" : kind == "volumeLimits" ? "Volume limits" : "Device Setup";
    pushPanel(title, [this, kind, saved, advanced](std::vector<PRow> &rows) {
        const Json &zsu = m_store.prop("zoneSetup");
        const Json &setup = jget(zsu, "setup");
        if (!jbool(setup, "active") || jstr(setup, "kind") != kind) {
            rows.push_back(pText(jstr(setup, "error").empty() ? "Loading…" : s(setup, "error"), true));
            return;
        }
        if (!s(setup, "error").empty()) {
            rows.push_back(pText(s(setup, "error")));
            rows.back().err = true;
        }
        if (kind == "autoStandby") {
            const Json &as = jget(setup, "autoStandby");
            addWrapped(rows, "Roon will automatically set your device to standby if you haven't played anything recently.", true);
            const Json &secs = jget(as, "seconds");
            rows.push_back(pField("Set auto standby", secs.is_null() ? std::string("Never") : std::to_string(jint(as, "seconds") / 60) + " minutes", [this, as] {
                std::vector<MenuItem> items;
                items.push_back({"Never", 0, [this] { m_ipc.call("zoneSetupAutoStandby", Json{{"seconds", nullptr}}); }});
                for (const auto &v : jget(as, "values")) {
                    const int sec = v.is_number() ? v.get<int>() : 0;
                    items.push_back({sec >= 3600 ? std::to_string(sec / 3600) + (sec == 3600 ? " hour" : " hours") : std::to_string(sec / 60) + " minutes", 0,
                                     [this, sec] { m_ipc.call("zoneSetupAutoStandby", Json{{"seconds", sec}}); }});
                }
                openMenu("Auto standby", std::move(items));
            }));
        } else if (kind == "volumeLimits") {
            const Json &vl = jget(setup, "volumeLimits");
            addWrapped(rows, "Set volume limits for safe and comfortable listening.", true);
            auto num = [this, vl](const char *key, const char *label) {
                return pField(label, jget(vl, key).is_null() ? std::string("none") : base::formatDouble(jdouble(vl, key)), [this, vl, key, label] {
                    openPrompt(label, jget(vl, key).is_null() ? std::string() : base::formatDouble(jdouble(vl, key)), [this, vl, key](const std::string &t) {
                        Json a = Json{{"hardMin", jget(vl, "hardMin")}, {"hardMax", jget(vl, "hardMax")}, {"soft", jget(vl, "soft")}};
                        const auto d = base::parseDouble(base::trimmed(t));
                        a[key] = d ? Json(*d) : Json(nullptr);
                        m_ipc.call("zoneSetupVolumeLimits", a);
                    });
                });
            };
            rows.push_back(pHead("Comfort limit"));
            addWrapped(rows, "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit.", true);
            rows.push_back(num("soft", "Comfort limit"));
            rows.push_back(pHead("Safety limits"));
            addWrapped(rows, "Set limits for minimum and maximum volume that reflect the usable volume range for this device.", true);
            rows.push_back(num("hardMin", "Minimum volume"));
            rows.push_back(num("hardMax", "Maximum volume"));
            for (const auto &ep : jget(zsu, "endpoints"))
                if (jbool(ep, "supportsVolumeLimits")) {
                    rows.push_back(pHead("Device limits"));
                    addWrapped(rows, "These are the minimum and maximum Volume limits as reported by your device.", true);
                    rows.push_back(pField("Minimum", base::formatDouble(jdouble(ep, "minVolume")), nullptr));
                    rows.push_back(pField("Maximum", base::formatDouble(jdouble(ep, "maxVolume")), nullptr));
                    break;
                }
            PRow reset = pItem("Reset", "", [this] { m_ipc.call("zoneSetupVolumeLimitsReset"); });
            reset.enabled = jbool(vl, "canReset");
            rows.push_back(reset);
        } else {
            const Json &dev = jget(setup, "device");
            rows.push_back(pHead(s(dev, "deviceName")));
            if (!s(dev, "bridgedDeviceName").empty())
                rows.push_back(pField("Bridge device", s(dev, "bridgedDeviceName"), nullptr));
            const Json &prod = jget(dev, "product");
            if (jbool(dev, "supportsProduct"))
                rows.push_back(pField("Identify this device", jstr(prod, "name").empty() ? std::string("Unidentified device") : s(prod, "name"), [this, dev] {
                    openProductPicker("", jstr(dev, "deviceOid"), false, jstr(dev, "deviceName"));
                }));
            for (const auto &f : jget(dev, "fields")) {
                if (jbool(f, "advanced") && !*advanced)
                    continue;
                const std::string key = jstr(f, "key"), type = jstr(f, "kind"), label = s(f, "label");
                const bool locked = jbool(f, "locked");
                if (type == "switch") {
                    PRow r = pToggle(label, jbool(f, "value"), [this, key, on = jbool(f, "value")] { m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", !on}}); });
                    r.enabled = !locked;
                    rows.push_back(r);
                } else if (type == "choice") {
                    std::string cur;
                    for (const auto &o : jget(f, "options"))
                        if (jget(o, "value") == jget(f, "value"))
                            cur = s(o, "label");
                    const Json opts = jget(f, "options");
                    PRow r = pField(label, cur, [this, key, opts, label] {
                        std::vector<MenuItem> items;
                        for (const auto &o : opts) {
                            const Json v = jget(o, "value");
                            items.push_back({s(o, "label"), 0, [this, key, v] { m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", v}}); }});
                        }
                        openMenu(label, std::move(items));
                    });
                    r.enabled = !locked;
                    rows.push_back(r);
                } else if (type == "number") {
                    rows.push_back(pField(label, jget(f, "value").is_null() ? s(f, "placeholder") : base::formatDouble(jdouble(f, "value")), [this, key, label, f] {
                        openPrompt(label, jget(f, "value").is_null() ? std::string() : base::formatDouble(jdouble(f, "value")), [this, key](const std::string &t) {
                            const auto d = base::parseDouble(base::trimmed(t));
                            m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", d ? Json(*d) : Json(nullptr)}});
                        });
                    }));
                } else if (type == "sources") {
                    rows.push_back(pHead(label));
                    std::vector<std::string> cur;
                    for (const auto &v : jget(f, "value"))
                        cur.push_back(jstr(v, "oid").empty() && v.is_string() ? v.get<std::string>() : jstr(v, "oid"));
                    for (const auto &v : jget(f, "value")) {
                        const std::string oid = v.is_string() ? v.get<std::string>() : jstr(v, "oid");
                        rows.push_back(pItem("    " + (v.is_string() ? sanitize(oid) : s(v, "name")), "Remove", [this, key, cur, oid] {
                            Json next = Json::array();
                            for (const auto &c : cur)
                                if (c != oid)
                                    next.push_back(c);
                            m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", next}});
                        }));
                    }
                    const Json opts = jget(f, "options");
                    rows.push_back(pItem("    " + (s(f, "addLabel").empty() ? std::string("Add") : s(f, "addLabel")), "", [this, key, opts, cur] {
                        std::vector<MenuItem> items;
                        for (const auto &o : opts) {
                            const std::string v = jstr(o, "value");
                            items.push_back({s(o, "label"), 0, [this, key, cur, v] {
                                                 Json next = Json::array();
                                                 for (const auto &c : cur)
                                                     next.push_back(c);
                                                 next.push_back(v);
                                                 m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", next}});
                                             }});
                        }
                        openMenu("Add external source control", std::move(items));
                    }));
                }
                if (!s(f, "help").empty())
                    addWrapped(rows, jstr(f, "help"), true, 3);
            }
            rows.push_back(pToggle(*advanced ? "Hide advanced" : "Show advanced", *advanced, [advanced] { *advanced = !*advanced; }));
            rows.push_back(pItem("Restore defaults", "", [this] { m_ipc.call("zoneSetupRestoreDefaults"); }));
        }
        rows.push_back(pHead(""));
        PRow save = pItem("Save", "", [this, saved] {
            *saved = true;
            m_ipc.call("zoneSetupSave");
            popPanel();
        });
        save.enabled = kind != "device" || jbool(setup, "hasUnsavedChanges") || true;
        rows.push_back(save);
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Enter: change   Esc: cancel", [this, saved] {
        if (!*saved)
            m_ipc.call("zoneSetupCancel");
    });
}

// ZN-92: Roon's device picker ("Find your device", or "Enable this device" in the enable flow). `deviceOid` is the audio
// device whose auto-detected "Possible matches" are listed; `enable` makes a pick enable that device with the product.
void App::openProductPicker(const std::string &filter, const std::string &deviceOid, bool enable, const std::string &deviceName)
{
    struct St {
        std::string filter, vendor, vendorName;
        bool vendors = false;
    };
    auto st = std::make_shared<St>();
    st->filter = filter;
    auto load = [this, st, deviceOid] {
        Json a = Json::object();
        if (!st->filter.empty())
            a["filter"] = st->filter;
        if (!st->vendor.empty())
            a["vendor"] = st->vendor;
        else if (!deviceOid.empty() && st->filter.empty())
            a["device"] = deviceOid;   // "Possible matches": what the Core auto-detected for this device
        m_ipc.call("zoneSetupProducts", a);
    };
    load();
    m_ipc.call("zoneSetupVendors", deviceOid.empty() ? Json::object() : Json{{"device", deviceOid}});
    pushPanel(enable ? "Enable this device" : "Find your device", [this, st, load, deviceOid, enable, deviceName](std::vector<PRow> &rows) {
        addWrapped(rows, enable ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                                : "By selecting your device Roon can use the proper artwork and audio settings for your setup.", true);
        if (!deviceName.empty())
            rows.push_back(pField("Device name", sanitize(deviceName), nullptr));
        const Json &setup = jget(m_store.prop("zoneSetup"), "setup");
        const Json &cur = jget(jget(setup, "device"), "product");
        if (!enable && jstr(cur, "name").size()) {
            rows.push_back(pField("Current device", s(cur, "name"), nullptr));
            rows.push_back(pItem("Clear", "", [this] { m_ipc.call("zoneSetupIdentify", Json{{"product", nullptr}}); }));
        }
        rows.push_back(pField("Search by model name or manufacturer", sanitize(st->filter), [this, st, load] {
            openPrompt("Search by model name or manufacturer", st->filter, [st, load](const std::string &f) {
                st->filter = base::trimmed(f);
                load();
            });
        }));
        if (!st->vendor.empty())
            rows.push_back(pItem("Back to all manufacturers", sanitize(st->vendorName), [st, load] {
                st->vendor.clear();
                st->vendors = false;
                load();
            }));
        if (!st->filter.empty())
            rows.push_back(pText("Filtered on \"" + sanitize(st->filter) + "\"", true));
        const Json &zs = m_store.prop("zoneSetup");
        const Json &products = jget(zs, "products");
        auto pick = [this, enable, deviceOid](const std::string &oid) {
            if (enable)
                m_ipc.call("enableAudioDeviceAs", Json{{"oid", deviceOid}, {"product", oid.empty() ? Json(nullptr) : Json(oid)}});
            else
                m_ipc.call("zoneSetupIdentify", Json{{"product", oid}});
            popPanel();
        };
        if (products.is_array() && !products.empty())
            rows.push_back(pHead(st->vendor.empty() && st->filter.empty() ? "Possible matches" : "Products"));
        if (products.is_array() && !products.empty()) {
            for (const auto &p : products) {
                const std::string oid = jstr(p, "oid");
                rows.push_back(pItem(s(p, "name"), s(p, "vendor"), [pick, oid] { pick(oid); }));
            }
        } else if (!st->filter.empty() || !st->vendor.empty()) {
            rows.push_back(pText("No devices found that match \"" + sanitize(st->filter) + "\"", true));
            rows.push_back(pItem("Reset filter", "", [st, load] {
                st->filter.clear();
                st->vendor.clear();
                load();
            }));
        }
        if (st->vendor.empty() && st->filter.empty()) {
            rows.push_back(pHead("All manufacturers"));
            for (const auto &v : jget(zs, "vendors")) {
                const std::string oid = jstr(v, "oid"), name = jstr(v, "name");
                rows.push_back(pItem(s(v, "name"), "", [st, load, oid, name] {
                    st->vendor = oid;
                    st->vendorName = name;
                    load();
                }));
            }
        }
        if (enable)
            rows.push_back(pItem("My device isn't here", "", [pick] { pick(""); }));
    }, "Enter: choose   Esc: back");
}

// --- audio devices (Settings > Audio) -------------------------------------------------------------------------------------------

void App::openAudioDevices()
{
    pushPanel("Audio devices", [this](std::vector<PRow> &rows) {
        const Json &groups = m_store.prop("audioDevices");
        if (!groups.is_array() || groups.empty()) {
            rows.push_back(pText("No audio devices found.", true));
            return;
        }
        for (const auto &g : groups) {
            const std::string host = jbool(g, "isCore") ? "Connected to Roon Server" : jbool(g, "isThisMachine") ? "This PC" : s(g, "host").empty() ? std::string("Networked & Other") : s(g, "host");
            rows.push_back(pHead(host + (jbool(g, "refreshing") ? "  Refreshing..." : "")));
            if (jbool(g, "isCore"))
                addWrapped(rows, "These devices are connected to your Roon Server directly.", true);
            if (jbool(g, "softwareOlder")) {   // ZN-119
                addWrapped(rows, "Warning: The software running on this PC is older than the software managing your Audio devices.");
                for (size_t i = rows.size(); i > 0 && rows[i - 1].kind == PRow::Text && rows[i - 1].text.size(); --i)
                    rows[i - 1].err = true;
            }
            if (jstr(g, "oid").size() || jstr(g, "machineId").size())
                rows.push_back(pItem("Scan for devices", "", [this, server = jstr(g, "oid")] { m_ipc.call("audioDeviceRefresh", Json{{"server", server}}); }));
            // ZN-112: the devices Roon marks not shown (uncommon) are folded: Show all / Show <n> more / Hide <n>.
            int hidden = 0, common = 0;
            for (const auto &d : jget(g, "devices"))
                (jget(d, "shown").is_boolean() && !jbool(d, "shown") ? hidden : common)++;
            if (g.contains("hiddenCount"))
                hidden = jint(g, "hiddenCount");
            const std::string gk = jstr(g, "oid") + "|" + jstr(g, "host");
            const bool showAll = m_deviceShowAll.count(gk) > 0;
            if (hidden > 0 && common == 0 && !showAll)
                addWrapped(rows, "No commonly used devices found. Click to see all available Audio devices.", true);
            if (hidden > 0)
                rows.push_back(pItem(showAll ? "Hide " + std::to_string(hidden) : common == 0 ? "Show all" : "Show " + std::to_string(hidden) + " more", "", [this, gk, showAll] {
                    if (showAll)
                        m_deviceShowAll.erase(gk);
                    else
                        m_deviceShowAll.insert(gk);
                }));
            std::string section;
            for (const auto &d : jget(g, "devices")) {
                if (jget(d, "shown").is_boolean() && !jbool(d, "shown") && !showAll)
                    continue;
                const std::string sec = jstr(d, "listSection");
                if (sec != section && !sec.empty() && sec != "raatServer") {
                    section = sec;
                    rows.push_back(pText(sec == "roonReady" ? "Roon Ready" : sec == "roonTested" ? "Roon Tested" : sec == "squeezebox" ? "Squeezebox" : sec == "hqplayer" ? "HQPlayer" : "Other network devices", true));
                }
                const Json dev = d;
                const std::string oid = jstr(d, "oid");
                std::string right = s(d, "statusText");
                if (jbool(d, "statusFailed") && !s(d, "errorMessage").empty())
                    right = s(d, "errorMessage");
                std::string name = s(d, "name");
                if (jbool(d, "notCertified"))
                    name += " (Uncertified)";
                if (jbool(d, "isHdmiPort"))
                    name += " · " + s(d, "hdmiText");
                if (!s(d, "outputText").empty())
                    name += " · " + s(d, "outputText");
                if (!s(d, "connectionText").empty())
                    name += " · " + s(d, "connectionText");
                PRow r = pItem(name, right, [this, dev] {
                    if (jbool(dev, "enabled"))
                        openDeviceMenu(dev);
                    else
                        enableDevice(dev);
                }, [this, dev] { openDeviceMenu(dev); });
                r.err = jbool(d, "statusFailed");
                rows.push_back(r);
            }
        }
    }, "Enter: enable (or menu if enabled)   M: device menu   Esc: close");
}

void App::enableDevice(const Json &d)
{
    const std::string oid = jstr(d, "oid");
    if (jbool(d, "notCertified")) {   // ZN-105: Roon's dialog for a Roon Ready device that is not certified yet
        pushPanel("There's a problem with this device.", [this, d](std::vector<PRow> &rows) {
            rows.push_back(pHead(s(d, "name") + (s(d, "ip").empty() ? "" : " · " + s(d, "ip"))));
            addWrapped(rows, "Unfortunately, the manufacturer has not yet completed certification for this device.");
            addWrapped(rows, "Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon.", true);
            rows.push_back(pItem("Close", "", [this] { popPanel(); }));
        }, "Enter: choose   Esc: close");
        return;
    }
    if (jstr(d, "productState") == "candidate_match") {   // ZN-98: choose the product first, then the device is enabled with it
        openProductPicker("", oid, true, jstr(d, "name"));
        return;
    }
    if (jbool(d, "requiresPassword") || jstr(d, "deviceType") == "AirPlayAudioDevice") {
        m_ipc.call("airplayStartPin", Json{{"oid", oid}});
        openPrompt("Enter the code shown on " + jstr(d, "name"), "", [this, oid](const std::string &code) { m_ipc.call("enableAudioDevice", Json{{"oid", oid}, {"password", base::trimmed(code)}}); });
        return;
    }
    m_ipc.call("enableAudioDevice", Json{{"oid", oid}});
}

void App::openDeviceMenu(const Json &d)
{
    const std::string oid = jstr(d, "oid");
    std::vector<MenuItem> items;
    if (jbool(d, "supportsDeviceSetup"))
        items.push_back({"Device setup", 0, [this, oid] {
                             m_ipc.call("zoneSetupBeginDevice", Json{{"oid", oid}});
                             openZoneSetupOpen();
                         }});
    if (jbool(d, "hasZone"))
        items.push_back({"Rename the zone", 0, [this, zo = jstr(d, "zoneOid"), zn = jstr(d, "zoneName")] {
                             openPrompt("Zone name", zn, [this, zo](const std::string &n) { m_ipc.call("renameAudioZone", Json{{"zoneOid", zo}, {"name", base::trimmed(n)}}); });
                         }});
    if (jbool(d, "canRetry"))
        items.push_back({"Retry", 0, [this, oid] { m_ipc.call("retryAudioDevice", Json{{"oid", oid}}); }});
    if (jbool(d, "canRemove"))
        items.push_back({"Remove", 0, [this, oid] { m_ipc.call("removeAudioDevice", Json{{"oid", oid}}); }});
    if (jbool(d, "supportsForceExit"))
        items.push_back({"Force Exit", 0, [this, oid] { m_ipc.call("forceExitAudioDevice", Json{{"oid", oid}}); }});
    if (jbool(d, "enabled"))
        items.push_back({"Disable", 0, [this, oid] { m_ipc.call("disableAudioDevice", Json{{"oid", oid}}); }});
    items.push_back({"Device info", 0, [this, d] {
                         const Json dev = d;
                         pushPanel("Device info", [this, dev](std::vector<PRow> &rows) {
                             rows.push_back(pHead(s(dev, "name")));
                             const Json &di = jget(dev, "deviceInfo");
                             for (const auto &[label, v] : {std::pair<const char *, std::string>{"Version", s(di, "version")}, {"RAAT version", s(di, "raatVersion")}, {"Address", s(dev, "ip")}, {"Output", s(dev, "outputText")}})
                                 if (!v.empty())
                                     rows.push_back(pField(label, v, nullptr));
                             if (jbool(dev, "notCertified"))
                                 addWrapped(rows, "This device has not been certified by Roon Labs and may not work as expected.", true);
                         });
                     }});
    openMenu(s(d, "name"), std::move(items));
}

// A device-setup panel for a device row that has no endpoint yet (zoneSetupBeginDevice): the same transaction panel.
void App::openZoneSetupOpen()
{
    auto saved = std::make_shared<bool>(false);
    pushPanel("Device Setup", [this, saved](std::vector<PRow> &rows) {
        const Json &setup = jget(m_store.prop("zoneSetup"), "setup");
        if (!jbool(setup, "active")) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        const Json &dev = jget(setup, "device");
        rows.push_back(pHead(s(dev, "deviceName")));
        for (const auto &f : jget(dev, "fields")) {
            const std::string key = jstr(f, "key"), type = jstr(f, "kind"), label = s(f, "label");
            if (type == "switch")
                rows.push_back(pToggle(label, jbool(f, "value"), [this, key, on = jbool(f, "value")] { m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", !on}}); }));
            else if (type == "choice") {
                std::string cur;
                for (const auto &o : jget(f, "options"))
                    if (jget(o, "value") == jget(f, "value"))
                        cur = s(o, "label");
                const Json opts = jget(f, "options");
                rows.push_back(pField(label, cur, [this, key, opts, label] {
                    std::vector<MenuItem> items;
                    for (const auto &o : opts) {
                        const Json v = jget(o, "value");
                        items.push_back({s(o, "label"), 0, [this, key, v] { m_ipc.call("zoneSetupSet", Json{{"field", key}, {"value", v}}); }});
                    }
                    openMenu(label, std::move(items));
                }));
            }
        }
        rows.push_back(pItem("Save", "", [this, saved] {
            *saved = true;
            m_ipc.call("zoneSetupSave");
            popPanel();
        }));
        rows.push_back(pItem("Cancel", "", [this] { popPanel(); }));
    }, "Esc: cancel", [this, saved] {
        if (!*saved)
            m_ipc.call("zoneSetupCancel");
    });
}

// --- displays -----------------------------------------------------------------------------------------------------------------------

void App::openDisplays()
{
    pushPanel("Displays", [this](std::vector<PRow> &rows) {
        const Json &ds = m_store.prop("displays");
        if (!ds.is_array() || ds.empty()) {
            rows.push_back(pText("No available displays", true));
            return;
        }
        for (const auto &d : ds) {
            const std::string oid = jstr(d, "oid");
            const bool onHere = jbool(d, "activeOnCurrent"), elsewhere = jbool(d, "active") && !onHere;
            rows.push_back(pHead((s(d, "name").empty() ? std::string("Unnamed") : s(d, "name")) + "  " + s(d, "type")));
            rows.push_back(pToggle(onHere ? "Display on (Stop display)" : "Display on (Display now)", onHere, [this, oid, onHere] { m_ipc.call("setDisplayMode", Json{{"oid", oid}, {"mode", onHere ? "stop" : "now"}}); }));
            if (elsewhere)
                rows.push_back(pText("Showing " + s(d, "activeZoneName") + ". Turn on to show this zone instead.", true));
            rows.push_back(pToggle("Start on playback", jbool(d, "automatic"), [this, oid, auto_ = jbool(d, "automatic")] { m_ipc.call("setDisplayMode", Json{{"oid", oid}, {"mode", auto_ ? "manual" : "start"}}); }));
            rows.push_back(pItem("Rename display", "", [this, oid, n = jstr(d, "name")] {
                openPrompt("Display name", n, [this, oid](const std::string &v) { m_ipc.call("renameDisplay", Json{{"oid", oid}, {"name", base::trimmed(v)}}); });
            }));
            if (jbool(d, "supportsEnabled"))
                rows.push_back(pToggle(jbool(d, "enabled") ? "Disable display" : "Enable display", jbool(d, "enabled"), [this, oid, on = jbool(d, "enabled")] { m_ipc.call("setDisplayEnabled", Json{{"oid", oid}, {"enabled", !on}}); }));
            if (jbool(d, "supportsLyrics"))
                rows.push_back(pToggle("Enable lyrics", jbool(d, "lyrics"), [this, oid, on = jbool(d, "lyrics")] { m_ipc.call("setDisplayLyrics", Json{{"oid", oid}, {"enabled", !on}}); }));
        }
        if (!m_store.propStr("webDisplayUrl").empty())
            rows.push_back(pItem("Web display: " + sanitize(m_store.propStr("webDisplayUrl")), "Copy", [this] {
                copyText(m_store.propStr("webDisplayUrl"));
                showMessage("Web display address copied.", 2500);
            }));
    }, "Enter: choose   Esc: close");
}

} // namespace loom::tui
