// ARC's MUSE in the terminal: this profile's presets, the output it plays to and a page per block. Everything runs in arcd on
// this device; presets sync with the Roon account.
#include "App.h"

#include "base/ArcWords.h"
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
namespace words = arcwords;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
bool truthy(const Json &o, const char *key, bool def) { return jget(o, key).is_boolean() ? jbool(o, key) : def; }
double at(const Json &list, size_t i) { return list.is_array() && i < list.size() && list[i].is_number() ? list[i].get<double>() : 0.0; }
bool isPass(const std::string &type) { return type == "low_pass" || type == "high_pass"; }

std::string bandText(const Json &b)
{
    const std::string t = jstr(b, "type");
    return std::to_string(jint(b, "frequency")) + " Hz  "
           + (isPass(t) ? std::to_string(jint(b, "slope")) + " dB/oct" : words::db(jdouble(b, "gain_db")) + "  Q " + base::formatDouble(jdouble(b, "q")));
}
// The name in a vendor or product of the headphone directory.
std::string opraName(const Json &item) { return s(jget(item, "data"), "name"); }
} // namespace

const Json &App::arcMuse(const char *block) const { return jget(jget(arc("muse"), "settings"), block); }
void App::setArcMuse(const std::string &block, const Json &values) { arcCall("setDspSettings", Json{{"settings", Json{{block, values}}}}); }

std::string App::arcMuseSummary(const arcwords::Block &b) const
{
    const Json &v = arcMuse(b.key);
    const std::string id = b.id;
    if (id == "eq") {
        int n = 0;
        for (const Json &x : jget(v, "bands"))
            n += truthy(x, "is_enabled", true);
        return std::to_string(n) + (n == 1 ? " band" : " bands");
    }
    if (id == "hpeq")
        return opraName(jget(v, "product")).empty() ? "Select your headphones" : opraName(jget(v, "vendor")) + " " + opraName(jget(v, "product"));
    if (id == "crossfeed")
        return std::to_string(std::lround(jdouble(v, "frequency"))) + " Hz · " + words::db(jdouble(v, "feed_level_db"));
    if (id == "leveling")
        return words::text(words::kLeveling, jstr(v, "mode"));
    if (id == "balance") {
        const Json &g = jget(v, "channel_gain_db");
        return "Left " + words::db(at(g, 0)) + " · Right " + words::db(at(g, 1)) + (jbool(v, "mono_mode") ? " · Mono" : "");
    }
    if (id == "src")
        return words::text(words::kSrcModes, jstr(v, "mode"));
    if (id == "dsd")
        return words::text(words::kDsdFilters, jstr(v, "dsd_to_pcm_filter"));
    return words::text(words::kHeadroom, jstr(v, "mode"));
}

void App::arcNumber(std::vector<PRow> &rows, const std::string &label, double now, double lo, double hi, const std::string &unit, std::function<void(double)> set)
{
    const std::string u = unit.empty() ? "" : " " + unit;
    rows.push_back(pField(label, base::formatDouble(now) + u, [this, label, now, lo, hi, u, set] {
        openPrompt(label + " (" + base::formatDouble(lo) + " to " + base::formatDouble(hi) + u + ")", base::formatDouble(now), [this, lo, hi, set](const std::string &t) {
            if (const auto d = base::parseDouble(base::trimmed(t)))
                set(std::clamp(*d, lo, hi));
            else
                showMessage("That isn't a number.");
        });
    }));
}

void App::askNewArcPreset()
{
    openPrompt("New preset", "", [this](const std::string &n) {
        if (!base::trimmed(n).empty())
            arcCall("newDspPreset", Json{{"name", base::trimmed(n)}});
    });
}

void App::openArcMuse()
{
    auto ids = std::make_shared<std::vector<std::string>>();   // block of each row, for Space
    pushPanel("MUSE", [this, ids](std::vector<PRow> &rows) {
        ids->clear();
        const Json &m = arc("muse");
        rows.push_back(pHead("Preset"));
        for (const Json &p : jget(m, "presets")) {
            const std::string id = jstr(p, "dspPresetId");
            rows.push_back(pItem((id == jstr(m, "presetId") ? "● " : "  ") + s(p, "name"), "", [this, id] { arcCall("selectDspPreset", Json{{"dspPresetId", id}}); }, [this, p] { openArcPresetMenu(p); }));
        }
        rows.push_back(pItem("New preset…", "", [this] { askNewArcPreset(); }));
        rows.push_back(pHead("Output"));
        rows.push_back(pItem(s(jget(m, "output"), "name").empty() ? "No output" : s(jget(m, "output"), "name"), "Device settings", [this] { openArcDevice(); }));
        if (jbool(arcOutput(), "bitPerfect"))
            rows.push_back(pText("This output is bit-perfect, so MUSE is skipped.", true));
        bool sound = true;
        rows.push_back(pHead("Sound"));
        for (const auto &b : words::kBlocks) {
            if (sound && !b.switchable) {
                sound = false;
                rows.push_back(pHead("Conversion"));
            }
            const bool on = jbool(arcMuse(b.key), "is_enabled");
            rows.push_back(pItem(std::string(!b.switchable ? "" : on ? "[x] " : "[ ] ") + b.title, sanitize(arcMuseSummary(b)), [this, &b] { openArcMuseBlock(b); }));
            ids->resize(rows.size());
            ids->back() = b.switchable ? b.id : "";
        }
        rows.push_back(pItem("Sync presets", "", [this] { arcCall("museSync", Json::object(), "Your presets are syncing."); }));
    }, "Enter: open   Space: on / off   M: preset menu   Esc: close", nullptr, [this, ids](const InputEvent &e, Panel &p) {
        if (e.key != ' ' || p.st.sel < 0 || p.st.sel >= int(ids->size()))
            return false;
        const words::Block *b = words::block((*ids)[size_t(p.st.sel)]);
        if (!b)
            return false;
        setArcMuse(b->key, Json{{"is_enabled", !jbool(arcMuse(b->key), "is_enabled")}});
        return true;
    });
}

void App::openArcPresetMenu(const Json &preset)
{
    const std::string id = jstr(preset, "dspPresetId"), name = jstr(preset, "name");
    std::vector<std::string> order;
    for (const Json &p : jget(arc("muse"), "presets"))
        order.push_back(jstr(p, "dspPresetId"));
    const auto here = std::find(order.begin(), order.end(), id);
    if (here == order.end())
        return;
    const size_t i = size_t(here - order.begin());
    auto moved = [this, order](size_t from, size_t to) {
        return [this, order, from, to] {
            std::vector<std::string> o = order;
            std::swap(o[from], o[to]);
            arcCall("reorderDspPresets", Json{{"ids", o}});
        };
    };
    std::vector<MenuItem> items;
    items.push_back({"Rename", 0, [this, id, name] {
                         openPrompt("Rename preset", name, [this, id](const std::string &n) {
                             if (!base::trimmed(n).empty())
                                 arcCall("updateDspPreset", Json{{"dspPresetId", id}, {"name", base::trimmed(n)}});
                         });
                     }});
    if (i > 0)
        items.push_back({"Move up", 0, moved(i, i - 1)});
    if (i + 1 < order.size())
        items.push_back({"Move down", 0, moved(i, i + 1)});
    items.push_back({"Delete", 0, [this, id, name] {
                         confirm("Delete preset? \"" + sanitize(name) + "\" is removed from your account. (y/n)", [this, id] { arcCall("deleteDspPreset", Json{{"dspPresetId", id}}); });
                     }});
    openMenu(sanitize(name), std::move(items));
}

// The output's own settings: its highest rate and how DSD reaches it.
void App::openArcDevice()
{
    pushPanel("Device settings", [this](std::vector<PRow> &rows) {
        const Json &d = jget(arc("muse"), "device");
        rows.push_back(pHead(s(jget(arc("muse"), "output"), "name")));
        arcRate(rows, "Max PCM sample rate", {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000}, jint(d, "max_pcm_sample_rate"),
                [this](int v) { arcCall("setDeviceSettings", Json{{"max_pcm_sample_rate", v}}); });
        const auto set = [this](const std::string &v) { arcCall("setDeviceSettings", Json{{"dsd_playback_strategy", v}}); };
        if (jstr(arcOutput(), "kind") == "alsa") {
            arcWord(rows, "DSD playback strategy", words::kDsdStrategy, jstr(d, "dsd_playback_strategy") == "dop" ? "dop" : "convert_to_pcm", set);
        } else {   // DoP needs the sound card itself
            rows.push_back(pField("DSD playback strategy", words::kDsdStrategy[0].text, nullptr));
            rows.push_back(pText("DSD over PCM needs a sound card picked under Outputs.", true));
        }
        rows.push_back(pItem("Outputs", "", [this] { openOutputs(); }));
    }, "Enter: change   Esc: back");
}

void App::arcRate(std::vector<PRow> &rows, const std::string &label, std::vector<int> rates, int now, std::function<void(int)> set)
{
    rows.push_back(pField(label, words::sampleRate(now), [this, label, rates, now, set] {
        std::vector<MenuItem> items;
        int sel = 0;
        for (int r : rates) {
            if (r == now)
                sel = int(items.size());
            items.push_back({words::sampleRate(r), 0, [set, r] { set(r); }});
        }
        openMenu(label, std::move(items));
        m_menuSel = sel;
    }));
}

void App::openArcMuseBlock(const arcwords::Block &b)
{
    pushPanel(b.title, [this, &b](std::vector<PRow> &rows) {
        const Json &v = arcMuse(b.key);
        const std::string id = b.id, key = b.key;
        if (*b.help)
            addWrapped(rows, b.help, true);
        if (b.switchable)
            rows.push_back(pToggle(b.title, jbool(v, "is_enabled"), [this, key, on = jbool(v, "is_enabled")] { setArcMuse(key, Json{{"is_enabled", !on}}); }));
        auto number = [&](const std::string &label, const char *name, double lo, double hi, const std::string &unit, bool whole = false) {
            arcNumber(rows, label, jdouble(v, name), lo, hi, unit, [this, key, name, whole](double x) { setArcMuse(key, Json{{name, whole ? Json(std::lround(x)) : Json(x)}}); });
        };
        auto word = [&](const std::string &label, const char *name, const words::Words &list) {
            arcWord(rows, label, list, jstr(v, name), [this, key, name](const std::string &x) { setArcMuse(key, Json{{name, x}}); });
        };
        if (id == "eq") {
            addArcEq(rows);
        } else if (id == "hpeq") {
            addArcHeadphones(rows);
        } else if (id == "crossfeed") {
            static const words::Words levels = {{"4.5", "Low"}, {"6", "Medium"}, {"9", "High"}};
            const std::string level = std::lround(jdouble(v, "frequency")) == 700 ? base::formatDouble(jdouble(v, "feed_level_db")) : "";
            const bool known = std::any_of(levels.begin(), levels.end(), [&](const auto &w) { return level == w.value; });
            arcWord(rows, "Strength", levels, known ? level : "Custom", [this](const std::string &x) {
                setArcMuse("crossfeed", Json{{"frequency", 700}, {"feed_level_db", base::parseDouble(x).value_or(6)}});
            });
            number("Frequency", "frequency", 300, 2000, "Hz", true);
            number("Feed level", "feed_level_db", 1, 15, "dB");
        } else if (id == "leveling") {
            static const words::Words modes(words::kLeveling.begin() + 1, words::kLeveling.end());   // the switch above is Off
            word("Mode", "mode", modes);
            number("Target volume level", "target_level_db", -25, -14, "LUFS");
            number("Volume adjustment", "default_gain_db", -15, -1, "dB");
            rows.push_back(pText("For tracks with unknown loudness.", true));
        } else if (id == "balance") {   // both sides are one value on the wire
            const double l = at(jget(v, "channel_gain_db"), 0), r = at(jget(v, "channel_gain_db"), 1);
            arcNumber(rows, "Left", l, -15, 0, "dB", [this, r](double x) { setArcMuse("balance", Json{{"channel_gain_db", {x, r}}}); });
            arcNumber(rows, "Right", r, -15, 0, "dB", [this, l](double x) { setArcMuse("balance", Json{{"channel_gain_db", {l, x}}}); });
            rows.push_back(pToggle("Mono", jbool(v, "mono_mode"), [this, on = jbool(v, "mono_mode")] { setArcMuse("balance", Json{{"mono_mode", !on}}); }));
            rows.push_back(pText("Both ears get both channels.", true));
        } else if (id == "src") {
            word("Sample rate conversion", "mode", words::kSrcModes);
            if (jstr(v, "mode") == "fixed_rate")
                arcRate(rows, "Sample rate", {44100, 48000, 88200, 96000, 176400, 192000}, jint(v, "sample_rate"), [this](int r) { setArcMuse("sample_rate_conversion", Json{{"sample_rate", r}}); });
            word("Filter", "filter", words::kSrcFilters);
        } else if (id == "dsd") {
            word("DSD to PCM filter", "dsd_to_pcm_filter", words::kDsdFilters);
            number("DSD to PCM gain", "dsd_to_pcm_gain_db", 0, 6, "dB");
            word("Sigma-delta modulator", "modulator", words::kModulators);
        } else {
            word("Headroom management", "mode", words::kHeadroom);
            if (jstr(v, "mode") == "manual")
                number("Headroom adjustment", "manual_gain_db", -30, 0, "dB");
        }
    }, b.id == std::string("eq") ? "Enter: edit   Space: band on / off   M: remove   Esc: back" : "Enter / Space: change   Esc: back", nullptr,
              b.id != std::string("eq") ? std::function<bool(const InputEvent &, Panel &)>() : [this](const InputEvent &e, Panel &p) {
        if (e.key != ' ' || p.st.sel < 0 || p.st.sel >= int(p.rows.size()))
            return false;
        const int i = p.st.sel - m_arcBandRow;
        Json bands = jget(arcMuse("parametric_eq"), "bands");
        if (i < 0 || !bands.is_array() || i >= int(bands.size()))
            return false;
        bands[size_t(i)]["is_enabled"] = !truthy(bands[size_t(i)], "is_enabled", true);
        setArcMuse("parametric_eq", Json{{"bands", bands}});
        return true;
    });
}

void App::addArcEq(std::vector<PRow> &rows)
{
    const Json &v = arcMuse("parametric_eq");
    const Json bands = jget(v, "bands").is_array() ? jget(v, "bands") : Json::array();
    arcNumber(rows, "Gain", jdouble(v, "gain_db"), -24, 24, "dB", [this](double x) { setArcMuse("parametric_eq", Json{{"gain_db", x}}); });
    rows.push_back(pHead("Bands"));
    m_arcBandRow = int(rows.size());
    for (size_t i = 0; i < bands.size(); ++i) {
        const bool on = truthy(bands[i], "is_enabled", true);
        rows.push_back(pItem(std::string(on ? "[x] " : "[ ] ") + words::text(words::kBandTypes, jstr(bands[i], "type")), bandText(bands[i]), [this, i] { openArcBand(i); }, [this, i] {
            openMenu("Band", {{"Remove", 0, [this, i] { removeArcBand(i); }}});
        }));
    }
    rows.push_back(pItem("Add a band", "", [this, bands] {
        Json b = bands;
        b.push_back(Json{{"type", "peak_dip"}, {"is_enabled", true}, {"frequency", 1000}, {"gain_db", 0.0}, {"q", 1.0}, {"slope", 6}});
        setArcMuse("parametric_eq", Json{{"bands", b}});
    }));
    rows.push_back(pItem("Reset", "Every band back to 0 dB", [this] {
        confirm("Reset the equalizer? Every band goes back to 0 dB. (y/n)", [this] {
            Json b = Json::array();
            for (const auto &[type, hz] : {std::pair{"low_shelf", 100}, std::pair{"peak_dip", 200}, std::pair{"peak_dip", 1000}, std::pair{"peak_dip", 2000}, std::pair{"high_shelf", 6000}})
                b.push_back(Json{{"type", type}, {"is_enabled", true}, {"frequency", hz}, {"gain_db", 0.0}, {"q", 1.0}, {"slope", 6}});
            setArcMuse("parametric_eq", Json{{"gain_db", 0.0}, {"bands", b}});
        });
    }));
    rows.push_back(pHead("Saved EQs"));
    const Json &m = arc("muse");
    const std::string used = jstr(jget(m, "preset"), "equalizerPreset");
    for (const Json &p : jget(m, "eqPresets")) {
        const std::string id = jstr(p, "equalizerPresetId"), name = s(p, "name");
        rows.push_back(pItem((id == used ? "● " : "  ") + name, "", [this, id] { arcCall("applyEqPreset", Json{{"equalizerPresetId", id}}); }, [this, id, name] {
            openMenu(name, {{"Delete", 0, [this, id, name] {
                                 confirm("Delete EQ? \"" + name + "\" is removed from your account. (y/n)", [this, id] { arcCall("deleteEqPreset", Json{{"equalizerPresetId", id}}); });
                             }}});
        }));
    }
    rows.push_back(pItem("Save this EQ…", "", [this] {
        openPrompt("Save this EQ", "", [this](const std::string &n) {
            if (!base::trimmed(n).empty())
                arcCall("saveEqPreset", Json{{"name", base::trimmed(n)}});
        });
    }));
}

void App::removeArcBand(size_t i)
{
    Json bands = jget(arcMuse("parametric_eq"), "bands");
    if (!bands.is_array() || i >= bands.size())
        return;
    bands.erase(i);
    setArcMuse("parametric_eq", Json{{"bands", bands}});
}

void App::openArcBand(size_t i)
{
    pushPanel("Band " + std::to_string(i + 1), [this, i](std::vector<PRow> &rows) {
        const Json &bands = jget(arcMuse("parametric_eq"), "bands");
        if (!bands.is_array() || i >= bands.size()) {
            rows.push_back(pText("This band is gone.", true));
            return;
        }
        const Json &b = bands[i];
        auto set = [this, i](const char *name, const Json &v) {
            Json all = jget(arcMuse("parametric_eq"), "bands");
            if (!all.is_array() || i >= all.size())
                return;
            all[i][name] = v;
            setArcMuse("parametric_eq", Json{{"bands", all}});
        };
        const std::string type = jstr(b, "type");
        rows.push_back(pToggle("On", truthy(b, "is_enabled", true), [set, on = truthy(b, "is_enabled", true)] { set("is_enabled", !on); }));
        arcWord(rows, "Type", words::kBandTypes, type, [set](const std::string &v) { set("type", v); });
        arcNumber(rows, "Frequency", jdouble(b, "frequency"), 20, 20000, "Hz", [set](double v) { set("frequency", std::lround(v)); });
        if (isPass(type)) {
            static const words::Words slopes = {{"6", "6 dB/oct"}, {"12", "12 dB/oct"}, {"18", "18 dB/oct"}, {"24", "24 dB/oct"}, {"30", "30 dB/oct"}, {"36", "36 dB/oct"}};
            arcWord(rows, "Slope", slopes, std::to_string(jint(b, "slope")), [set](const std::string &v) { set("slope", base::parseInt32(v).value_or(6)); });
        } else {
            arcNumber(rows, "Gain", jdouble(b, "gain_db"), -24, 24, "dB", [set](double v) { set("gain_db", v); });
            arcNumber(rows, "Q", jdouble(b, "q"), 0.01, 10, "", [set](double v) { set("q", v); });
        }
        rows.push_back(pItem("Remove", "", [this, i] {
            popPanel();
            removeArcBand(i);
        }));
    }, "Enter / Space: change   Esc: back");
}

// --- headphones (OPRA) -----------------------------------------------------------------------------------------------------

void App::addArcHeadphones(std::vector<PRow> &rows)
{
    const Json &v = arcMuse("headphone_eq"), &line = jget(v, "equalizer"), &data = jget(line, "data");
    rows.push_back(pItem("Select your headphones…", "Manufacturer or model", [this] { openArcOpra("Select your headphones", Json{{"op", "vendors"}}); }));
    if (!line.is_object())
        return;
    rows.push_back(pHead(opraName(jget(v, "vendor")) + " " + opraName(jget(v, "product"))));
    rows.push_back(pText("Preset by " + s(data, "author") + ".", true));
    const Json &params = jget(data, "parameters").is_object() ? jget(data, "parameters") : jget(line, "parameters");
    rows.push_back(pField("Gain", words::db(jdouble(params, "gain_db")), nullptr));
    for (const Json &b : jget(params, "bands"))
        rows.push_back(pField(words::text(words::kBandTypes, jstr(b, "type")), bandText(b), nullptr));
    rows.push_back(pItem("Look for a newer version", "", [this] {
        m_ipc.request("arc:opra", Json{{"op", "check"}}, [this](bool ok, const Json &r) {
            showMessage(!ok ? jstr(r) : jbool(r, "updated") ? "There's a newer version of this preset. Choose it again to update." : "This preset is up to date.");
        });
    }));
    rows.push_back(pItem("Remove", "", [this] { arcCall("clearHeadphoneEq"); }));
}

// One page of the directory: the manufacturers, a search, one manufacturer's headphones, or one headphone's presets.
void App::openArcOpra(const std::string &title, const Json &args)
{
    struct State {
        bool loading = true;
        std::string error, query;
        Json answer;
        int asked = 0;
    };
    auto st = std::make_shared<State>();
    auto load = [this, st](const Json &a) {
        const int mine = ++st->asked;
        st->loading = true;
        m_ipc.request("arc:opra", a, [this, st, mine](bool ok, const Json &r) {
            if (mine != st->asked)   // only the answer to the newest question
                return;
            st->loading = false;
            st->error = ok ? "" : jstr(r);
            st->answer = ok ? r : Json();
            scheduleRender();
        });
    };
    load(args);
    const std::string op = jstr(args, "op");
    pushPanel(title, [this, st, load, op](std::vector<PRow> &rows) {
        if (op == "vendors")
            rows.push_back(pField("Search", st->query.empty() ? "Model or manufacturer" : sanitize(st->query), [this, st, load] {
                openPrompt("Model or manufacturer", st->query, [st, load](const std::string &t) {
                    st->query = base::trimmed(t);
                    load(st->query.empty() ? Json{{"op", "vendors"}} : Json{{"op", "search"}, {"q", st->query}});
                });
            }));
        if (st->loading) {
            rows.push_back(pText("Loading…", true));
            return;
        }
        if (!st->error.empty()) {
            addWrapped(rows, st->error);
            rows.back().err = true;
            return;
        }
        const Json &vendors = jget(st->answer, "vendors"), &products = jget(st->answer, "products"), &eqs = jget(st->answer, "eqs");
        if (vendors.is_array() && !vendors.empty()) {
            rows.push_back(pHead("Manufacturers"));
            for (const Json &v : vendors)
                rows.push_back(pItem(s(v, "name"), "", [this, id = jstr(v, "id"), name = s(v, "name")] { openArcOpra(name, Json{{"op", "products"}, {"vendorId", id}}); }));
        }
        if (products.is_array() && !products.empty()) {
            rows.push_back(pHead("Headphones"));
            for (const Json &p : products) {
                const std::string kind = jstr(p, "subtype"), vendor = op == "vendors" ? s(p, "vendor") + " " : "";
                rows.push_back(pItem(vendor + s(p, "name"), kind == "over_the_ear" ? "Over-ear" : kind == "on_ear" ? "On-ear" : kind == "in_ear" ? "In-ear" : kind == "earbuds" ? "Earbuds" : "",
                                     [this, id = jstr(p, "id"), name = vendor + s(p, "name")] { openArcOpra(name, Json{{"op", "eqs"}, {"productId", id}}); }));
            }
        }
        for (const Json &e : eqs) {
            rows.push_back(pItem("Preset by " + s(e, "author"), "", [this, id = jstr(e, "id")] {
                m_ipc.request("arc:selectHeadphoneEq", Json{{"eqId", id}}, [this](bool ok, const Json &r) {
                    if (!ok) {
                        showMessage(jstr(r));
                        return;
                    }
                    while (!m_panels.empty() && m_panels.back()->title != "Headphone EQ")
                        popPanel();
                });
            }));
            if (!s(e, "details").empty())
                addWrapped(rows, jstr(e, "details"), true);
        }
        if (vendors.empty() && products.empty() && eqs.empty())
            rows.push_back(pText(op == "eqs" ? "No presets for these headphones." : "No headphones found.", true));
    }, op == "vendors" ? "Enter: open   /: search   Esc: back" : "Enter: choose   Esc: back", nullptr, [this, st, load, op](const InputEvent &e, Panel &) {
        if (e.key != '/' || op != "vendors")
            return false;
        openPrompt("Model or manufacturer", st->query, [st, load](const std::string &t) {
            st->query = base::trimmed(t);
            load(st->query.empty() ? Json{{"op", "vendors"}} : Json{{"op", "search"}, {"q", st->query}});
        });
        return true;
    });
}

} // namespace loom::tui
