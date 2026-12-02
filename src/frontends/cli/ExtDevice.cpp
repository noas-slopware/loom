// Device Setup (Roon's dialog_audio_device_setup), the device picker, zone link candidates and the audio device info.
// Device Setup is a transaction on loomd's side: zoneSetupBegin opens it (BeginSetup is asynchronous: setup.loaded turns
// true when the Core answered), zoneSetupSet changes one field of it, zoneSetupSave commits it. A Set sent before
// setup.loaded is dropped, so every verb here waits for the prop.
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

const Json &setupOf(App &a) { return jget(a.store.prop("zoneSetup"), "setup"); }

bool deviceOpen(App &a, const std::string &endpoint)
{
    const Json &s = setupOf(a);
    return jbool(s, "active") && jstr(s, "kind") == "device" && jbool(s, "loaded") && jstr(s, "endpoint") == endpoint;
}

// Opens Device Setup of an output and waits until loomd has the Core's answer; cb gets the output row.
void openDevice(App &a, const std::string &name, std::function<void(const Json &output, const std::string &endpoint)> cb)
{
    std::string err;
    const Json *o = findOutputRow(a, name, &err);
    if (!o) {
        a.fail(Failed, err);
        return;
    }
    const Json out = *o;
    const std::string endpoint = jstr(out, "endpointOid");
    a.ipc.call("zoneSetupBegin", Json{{"endpoint", endpoint}, {"kind", "device"}});
    waitProp(a, "zoneSetup", [&a, endpoint] { return deviceOpen(a, endpoint) || !jstr(setupOf(a), "error").empty(); }, 8000,
             [&a, out, endpoint, cb](bool ok) {
                 if (!ok || !deviceOpen(a, endpoint)) {
                     const std::string e = jstr(setupOf(a), "error");
                     a.fail(Failed, ok ? "Roon couldn't open the device settings (" + e + ")." : "Roon didn't open the device settings in time.");
                     return;
                 }
                 cb(out, endpoint);
             });
}

std::string optionLabel(const Json &f)
{
    for (const auto &o : jget(f, "options"))
        if (o["value"] == f["value"])
            return jstr(o, "label");
    return {};
}

std::string valueText(const Json &f)
{
    const std::string kind = jstr(f, "kind");
    const Json &v = jget(f, "value");
    if (kind == "switch")
        return v.is_boolean() && v.get<bool>() ? "on" : "off";
    if (kind == "choice") {
        const std::string l = optionLabel(f);
        if (!l.empty())
            return l;
        if (v.is_null())
            return "Default";
        return v.is_string() ? v.get<std::string>() : v.dump();
    }
    if (kind == "sources") {
        std::string s;
        for (const auto &x : v)
            s += (s.empty() ? "" : ", ") + jstr(x, "extension") + ": " + jstr(x, "name");
        return s.empty() ? "none" : s;
    }
    if (v.is_null())
        return jstr(f, "placeholder").empty() ? "default" : jstr(f, "placeholder");
    return v.is_string() ? v.get<std::string>() : v.dump();
}

void printFields(App &a, const Json &setup, bool advanced)
{
    const Json &dev = jget(setup, "device");
    if (a.o.json) {
        a.printJson(dev);
        return;
    }
    a.out(a.bold("Device setup") + "  " + sanitize(jstr(dev, "deviceName")) + (jstr(dev, "bridgedDeviceName").empty() ? "" : "  (bridge: " + sanitize(jstr(dev, "bridgedDeviceName")) + ")"));
    const Json &prod = jget(dev, "product");
    if (dev.contains("product") && prod.is_object() && !prod.empty())
        a.out(a.dim("Identified as " + sanitize(jstr(prod, "name"))));
    else if (jbool(dev, "supportsProduct"))
        a.out(a.dim("Unidentified device (loom zone device-products finds the right product)."));
    int hidden = 0;
    size_t w = 0;
    for (const auto &f : jget(dev, "fields"))
        if (!jbool(f, "advanced") || advanced)
            w = std::max<size_t>(w, jstr(f, "label").size());
    for (const auto &f : jget(dev, "fields")) {
        if (jbool(f, "advanced") && !advanced) {
            ++hidden;
            continue;
        }
        std::string label = jstr(f, "label");
        label.resize(std::max(label.size(), w), ' ');
        a.out(label + "  " + valueText(f) + (jbool(f, "locked") ? "  (locked)" : "") + "  " + a.dim("[" + jstr(f, "key") + "]"));
        if (!jstr(f, "help").empty())
            a.out(a.dim("    " + sanitize(jstr(f, "help"))));
        if (jstr(f, "kind") == "choice" && f.contains("options")) {
            std::string opts;
            for (const auto &o : f["options"])
                opts += (opts.empty() ? "" : " | ") + jstr(o, "label");
            a.out(a.dim("    choices: " + sanitize(opts)));
        }
    }
    if (hidden)
        a.out(a.dim(std::to_string(hidden) + " advanced settings hidden (--advanced shows them)."));
}

void closeSetup(App &a, bool save)
{
    a.ipc.call(save ? "zoneSetupSave" : "zoneSetupCancel");
}

// ---- loom zone device OUTPUT [--advanced] ----------------------------------------------------------------------

void deviceShow(ExtCtx &c)
{
    App &a = c.a;
    openDevice(a, c.pos[0], [&a](const Json &, const std::string &) {
        const Json setup = setupOf(a);
        printFields(a, setup, a.o.flag("advanced"));
        closeSetup(a, false);
        a.done(Ok);
    });
}

// A choice's value from what was typed: an option's label or its value.
bool pickOption(const Json &f, const std::string &t, Json *out, std::string *list)
{
    const std::string l = lower(t);
    for (const auto &o : jget(f, "options")) {
        const Json &v = o["value"];
        const std::string vs = v.is_string() ? v.get<std::string>() : v.dump();
        if (lower(jstr(o, "label")) == l || lower(vs) == l) {
            *out = v;
            return true;
        }
        *list += (list->empty() ? "" : ", ") + jstr(o, "label");
    }
    return false;
}

const Json *fieldNamed(const Json &fields, const std::string &name)
{
    const std::string l = lower(name);
    const Json *prefix = nullptr;
    int n = 0;
    for (const auto &f : fields) {
        if (lower(jstr(f, "key")) == l || lower(jstr(f, "label")) == l)
            return &f;
        if (lower(jstr(f, "label")).find(l) != std::string::npos || lower(jstr(f, "key")).find(l) != std::string::npos) {
            prefix = &f;
            ++n;
        }
    }
    return n == 1 ? prefix : nullptr;
}

// ---- loom zone device-set OUTPUT FIELD VALUE [FIELD VALUE ...] ----------------------------------------------------

void deviceSet(ExtCtx &c)
{
    App &a = c.a;
    if ((c.pos.size() - 1) % 2 != 0) {
        std::fprintf(stderr, "loom: every FIELD needs a VALUE (loom zone device-set OUTPUT FIELD VALUE ...)\n");
        a.done(Usage);
        return;
    }
    openDevice(a, c.pos[0], [&a, pos = c.pos](const Json &out, const std::string &) {
        const Json fields = jget(jget(setupOf(a), "device"), "fields");
        std::vector<std::pair<std::string, Json>> sets;
        for (size_t i = 1; i + 1 < pos.size(); i += 2) {
            const Json *f = fieldNamed(fields, pos[i]);
            if (!f) {
                closeSetup(a, false);
                std::string keys;
                for (const auto &x : fields)
                    keys += (keys.empty() ? "" : ", ") + jstr(x, "key");
                a.fail(Usage, "no setting '" + pos[i] + "' on this device (it has: " + keys + ")");
                return;
            }
            const std::string kind = jstr(*f, "kind"), key = jstr(*f, "key"), t = pos[i + 1];
            Json v;
            if (jbool(*f, "locked")) {
                closeSetup(a, false);
                a.fail(Failed, jstr(*f, "label") + " is locked on this device.");
                return;
            }
            if (kind == "switch") {
                bool on = false;
                if (!parseSwitch(t, &on)) {
                    closeSetup(a, false);
                    a.fail(Usage, jstr(*f, "label") + " needs on or off.");
                    return;
                }
                v = on;
            } else if (kind == "choice") {
                std::string list;
                if (!pickOption(*f, t, &v, &list)) {
                    closeSetup(a, false);
                    a.fail(Usage, jstr(*f, "label") + " is one of: " + list);
                    return;
                }
            } else if (kind == "number") {
                const std::string l = lower(t);
                if (l == "default" || l == "none" || l == "null" || l.empty()) {
                    v = Json();
                } else if (const auto d = base::parseDouble(t)) {
                    v = *d;
                } else {
                    closeSetup(a, false);
                    a.fail(Usage, jstr(*f, "label") + " needs a number (or default).");
                    return;
                }
            } else if (kind == "sources") {
                // +NAME adds one of the Core's source controls, -NAME takes one away; the whole list goes out.
                Json oids = Json::array();
                for (const auto &x : jget(*f, "value"))
                    oids.push_back(jstr(x, "oid"));
                // "add:NAME" and "remove:NAME" are the same as +NAME and -NAME (a word starting with - is an option to the shell).
                std::string tt = t;
                if (tt.starts_with("add:"))
                    tt = "+" + tt.substr(4);
                else if (tt.starts_with("remove:"))
                    tt = "-" + tt.substr(7);
                const bool add = !tt.empty() && tt[0] == '+', rem = !tt.empty() && tt[0] == '-';
                const std::string name = lower(add || rem ? tt.substr(1) : tt);
                if (!add && !rem) {
                    closeSetup(a, false);
                    a.fail(Usage, jstr(*f, "label") + " takes add:NAME (" + jstr(*f, "addLabel") + ") or remove:NAME.");
                    return;
                }
                bool found = false;
                if (add) {
                    for (const auto &o : jget(*f, "options"))
                        if (!found && (jstr(o, "value") == tt.substr(1) || lower(jstr(o, "label")).find(name) != std::string::npos)) {
                            oids.push_back(jstr(o, "value"));
                            found = true;
                        }
                } else {
                    Json keep = Json::array();
                    for (const auto &x : jget(*f, "value")) {
                        if (!found && (jstr(x, "oid") == tt.substr(1) || lower(jstr(x, "name")).find(name) != std::string::npos))
                            found = true;
                        else
                            keep.push_back(jstr(x, "oid"));
                    }
                    oids = keep;
                }
                if (!found) {
                    closeSetup(a, false);
                    a.fail(Failed, "no source control matches '" + tt.substr(1) + "'.");
                    return;
                }
                v = oids;
            } else {
                v = parseLoose(t);
            }
            sets.push_back({key, v});
        }
        for (const auto &s : sets)
            a.ipc.call("zoneSetupSet", Json{{"field", s.first}, {"value", s.second}});
        closeSetup(a, true);
        const std::string name = jstr(out, "name");
        a.awaitMessage(1200, [&a, name](const std::string &m) {
            if (!m.empty()) {
                finishWith(a, !failureWords(m), m);
                return;
            }
            finishWith(a, true, "Saved the device setup of " + name + ".");
        });
    });
}

// ---- loom zone device-defaults OUTPUT ("Load defaults") -------------------------------------------------------------

void deviceDefaults(ExtCtx &c)
{
    App &a = c.a;
    openDevice(a, c.pos[0], [&a](const Json &out, const std::string &) {
        a.ipc.call("zoneSetupRestoreDefaults");
        closeSetup(a, true);
        const std::string name = jstr(out, "name");
        a.awaitMessage(1200, [&a, name](const std::string &m) {
            finishWith(a, m.empty() || !failureWords(m), m.empty() ? "Loaded the defaults of " + name + "." : m);
        });
    });
}

// ---- the device picker: vendors, products, identify ---------------------------------------------------------------

std::string deviceOidOf(App &a, const std::string &endpoint)
{
    for (const auto &e : jget(a.store.prop("zoneSetup"), "endpoints"))
        if (jstr(e, "oid") == endpoint)
            return jstr(e, "deviceOid");
    return {};
}

void printProducts(App &a, const Json &rows)
{
    if (a.o.json) {
        a.printJson(rows);
        return;
    }
    if (rows.empty()) {
        a.out(a.dim("No devices found."));
        return;
    }
    a.out(a.dim(fitCols("ID", 10) + fitCols("Product", 40) + fitCols("Vendor", 22) + "Roon"));
    for (const auto &p : rows)
        a.out(fitCols(jstr(p, "oid"), 10) + fitCols(sanitize(jstr(p, "name")), 40) + fitCols(sanitize(jstr(p, "vendor")), 22)
              + (jbool(p, "roonReady") ? "Roon Ready" : jbool(p, "roonTested") ? "Roon Tested" : ""));
}

void deviceVendors(ExtCtx &c)
{
    App &a = c.a;
    std::string err;
    const Json *o = findOutputRow(a, c.pos[0], &err);
    if (!o) {
        a.fail(Failed, err);
        return;
    }
    const std::string dev = deviceOidOf(a, jstr(*o, "endpointOid"));
    Json args = Json::object();
    if (c.pos.size() > 1)
        args["filter"] = c.pos[1];
    if (!dev.empty())
        args["device"] = dev;
    a.ipc.call("zoneSetupVendors", args);
    waitProp(a, "zoneSetup", [&a] { return a.store.prop("zoneSetup").contains("vendors"); }, 6000, [&a](bool ok) {
        const Json &rows = jget(a.store.prop("zoneSetup"), "vendors");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't list the manufacturers in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(rows);
        } else if (rows.empty()) {
            a.out(a.dim("No manufacturers found."));
        } else {
            a.out(a.dim(fitCols("ID", 10) + "Manufacturer"));
            for (const auto &v : rows)
                a.out(fitCols(jstr(v, "oid"), 10) + sanitize(jstr(v, "name")));
        }
        a.done(Ok);
    });
}

void deviceProducts(ExtCtx &c)
{
    App &a = c.a;
    std::string err;
    const Json *o = findOutputRow(a, c.pos[0], &err);
    if (!o) {
        a.fail(Failed, err);
        return;
    }
    const std::string dev = deviceOidOf(a, jstr(*o, "endpointOid"));
    Json args = Json::object();
    if (c.pos.size() > 1)
        args["filter"] = c.pos[1];
    if (a.o.values.count("select"))
        args["vendor"] = a.o.value("select");
    else if (c.pos.size() == 1 && !dev.empty())
        args["device"] = dev;   // no filter, no vendor: Roon's "Possible matches"
    a.ipc.call("zoneSetupProducts", args);
    waitProp(a, "zoneSetup", [] { return true; }, 6000, [&a](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't list the devices in time.");
            return;
        }
        printProducts(a, jget(a.store.prop("zoneSetup"), "products"));
        a.done(Ok);
    });
}

void deviceIdentify(ExtCtx &c)
{
    App &a = c.a;
    // PRODUCT_ID, or "none" for the picker's Clear.
    const std::string p = c.pos.size() > 1 ? c.pos[1] : "none";
    openDevice(a, c.pos[0], [&a, p](const Json &out, const std::string &) {
        const bool clear = p == "none" || p == "clear";
        a.ipc.call("zoneSetupIdentify", Json{{"product", clear ? Json() : Json(p)}});
        closeSetup(a, true);
        const std::string name = jstr(out, "name");
        a.awaitMessage(1200, [&a, name, clear](const std::string &m) {
            finishWith(a, m.empty() || !failureWords(m), m.empty() ? (clear ? "Cleared the device of " + name + "." : "Identified the device of " + name + ".") : m);
        });
    });
}

void deviceIdentifyBridged(ExtCtx &c)
{
    App &a = c.a;
    const std::string p = c.pos.size() > 1 ? c.pos[1] : "none";
    openDevice(a, c.pos[0], [&a, p](const Json &out, const std::string &) {
        const bool clear = p == "none" || p == "clear";
        a.ipc.call("zoneSetupIdentifyBridged", Json{{"product", clear ? Json() : Json(p)}});
        closeSetup(a, true);
        const std::string name = jstr(out, "name");
        a.awaitMessage(1200, [&a, name, clear](const std::string &m) {
            finishWith(a, m.empty() || !failureWords(m), m.empty() ? (clear ? "Cleared the bridge device of " + name + "." : "Identified the bridge device of " + name + ".") : m);
        });
    });
}

// ---- loom audio enable-as DEVICE_OID [PRODUCT_ID|none] -----------------------------------------------------------------

void audioEnableAs(ExtCtx &c)
{
    App &a = c.a;
    const std::string p = c.pos.size() > 1 ? c.pos[1] : "none";
    a.ipc.call("enableAudioDeviceAs", Json{{"oid", c.pos[0]}, {"product", p == "none" ? Json() : Json(p)}});
    finishWithMessage(a, 1500);
}

// ---- loom audio info DEVICE_OID ---------------------------------------------------------------------------------------

void audioInfo(ExtCtx &c)
{
    App &a = c.a;
    const Json *found = nullptr;
    for (const auto &g : a.store.prop("audioDevices"))
        for (const auto &d : jget(g, "devices"))
            if (jstr(d, "oid") == c.pos[0] || lower(jstr(d, "name")) == lower(c.pos[0]))
                found = &d;
    if (!found) {
        a.fail(Failed, "no audio device '" + c.pos[0] + "'");
        return;
    }
    const Json &i = jget(*found, "deviceInfo");
    if (a.o.json) {
        a.printJson(i);
        a.done(Ok);
        return;
    }
    a.out(a.bold(sanitize(jstr(*found, "name"))) + "  " + sanitize(jstr(*found, "statusText")));
    const std::pair<const char *, const char *> rows[] = {{"version", "Version"}, {"raatVersion", "RAAT version"}, {"serial", "Serial"},
                                                          {"vendor", "Vendor"}, {"model", "Model"}, {"softwareVersion", "Software version"},
                                                          {"roomName", "Room"}, {"networkText", "Network"}, {"signalText", "Signal"},
                                                          {"firmwareText", "Firmware"}, {"configUrl", "Configure device"}};
    for (const auto &r : rows)
        if (!jstr(i, r.first).empty())
            a.out(fitCols(r.second, 18) + sanitize(jstr(i, r.first)));
    if (jbool(*found, "notCertified"))
        a.out(a.dim("Uncertified: This device has not been certified by Roon Labs and may not function properly."));
    a.done(Ok);
}

// ---- loom zone candidates [ZONE]: "Add to zone" and the zones that can't join, with "Why?" ---------------------------

void zoneCandidates(ExtCtx &c)
{
    App &a = c.a;
    std::string err;
    const Json &zone = c.pos.empty() ? a.targetZone(&err) : a.store.findZone(c.pos[0], &err);
    if (zone.is_null()) {
        a.fail(Failed, err);
        return;
    }
    Json result = Json::object();
    Json can = Json::array(), cannot = Json::array();
    const Json &outs = jget(zone, "outputs");
    std::vector<std::string> inZone;
    for (const auto &o : outs)
        inZone.push_back(jstr(o, "id"));
    std::vector<std::string> candidateIds;
    if (!outs.empty())
        for (const auto &cd : jget(outs[0], "linkCandidates"))
            candidateIds.push_back(jstr(cd, "output"));
    const std::string firstType = outs.empty() ? "" : jstr(outs[0], "type");
    for (const auto &z : a.store.prop("zones"))
        for (const auto &o : jget(z, "outputs")) {
            if (std::find(inZone.begin(), inZone.end(), jstr(o, "id")) != inZone.end())
                continue;
            Json row = Json{{"output", jstr(o, "id")}, {"name", jstr(o, "name")}, {"zone", jstr(z, "name")}, {"type", jstr(o, "type")}};
            if (std::find(candidateIds.begin(), candidateIds.end(), jstr(o, "id")) != candidateIds.end())
                can.push_back(row);
            else
                cannot.push_back(row);
        }
    result["zone"] = jstr(zone, "name");
    result["canJoin"] = can;
    result["cannotJoin"] = cannot;
    if (a.o.json) {
        a.printJson(result);
        a.done(Ok);
        return;
    }
    a.out(a.bold("Add to zone") + "  " + sanitize(jstr(zone, "name")));
    if (can.empty())
        a.out(a.dim("Nothing can be added to this zone."));
    for (const auto &r : can)
        a.out("  " + fitCols(sanitize(jstr(r, "name")), 30) + a.dim(sanitize(jstr(r, "type"))));
    if (!cannot.empty()) {
        a.out(std::to_string(cannot.size()) + (cannot.size() == 1 ? " zone can't be grouped here." : " zones can't be grouped here."));
        a.out(a.dim("Why? It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)."));
        for (const auto &r : cannot)
            a.out("  " + fitCols(sanitize(jstr(r, "name")), 30) + a.dim(sanitize(jstr(r, "type")) + (jstr(r, "type") != firstType ? " (not " + firstType + ")" : "")));
    }
    a.done(Ok);
}

// ---- loom audio groups [--all]: Settings > Audio as sections, with the hidden devices behind "Show N more" -------------------------------

void audioGroups(ExtCtx &c)
{
    App &a = c.a;
    const bool all = a.o.flag("all");
    if (a.o.json) {
        a.printJson(a.store.prop("audioDevices"));
        a.done(Ok);
        return;
    }
    for (const auto &g : a.store.prop("audioDevices")) {
        std::string head = sanitize(jstr(g, "host"));
        if (jbool(g, "isCore"))
            head = "Connected to Roon Server";
        else if (jbool(g, "isThisMachine"))
            head += "  (This PC)";
        a.out(a.bold(head) + (jbool(g, "refreshing") ? "  Refreshing..." : "") + (jbool(g, "isCore") ? a.dim("  These devices are connected to your Roon Server directly.") : ""));
        if (jbool(g, "softwareOlder"))
            a.out("Warning: The software running on this " + std::string(jbool(g, "isThisMachine") ? "PC" : "device") + " is older than the software managing your Audio devices.");
        int hidden = 0;
        for (const auto &d : jget(g, "devices")) {
            const bool shown = !d.contains("shown") || jbool(d, "shown");
            if (!shown && !all) {
                ++hidden;
                continue;
            }
            a.out("  " + fitCols(jstr(d, "oid"), 10) + fitCols(sanitize(jstr(d, "name")), 36) + fitCols(sanitize(jstr(d, "statusText")), 14) + a.dim(sanitize(jstr(d, "outputText"))));
        }
        if (hidden)
            a.out(a.dim("  Show " + std::to_string(hidden) + " more (--all)"));
        else if (all && jint(g, "hiddenCount") > 0)
            a.out(a.dim("  Hide " + std::to_string(jint(g, "hiddenCount"))));
    }
    a.done(Ok);
}

} // namespace

void extDevice(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"zone", "device", "OUTPUT [--advanced]", "Show the Device Setup of an output: every field, its value, its choices and help.", "ZN-55 ZN-56 ZN-57 ZN-58 ZN-59 ZN-60 ZN-61 ZN-62 ZN-63 ZN-64 ZN-65 ZN-66 ZN-67 ZN-68 ZN-69 ZN-70 ZN-71 ZN-72 ZN-73 ZN-74 ZN-75 ZN-76 ZN-77 ZN-78 ZN-79 ZN-80 ZN-81 ZN-82 ZN-83 ZN-84 ZN-85 ZN-86 ZN-87 ZN-88 ZN-89 ZN-90 ZN-93", 1, deviceShow},
        {"zone", "device-set", "OUTPUT FIELD VALUE...", "Change Device Setup fields (FIELD is the [key] or the label; VALUE on|off, a choice's label, a number or default; add:NAME / remove:NAME for external source controls) and save.", "ZN-55 ZN-56 ZN-57 ZN-58 ZN-59 ZN-60 ZN-61 ZN-62 ZN-63 ZN-64 ZN-65 ZN-66 ZN-67 ZN-68 ZN-69 ZN-70 ZN-71 ZN-72 ZN-73 ZN-74 ZN-75 ZN-76 ZN-77 ZN-78 ZN-79 ZN-80 ZN-81 ZN-82 ZN-83 ZN-84 ZN-85 ZN-86 ZN-87 ZN-88 ZN-89 ZN-90 ZN-91", 3, deviceSet},
        {"zone", "device-defaults", "OUTPUT", "Load defaults (Device Setup) and save.", "ZN-55", 1, deviceDefaults},
        {"zone", "device-vendors", "OUTPUT [FILTER]", "List the manufacturers of the device picker (Find your device).", "ZN-92", 1, deviceVendors},
        {"zone", "device-products", "OUTPUT [FILTER] [--select VENDOR_ID]", "List the devices of the picker: the possible matches, a manufacturer's devices, or a search.", "ZN-92", 1, deviceProducts},
        {"zone", "device-identify", "OUTPUT [PRODUCT_ID|none]", "Set the product of the output's device (none clears it) and save.", "ZN-92", 1, deviceIdentify},
        {"zone", "device-identify-bridged", "OUTPUT [PRODUCT_ID|none]", "Set the product of the bridge device behind the output and save.", "ZN-55", 1, deviceIdentifyBridged},
        {"zone", "candidates", "[ZONE]", "List the outputs that can join the zone, and the ones that can't with Roon's \"Why?\" text.", "ZN-23 ZN-24 ZN-25", 0, zoneCandidates},
        {"audio", "enable-as", "DEVICE_OID [PRODUCT_ID|none]", "Identify a device as a product, then enable it (none enables it as it is).", "ZN-98", 1, audioEnableAs},
        {"audio", "groups", "[--all]", "Settings > Audio by section: \"Connected to Roon Server\", \"This PC\", the older software warning, and the devices behind \"Show N more\" (--all).", "ZN-95 ZN-112 ZN-119", 0, audioGroups},
        {"audio", "info", "DEVICE_OID|NAME", "Show the device info popup of an audio device.", "ZN-111", 1, audioInfo},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
