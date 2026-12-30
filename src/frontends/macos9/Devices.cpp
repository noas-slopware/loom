#include "Devices.h"

#include "App.h"
#include "Sheets.h"
#include "Text.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <memory>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;

namespace {

using Rows_ = std::vector<FormRow>;
const Json &prop(const char *name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string outputName(const Json &o) { return !jstr(o, "endpointName").empty() ? jstr(o, "endpointName") : !jstr(o, "name").empty() ? jstr(o, "name") : "Unnamed"; }

// ---- device setup

void productPicker(const std::string &device, const std::string &name, bool enable, bool bridged);

FormRow setupField(const Json &f)
{
    const std::string key = jstr(f, "key"), kind = jstr(f, "kind"), label = jstr(f, "label");
    const auto send = [key](const Json &v) { call("zoneSetupSet", Json{{"field", key}, {"value", v}}); };
    FormRow row = note("");
    if (kind == "switch") {
        row = check(label, jbool(f, "value"), send);
    } else if (kind == "choice") {
        row = choice(key, label, optionsOf(jget(f, "options")), jget(f, "value"), send);
    } else if (kind == "number") {
        // A field that may be empty: the device's own value then.
        row = field(key, label, jget(f, "value").is_null() ? "" : base::formatDouble(jdouble(f, "value")), [send](const std::string &t) {
            const auto d = base::parseDouble(base::trimmed(t));
            send(d ? Json(*d) : Json(nullptr));
        });
        if (jget(f, "value").is_null() && !jstr(f, "placeholder").empty())
            row.help = jstr(f, "placeholder");
    }
    if (!jstr(f, "help").empty())
        row.help += (row.help.empty() ? "" : "\n") + jstr(f, "help");
    row.enabled = !jbool(f, "locked");
    return row;
}

void addSources(Rows_ &rows, const Json &f)
{
    const std::string key = jstr(f, "key");
    rows.push_back(head(jstr(f, "label"), jstr(f, "help")));
    Json now = Json::array();
    for (const Json &v : asArray(jget(f, "value")))
        now.push_back(v.is_string() ? v.get<std::string>() : jstr(v, "oid"));
    size_t i = 0;
    for (const Json &v : asArray(jget(f, "value"))) {
        Json rest = now;
        rest.erase(i++);
        rows.push_back(buttons({{"Remove", [key, rest] { call("zoneSetupSet", Json{{"field", key}, {"value", rest}}); }}}, v.is_string() ? v.get<std::string>() : jstr(v, "name")));
    }
    rows.push_back(buttons({{jstr(f, "addLabel").empty() ? "Add" : jstr(f, "addLabel"), {}, true, [key, now, options = asArray(jget(f, "options"))] {
                                 Entries out;
                                 for (const Json &o : options) {
                                     Json next = now;
                                     next.push_back(jstr(o, "value"));
                                     out.push_back({.text = jstr(o, "label"), .run = [key, next] { call("zoneSetupSet", Json{{"field", key}, {"value", next}}); }});
                                 }
                                 return out;
                             }}}));
}

Rows_ setupRows(const std::string &kind, bool &advanced, FormDialog &d)
{
    const Json &all = prop("zoneSetup"), &setup = jget(all, "setup");
    Rows_ rows;
    const bool here = jbool(setup, "active") && (kind.empty() || jstr(setup, "kind") == kind);
    d.enableDefault(here && (kind == "autoStandby" || jbool(setup, "hasUnsavedChanges")));
    if (!here)
        return {note(jstr(setup, "error").empty() ? "Loading…" : jstr(setup, "error"))};
    if (!jstr(setup, "error").empty())
        rows.push_back(note(jstr(setup, "error")));
    if (kind == "autoStandby") {
        const Json &a = jget(setup, "autoStandby");
        rows.push_back(note("Roon will automatically set your device to standby if you haven't played anything recently."));
        std::vector<Option> times = {{"Never", nullptr}};
        for (const Json &v : asArray(jget(a, "values")))
            if (const int s = v.is_number() ? v.get<int>() : 0; s > 0)
                times.push_back({s >= 3600 ? counted(s / 3600, "hour") : counted(s / 60, "minute"), v});
        rows.push_back(choice("standby", "Set auto standby", times, jget(a, "seconds"), [](const Json &v) { call("zoneSetupAutoStandby", Json{{"seconds", v}}); }));
        return rows;
    }
    if (kind == "volumeLimits") {
        const Json limits = jget(setup, "volumeLimits");
        const auto limit = [&](const char *key, const char *label) {
            rows.push_back(field(key, label, jget(limits, key).is_null() ? "" : base::formatDouble(jdouble(limits, key)), [limits, key](const std::string &t) {
                Json a{{"hardMin", jget(limits, "hardMin")}, {"hardMax", jget(limits, "hardMax")}, {"soft", jget(limits, "soft")}};
                const auto v = base::parseDouble(base::trimmed(t));
                a[key] = v ? Json(*v) : Json(nullptr);
                call("zoneSetupVolumeLimits", a);
            }));
        };
        rows.push_back(head("Comfort limit", "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit."));
        limit("soft", "Comfort limit");
        rows.push_back(head("Safety limits", "Set limits for minimum and maximum volume that reflect the usable volume range for this device."));
        limit("hardMin", "Minimum volume");
        limit("hardMax", "Maximum volume");
        for (const Json &e : asArray(jget(all, "endpoints")))
            if (jbool(e, "supportsVolumeLimits") && (jstr(setup, "endpoint").empty() || jstr(e, "oid") == jstr(setup, "endpoint"))) {
                rows.push_back(head("Device limits", "These are the minimum and maximum volume limits as reported by your device."));
                rows.push_back(fact("Minimum", base::formatDouble(jdouble(e, "minVolume"))));
                rows.push_back(fact("Maximum", base::formatDouble(jdouble(e, "maxVolume"))));
                break;
            }
        rows.push_back(buttons({{"Reset", [] { call("zoneSetupVolumeLimitsReset"); }, jbool(limits, "canReset")}}));
        return rows;
    }
    const Json &dev = jget(setup, "device");
    rows.push_back(head(jstr(dev, "deviceName")));
    // Behind a bridge is the device itself, and both can be told what they are.
    const bool bridge = jbool(dev, "supportsBridgedProduct");
    const auto product = [&](const char *label, const char *which, const char *can, const char *called, bool bridged) {
        const std::string name = jstr(jget(dev, which), "name"), calls = jstr(dev, called);
        rows.push_back(fact(label, (name.empty() ? "Unidentified device" : name) + (calls.empty() || !bridge ? "" : "\n" + calls)));
        if (jbool(dev, can))
            rows.push_back(buttons({{name.empty() ? "Identify This Device…" : "Not Your Device?…", [o = jstr(dev, "deviceOid"), calls, bridged] { productPicker(o, calls, false, bridged); }}}));
    };
    if (bridge || jbool(dev, "supportsProduct"))
        product(bridge ? "Bridge device" : "Audio device", "product", "supportsProduct", "deviceName", false);
    if (bridge)
        product("Audio device", "bridgedProduct", "supportsBridgedProduct", "bridgedDeviceName", true);
    bool more = false;
    for (const Json &f : asArray(jget(dev, "fields"))) {
        more = more || jbool(f, "advanced");
        if (jbool(f, "advanced") && !advanced)
            continue;
        jstr(f, "kind") == "sources" ? addSources(rows, f) : rows.push_back(setupField(f));
    }
    if (more)
        rows.push_back(buttons({{advanced ? "Hide Advanced" : "Show Advanced", [&advanced, &d] {
                                     advanced = !advanced;
                                     d.redo();
                                 }}}));
    rows.push_back(buttons({{"Restore Defaults", [] { call("zoneSetupRestoreDefaults"); }}}));
    return rows;
}

// The Core keeps the changes apart until they are saved.
void setupDialog(const std::string &kind)
{
    auto advanced = std::make_shared<bool>(false);
    auto saved = std::make_shared<bool>(false);
    showForm(kind == "autoStandby" ? "Auto Standby" : kind == "volumeLimits" ? "Volume Limits" : "Device Setup", 460, kind == "autoStandby" ? 150 : 340, {"zoneSetup"},
             [kind, advanced](FormDialog &d) { return setupRows(kind, *advanced, d); }, [saved](FormDialog &d) {
                 d.button("Save", [saved] {
                     *saved = true;
                     call("zoneSetupSave");
                     return true;
                 });
                 d.cancelButton();
                 d.closed = [saved] {
                     if (!*saved)
                         call("zoneSetupCancel");
                 };
             });
}

} // namespace

void setupEndpoint(const std::string &kind, const std::string &endpoint)
{
    call("zoneSetupBegin", Json{{"endpoint", endpoint}, {"kind", kind}});
    setupDialog(kind);
}

namespace {

// Roon's device picker: what the Core thinks it may be, then every maker's products.
void productPicker(const std::string &device, const std::string &name, bool enable, bool bridged)
{
    struct State {
        std::string filter, vendor;
    };
    auto st = std::make_shared<State>();
    const auto load = [st, device, bridged] {
        Json a = Json::object();
        if (bridged)
            a["bridged"] = true;
        if (!st->filter.empty())
            a["filter"] = st->filter;
        if (!st->vendor.empty())
            a["vendor"] = st->vendor;
        else if (!device.empty() && st->filter.empty())
            a["device"] = device;
        call("zoneSetupProducts", a);
    };
    load();
    call("zoneSetupVendors", device.empty() ? Json::object() : Json{{"device", device}});
    const auto pick = [device, enable, bridged](const Json &product) {
        enable ? call("enableAudioDeviceAs", Json{{"oid", device}, {"product", product}}) : call(bridged ? "zoneSetupIdentifyBridged" : "zoneSetupIdentify", Json{{"product", product}});
    };
    auto chosen = std::make_shared<Json>(nullptr);
    showForm(enable ? "Enable This Device" : "Find Your Device", 460, 280, {"zoneSetup"}, [st, load, chosen, name, enable, bridged](FormDialog &d) {
        Rows_ rows = {note(enable ? "To finish enabling this device, choose your product below so that Roon can use the proper artwork and audio settings for your setup."
                                  : "By selecting your device Roon can use the proper artwork and audio settings for your setup.")};
        const Json &all = prop("zoneSetup");
        if (!name.empty())
            rows.push_back(fact("Device name", name));
        if (const std::string now = jstr(jget(jget(jget(all, "setup"), "device"), bridged ? "bridgedProduct" : "product"), "name"); !enable && !now.empty())
            rows.push_back(fact("Current device", now));
        rows.push_back(field("filter", "Search", st->filter, [st, load, chosen](const std::string &t) {
            st->filter = base::trimmed(t);
            *chosen = nullptr;
            load();
        }));
        rows.back().help = "By model name or manufacturer.";
        std::vector<Option> vendors = {{"All Manufacturers", ""}};
        for (const Json &v : asArray(jget(all, "vendors")))
            vendors.push_back({jstr(v, "name"), jstr(v, "oid")});
        rows.push_back(choice("vendor", "Manufacturer", vendors, st->vendor, [st, load, chosen](const Json &v) {
            st->vendor = v.get<std::string>();
            *chosen = nullptr;
            load();
        }));
        std::vector<Option> products;
        for (const Json &p : asArray(jget(all, "products")))
            products.push_back({jstr(p, "vendor").empty() ? jstr(p, "name") : jstr(p, "vendor") + " " + jstr(p, "name"), jstr(p, "oid")});
        if (products.empty()) {
            rows.push_back(note(st->filter.empty() ? "Choose a manufacturer or search." : "No devices found that match \"" + st->filter + "\"."));
        } else {
            rows.push_back(choice("product", st->filter.empty() && st->vendor.empty() ? "Possible matches" : "Product", products, *chosen, [chosen, &d](const Json &v) {
                *chosen = v;
                d.redo();
            }));
        }
        d.enableDefault(!chosen->is_null());
        return rows;
    }, [pick, chosen, enable](FormDialog &d) {
        d.button(enable ? "Enable" : "Choose", [pick, chosen] {
            pick(*chosen);
            return true;
        });
        d.cancelButton();
        d.sideButton(enable ? "My Device Isn't Here" : "Clear", [pick] {
            pick(nullptr);
            return true;
        });
    });
}

std::unique_ptr<base::Lifetime> g_pin;   // while an AirPlay device is asked for its code

void enableDevice(const Json &d)
{
    const std::string oid = jstr(d, "oid"), name = jstr(d, "name");
    if (jbool(d, "notCertified")) {
        ask("There's a problem with this device.", name + (jstr(d, "ip").empty() ? "" : " (" + jstr(d, "ip") + ")") + "\n\nUnfortunately, the manufacturer has not yet completed certification for this device. Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon.", {{"OK"}});
    } else if (jstr(d, "productState") == "candidate_match") {
        productPicker(oid, name, true, false);
    } else if (jstr(d, "deviceType") == "AirPlayAudioDevice") {
        const auto enter = [oid, name](const char *what) { askText("Enable " + name, what, "", "Enable", [oid](const std::string &code) { call("enableAudioDevice", Json{{"oid", oid}, {"password", base::trimmed(code)}}); }); };
        if (jbool(d, "requiresPassword"))
            return enter("Password:");
        // The device shows a code first; Roon says when it does.
        g_pin = std::make_unique<base::Lifetime>();
        Backend::get().changed.connect(*g_pin, [oid, enter](const std::set<std::string> &names) {
            if (!names.contains("audioDevices"))
                return;
            for (const Json &g : asArray(prop("audioDevices")))
                for (const Json &x : asArray(jget(g, "devices")))
                    if (jstr(x, "oid") == oid && jbool(x, "pinStarted")) {
                        base::Loop::instance().invokeLater([] { g_pin.reset(); });
                        return enter("Code on the device:");
                    }
        });
        App::get().message("Waiting for " + name + " to show its code…");
        call("airplayStartPin", Json{{"oid", oid}});
    } else {
        call("enableAudioDevice", Json{{"oid", oid}});
    }
}

Entries deviceMenu(const Json &d)
{
    const std::string oid = jstr(d, "oid");
    Entries out;
    const auto simple = [&](const char *when, const char *text, const char *method) {
        if (jbool(d, when))
            out.push_back({.text = text, .run = [oid, method] { call(method, Json{{"oid", oid}}); }});
    };
    if (jbool(d, "supportsDeviceSetup"))
        out.push_back({.text = "Device Setup…", .run = [oid] {
                           call("zoneSetupBeginDevice", Json{{"oid", oid}});
                           setupDialog("");
                       }});
    if (jbool(d, "hasZone"))
        out.push_back({.text = "Rename Zone…", .run = [zone = jstr(d, "zoneOid"), name = jstr(d, "zoneName")] {
                           askText("Rename Zone", "Name:", name, "Rename", [zone](const std::string &n) { call("renameAudioZone", Json{{"zoneOid", zone}, {"name", base::trimmed(n)}}); });
                       }});
    simple("canRetry", "Retry", "retryAudioDevice");
    simple("canRemove", "Remove", "removeAudioDevice");
    simple("supportsForceExit", "Force Exit", "forceExitAudioDevice");
    simple("enabled", "Disable", "disableAudioDevice");
    out.push_back({.text = "Device Info…", .run = [d] {
                       showForm("Device Info", 400, 200, {}, [d](FormDialog &) {
                           const Json &info = jget(d, "deviceInfo");
                           Rows_ rows = {head(jstr(d, "name"))};
                           for (const auto &[label, v] : {std::pair{"Version", jstr(info, "version")}, {"RAAT version", jstr(info, "raatVersion")}, {"Serial number", jstr(info, "serial")}, {"Vendor", jstr(info, "vendor")}, {"Model", jstr(info, "model")},
                                                          {"Software", jstr(info, "softwareVersion")}, {"Room", jstr(info, "roomName")}, {"Network", jstr(info, "networkText")}, {"Signal", jstr(info, "signalText")},
                                                          {"Address", jstr(d, "ip")}, {"Output", jstr(d, "outputText")}})
                               if (!v.empty())
                                   rows.push_back(fact(label, v));
                           if (const std::string firmware = jstr(info, "firmwareText"); !firmware.empty())
                               rows.push_back(note(firmware));
                           if (const std::string url = jstr(info, "configUrl"); !url.empty())
                               rows.push_back(buttons({{"Configure Device…", [url] { openInBrowser(url); }}}));
                           if (jbool(d, "notCertified"))
                               rows.push_back(note("This device has not been certified by Roon Labs and may not work as expected."));
                           return rows;
                       });
                   }});
    return out;
}

} // namespace

// ---- Preferences > Audio

std::vector<FormRow> audioRows(std::set<std::string> &open, const std::function<void()> &redo)
{
    Rows_ rows;
    const Json &mac = prop("raatEndpoint");
    const std::string error = jstr(mac, "error"), name = jstr(mac, "effectiveName");
    rows.push_back(head("Play on This Mac"));
    rows.push_back(check("Let Roon play on this Mac", jbool(mac, "enabled"), [](bool on) { call("setRaatEndpoint", Json{{"enabled", on}}); },
                         !error.empty() ? error : jbool(mac, "running") ? "Roon knows this Mac as “" + name + "”. The first time, enable it below." : "It becomes a zone like any other audio device."));
    if (jbool(mac, "enabled"))
        rows.push_back(field("raatName", "Name", name, [](const std::string &n) { call("setRaatEndpoint", Json{{"name", base::trimmed(n)}}); }));
    for (const Json &g : asArray(prop("audioDevices"))) {
        const std::string host = jbool(g, "isCore") ? "Connected to Roon Server" : jbool(g, "isThisMachine") ? "This Mac" : jstr(g, "host").empty() ? "Networked & Other" : jstr(g, "host");
        rows.push_back(head(host, jbool(g, "isCore") ? "These devices are connected to your Roon Server directly." : ""));
        if (jbool(g, "softwareOlder"))
            rows.push_back(note("Warning: The software running on this computer is older than the software managing your audio devices."));
        const Json devices = asArray(jget(g, "devices"));
        const auto uncommon = [](const Json &d) { return jget(d, "shown").is_boolean() && !jbool(d, "shown"); };
        const int hidden = g.contains("hiddenCount") ? jint(g, "hiddenCount") : int(std::count_if(devices.begin(), devices.end(), uncommon));
        const bool none = std::all_of(devices.begin(), devices.end(), uncommon);
        const std::string key = jstr(g, "oid") + "|" + jstr(g, "host");
        const bool all = open.contains(key);
        if (hidden > 0 && none && !all)
            rows.push_back(note("No commonly used devices found."));
        std::string section;
        for (const Json &d : devices) {
            if (uncommon(d) && !all)
                continue;
            if (const std::string s = jstr(d, "listSection"); s != section && !s.empty() && s != "raatServer") {
                section = s;
                rows.push_back(note(s == "roonReady" ? "Roon Ready" : s == "roonTested" ? "Roon Tested" : s == "squeezebox" ? "Squeezebox" : s == "hqplayer" ? "HQPlayer" : "Other network devices"));
            }
            std::string more = jbool(d, "statusFailed") && !jstr(d, "errorMessage").empty() ? jstr(d, "errorMessage") : jstr(d, "statusText");
            for (const std::string &t : {jbool(d, "isHdmiPort") ? jstr(d, "hdmiText") : std::string(), jstr(d, "outputText"), jstr(d, "connectionText")})
                if (!t.empty())
                    more += (more.empty() ? "" : ", ") + t;
            const bool on = jbool(d, "enabled");
            if (const std::string ip = jstr(d, "ip"); !ip.empty())
                more += (more.empty() ? "" : ", ") + ip;
            const std::string zone = on ? jstr(d, "zoneName") : "";
            if (!zone.empty() && zone != jstr(d, "name"))
                more = jstr(d, "name") + (more.empty() ? "" : ", " + more);
            rows.push_back(buttons({{on ? "Disable" : "Enable", [d, on, oid = jstr(d, "oid")] { on ? call("disableAudioDevice", Json{{"oid", oid}}) : enableDevice(d); }},
                                    {"More", {}, true, [d] { return deviceMenu(d); }}},
                                   (zone.empty() ? jstr(d, "name") : zone) + (jbool(d, "notCertified") ? " (Uncertified)" : ""), more));
        }
        std::vector<Action> last;
        if (!jstr(g, "oid").empty() || !jstr(g, "machineId").empty())
            last.push_back({jbool(g, "refreshing") ? "Scanning…" : "Scan for Devices", [o = jstr(g, "oid")] { call("audioDeviceRefresh", Json{{"server", o}}); }, !jbool(g, "refreshing")});
        if (hidden > 0)
            last.push_back({all ? std::format("Hide {}", hidden) : none ? "Show All" : std::format("Show {} More", hidden), [&open, key, all, redo] {
                                all ? void(open.erase(key)) : void(open.insert(key));
                                redo();
                            }});
        if (!last.empty())
            rows.push_back(buttons(std::move(last)));
    }
    if (asArray(prop("audioDevices")).empty())
        rows.push_back(note("No audio devices found."));
    const Json &set = jget(prop("serverSettings"), "setup"), &squeeze = jget(set, "squeezebox");
    if (jbool(squeeze, "supported") && !jbool(squeeze, "enabled")) {
        rows.push_back(head("Squeezebox", jbool(squeeze, "activity") ? "Roon's Squeezebox support conflicts with LMS. Make sure that LMS is turned off before turning on Squeezebox support." : ""));
        rows.push_back(buttons({{"Enable Squeezebox Support", [] { call("coreSetEnableSqueezebox", Json{{"on", true}}); }}}));
    }
    if (jbool(jget(set, "hqplayer"), "supported")) {
        rows.push_back(head("HQPlayer"));
        rows.push_back(buttons({{"Add HQPlayer…", [] { askText("Add HQPlayer", "Address:", "localhost", "Add", [](const std::string &h) { call("coreAddHqPlayer", Json{{"host", base::trimmed(h)}}); }); }}}));
    }
    return rows;
}

// ---- displays

std::vector<FormRow> displayRows()
{
    Rows_ rows;
    for (const Json &d : asArray(prop("displays"))) {
        const std::string oid = jstr(d, "oid"), name = jstr(d, "name");
        const bool here = jbool(d, "activeOnCurrent");
        const auto mode = [oid](const char *on, const char *off) { return [oid, on, off](bool v) { call("setDisplayMode", Json{{"oid", oid}, {"mode", v ? on : off}}); }; };
        rows.push_back(head((name.empty() ? "Unnamed" : name) + (jstr(d, "type").empty() ? "" : ", " + jstr(d, "type"))));
        rows.push_back(check("Show this zone now", here, mode("now", "stop"), jbool(d, "active") && !here ? "Showing " + jstr(d, "activeZoneName") + "." : ""));
        rows.push_back(check("Start on playback", jbool(d, "automatic"), mode("start", "manual")));
        if (jbool(d, "supportsLyrics"))
            rows.push_back(check("Show lyrics", jbool(d, "lyrics"), [oid](bool on) { call("setDisplayLyrics", Json{{"oid", oid}, {"enabled", on}}); }));
        if (jbool(d, "supportsEnabled"))
            rows.push_back(check("Enable this display", jbool(d, "enabled"), [oid](bool on) { call("setDisplayEnabled", Json{{"oid", oid}, {"enabled", on}}); }));
        rows.push_back(field("name" + oid, "Name", name, [oid](const std::string &n) { call("renameDisplay", Json{{"oid", oid}, {"name", base::trimmed(n)}}); }));
    }
    if (rows.empty())
        rows.push_back(note("No available displays."));
    if (const Json &url = prop("webDisplayUrl"); url.is_string() && !url.get<std::string>().empty()) {
        rows.push_back(head("Web display", "Launch a Roon web display in a supported browser."));
        rows.push_back(note(url.get<std::string>()));
        rows.push_back(buttons({{"Open", [u = url.get<std::string>()] { openInBrowser(u); }}, {"Copy Address", [u = url.get<std::string>()] { copyText(u); App::get().message("The address is on the Clipboard."); }}}));
    }
    return rows;
}

void displays() { showForm("Displays", 460, 300, {"displays", "webDisplayUrl", "currentZone"}, [](FormDialog &) { return displayRows(); }); }

// ---- zones

// How the last `what` goes that was asked for when the Core had said `since` things: 1 at work, 0 nothing asked, -1 failed.
// Done closes the dialog.
int working(const Json &op, const std::string &what, int since, Dialog &d)
{
    if (since < 0)
        return 0;
    if (jstr(op, "op") != what || jint(op, "seq") <= since)
        return 1;
    if (jstr(op, "state") == "done")
        App::get().close(&d);
    return jstr(op, "state") == "failed" ? -1 : 1;
}

void groupZones()
{
    const std::string zoneId = jstr(App::get().zone(), "id");
    auto want = std::make_shared<std::set<std::string>>();
    const auto since = std::make_shared<int>(-1);
    for (const Json &o : asArray(jget(App::get().zone(), "outputs")))
        want->insert(jstr(o, "id"));
    showForm("Group Zones", 400, 280, {"zones", "zoneOp"}, [zoneId, want, since](FormDialog &d) {
        const Json zones = asArray(prop("zones"));
        const auto at = std::find_if(zones.begin(), zones.end(), [&](const Json &z) { return jstr(z, "id") == zoneId; });
        const Json outputs = at == zones.end() ? Json::array() : asArray(jget(*at, "outputs"));
        d.enableDefault(false);
        if (outputs.empty())
            return Rows_{note("This zone is not available.")};
        Rows_ rows;
        const Json &op = prop("zoneOp");
        const int went = working(op, "link", *since, d);
        if (went)
            rows.push_back(note(went > 0 ? "Linking…" : "These zones couldn't be grouped (" + jstr(op, "error") + ")."));
        const auto line = [&](const Json &o, const std::string &more, bool can, const std::string &playing = {}) {
            FormRow r = check(outputName(o) + more, want->contains(jstr(o, "id")), [want, id = jstr(o, "id"), &d](bool on) {
                on ? void(want->insert(id)) : void(want->erase(id));
                d.redo();
            });
            r.enabled = can;
            for (const std::string &part : {jget(o, "available") == Json(false) ? std::string("Not available") : jstr(o, "typeText"), std::string(jbool(o, "isPrivate") ? "Private" : ""), playing})
                if (!part.empty())
                    r.help += (r.help.empty() ? "" : ". ") + part;
            rows.push_back(std::move(r));
        };
        std::set<std::string> in, can;
        rows.push_back(head("Currently in zone"));
        for (const Json &o : outputs) {
            line(o, "", in.size() > 0);   // the zone keeps its first output
            in.insert(jstr(o, "id"));
        }
        for (const Json &c : asArray(jget(outputs[0], "linkCandidates")))
            can.insert(jstr(c, "output"));
        rows.push_back(head("Add to zone"));
        int cannot = 0;
        std::string others;
        bool any = false;
        for (const Json &z : zones)
            for (const Json &o : asArray(jget(z, "outputs"))) {
                const std::string id = jstr(o, "id");
                if (in.contains(id))
                    continue;
                if (can.contains(id)) {
                    any = true;
                    line(o, jstr(z, "name") == outputName(o) ? "" : " (" + jstr(z, "name") + ")", true,
                         jstr(jget(z, "nowPlaying"), "title").empty() ? "Nothing playing" : (jstr(z, "state") == "playing" ? "Playing " : "Paused: ") + jstr(jget(z, "nowPlaying"), "title"));
                } else {
                    ++cannot;
                    others += (others.empty() ? "" : ", ") + (outputName(o).empty() ? "Unnamed" : outputName(o));
                }
            }
        d.enableDefault(*want != in && went <= 0);
        if (!any)
            rows.push_back(note("Nothing to add."));
        if (cannot)
            rows.push_back(buttons({{"Why?", [others] {
                                         ask("The following can't be grouped with the currently selected zone: " + others + ".",
                                             "It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay). Zones that use RAAT (like Roon Bridge or Roon Ready devices) can be linked with each other, unless they're configured as Private zones.", {{"OK"}});
                                     }}}, "", counted(cannot, "zone") + " can't be grouped here."));
        return rows;
    }, [zoneId, want, since](FormDialog &d) {
        d.button("Group", [zoneId, want, since, d = &d] {
            *since = jint(prop("zoneOp"), "seq");
            Json outputs = Json::array();
            for (const std::string &o : *want)
                outputs.push_back(o);
            call("group", Json{{"zone", zoneId}, {"outputs", outputs}});
            d->redo();
            return false;
        });
        d.cancelButton();
        if (want->size() > 1)
            d.sideButton("Ungroup", [zoneId] {
                call("ungroup", Json{{"zone", zoneId}});
                return true;
            });
    });
}

void transferZone()
{
    auto to = std::make_shared<Json>(nullptr);
    const auto since = std::make_shared<int>(-1);
    const std::string from = jstr(App::get().zone(), "id"), name = jstr(App::get().zone(), "name");
    showForm("Transfer to Zone", 400, 150, {"zones", "zoneOp"}, [to, from, name, since](FormDialog &d) {
        std::vector<Option> zones;
        for (const Json &z : asArray(prop("zones")))
            if (jstr(z, "id") != from) {
                const std::string playing = jstr(jget(z, "nowPlaying"), "title");
                zones.push_back({jstr(z, "name") + (playing.empty() ? "" : " (" + playing + ")"), jstr(z, "id")});
            }
        if (to->is_null() && !zones.empty())
            *to = zones.front().value;
        const Json &op = prop("zoneOp");
        const int went = working(op, "transfer", *since, d);
        d.enableDefault(!zones.empty() && went <= 0);
        if (zones.empty())
            return Rows_{note("No other zones.")};
        Rows_ rows{note("Transfer the queue and playback of " + name + " to:"), choice("to", "Zone", zones, *to, [to, &d](const Json &v) {
                         *to = v;
                         d.redo();
                     })};
        if (went)
            rows.push_back(note(went > 0 ? "Transferring…" : "The music couldn't be transferred (" + jstr(op, "error") + ")."));
        return rows;
    }, [to, from, since](FormDialog &d) {
        d.button("Transfer", [to, from, since, d = &d] {
            *since = jint(prop("zoneOp"), "seq");
            call("transfer", Json{{"zone", from}, {"to", *to}});
            d->redo();
            return false;
        });
        d.cancelButton();
    });
}

// "hometheater" and "desk2" as a menu says them.
std::string iconName(std::string k)
{
    static const std::map<std::string, std::string> apart = {{"livingroom", "Living Room"}, {"bunkbed", "Bunk Bed"}, {"diningroom", "Dining Room"}, {"hometheater", "Home Theater"}, {"tv", "TV"}, {"listeningroom", "Listening Room"},
                                                             {"gameroom", "Game Room"}, {"beermug", "Beer Mug"}, {"artistcanvas", "Artist Canvas"}, {"animalhead", "Animal Head"}, {"doghouse", "Dog House"}};
    if (const auto it = apart.find(k); it != apart.end())
        return it->second;
    k[0] = char(std::toupper(k[0]));
    if (k.back() >= '0' && k.back() <= '9')
        k.insert(k.size() - 1, " ");
    return k;
}

void zoneSettings()
{
    showForm("Zone Settings", 480, 330, {"zoneSettings", "zoneSetup", "currentZone", "zones"}, [](FormDialog &) {
        const Json &s = prop("zoneSettings");
        const Json z = App::get().zone();
        const auto set = [](const char *key) { return [key](const Json &v) { call("zoneSetting", Json{{"key", key}, {"value", v}}); }; };
        const Json outputs = asArray(jget(z, "outputs"));
        Rows_ rows = {field("name", outputs.size() > 1 ? "Grouped zone name" : "Zone name", jstr(s, "name").empty() ? jstr(z, "name") : jstr(s, "name"), [set](const std::string &n) { set("name")(base::trimmed(n)); })};
        std::vector<Option> options;
        // The pictures Roon's own clients show for this zone.
        static constexpr const char *kIcons[] = {"default", "sofa", "chair", "livingroom", "bedroom", "bed", "bunkbed", "desk", "desk2", "desk3", "diningroom", "bookshelf", "fireplace", "hometheater", "theater", "theater2", "tv",
                                                 "listeningroom", "gameroom", "silverware", "coffee", "pan", "shower", "sink", "toilet", "bathtub", "bar", "beermug", "martini", "artistcanvas", "garage", "garden", "grill",
                                                 "weights", "basketball", "football", "hoop", "animalhead", "dog", "bed2", "trophy", "pool", "jacuzzi", "patio", "house", "rooftop", "doghouse", "saw", "car",
                                                 "earbuds", "headphones", "boombox", "tablet", "phone", "laptop", "woman", "man", "boy", "girl"};
        for (const char *k : kIcons)
            options.push_back({std::string_view(k) == "default" ? "Default Icon" : iconName(k), k});
        const std::string icon = jstr(jget(prop("zoneSetup"), "zone"), "iconKey");
        rows.push_back(head("Zone options"));
        rows.push_back(choice("icon", "Zone icon", options, icon.empty() ? "default" : icon, [](const Json &v) { call("zoneIcon", Json{{"key", v}}); }));
        options.clear();
        if (jbool(s, "analysisSupported")) {
            for (int i = 0; i <= 10; ++i)
                options.push_back({counted(i, "second"), i});
            rows.push_back(choice("crossfade", "Crossfade time", options, jint(s, "crossfade"), set("crossfade")));
            rows.push_back(choice("leveling", "Volume leveling", {{"Off", 0}, {"Auto", 3}, {"Track", 1}, {"Album", 2}}, jint(s, "leveling"), set("leveling")));
        }
        const auto own = [&](const char *supports) { return jbool(s, supports) ? &s : jbool(z, supports) ? &z : nullptr; };
        if (const Json *from = own("supportsLevelingTarget")) {
            options.clear();
            for (int i = 14; i <= 25; ++i)
                options.push_back({std::format("-{} LUFS{}", i, i == 14 ? " (Default)" : ""), -i});
            rows.push_back(choice("target", "Target volume level", options, int(std::lround(jdouble(*from, "levelingTarget"))), set("levelingTarget")));
        }
        if (const Json *from = own("supportsLevelingDefault")) {
            options = {{"No Adjustment", 0}};
            for (int i = 1; i <= 24; ++i)
                options.push_back({std::format("-{} dB", i), -i});
            rows.push_back(choice("default", "If loudness is unknown", options, int(std::lround(jdouble(*from, "levelingDefault"))), set("levelingDefault")));
        }
        for (const Json &e : asArray(jget(prop("zoneSetup"), "endpoints"))) {
            const std::string oid = jstr(e, "oid");
            rows.push_back(head(jstr(e, "name")));
            bool limits = jbool(e, "supportsVolumeLimits");
            for (const Json &o : outputs)
                if (outputName(o) == jstr(e, "name") || outputs.size() == 1) {
                    if (outputs.size() > 1)   // of a zone with only this one, the zone's name is its name
                        rows.push_back(field("output" + jstr(o, "id"), "Zone name", outputName(o), [id = jstr(o, "id")](const std::string &n) { call("outputRename", Json{{"output", id}, {"name", base::trimmed(n)}}); }));
                    for (const auto &[label, key] : {std::pair{"Type", "typeText"}, {"Device", "device"}, {"Address", "deviceInfo"}})
                        if (!jstr(o, key).empty())
                            rows.push_back(fact(label, jstr(o, key)));
                    if (jbool(o, "isPrivate"))
                        rows.push_back(note("Private audio output."));
                    limits = limits && jstr(o, "controlType") != "Fixed" && jstr(o, "controlType") != "None";
                    break;
                }
            std::vector<Action> actions = {{"Device Setup…", [oid] { setupEndpoint("device", oid); }}};
            if (jbool(e, "supportsVolumeLimits"))
                actions.push_back({"Volume Limits…", [oid] { setupEndpoint("volumeLimits", oid); }, limits});
            if (jbool(e, "supportsAutoSleep"))
                actions.push_back({"Auto Standby…", [oid] { setupEndpoint("autoStandby", oid); }});
            rows.push_back(buttons(std::move(actions)));
        }
        return rows;
    });
}

void sleepTimer()
{
    showForm("Sleep Timer", 340, 140, {"zoneSettings", "currentZone"}, [](FormDialog &) {
        const Json &s = prop("zoneSettings");
        const bool ending = jbool(s, "sleepPendingAtTrackEnd") || jbool(App::get().zone(), "sleepPendingAtTrackEnd"), on = jbool(s, "sleepOn");
        std::vector<Option> times = {{"Off", 0}, {"15 minutes", 15}, {"30 minutes", 30}, {"45 minutes", 45}, {"1 hour", 60}, {"2 hours", 120}};
        const int left = jint(s, "sleepMinutes");
        // What is left of a timer that runs is seldom one of the choices.
        if (on && left > 0 && std::none_of(times.begin(), times.end(), [left](const Option &o) { return o.value == left; }))
            times.push_back({counted(left, "minute"), left});
        FormRow row = choice("sleep", "Stop playback in", times, on ? left : 0, [](const Json &v) { call("zoneSetting", Json{{"key", "sleep"}, {"value", v}}); });
        row.help = ending ? "Playback will stop at the end of this track." : on ? "Playback stops in " + counted(left, "minute") + "." : "";
        std::vector<FormRow> rows = {std::move(row)};
        if (ending)
            rows.push_back(buttons({{"Cancel Sleep Timer", [] { call("zoneSetting", Json{{"key", "sleep"}, {"value", 0}}); }}}));
        return rows;
    });
}

void deviceSetup()
{
    const Json all = asArray(jget(prop("zoneSetup"), "endpoints"));
    if (all.size() > 1)
        zoneSettings();   // each has its button there
    else if (!all.empty())
        setupEndpoint("device", jstr(all[0], "oid"));
    else
        ask("No device to set up.", "", {{"OK"}}, false);
}

} // namespace loom::macos9
