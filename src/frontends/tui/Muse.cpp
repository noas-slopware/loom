// MUSE (the zone's DSP): header, presets, the filter list and every filter's editor, drawn from `zoneDsp`.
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

std::string num(double v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.4g", v);
    return buf;
}

const Json *findItem(const Json &items, const std::string &oid)
{
    for (const auto &it : items)
        if (jstr(it, "oid") == oid)
            return &it;
    return nullptr;
}

const char *bandTypeName(const std::string &t)
{
    if (t == "equalize_frequency") return "Peak/dip";
    if (t == "low_shelf") return "Low shelf";
    if (t == "high_shelf") return "High shelf";
    if (t == "low_pass") return "Low pass";
    if (t == "high_pass") return "High pass";
    if (t == "band_pass") return "Band pass";
    if (t == "band_stop") return "Band stop";
    return "Unknown filter";
}
} // namespace

// --- the page -----------------------------------------------------------------------------------------------------------

void App::openMuse()
{
    if (arcMode()) {
        openArcMuse();
        return;
    }
    auto ids = std::make_shared<std::vector<std::string>>();   // item oid per row ("" = none)
    pushPanel("MUSE", [this, ids](std::vector<PRow> &rows) {
        ids->clear();
        const Json &d = m_store.prop("zoneDsp");
        const Json &c = jget(d, "config");
        auto mark = [&](const std::string &id) {
            ids->resize(rows.size());
            if (!rows.empty())
                (*ids)[rows.size() - 1] = id;
        };
        if (!jbool(d, "supported") && !jbool(d, "loading")) {
            rows.push_back(pText(zone().is_null() ? "No zone selected." : "MUSE is not available for this zone.", true));
            return;
        }
        if (jbool(d, "loading") || !c.is_object()) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        rows.push_back(pHead("MUSE  " + s(zone(), "name") + (jbool(c, "isEnabled") ? "  On" : "  Off")));
        if (jget(d, "endpoints").is_array() && jget(d, "endpoints").size() > 1) {
            std::string cur;
            for (const auto &e : jget(d, "endpoints"))
                if (jstr(e, "oid") == jstr(d, "endpoint"))
                    cur = s(e, "name").empty() ? std::string("Unnamed") : s(e, "name");
            rows.push_back(pField("Endpoint", cur, [this, d] {
                std::vector<MenuItem> items;
                for (const auto &e : jget(d, "endpoints")) {
                    const std::string oid = jstr(e, "oid");
                    items.push_back({s(e, "name").empty() ? std::string("Unnamed") : s(e, "name"), 0, [this, oid] { m_ipc.call("dspSelectEndpoint", Json{{"oid", oid}}); }});
                }
                openMenu("Grouped zone", std::move(items));
            }));
            mark("");
            rows.push_back(pItem("Rename endpoint…", "", [this, d] {
                openPrompt("Endpoint name", "", [this, d](const std::string &n) { m_ipc.call("dspRenameEndpoint", Json{{"oid", jstr(d, "endpoint")}, {"name", base::trimmed(n)}}); });
            }));
            mark("");
        }
        const Json &ap = jget(c, "activePreset");
        const std::string pname = ap.is_object() ? s(ap, "name") : std::string();
        rows.push_back(pField("Preset", pname.empty() ? std::string("No preset set") : pname + (jbool(c, "activePresetIsModified") ? " (modified)" : ""), [this, c] {
            std::vector<MenuItem> items;
            for (const auto &p : jget(c, "presets")) {
                const std::string oid = jstr(p, "oid"), name = jstr(p, "name");
                items.push_back({sanitize(name), 0, [this, oid, name] {
                                     confirm("Load " + name + "? This will replace the configuration for MUSE with the selected preset. It cannot be undone. (y/n)", [this, oid] { m_ipc.call("loadDspPreset", Json{{"oid", oid}}); });
                                 }});
            }
            items.push_back({"Save preset as…", 0, [this] {
                                 openPrompt("Preset name", "", [this](const std::string &n) { m_ipc.call("dspSavePreset", Json{{"name", base::trimmed(n)}}); });
                             }});
            items.push_back({"Manage presets", 0, [this] { openManagePresets(); }});
            openMenu("Presets", std::move(items));
        }));
        mark("");
        if (jbool(c, "activePresetIsModified")) {
            rows.push_back(pItem("Save", "", [this] { m_ipc.call("dspSaveActive"); }));
            mark("");
            rows.push_back(pItem("Revert", "", [this] { m_ipc.call("dspRevert"); }));
            mark("");
        }
        if (jbool(c, "isApplyPending")) {
            rows.push_back(pItem("Apply changes", "", [this] { m_ipc.call("dspApply"); }));
            mark("");
        }
        rows.push_back(pToggle("Automatically apply settings", jbool(c, "autoApply"), [this, on = jbool(c, "autoApply")] { m_ipc.call("dspSetAutoApply", Json{{"on", !on}}); }));
        mark("");
        rows.push_back(pItem("Reset to default", "", [this] {
            confirm("This will reset MUSE for this zone back to the default settings. It cannot be undone. (y/n)", [this] { m_ipc.call("dspReset"); });
        }));
        mark("");
        rows.push_back(pHead("Filters"));
        mark("");
        if (jbool(c, "canBypass") || jbool(c, "canRestore")) {
            rows.push_back(pToggle("Bypass all filters", jbool(c, "isBypass"), [this, c] { m_ipc.call(jbool(c, "isBypass") || jbool(c, "canRestore") ? "dspRestore" : "dspBypass"); }));
            mark("");
        }
        for (const char *group : {"before", "items", "after"})
            for (const auto &it : jget(d, "items")) {
                if (jstr(it, "group") != group)
                    continue;
                const Json item = it;
                const std::string oid = jstr(it, "oid");
                rows.push_back(pItem(std::string(jbool(it, "enabled") ? "[x] " : "[ ] ") + (s(it, "title").empty() ? std::string("Unknown filter") : s(it, "title")), jbool(it, "canToggle") ? "" : "always on",
                                     [this, oid] { openMuseEditor(oid); }, [this, item] { openMuseRowMenu(item); }));
                mark(oid);
            }
        rows.push_back(pItem("Add filter", "", [this, c] {
            std::vector<MenuItem> items;
            for (const auto &t : jget(c, "addTypes")) {
                const std::string v = jstr(t, "value");
                items.push_back({s(t, "label").empty() ? std::string("Unknown filter") : s(t, "label"), 0, [this, v] { m_ipc.call("dspAddItem", Json{{"type", v}}); }});
            }
            openMenu("Add filter", std::move(items));
        }));
        mark("");
        const Json &sp = m_store.prop("signalPath");
        rows.push_back(pHead("Signal path" + (s(sp, "label").empty() ? std::string() : ": " + s(sp, "label"))));
        mark("");
        for (const auto &ep : jget(sp, "endpoints"))
            for (const auto &st : jget(ep, "stages")) {
                rows.push_back(pItem("● " + s(st, "title"), s(st, "subtitle"), [this] { openSignalPath(); }));
                mark("");
            }
    }, "Enter: open the filter   Space: on / off   M: filter menu   b: bypass   Esc: close", [this] {
        if (m_view == View::Muse)
            m_view = View::NowPlaying;
    }, [this, ids](const InputEvent &e, Panel &p) {
        if (e.key == ' ' && p.st.sel >= 0 && p.st.sel < int(ids->size()) && !(*ids)[size_t(p.st.sel)].empty()) {
            const Json *it = findItem(jget(m_store.prop("zoneDsp"), "items"), (*ids)[size_t(p.st.sel)]);
            if (it && jbool(*it, "canToggle"))
                m_ipc.call("setDspItemEnabled", Json{{"oid", jstr(*it, "oid")}, {"on", !jbool(*it, "enabled")}});
            return true;
        }
        if (e.key == 'b') {
            const Json &c = jget(m_store.prop("zoneDsp"), "config");
            if (jbool(c, "isBypass") || jbool(c, "canRestore"))
                m_ipc.call("dspRestore");
            else if (jbool(c, "canBypass"))
                m_ipc.call("dspBypass");
            return true;
        }
        if (e.key == 'e') {
            m_ipc.call("setDspEnabled", Json{{"on", !jbool(jget(m_store.prop("zoneDsp"), "config"), "isEnabled")}});
            return true;
        }
        return false;
    });
}

void App::openMuseRowMenu(const Json &item)
{
    const std::string oid = jstr(item, "oid");
    std::vector<MenuItem> items;
    if (jbool(item, "canMoveUp"))
        items.push_back({"Move up", 0, [this, oid] { m_ipc.call("dspMoveItem", Json{{"oid", oid}, {"dir", "up"}}); }});
    if (jbool(item, "canMoveDown"))
        items.push_back({"Move down", 0, [this, oid] { m_ipc.call("dspMoveItem", Json{{"oid", oid}, {"dir", "down"}}); }});
    if (jbool(item, "canRemove"))
        items.push_back({"Remove filter", 0, [this, oid] { m_ipc.call("dspRemoveItem", Json{{"oid", oid}}); }});
    if (items.empty())
        showMessage("This filter can't be moved or removed.");
    else
        openMenu(s(item, "title"), std::move(items));
}

void App::openManagePresets()
{
    pushPanel("Manage presets", [this](std::vector<PRow> &rows) {
        const Json &c = jget(m_store.prop("zoneDsp"), "config");
        if (!jget(c, "presets").is_array() || jget(c, "presets").empty())
            rows.push_back(pText("No presets saved.", true));
        for (const auto &p : jget(c, "presets")) {
            const std::string oid = jstr(p, "oid"), name = jstr(p, "name");
            rows.push_back(pItem(sanitize(name), "Rename / delete", [this, oid, name] {
                std::vector<MenuItem> items;
                items.push_back({"Rename", 0, [this, oid, name] {
                                     openPrompt("Preset name", name, [this, oid](const std::string &n) { m_ipc.call("dspRenamePreset", Json{{"oid", oid}, {"name", base::trimmed(n)}}); });
                                 }});
                items.push_back({"Delete", 0, [this, oid, name] {
                                     confirm("Delete the preset " + name + "? (y/n)", [this, oid] { m_ipc.call("dspDeletePreset", Json{{"oid", oid}}); });
                                 }});
                openMenu("Preset", std::move(items));
            }));
        }
    });
}

// --- editors ------------------------------------------------------------------------------------------------------------

namespace {
double clampTo(double v, const Json &c)
{
    if (c.contains("min") && c["min"].is_number())
        v = std::max(v, c["min"].get<double>());
    if (c.contains("max") && c["max"].is_number())
        v = std::min(v, c["max"].get<double>());
    return v;
}
}

// One control of a filter: switch, number or choice, with its help text.
void App::addMuseControl(std::vector<PRow> &rows, const Json &c)
{
    const std::string oid = jstr(c, "oid"), prop = jstr(c, "prop"), type = jstr(c, "type");
    if (!s(c, "section").empty()) {
        rows.push_back(pHead(s(c, "section")));
        if (!s(c, "sectionHelp").empty())
            addWrapped(rows, jstr(c, "sectionHelp"), true);
    }
    const bool sensitive = !jget(c, "sensitive").is_boolean() || jbool(c, "sensitive");
    const std::string label = s(c, "label");
    auto send = [this, oid, prop](const Json &v) { m_ipc.call("dspSet", Json{{"oid", oid}, {"prop", prop}, {"value", v}}); };
    if (type == "switch") {
        PRow r = pToggle(label, jbool(c, "value"), [send, on = jbool(c, "value")] { send(!on); });
        r.enabled = sensitive;
        rows.push_back(r);
    } else if (type == "number") {
        const bool pct = jbool(c, "percent");
        const double v = jdouble(c, "value");
        std::string txt = pct ? num(v * 100) + "%" : num(v) + (s(c, "unit").empty() ? "" : " " + s(c, "unit"));
        if (pct && !s(c, "minLabel").empty())
            txt += "  (" + s(c, "minLabel") + " to " + s(c, "maxLabel") + ")";
        PRow r = pField(label, txt, [this, c, send, pct, label] {
            openPrompt(label + (s(c, "rangeHint").empty() ? "" : " (" + s(c, "rangeHint") + ")"), pct ? num(jdouble(c, "value") * 100) : num(jdouble(c, "value")), [c, send, pct](const std::string &t) {
                const auto d = base::parseDouble(base::trimmed(t));
                if (d)
                    send(pct ? clampTo(*d / 100.0, c) : clampTo(*d, c));
            });
        });
        r.enabled = sensitive;
        rows.push_back(r);
    } else if (type == "choice") {
        std::string cur;
        for (const auto &o : jget(c, "options"))
            if (jget(o, "value") == jget(c, "value"))
                cur = s(o, "label");
        const Json opts = jget(c, "options");
        PRow r = pField(label, cur.empty() ? s(c, "value") : cur, [this, opts, send, label] {
            std::vector<MenuItem> items;
            std::string series;
            for (const auto &o : opts) {
                if (!s(o, "series").empty() && s(o, "series") != series) {
                    series = s(o, "series");
                    items.push_back({series, 0, nullptr, true, true});
                }
                const Json v = jget(o, "value");
                items.push_back({s(o, "label"), 0, [send, v] { send(v); }});
            }
            openMenu(label, std::move(items));
        });
        r.enabled = sensitive;
        rows.push_back(r);
    }
    if (!s(c, "help").empty())
        addWrapped(rows, jstr(c, "help"), true, 3);
}

void App::sendSpec(const std::string &oid, Json spec)
{
    // Roon's clamps: frequency 20..22000 Hz, gain -24..24 dB, Q 0.01..100, pre-gain -12..12 dB.
    spec["gainDb"] = std::clamp(jdouble(spec, "gainDb"), -12.0, 12.0);
    for (auto &b : spec["bands"]) {
        b["frequency"] = std::clamp(jdouble(b, "frequency"), 20.0, 22000.0);
        b["gainDb"] = std::clamp(jdouble(b, "gainDb"), -24.0, 24.0);
        b["q"] = std::clamp(jdouble(b, "q"), 0.01, 100.0);
    }
    m_ipc.call("dspSetSpec", Json{{"oid", oid}, {"spec", spec}, {"apply", true}});
}

void App::addSpecRows(std::vector<PRow> &rows, const std::string &oid, const Json &spec)
{
    rows.push_back(pField("Pre-gain", num(jdouble(spec, "gainDb")) + " dB", [this, oid, spec] {
        openPrompt("Pre-gain (-12 to 12 dB)", num(jdouble(spec, "gainDb")), [this, oid, spec](const std::string &t) {
            if (auto d = base::parseDouble(base::trimmed(t))) {
                Json sp = spec;
                sp["gainDb"] = *d;
                sendSpec(oid, sp);
            }
        });
    }));
    rows.push_back(pHead("Bands"));
    for (size_t i = 0; i < jget(spec, "bands").size(); ++i) {
        const size_t idx = i;
        const Json &b = jget(spec, "bands")[i];
        const std::string type = jstr(b, "type");
        std::string line = std::string(jbool(b, "enabled") ? "[x] " : "[ ] ") + std::to_string(i + 1) + "  " + bandTypeName(type) + "  " + num(jdouble(b, "frequency")) + " Hz";
        if (type == "equalize_frequency" || type == "low_shelf" || type == "high_shelf")
            line += "  " + num(jdouble(b, "gainDb")) + " dB";
        rows.push_back(pItem(line, "", [this, oid, spec, idx] { openBandEditor(oid, spec, int(idx)); }));
    }
    rows.push_back(pItem("Add band", "", [this, oid, spec] {
        Json sp = spec;
        sp["bands"].push_back(Json{{"type", "equalize_frequency"}, {"frequency", 1000}, {"gainDb", 0}, {"q", 1}, {"order", nullptr}, {"enabled", true}});
        sendSpec(oid, sp);
    }));
}

void App::openBandEditor(const std::string &oid, const Json &, int idx)
{
    pushPanel("Band " + std::to_string(idx + 1), [this, oid, idx](std::vector<PRow> &rows) {
        // The band is read from the live item each frame (the spec of the filter whose subOid is `oid`).
        Json spec;
        for (const auto &it : jget(m_store.prop("zoneDsp"), "items")) {
            if (jstr(it, "subOid") == oid && it.contains("spec"))
                spec = it["spec"];
            for (const auto &f : jget(it, "filters"))
                if (jstr(f, "oid") == oid && f.contains("spec"))
                    spec = f["spec"];
        }
        if (!jget(spec, "bands").is_array() || idx >= int(spec["bands"].size())) {
            rows.push_back(pText("This band is gone.", true));
            return;
        }
        const Json b = spec["bands"][size_t(idx)];
        const std::string type = jstr(b, "type");
        auto edit = [this, oid, spec, idx](const char *key, Json v) {
            Json sp = spec;
            sp["bands"][size_t(idx)][key] = v;
            sendSpec(oid, sp);
        };
        auto numField = [&](const char *label, const char *key, const char *unit) {
            rows.push_back(pField(label, num(jdouble(b, key)) + (unit[0] ? std::string(" ") + unit : std::string()), [this, label, key, b, edit] {
                openPrompt(label, num(jdouble(b, key)), [key, edit](const std::string &t) {
                    if (auto d = base::parseDouble(base::trimmed(t)))
                        edit(key, *d);
                });
            }));
        };
        rows.push_back(pToggle("Enabled", jbool(b, "enabled"), [edit, on = jbool(b, "enabled")] { edit("enabled", !on); }));
        rows.push_back(pField("Type", bandTypeName(type), [this, edit] {
            std::vector<MenuItem> items;
            for (const char *t : {"equalize_frequency", "low_shelf", "high_shelf", "low_pass", "high_pass", "band_pass", "band_stop"}) {
                const std::string tt = t;
                items.push_back({bandTypeName(tt), 0, [edit, tt] { edit("type", tt); }});
            }
            openMenu("Filter type", std::move(items));
        }));
        numField("Frequency (20 to 22000)", "frequency", "Hz");
        if (type == "equalize_frequency" || type == "low_shelf" || type == "high_shelf")
            numField("Gain (-24 to 24)", "gainDb", "dB");
        if (type == "equalize_frequency" || type == "low_shelf" || type == "high_shelf" || type == "band_pass" || type == "band_stop")
            numField("Q (0.01 to 100)", "q", "");
        if (type == "low_pass" || type == "high_pass")
            rows.push_back(pField("Slope", std::to_string(std::max(1, jint(b, "order"))) + " (1 to 6)", [this, edit, b] {
                std::vector<MenuItem> items;
                for (int o = 1; o <= 6; ++o)
                    items.push_back({std::to_string(o), 0, [edit, o] { edit("order", o); }});
                openMenu("Slope", std::move(items));
            }));
        rows.push_back(pItem("Remove band", "", [this, oid, spec, idx] {
            confirm("Remove band " + std::to_string(idx + 1) + "? (y/n)", [this, oid, spec, idx] {
                Json sp = spec;
                Json bands = Json::array();
                for (size_t i = 0; i < sp["bands"].size(); ++i)
                    if (int(i) != idx)
                        bands.push_back(sp["bands"][i]);
                sp["bands"] = bands;
                sendSpec(oid, sp);
                popPanel();
            });
        }));
    }, "Enter: change   Esc: back");
}

void App::openMuseEditor(const std::string &itemOid)
{
    auto advanced = std::make_shared<bool>(false);
    pushPanel("Filter", [this, itemOid, advanced](std::vector<PRow> &rows) {
        const Json *itp = findItem(jget(m_store.prop("zoneDsp"), "items"), itemOid);
        if (!itp) {
            rows.push_back(pText("This filter is gone.", true));
            return;
        }
        const Json &it = *itp;
        const std::string kind = jstr(it, "kind"), sub = jstr(it, "subOid");
        rows.push_back(pHead(s(it, "title").empty() ? std::string("Unknown filter") : s(it, "title")));
        if (jbool(it, "canToggle"))
            rows.push_back(pToggle("Enabled", jbool(it, "enabled"), [this, itemOid, on = jbool(it, "enabled")] { m_ipc.call("setDspItemEnabled", Json{{"oid", itemOid}, {"on", !on}}); }));
        if (!s(it, "description").empty())
            addWrapped(rows, jstr(it, "description"), true);
        for (const auto &l : jget(it, "descriptionLinks"))
            rows.push_back(pText(s(l, "text") + ": " + s(l, "url"), true));
        for (const auto &c : jget(it, "controls"))
            addMuseControl(rows, c);
        if (kind == "src") {
            const Json &rules = jget(it, "rules");
            if (rules.is_array() && !rules.empty()) {
                rows.push_back(pHead("Output sample rate by input rate"));
                for (const auto &r : rules) {
                    const std::string roid = jstr(r, "oid");
                    std::string cur = jget(r, "value").is_null() ? "Default" : num(jdouble(r, "value")) + " Hz";
                    const Json opts = jget(r, "options");
                    rows.push_back(pField(s(r, "input"), cur, [this, roid, opts, r] {
                        std::vector<MenuItem> items;
                        items.push_back({"Default", 0, [this, roid] { m_ipc.call("dspSet", Json{{"oid", roid}, {"prop", "OutputSampleRate"}, {"value", nullptr}}); }});
                        for (const auto &o : opts) {
                            const Json v = o.is_object() ? jget(o, "value") : o;
                            items.push_back({o.is_object() ? s(o, "label") : num(jdouble(o, "")) , 0, [this, roid, v] { m_ipc.call("dspSet", Json{{"oid", roid}, {"prop", "OutputSampleRate"}, {"value", v}}); }});
                        }
                        openMenu("Output sample rate", std::move(items));
                    }));
                }
            }
        } else if (kind == "speakerSetup") {
            for (const auto &sp : jget(it, "speakers")) {
                const std::string soid = jstr(sp, "oid");
                rows.push_back(pHead(s(sp, "name") + "   " + num(jdouble(sp, "delayMs")) + " ms delay"));
                auto n = [&](const char *label, const char *key, const char *prop, const char *unit) {
                    rows.push_back(pField(label, num(jdouble(sp, key)) + " " + unit, [this, soid, label, key, prop, sp] {
                        openPrompt(label, num(jdouble(sp, key)), [this, soid, prop](const std::string &t) {
                            if (auto d = base::parseDouble(base::trimmed(t)))
                                m_ipc.call("dspSet", Json{{"oid", soid}, {"prop", prop}, {"value", *d}});
                        });
                    }));
                };
                n("Distance", "distanceCm", "DistanceCm", "cm");
                n("Gain", "gainDb", "GainDb", "dB");
                rows.push_back(pToggle("Invert phase", jbool(sp, "invertPhase"), [this, soid, on = jbool(sp, "invertPhase")] { m_ipc.call("dspSet", Json{{"oid", soid}, {"prop", "InvertPhase"}, {"value", !on}}); }));
            }
        } else if (kind == "convolution") {
            rows.push_back(pField("Currently selected filter", s(it, "filterLabel").empty() ? (s(it, "filterName").empty() ? std::string("(none)") : s(it, "filterName")) : s(it, "filterLabel"), nullptr));
            std::string exts;
            for (const auto &e : jget(it, "extensions"))
                exts += (exts.empty() ? "" : ", ") + sanitize(e.is_string() ? e.get<std::string>() : std::string());
            rows.push_back(pItem("Load convolution filter…", exts, [this, sub] {
                openPrompt("Path of the filter file (zip, wav, flac, aiff, ...)", "", [this, sub](const std::string &p) { m_ipc.call("dspConvolutionUpload", Json{{"oid", sub}, {"path", base::trimmed(p)}}); });
            }));
            rows.push_back(pItem("Clear", "", [this, sub] { m_ipc.call("dspConvolutionClear", Json{{"oid", sub}}); }));
            const Json &ur = m_store.prop("dspUploadResult");
            for (const auto &e : jget(ur, "errors")) {
                rows.push_back(pText((s(e, "file").empty() ? "" : s(e, "file") + (jint(e, "line") ? ":" + std::to_string(jint(e, "line")) : std::string()) + "  ") + s(e, "text")));
                rows.back().err = true;
            }
        } else if (kind == "parametricEq") {
            addSpecRows(rows, sub, jget(it, "spec"));
            rows.push_back(pHead("EQ presets"));
            rows.push_back(pItem("Load an EQ preset…", "", [this, sub] {
                std::vector<MenuItem> items;
                for (const auto &p : jget(jget(m_store.prop("zoneDsp"), "config"), "eqPresets")) {
                    const std::string poid = jstr(p, "oid");
                    items.push_back({s(p, "name"), 0, [this, sub, poid] { m_ipc.call("dspEqLoadPreset", Json{{"oid", sub}, {"preset", poid}}); }});
                }
                if (items.empty())
                    showMessage("No EQ presets saved.");
                else
                    openMenu("Load EQ", std::move(items));
            }));
            rows.push_back(pItem("Save EQ as…", "", [this, sub] {
                openPrompt("EQ preset name", "", [this, sub](const std::string &n) { m_ipc.call("dspEqSavePreset", Json{{"oid", sub}, {"name", base::trimmed(n)}}); });
            }));
            rows.push_back(pItem("Reset EQ", "", [this, sub] { m_ipc.call("dspEqReset", Json{{"oid", sub}}); }));
            rows.push_back(pItem("Manage EQ presets…", "", [this, sub] {
                std::vector<MenuItem> items;
                for (const auto &p : jget(jget(m_store.prop("zoneDsp"), "config"), "eqPresets")) {
                    const std::string poid = jstr(p, "oid"), name = jstr(p, "name");
                    items.push_back({"Rename " + sanitize(name), 0, [this, poid, name] {
                                         openPrompt("EQ preset name", name, [this, poid](const std::string &n) { m_ipc.call("dspEqRenamePreset", Json{{"oid", poid}, {"name", base::trimmed(n)}}); });
                                     }});
                    items.push_back({"Delete " + sanitize(name), 0, [this, poid] { m_ipc.call("dspEqDeletePreset", Json{{"oid", poid}}); }});
                }
                if (items.empty())
                    showMessage("No EQ presets saved.");
                else
                    openMenu("EQ presets", std::move(items));
            }));
        } else if (kind == "peq") {
            rows.push_back(pHead("Operations"));
            const Json &filters = jget(it, "filters");
            if (!filters.is_array() || filters.empty())
                rows.push_back(pText("No operations yet.", true));
            for (const auto &f : filters) {
                const Json op = f;
                const std::string foid = jstr(f, "oid");
                static const std::map<std::string, std::string> names = {{"parametricEq", "Parametric equalizer"}, {"sos", "Generic IIR filter"}, {"mute", "Mute channels"}, {"gain", "Volume"}, {"delay", "Delay"}, {"remix", "Mix"}, {"invertPhase", "Invert phase"}};
                const auto nm = names.find(jstr(f, "kind"));
                rows.push_back(pItem(std::string(jbool(f, "enabled") ? "[x] " : "[ ] ") + (nm == names.end() ? std::string("Unknown filter") : nm->second), "", [this, op, sub] { openPeqOperation(sub, op); }, [this, foid, sub, f] {
                    std::vector<MenuItem> items;
                    items.push_back({jbool(f, "enabled") ? "Disable" : "Enable", 0, [this, foid, on = jbool(f, "enabled")] { m_ipc.call("dspSet", Json{{"oid", foid}, {"prop", "IsEnabled"}, {"value", !on}}); }});
                    items.push_back({"Move up", 0, [this, foid, sub] { m_ipc.call("dspPeqMoveFilter", Json{{"oid", sub}, {"filter", foid}, {"dir", "up"}}); }});
                    items.push_back({"Move down", 0, [this, foid, sub] { m_ipc.call("dspPeqMoveFilter", Json{{"oid", sub}, {"filter", foid}, {"dir", "down"}}); }});
                    items.push_back({"Remove", 0, [this, foid, sub] { m_ipc.call("dspPeqRemoveFilter", Json{{"oid", sub}, {"filter", foid}}); }});
                    openMenu("Operation", std::move(items));
                }));
            }
            const Json add = jget(it, "addFilterTypes");
            rows.push_back(pItem("Add operation", "", [this, sub, add] {
                std::vector<MenuItem> items;
                for (const auto &t : add) {
                    const std::string v = jstr(t, "value");
                    items.push_back({s(t, "label"), 0, [this, sub, v] { m_ipc.call("dspPeqAddFilter", Json{{"oid", sub}, {"type", v}}); }});
                }
                openMenu("Add operation", std::move(items));
            }));
        } else if (kind == "headphoneEq") {
            openHeadphoneRows(rows, it);
        }
        if (kind == "audezePresets" || kind == "audezeSpatializer" || kind == "sonarworks" || kind == "radiance")
            if (kind == "radiance" && !jbool(it, "licensed"))
                rows.push_back(pText("Radiance needs a license. Get the Radiance App to set it up.", true));
        (void)advanced;
    }, "Enter: change   M: row menu   Esc: back", nullptr, [this, itemOid](const InputEvent &e, Panel &) {
        const Json *itp = findItem(jget(m_store.prop("zoneDsp"), "items"), itemOid);
        if (itp && jstr(*itp, "kind") == "headphoneEq" && e.key == '/') {
            const std::string sub = jstr(*itp, "subOid");
            openPrompt("Search headphones", "", [this, sub](const std::string &q) { m_ipc.call("dspHeadphoneBrowse", Json{{"oid", sub}, {"query", base::trimmed(q)}}); });
            return true;
        }
        return false;
    });
    const Json *it = findItem(jget(m_store.prop("zoneDsp"), "items"), itemOid);
    if (it && jstr(*it, "kind") == "headphoneEq")
        m_ipc.call("dspHeadphoneLoad", Json{{"oid", jstr(*it, "subOid")}});
}

void App::openHeadphoneRows(std::vector<PRow> &rows, const Json &it)
{
    const std::string sub = jstr(it, "subOid");
    addWrapped(rows, "Headphone correction from the open headphone database.", true);
    if (!s(it, "loadErrorText").empty()) {
        rows.push_back(pText(s(it, "loadErrorText")));
        rows.back().err = true;
    } else if (jstr(it, "loadStatus") == "IsLoading") {
        rows.push_back(pText("Loading the database…", true));
    } else {
        rows.push_back(pText(std::to_string(jint(it, "vendorCount")) + " manufacturers", true));
    }
    if (!s(it, "selectedText").empty() || !s(jget(it, "preset"), "name").empty())
        rows.push_back(pField("Selected", s(it, "selectedText").empty() ? s(jget(it, "preset"), "name") : s(it, "selectedText"), nullptr));
    if (jget(it, "updatedPreset").is_object() && !jget(it, "updatedPreset").empty())
        rows.push_back(pItem("There's an updated version of this preset", "Update", [this, sub, up = jstr(jget(it, "updatedPreset"), "oid")] { m_ipc.call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", up}}); }));
    rows.push_back(pItem("Search…", "or press /", [this, sub] {
        openPrompt("Search headphones", "", [this, sub](const std::string &q) { m_ipc.call("dspHeadphoneBrowse", Json{{"oid", sub}, {"query", base::trimmed(q)}}); });
    }));
    rows.push_back(pItem("Clear selected preset", "", [this, sub] { m_ipc.call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", nullptr}}); }));
    rows.push_back(pItem("Export to Parametric EQ…", "", [this, sub] {
        openPrompt("Name of the Parametric EQ", "", [this, sub](const std::string &n) { m_ipc.call("dspHeadphoneExport", Json{{"oid", sub}, {"name", base::trimmed(n)}}); });
    }));
    rows.push_back(pItem("Custom repo…", s(it, "customUrl"), [this, sub] {
        openPrompt("Custom repository URL (empty clears)", "", [this, sub](const std::string &u) { m_ipc.call("dspHeadphoneSetCustomUrl", Json{{"oid", sub}, {"url", base::trimmed(u)}}); });
    }));
    const Json &db = m_store.prop("dspHeadphoneDb");
    for (const auto &v : jget(db, "vendors"))
        rows.push_back(pItem(s(v, "name"), std::to_string(jint(v, "count")) + (jint(v, "count") == 1 ? " preset" : " presets"), [this, sub, vo = jstr(v, "oid")] { m_ipc.call("dspHeadphoneBrowse", Json{{"oid", sub}, {"vendor", vo}}); }));
    for (const auto &p : jget(db, "products")) {
        rows.push_back(pHead(s(p, "name") + "  " + s(p, "vendor")));
        for (const auto &pr : jget(p, "presets"))
            rows.push_back(pItem("    " + s(pr, "author") + "  " + s(pr, "type"), s(pr, "details"), [this, sub, po = jstr(pr, "oid")] { m_ipc.call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", po}}); }));
    }
}

void App::openPeqOperation(const std::string &peqSub, const Json &op0)
{
    const std::string foid = jstr(op0, "oid");
    pushPanel("Operation", [this, foid, peqSub](std::vector<PRow> &rows) {
        Json op;
        for (const auto &it : jget(m_store.prop("zoneDsp"), "items"))
            for (const auto &f : jget(it, "filters"))
                if (jstr(f, "oid") == foid)
                    op = f;
        if (!op.is_object()) {
            rows.push_back(pText("This operation is gone.", true));
            return;
        }
        const std::string kind = jstr(op, "kind");
        rows.push_back(pToggle("Enabled", jbool(op, "enabled"), [this, foid, on = jbool(op, "enabled")] { m_ipc.call("dspSet", Json{{"oid", foid}, {"prop", "IsEnabled"}, {"value", !on}}); }));
        if (kind == "parametricEq") {
            addSpecRows(rows, jstr(op, "subOid").empty() ? foid : jstr(op, "subOid"), jget(op, "spec"));
        } else if (kind == "sos") {
            for (const char *k : {"A1", "A2", "B0", "B1", "B2"}) {
                const std::string key = k;
                const std::string soid = jstr(op, "subOid").empty() ? foid : jstr(op, "subOid");
                rows.push_back(pField(key, num(jdouble(op, key.c_str())), [this, soid, key, op] {
                    openPrompt(key, num(jdouble(op, key.c_str())), [this, soid, key](const std::string &t) {
                        if (auto d = base::parseDouble(base::trimmed(t)))
                            m_ipc.call("dspSet", Json{{"oid", soid}, {"prop", key}, {"value", *d}});
                    });
                }));
            }
        } else if (kind == "gain") {
            const std::string goid = jstr(op, "subOid").empty() ? foid : jstr(op, "subOid");
            rows.push_back(pField("Volume", num(jdouble(op, "gainDb")) + " dB", [this, goid, op] {
                openPrompt("Volume (dB)", num(jdouble(op, "gainDb")), [this, goid](const std::string &t) {
                    if (auto d = base::parseDouble(base::trimmed(t)))
                        m_ipc.call("dspSet", Json{{"oid", goid}, {"prop", "GainDb"}, {"value", *d}});
                });
            }));
        } else if (kind == "delay") {
            for (const auto &r : jget(op, "rules")) {
                if (jbool(r, "hidden"))
                    continue;
                const std::string roid = jstr(r, "oid");
                rows.push_back(pField(s(r, "name"), num(jdouble(r, "delayMs")) + " ms", [this, roid, r] {
                    openPrompt("Delay (ms)", num(jdouble(r, "delayMs")), [this, roid](const std::string &t) {
                        if (auto d = base::parseDouble(base::trimmed(t)))
                            m_ipc.call("dspSet", Json{{"oid", roid}, {"prop", "DelayMs"}, {"value", *d}});
                    });
                }));
            }
        } else if (kind == "remix") {
            rows.push_back(pHead("Mixing rules"));
            const std::string rsub = jstr(op, "subOid").empty() ? foid : jstr(op, "subOid");
            for (const auto &r : jget(op, "rules")) {
                const std::string roid = jstr(r, "oid");
                rows.push_back(pItem(s(r, "input") + " → " + s(r, "output") + "  " + num(jdouble(r, "gainDb")) + " dB" + (jbool(r, "invertPhase") ? "  inverted" : ""), "Remove", [this, roid, rsub] {
                    m_ipc.call("dspRemixRemoveRule", Json{{"oid", rsub}, {"rule", roid}});
                }));
            }
            const Json chans = jget(op, "allChannels");
            rows.push_back(pItem("Add mixing rule", "", [this, chans, rsub] {
                std::vector<MenuItem> in;
                for (size_t i = 0; i < chans.size(); ++i) {
                    const size_t ii = i;
                    in.push_back({s(chans[i], "name"), 0, [this, chans, rsub, ii] {
                                      std::vector<MenuItem> out;
                                      for (size_t j = 0; j < chans.size(); ++j) {
                                          const size_t jj = j;
                                          out.push_back({"to " + s(chans[j], "name"), 0, [this, chans, rsub, ii, jj] {
                                                             m_ipc.call("dspRemixAddRule", Json{{"oid", rsub}, {"input", Json{{"name", jstr(chans[ii], "name")}, {"channel", chans[ii]["channel"]}}},
                                                                                                 {"output", Json{{"name", jstr(chans[jj], "name")}, {"channel", chans[jj]["channel"]}}}, {"gainDb", 0}});
                                                         }});
                                      }
                                      openMenu("Output channel", std::move(out));
                                  }});
                }
                openMenu("Input channel", std::move(in));
            }));
        }
        if (kind != "sos" && kind != "gain" && kind != "parametricEq" && kind != "remix" && kind != "delay") {
            rows.push_back(pText("Applies to the channels below.", true));
        }
        // Apply to channels (hidden ones only when "Show all channels" is on).
        bool showAll = false;
        for (const auto &it : jget(m_store.prop("zoneDsp"), "items"))
            for (const auto &c : jget(it, "controls"))
                if (jstr(c, "prop") == "ShowAllChannels")
                    showAll = jbool(c, "value");
        if (jget(op, "channels").is_array() && !jget(op, "channels").empty()) {
            rows.push_back(pHead("Apply to channels:"));
            for (const auto &c : jget(op, "channels")) {
                if (jbool(c, "hidden") && !showAll)
                    continue;
                const std::string coid = jstr(c, "oid");
                rows.push_back(pToggle(s(c, "name").empty() ? "Channel " + std::to_string(jint(c, "channel")) : s(c, "name"), jbool(c, "enabled"), [this, coid, on = jbool(c, "enabled")] {
                    m_ipc.call("dspSet", Json{{"oid", coid}, {"prop", "IsEnabled"}, {"value", !on}});
                }));
            }
        }
        (void)peqSub;
    }, "Enter: change   Esc: back");
}

} // namespace loom::tui
