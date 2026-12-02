// MUSE's special editors on the command line: the parametric EQ (bands, pre-gain, graph, EQ presets), Procedural EQ operations,
// speaker setup, the sample rate conversion rules, a filter's own controls (Audeze, Radiance, crossfeed, SRC, ...), and the
// headphone database search. The generic part (add, move, enable, remove, presets) is in the table verbs (`muse filters`, ...).
//
// A filter is named by its oid (the `oid` of `loom muse filters`), or by its kind ("parametricEq", "peq", "speakerSetup", ...);
// a Procedural EQ operation as ITEM:OPERATION (the operation's oid, or its position 1, 2, ...).
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

const Json &dsp(App &a) { return a.store.prop("zoneDsp"); }

const Json *findItem(App &a, const std::string &spec)
{
    const std::string l = lower(spec);
    const Json *byTitle = nullptr;
    for (const auto &it : jget(dsp(a), "items")) {
        if (jstr(it, "oid") == spec || jstr(it, "subOid") == spec)
            return &it;
        if (lower(jstr(it, "kind")) == l && !byTitle)
            byTitle = &it;
    }
    if (byTitle)
        return byTitle;
    for (const auto &it : jget(dsp(a), "items"))
        if (lower(jstr(it, "title")).find(l) != std::string::npos)
            return &it;
    return nullptr;
}

bool needItem(App &a, const std::string &spec, const char *kind, const Json **out)
{
    const Json *it = findItem(a, spec);
    if (!it || (kind && jstr(*it, "kind") != kind)) {
        std::string kinds;
        for (const auto &x : jget(dsp(a), "items"))
            kinds += (kinds.empty() ? "" : ", ") + jstr(x, "oid") + " " + jstr(x, "kind");
        a.fail(Failed, std::string("no ") + (kind ? kind : "MUSE") + " filter '" + spec + "' in this zone's MUSE (" + kinds + ")");
        return false;
    }
    *out = it;
    return true;
}

// ITEM[:OPERATION]
std::pair<std::string, std::string> splitAddr(const std::string &s)
{
    const size_t c = s.find(':');
    return {s.substr(0, c), c == std::string::npos ? "" : s.substr(c + 1)};
}

const Json *findOperation(const Json &peq, const std::string &spec)
{
    const Json &fs = jget(peq, "filters");
    if (const auto n = base::parseInt32(spec); n && *n >= 1 && size_t(*n) <= fs.size() && std::to_string(*n) == spec && spec.size() < 4)
        return &fs[size_t(*n - 1)];
    for (const auto &f : fs)
        if (jstr(f, "oid") == spec || jstr(f, "subOid") == spec)
            return &f;
    return nullptr;
}

// ---- parametric EQ ---------------------------------------------------------------------------------------------------------

struct EqRef {
    Json spec;
    std::string sub;      // loomd's oid for dspSetSpec
    std::string label;
};

bool eqRef(App &a, const std::string &addr, EqRef *r)
{
    const auto [itemSpec, opSpec] = splitAddr(addr);
    const Json *it = nullptr;
    if (!needItem(a, itemSpec, nullptr, &it))
        return false;
    if (jstr(*it, "kind") == "parametricEq") {
        *r = {jget(*it, "spec"), jstr(*it, "subOid"), jstr(*it, "title")};
        return true;
    }
    if (jstr(*it, "kind") == "peq") {
        const Json *op = findOperation(*it, opSpec);
        if (!op || jstr(*op, "kind") != "parametricEq") {
            a.fail(Failed, "Procedural EQ needs ITEM:OPERATION of a Parametric equalizer operation (loom muse peq " + jstr(*it, "oid") + " lists them)");
            return false;
        }
        *r = {jget(*op, "spec"), jstr(*op, "subOid"), jstr(*it, "title") + " / " + jstr(*op, "title")};
        return true;
    }
    a.fail(Failed, "that MUSE filter has no equalizer bands");
    return false;
}

const std::pair<const char *, const char *> kBandTypes[] = {{"equalize_frequency", "Peak/dip"}, {"low_shelf", "Low shelf"}, {"high_shelf", "High shelf"},
                                                            {"low_pass", "Low pass"}, {"high_pass", "High pass"}, {"band_pass", "Band pass"}, {"band_stop", "Band stop"}};

std::string typeLabel(const std::string &t)
{
    for (const auto &x : kBandTypes)
        if (t == x.first)
            return x.second;
    return t;
}

bool typeOf(const std::string &s, std::string *out)
{
    const std::string l = lower(s);
    for (const auto &x : kBandTypes)
        if (l == x.first || l == lower(x.second) || (l == "peak" && std::string(x.first) == "equalize_frequency") || (l == "dip" && std::string(x.first) == "equalize_frequency")) {
            *out = x.first;
            return true;
        }
    return false;
}

bool hasGain(const std::string &t) { return t == "equalize_frequency" || t == "low_shelf" || t == "high_shelf"; }
bool hasQ(const std::string &t) { return t == "equalize_frequency" || t == "low_shelf" || t == "high_shelf" || t == "band_pass" || t == "band_stop"; }
bool hasSlope(const std::string &t) { return t == "low_pass" || t == "high_pass"; }

// |H| in dB of one band at f (RBJ cookbook at 48 kHz; the passes as Butterworth of the slope's order).
double bandDb(const Json &b, double f)
{
    if (!jbool(b, "enabled"))
        return 0;
    const std::string t = jstr(b, "type");
    const double fc = b.contains("frequency") && b["frequency"].is_number() ? b["frequency"].get<double>() : 1000;
    const double g = b.contains("gainDb") && b["gainDb"].is_number() ? b["gainDb"].get<double>() : 0;
    const double q = b.contains("q") && b["q"].is_number() ? b["q"].get<double>() : 0.7071;
    const int ord = b.contains("order") && b["order"].is_number() ? std::max(1, b["order"].get<int>()) : 1;
    if (t == "low_pass")
        return -10 * std::log10(1 + std::pow(f / fc, 2.0 * ord));
    if (t == "high_pass")
        return -10 * std::log10(1 + std::pow(fc / f, 2.0 * ord));
    const double fs = 48000, w0 = 2 * M_PI * fc / fs, cw = std::cos(w0), sw = std::sin(w0), alpha = sw / (2 * q);
    const double A = std::pow(10.0, g / 40);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    if (t == "equalize_frequency") {
        b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
    } else if (t == "low_shelf") {
        const double s = 2 * std::sqrt(A) * alpha;
        b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
        a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
    } else if (t == "high_shelf") {
        const double s = 2 * std::sqrt(A) * alpha;
        b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
        a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
    } else if (t == "band_pass") {
        b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
    } else if (t == "band_stop") {
        b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
    } else {
        return 0;
    }
    const double w = 2 * M_PI * f / fs;
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = std::polar(1.0, -2 * w);
    return 20 * std::log10(std::abs(b0 + b1 * z1 + b2 * z2) / std::abs(a0 + a1 * z1 + a2 * z2));
}

void printEq(App &a, const EqRef &r)
{
    if (a.o.json) {
        a.printJson(Json{{"filter", r.label}, {"oid", r.sub}, {"spec", r.spec}});
        return;
    }
    const double pre = r.spec.contains("gainDb") && r.spec["gainDb"].is_number() ? r.spec["gainDb"].get<double>() : 0;
    a.out(a.bold(sanitize(r.label)) + "  pre-gain " + base::formatDoubleG(pre, 6) + " dB");
    a.out(a.dim(fitCols("Band", 6) + fitCols("Type", 12) + fitCols("Frequency", 11) + fitCols("Gain", 8) + fitCols("Q", 7) + fitCols("Slope", 13) + "On"));
    int n = 0;
    for (const auto &b : jget(r.spec, "bands")) {
        ++n;
        const std::string t = jstr(b, "type");
        auto num = [&b](const char *k, const char *unit) {
            return b.contains(k) && b[k].is_number() ? base::formatDoubleG(b[k].get<double>(), 6) + unit : std::string("-");
        };
        a.out(fitCols(std::to_string(n), 6) + fitCols(typeLabel(t), 12) + fitCols(num("frequency", " Hz"), 11) + fitCols(hasGain(t) ? num("gainDb", " dB") : "-", 8)
              + fitCols(hasQ(t) ? num("q", "") : "-", 7) + fitCols(hasSlope(t) && b["order"].is_number() ? std::to_string(6 * b["order"].get<int>()) + " dB/octave" : "-", 13) + (jbool(b, "enabled") ? "on" : "off"));
    }
    if (jget(r.spec, "bands").empty())
        a.out(a.dim("No bands (loom muse eq-band ITEM add)."));
    // The response (Roon's graph): 60 columns on a log axis from 20 Hz to 22 kHz.
    const int W = 60, H = 11;
    std::vector<double> y(W);
    double lo = -12, hi = 12;
    if (r.spec.contains("yMinDb") && r.spec["yMinDb"].is_number())
        lo = r.spec["yMinDb"].get<double>();
    if (r.spec.contains("yMaxDb") && r.spec["yMaxDb"].is_number())
        hi = r.spec["yMaxDb"].get<double>();
    for (int i = 0; i < W; ++i) {
        const double f = 20 * std::pow(22000.0 / 20.0, double(i) / (W - 1));
        double db = pre;
        for (const auto &b : jget(r.spec, "bands"))
            db += bandDb(b, f);
        y[size_t(i)] = db;
    }
    std::vector<std::string> rows(H, std::string(W, ' '));
    const int zero = int(std::lround((hi - 0) / (hi - lo) * (H - 1)));
    if (zero >= 0 && zero < H)
        rows[size_t(zero)] = std::string(W, '-');
    for (int i = 0; i < W; ++i) {
        const int row = int(std::lround((hi - std::clamp(y[size_t(i)], lo, hi)) / (hi - lo) * (H - 1)));
        rows[size_t(row)][size_t(i)] = '*';
    }
    for (int r2 = 0; r2 < H; ++r2) {
        const double db = hi - (hi - lo) * r2 / (H - 1);
        char lab[16];
        std::snprintf(lab, sizeof lab, "%+5.0f ", db);
        a.out(a.dim(lab) + rows[size_t(r2)]);
    }
    a.out(a.dim("       20      100       1k       10k      22k Hz"));
}

void eqShow(ExtCtx &c)
{
    EqRef r;
    if (!eqRef(c.a, c.pos[0], &r))
        return;
    printEq(c.a, r);
    c.a.done(Ok);
}

// Sends the whole spec (loomd wants it whole every time) and prints it.
void sendSpec(App &a, const EqRef &r, Json spec, const std::string &what)
{
    a.ipc.call("dspSetSpec", Json{{"oid", r.sub}, {"spec", spec}, {"apply", true}});
    EqRef shown = r;
    shown.spec = spec;
    a.awaitMessage(700, [&a, shown, what](const std::string &m) {
        if (!m.empty() && failureWords(m)) {
            finishWith(a, false, m);
            return;
        }
        if (!a.o.json)
            a.out(what);
        printEq(a, shown);
        a.done(Ok);
    });
}

struct Clamp {
    const char *name;
    double lo, hi;
};

bool setNumber(App &a, Json &band, const char *key, const std::string &text, Clamp c)
{
    const auto v = base::parseDouble(text);
    if (!v) {
        a.fail(Usage, std::string(c.name) + " needs a number");
        return false;
    }
    if (*v < c.lo || *v > c.hi) {
        a.fail(Usage, std::string(c.name) + " is " + base::formatDoubleG(c.lo, 6) + " to " + base::formatDoubleG(c.hi, 6));
        return false;
    }
    band[key] = *v;
    return true;
}

// KEY=VALUE pairs of a band: type, frequency, gain, q, slope (dB/octave) or order, enabled.
bool applyBandKeys(App &a, Json &band, const std::vector<std::string> &kv)
{
    for (const std::string &t : kv) {
        const size_t eq = t.find('=');
        if (eq == std::string::npos) {
            a.fail(Usage, "'" + t + "' is not KEY=VALUE (type, frequency, gain, q, slope, enabled)");
            return false;
        }
        const std::string k = lower(t.substr(0, eq)), v = t.substr(eq + 1);
        if (k == "type") {
            std::string ty;
            if (!typeOf(v, &ty)) {
                a.fail(Usage, "type is Peak/dip, Low shelf, High shelf, Low pass, High pass, Band pass or Band stop");
                return false;
            }
            band["type"] = ty;
            if (hasGain(ty) && !(band["gainDb"].is_number()))
                band["gainDb"] = 0;
            if (!hasGain(ty))
                band["gainDb"] = Json();
            if (hasQ(ty) && !(band["q"].is_number()))
                band["q"] = 1;
            if (!hasQ(ty))
                band["q"] = Json();
            if (hasSlope(ty) && !(band["order"].is_number()))
                band["order"] = 1;
            if (!hasSlope(ty))
                band["order"] = Json();
        } else if (k == "frequency" || k == "freq" || k == "hz") {
            if (!setNumber(a, band, "frequency", v, {"Frequency", 20, 22000}))
                return false;
        } else if (k == "gain" || k == "gaindb") {
            if (!hasGain(jstr(band, "type"))) {
                a.fail(Usage, typeLabel(jstr(band, "type")) + " has no gain");
                return false;
            }
            if (!setNumber(a, band, "gainDb", v, {"Gain", -24, 24}))
                return false;
        } else if (k == "q") {
            if (!hasQ(jstr(band, "type"))) {
                a.fail(Usage, typeLabel(jstr(band, "type")) + " has no Q");
                return false;
            }
            if (!setNumber(a, band, "q", v, {"Q", 0.01, 100}))
                return false;
        } else if (k == "slope" || k == "order") {
            if (!hasSlope(jstr(band, "type"))) {
                a.fail(Usage, typeLabel(jstr(band, "type")) + " has no slope");
                return false;
            }
            const auto n = base::parseInt32(v);
            const int order = !n ? 0 : (k == "slope" ? (*n % 6 == 0 ? *n / 6 : 0) : *n);
            if (order < 1 || order > 6) {
                a.fail(Usage, "slope is 6, 12, 18, 24, 30 or 36 dB/octave (order 1 to 6)");
                return false;
            }
            band["order"] = order;
        } else if (k == "enabled" || k == "enable" || k == "on") {
            bool on = false;
            if (!parseSwitch(v, &on)) {
                a.fail(Usage, "enabled needs on or off");
                return false;
            }
            band["enabled"] = on;
        } else {
            a.fail(Usage, "unknown band setting '" + k + "' (type, frequency, gain, q, slope, enabled)");
            return false;
        }
    }
    return true;
}

// loom muse eq-band ITEM[:OP] add|set|remove|enable|disable ...
void eqBand(ExtCtx &c)
{
    App &a = c.a;
    EqRef r;
    if (!eqRef(a, c.pos[0], &r))
        return;
    const std::string act = lower(c.pos[1]);
    Json spec = r.spec;
    if (!spec.contains("bands") || !spec["bands"].is_array())
        spec["bands"] = Json::array();
    Json &bands = spec["bands"];
    auto index = [&](size_t at, size_t *out) {
        const auto n = at < c.pos.size() ? base::parseInt32(c.pos[at]) : std::nullopt;
        if (!n || *n < 1 || size_t(*n) > bands.size()) {
            a.fail(Usage, "BAND is 1 to " + std::to_string(bands.size()) + " (the Band column of `loom muse eq`)");
            return false;
        }
        *out = size_t(*n - 1);
        return true;
    };
    size_t i = 0;
    if (act == "add") {
        Json band = Json{{"type", "equalize_frequency"}, {"frequency", 1000}, {"gainDb", 0}, {"q", 1}, {"order", Json()}, {"enabled", true}};
        std::vector<std::string> kv(c.pos.begin() + 2, c.pos.end());
        if (!kv.empty() && kv[0].find('=') == std::string::npos) {
            kv[0] = "type=" + kv[0];
        }
        if (!applyBandKeys(a, band, kv))
            return;
        bands.push_back(band);
        sendSpec(a, r, spec, "Added band " + std::to_string(bands.size()) + ".");
    } else if (act == "set") {
        if (!index(2, &i))
            return;
        if (!applyBandKeys(a, bands[i], std::vector<std::string>(c.pos.begin() + 3, c.pos.end())))
            return;
        sendSpec(a, r, spec, "Changed band " + std::to_string(i + 1) + ".");
    } else if (act == "enable" || act == "disable") {
        if (!index(2, &i))
            return;
        bands[i]["enabled"] = act == "enable";
        sendSpec(a, r, spec, std::string(act == "enable" ? "Enabled" : "Disabled") + " band " + std::to_string(i + 1) + ".");
    } else if (act == "remove") {
        if (!index(2, &i))
            return;
        if (!a.o.flag("yes")) {
            a.fail(Failed, "Remove band? Are you sure you want to remove this band? All changes to this band will be lost. Run it again with --yes to go ahead; nothing was sent.");
            return;
        }
        Json keep = Json::array();
        for (size_t k = 0; k < bands.size(); ++k)
            if (k != i)
                keep.push_back(bands[k]);
        spec["bands"] = keep;
        sendSpec(a, r, spec, "Removed band " + std::to_string(i + 1) + ".");
    } else {
        a.fail(Usage, "ACTION is add, set, remove, enable or disable");
    }
}

// loom muse eq-gain ITEM[:OP] DB     loom muse eq-zoom ITEM[:OP] MIN MAX|default
void eqGain(ExtCtx &c)
{
    App &a = c.a;
    EqRef r;
    if (!eqRef(a, c.pos[0], &r))
        return;
    const auto v = base::parseDouble(c.pos[1]);
    if (!v || *v < -12 || *v > 12) {
        a.fail(Usage, "pre-gain is -12 to 12 dB");
        return;
    }
    Json spec = r.spec;
    spec["gainDb"] = *v;
    sendSpec(a, r, spec, "Pre-gain " + c.pos[1] + " dB.");
}

void eqZoom(ExtCtx &c)
{
    App &a = c.a;
    EqRef r;
    if (!eqRef(a, c.pos[0], &r))
        return;
    Json spec = r.spec;
    if (lower(c.pos[1]) == "default") {
        spec["yMinDb"] = Json();
        spec["yMaxDb"] = Json();
    } else {
        const auto lo = base::parseDouble(c.pos[1]);
        const auto hi = c.pos.size() > 2 ? base::parseDouble(c.pos[2]) : std::nullopt;
        if (!lo || !hi || *lo >= *hi) {
            a.fail(Usage, "zoom is MIN MAX in dB (MIN below MAX), or default");
            return;
        }
        spec["yMinDb"] = *lo;
        spec["yMaxDb"] = *hi;
    }
    sendSpec(a, r, spec, "Graph range set.");
}

// loom muse eq-preset ITEM[:OP] load|save|rename|delete|reset [NAME] [NEW]
void eqPreset(ExtCtx &c)
{
    App &a = c.a;
    EqRef r;
    if (!eqRef(a, c.pos[0], &r))
        return;
    const std::string act = lower(c.pos[1]);
    const Json &presets = jget(jget(dsp(a), "config"), "eqPresets");
    auto find = [&](const std::string &name) -> const Json * {
        for (const auto &p : presets)
            if (jstr(p, "oid") == name || lower(jstr(p, "name")) == lower(name))
                return &p;
        return nullptr;
    };
    if (act == "reset") {
        a.ipc.call("dspEqReset", Json{{"oid", r.sub}});
        finishSent(a, "Reset the equalizer.");
        return;
    }
    if (c.pos.size() < 3) {
        a.fail(Usage, "needs NAME");
        return;
    }
    if (act == "save") {
        a.ipc.call("dspEqSavePreset", Json{{"oid", r.sub}, {"name", c.pos[2]}});
        finishSent(a, "Saved EQ as " + c.pos[2] + ".");
        return;
    }
    const Json *p = find(c.pos[2]);
    if (!p) {
        std::string names;
        for (const auto &x : presets)
            names += (names.empty() ? "" : ", ") + jstr(x, "name");
        a.fail(Failed, "no EQ preset '" + c.pos[2] + "' (" + (names.empty() ? "none saved" : names) + ")");
        return;
    }
    if (act == "load") {
        a.ipc.call("dspEqLoadPreset", Json{{"oid", r.sub}, {"preset", jstr(*p, "oid")}});
        finishSent(a, "Loaded " + jstr(*p, "name") + ".");
    } else if (act == "rename") {
        if (c.pos.size() < 4) {
            a.fail(Usage, "needs the new name");
            return;
        }
        a.ipc.call("dspEqRenamePreset", Json{{"oid", jstr(*p, "oid")}, {"name", c.pos[3]}});
        finishSent(a, "Renamed.");
    } else if (act == "delete") {
        a.ipc.call("dspEqDeletePreset", Json{{"oid", jstr(*p, "oid")}});
        finishSent(a, "Deleted " + jstr(*p, "name") + ".");
    } else {
        a.fail(Usage, "ACTION is load, save, rename, delete or reset");
    }
}

// ---- Procedural EQ ---------------------------------------------------------------------------------------------------------

std::string channelsText(const Json &chs, bool all)
{
    std::string s;
    for (const auto &ch : chs) {
        if (jbool(ch, "hidden") && !all)
            continue;
        s += (s.empty() ? "" : ", ") + jstr(ch, "name") + (jbool(ch, "enabled") ? "" : " (off)") + (jbool(ch, "hidden") ? " (hidden)" : "");
    }
    return s;
}

void peqShow(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "peq", &it))
        return;
    if (a.o.json) {
        a.printJson(*it);
        a.done(Ok);
        return;
    }
    bool all = false;
    for (const auto &ct : jget(*it, "controls"))
        if (jstr(ct, "prop") == "ShowAllChannels")
            all = jbool(ct, "value");
    a.out(a.bold(sanitize(jstr(*it, "title"))) + "  " + (jbool(*it, "enabled") ? "on" : "off") + a.dim(all ? "  all channels shown" : "  hidden channels not shown (--set ShowAllChannels via loom muse control)"));
    if (jget(*it, "filters").empty())
        a.out("You have no filters. Add filters by tapping below.");
    int n = 0;
    for (const auto &f : jget(*it, "filters")) {
        ++n;
        std::string detail;
        const std::string k = jstr(f, "kind");
        if (k == "sos")
            detail = "A1 " + base::formatDoubleG(f["A1"].get<double>(), 6) + "  A2 " + base::formatDoubleG(f["A2"].get<double>(), 6) + "  B0 " + base::formatDoubleG(f["B0"].get<double>(), 6)
                     + "  B1 " + base::formatDoubleG(f["B1"].get<double>(), 6) + "  B2 " + base::formatDoubleG(f["B2"].get<double>(), 6);
        else if (k == "gain")
            detail = base::formatDoubleG(f["gainDb"].get<double>(), 6) + " dB";
        else if (k == "parametricEq")
            detail = std::to_string(jget(jget(f, "spec"), "bands").size()) + " bands (loom muse eq " + jstr(*it, "oid") + ":" + std::to_string(n) + ")";
        a.out(fitCols(std::to_string(n), 3) + fitCols(jstr(f, "oid"), 9) + fitCols(sanitize(jstr(f, "title")), 24) + fitCols(jbool(f, "enabled") ? "on" : "off", 5) + detail);
        if (k == "delay")
            for (const auto &r : jget(f, "rules"))
                if (!jbool(r, "hidden") || all)
                    a.out("      " + fitCols(sanitize(jstr(r, "name")), 12) + "Delay (ms) " + base::formatDoubleG(r["delayMs"].get<double>(), 6));
        if (k == "remix") {
            int m = 0;
            for (const auto &r : jget(f, "rules"))
                a.out("      " + std::to_string(++m) + ". " + sanitize(jstr(r, "input")) + " -> " + sanitize(jstr(r, "output")) + "  " + base::formatDoubleG(r["gainDb"].get<double>(), 6) + " dB" + (jbool(r, "invertPhase") ? "  inverted" : ""));
        }
        if (!jget(f, "channels").empty() && k != "delay" && k != "remix")
            a.out(a.dim("      Apply to channels: " + channelsText(jget(f, "channels"), all)));
    }
    std::string add;
    for (const auto &t : jget(*it, "addFilterTypes"))
        add += (add.empty() ? "" : ", ") + jstr(t, "label");
    a.out(a.dim("Add operation: " + add));
    a.done(Ok);
}

void peqAdd(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "peq", &it))
        return;
    std::string key;
    for (const auto &t : jget(*it, "addFilterTypes"))
        if (lower(jstr(t, "value")) == lower(c.pos[1]) || lower(jstr(t, "label")) == lower(c.pos[1]))
            key = jstr(t, "value");
    if (key.empty()) {
        std::string l;
        for (const auto &t : jget(*it, "addFilterTypes"))
            l += (l.empty() ? "" : ", ") + jstr(t, "value");
        a.fail(Usage, "TYPE is one of " + l);
        return;
    }
    a.ipc.call("dspPeqAddFilter", Json{{"oid", jstr(*it, "subOid")}, {"type", key}});
    finishSent(a, "Added the operation.");
}

void peqOp(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "peq", &it))
        return;
    const Json *op = findOperation(*it, c.pos[1]);
    if (!op) {
        a.fail(Failed, "no operation '" + c.pos[1] + "' (loom muse peq lists them)");
        return;
    }
    const std::string act = lower(c.pos[2]);
    if (act == "enable" || act == "disable")
        a.ipc.call("dspSet", Json{{"oid", jstr(*op, "oid")}, {"prop", "IsEnabled"}, {"value", act == "enable"}});
    else if (act == "remove")
        a.ipc.call("dspPeqRemoveFilter", Json{{"oid", jstr(*it, "subOid")}, {"filter", jstr(*op, "oid")}});
    else if (act == "up" || act == "down")
        a.ipc.call("dspPeqMoveFilter", Json{{"oid", jstr(*it, "subOid")}, {"filter", jstr(*op, "oid")}, {"dir", act}});
    else {
        a.fail(Usage, "ACTION is enable, disable, remove, up or down");
        return;
    }
    finishSent(a, "Done.");
}

// loom muse peq-set ITEM OPERATION KEY=VALUE...: A1 A2 B0 B1 B2 (Generic IIR filter), gain (Volume), delay.CHANNEL=ms, channel.NAME=on|off
// (Apply to channels), mix.N.gain=dB, mix.N.invert=on|off, mix.N.input=NAME, mix.N.output=NAME
void peqSet(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "peq", &it))
        return;
    const Json *op = findOperation(*it, c.pos[1]);
    if (!op) {
        a.fail(Failed, "no operation '" + c.pos[1] + "' (loom muse peq lists them)");
        return;
    }
    std::vector<Json> calls;
    for (size_t i = 2; i < c.pos.size(); ++i) {
        const size_t eq = c.pos[i].find('=');
        if (eq == std::string::npos) {
            a.fail(Usage, "'" + c.pos[i] + "' is not KEY=VALUE");
            return;
        }
        const std::string k = c.pos[i].substr(0, eq), v = c.pos[i].substr(eq + 1), lk = lower(k);
        const std::string kind = jstr(*op, "kind");
        auto num = [&](double *out) {
            const auto d = base::parseDouble(v);
            if (!d)
                a.fail(Usage, k + " needs a number");
            else
                *out = *d;
            return d.has_value();
        };
        double d = 0;
        if (kind == "sos" && (k == "A1" || k == "A2" || k == "B0" || k == "B1" || k == "B2")) {
            if (!num(&d))
                return;
            calls.push_back(Json{{"oid", jstr(*op, "subOid")}, {"prop", k}, {"value", d}});
        } else if (kind == "gain" && (lk == "gain" || lk == "gaindb")) {
            if (!num(&d))
                return;
            calls.push_back(Json{{"oid", jstr(*op, "subOid")}, {"prop", "GainDb"}, {"value", d}});
        } else if (kind == "delay" && lk.starts_with("delay.")) {
            const Json *rule = nullptr;
            for (const auto &r : jget(*op, "rules"))
                if (lower(jstr(r, "name")) == lk.substr(6))
                    rule = &r;
            if (!rule) {
                a.fail(Failed, "no channel '" + k.substr(6) + "' in this Delay");
                return;
            }
            if (!num(&d))
                return;
            calls.push_back(Json{{"oid", jstr(*rule, "oid")}, {"prop", "DelayMs"}, {"value", d}});
        } else if (lk.starts_with("channel.")) {
            const Json *ch = nullptr;
            for (const auto &x : jget(*op, "channels"))
                if (lower(jstr(x, "name")) == lk.substr(8))
                    ch = &x;
            bool on = false;
            if (!ch || !parseSwitch(v, &on)) {
                a.fail(Failed, !ch ? "no channel '" + k.substr(8) + "'" : "channel needs on or off");
                return;
            }
            calls.push_back(Json{{"oid", jstr(*ch, "oid")}, {"prop", "IsEnabled"}, {"value", on}});
        } else if (kind == "remix" && lk.starts_with("mix.")) {
            const auto parts = base::split(lk, '.');
            const auto n = parts.size() == 3 ? base::parseInt32(parts[1]) : std::nullopt;
            const Json &rules = jget(*op, "rules");
            if (!n || *n < 1 || size_t(*n) > rules.size()) {
                a.fail(Usage, "mix.N.gain|invert|input|output with N = 1 to " + std::to_string(rules.size()));
                return;
            }
            const Json &rule = rules[size_t(*n - 1)];
            if (parts[2] == "gain") {
                if (!num(&d))
                    return;
                calls.push_back(Json{{"oid", jstr(rule, "oid")}, {"prop", "GainDb"}, {"value", d}});
            } else if (parts[2] == "invert") {
                bool on = false;
                if (!parseSwitch(v, &on)) {
                    a.fail(Usage, "invert needs on or off");
                    return;
                }
                calls.push_back(Json{{"oid", jstr(rule, "oid")}, {"prop", "InvertPhase"}, {"value", on}});
            } else if (parts[2] == "input" || parts[2] == "output") {
                const Json *ch = nullptr;
                for (const auto &x : jget(*op, "allChannels"))
                    if (lower(jstr(x, "name")) == lower(v))
                        ch = &x;
                if (!ch) {
                    a.fail(Failed, "no channel '" + v + "'");
                    return;
                }
                calls.push_back(Json{{"oid", jstr(rule, "oid")}, {"prop", parts[2] == "input" ? "InputChannel" : "OutputChannel"}, {"value", Json{{"name", jstr(*ch, "name")}, {"channel", jint(*ch, "channel")}}}});
            } else {
                a.fail(Usage, "mix.N.gain|invert|input|output");
                return;
            }
        } else {
            a.fail(Usage, "'" + k + "' does not fit a " + kind + " operation");
            return;
        }
    }
    for (const Json &j : calls)
        a.ipc.call("dspSet", j);
    finishSent(a, "Done.");
}

// loom muse peq-mix ITEM OPERATION add INPUT OUTPUT [GAIN_DB] | remove N
void peqMix(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "peq", &it))
        return;
    const Json *op = findOperation(*it, c.pos[1]);
    if (!op || jstr(*op, "kind") != "remix") {
        a.fail(Failed, "that operation is not a Mix");
        return;
    }
    const std::string act = lower(c.pos[2]);
    auto channel = [&](const std::string &name) -> Json {
        for (const auto &x : jget(*op, "allChannels"))
            if (lower(jstr(x, "name")) == lower(name) || std::to_string(jint(x, "channel")) == name)
                return Json{{"name", jstr(x, "name")}, {"channel", jint(x, "channel")}};
        return Json();
    };
    if (act == "add") {
        if (c.pos.size() < 5) {
            a.fail(Usage, "needs INPUT OUTPUT [GAIN_DB]");
            return;
        }
        const Json in = channel(c.pos[3]), outc = channel(c.pos[4]);
        if (in.is_null() || outc.is_null()) {
            a.fail(Failed, "unknown channel (" + std::string(in.is_null() ? c.pos[3] : c.pos[4]) + ")");
            return;
        }
        const double g = c.pos.size() > 5 ? base::parseDouble(c.pos[5]).value_or(0) : 0;
        a.ipc.call("dspRemixAddRule", Json{{"oid", jstr(*op, "subOid")}, {"input", in}, {"output", outc}, {"gainDb", g}});
        finishSent(a, "Added the mixing rule.");
    } else if (act == "remove") {
        const auto n = c.pos.size() > 3 ? base::parseInt32(c.pos[3]) : std::nullopt;
        const Json &rules = jget(*op, "rules");
        if (!n || *n < 1 || size_t(*n) > rules.size()) {
            a.fail(Usage, "N is 1 to " + std::to_string(rules.size()));
            return;
        }
        a.ipc.call("dspRemixRemoveRule", Json{{"oid", jstr(*op, "subOid")}, {"rule", jstr(rules[size_t(*n - 1)], "oid")}});
        finishSent(a, "Removed the mixing rule.");
    } else {
        a.fail(Usage, "ACTION is add or remove");
    }
}

// ---- controls, speakers, SRC rules -----------------------------------------------------------------------------------------------

const Json *controlNamed(const Json &item, const std::string &name)
{
    const std::string l = lower(name);
    const Json *prefix = nullptr;
    int n = 0;
    for (const auto &ct : jget(item, "controls")) {
        if (lower(jstr(ct, "label")) == l || lower(jstr(ct, "prop")) == l)
            return &ct;
        if (lower(jstr(ct, "label")).find(l) != std::string::npos) {
            prefix = &ct;
            ++n;
        }
    }
    return n == 1 ? prefix : nullptr;
}

// loom muse control ITEM [LABEL [VALUE]]: show a filter's own controls, or change one.
void museControl(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], nullptr, &it))
        return;
    if (c.pos.size() == 1) {
        if (a.o.json) {
            a.printJson(*it);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(*it, "title"))) + a.dim("  " + jstr(*it, "kind") + (jbool(*it, "enabled") ? "  on" : "  off")));
        if (!jstr(*it, "description").empty())
            a.out(a.dim(sanitize(jstr(*it, "description"))));
        std::string section;
        for (const auto &ct : jget(*it, "controls")) {
            if (!jstr(ct, "section").empty() && jstr(ct, "section") != section) {
                section = jstr(ct, "section");
                a.out(a.bold(sanitize(section)) + a.dim("  " + sanitize(jstr(ct, "sectionHelp"))));
            }
            std::string val = ct.contains("value") && ct["value"].is_string() ? ct["value"].get<std::string>() : ct.contains("value") ? ct["value"].dump() : "";
            if (jstr(ct, "type") == "choice")
                for (const auto &o : jget(ct, "options"))
                    if (o["value"] == ct["value"])
                        val = jstr(o, "label");
            if (jstr(ct, "type") == "switch")
                val = jbool(ct, "value") ? "on" : "off";
            if (jstr(ct, "type") == "number" && jbool(ct, "percent") && ct["value"].is_number())
                val = base::formatDoubleG(ct["value"].get<double>() * 100, 6) + "%" + (jstr(ct, "minLabel").empty() ? "" : "  (" + jstr(ct, "minLabel") + " to " + jstr(ct, "maxLabel") + ")");
            a.out(fitCols(sanitize(jstr(ct, "label")), 34) + sanitize(val) + (jbool(ct, "sensitive") || !ct.contains("sensitive") ? "" : "  (not available now)"));
            if (jstr(ct, "type") == "choice") {
                std::string os;
                for (const auto &o : jget(ct, "options")) {
                    os += (os.empty() ? "" : " | ") + jstr(o, "label");
                }
                a.out(a.dim("    choices: " + sanitize(os)));
                for (const auto &o : jget(ct, "options"))
                    if (!jstr(o, "series").empty())
                        a.out(a.dim("      " + sanitize(jstr(o, "series")) + ": " + sanitize(jstr(o, "label")) + (jstr(o, "description").empty() ? "" : " - " + sanitize(jstr(o, "description")))));
            }
            if (!jstr(ct, "help").empty())
                a.out(a.dim("    " + sanitize(jstr(ct, "help"))));
            if (!jstr(ct, "rangeHint").empty())
                a.out(a.dim("    " + sanitize(jstr(ct, "rangeHint"))));
        }
        if (jstr(*it, "kind") == "radiance" && !jbool(*it, "licensed"))
            a.out("Radiance needs a license (see the Radiance App).");
        for (const char *k : {"rules", "speakers"})
            if (jget(*it, k).is_array() && !jget(*it, k).empty())
                a.out(a.dim(std::string("also: loom muse ") + (std::string(k) == "rules" ? "src-rule" : "speaker") + " " + jstr(*it, "oid")));
        a.done(Ok);
        return;
    }
    const Json *ct = controlNamed(*it, c.pos[1]);
    if (!ct) {
        std::string ls;
        for (const auto &x : jget(*it, "controls"))
            ls += (ls.empty() ? "" : ", ") + jstr(x, "label");
        a.fail(Failed, "no control '" + c.pos[1] + "' on this filter (" + ls + ")");
        return;
    }
    if (c.pos.size() < 3) {
        a.fail(Usage, "needs VALUE");
        return;
    }
    const std::string t = jstr(*ct, "type"), v = c.pos[2];
    Json value;
    if (t == "switch") {
        bool on = false;
        if (!parseSwitch(v, &on)) {
            a.fail(Usage, jstr(*ct, "label") + " needs on or off");
            return;
        }
        value = on;
    } else if (t == "number") {
        std::string s = v;
        const bool pct = !s.empty() && s.back() == '%';
        if (pct)
            s.pop_back();
        auto d = base::parseDouble(s);
        if (!d) {
            a.fail(Usage, jstr(*ct, "label") + " needs a number");
            return;
        }
        double x = *d;
        if (jbool(*ct, "percent") && (pct || x > 1))
            x /= 100;
        if ((ct->contains("min") && (*ct)["min"].is_number() && x < (*ct)["min"].get<double>()) || (ct->contains("max") && (*ct)["max"].is_number() && x > (*ct)["max"].get<double>())) {
            a.fail(Usage, jstr(*ct, "label") + " is " + base::formatDoubleG((*ct)["min"].get<double>(), 6) + " to " + base::formatDoubleG((*ct)["max"].get<double>(), 6));
            return;
        }
        value = x;
    } else {
        bool found = false;
        std::string ls;
        for (const auto &o : jget(*ct, "options")) {
            const std::string vs = o["value"].is_string() ? o["value"].get<std::string>() : o["value"].dump();
            if (lower(jstr(o, "label")) == lower(v) || lower(vs) == lower(v) || lower(jstr(o, "presetKey")) == lower(v)) {
                value = o["value"];
                found = true;
            }
            ls += (ls.empty() ? "" : ", ") + jstr(o, "label");
        }
        if (!found) {
            a.fail(Usage, jstr(*ct, "label") + " is one of: " + ls);
            return;
        }
    }
    a.ipc.call("dspSet", Json{{"oid", jstr(*ct, "oid")}, {"prop", jstr(*ct, "prop")}, {"value", value}});
    finishSent(a, "Done.");
}

// loom muse speaker ITEM [CHANNEL KEY=VALUE...]: distance (cm), gain (dB), invert on|off
void museSpeaker(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "speakerSetup", &it))
        return;
    if (c.pos.size() == 1) {
        if (a.o.json) {
            a.printJson(jget(*it, "speakers"));
            a.done(Ok);
            return;
        }
        a.out(a.bold("Speakers"));
        for (const auto &s : jget(*it, "speakers"))
            a.out(fitCols(sanitize(jstr(s, "name")), 16) + fitCols("Distance " + base::formatDoubleG(s["distanceCm"].get<double>(), 6) + " cm", 20)
                  + fitCols(base::formatDoubleG(s["delayMs"].get<double>(), 6) + " ms delay", 16) + fitCols("Gain " + base::formatDoubleG(s["gainDb"].get<double>(), 6) + " dB", 14) + (jbool(s, "invertPhase") ? "inverted" : ""));
        for (const auto &ct : jget(*it, "controls"))
            a.out(sanitize(jstr(ct, "label")) + "  " + (jbool(ct, "value") ? "on" : "off") + a.dim("  " + sanitize(jstr(ct, "help"))));
        a.done(Ok);
        return;
    }
    const Json *sp = nullptr;
    for (const auto &s : jget(*it, "speakers"))
        if (lower(jstr(s, "name")) == lower(c.pos[1]) || jstr(s, "oid") == c.pos[1])
            sp = &s;
    if (!sp) {
        a.fail(Failed, "no speaker '" + c.pos[1] + "'");
        return;
    }
    std::vector<Json> calls;
    for (size_t i = 2; i < c.pos.size(); ++i) {
        const size_t eq = c.pos[i].find('=');
        const std::string k = lower(c.pos[i].substr(0, eq)), v = eq == std::string::npos ? "" : c.pos[i].substr(eq + 1);
        if (k == "distance" || k == "gain") {
            const auto d = base::parseDouble(v);
            if (!d) {
                a.fail(Usage, k + " needs a number");
                return;
            }
            calls.push_back(Json{{"oid", jstr(*sp, "oid")}, {"prop", k == "distance" ? "DistanceCm" : "GainDb"}, {"value", *d}});
        } else if (k == "invert") {
            bool on = false;
            if (!parseSwitch(v, &on)) {
                a.fail(Usage, "invert needs on or off");
                return;
            }
            calls.push_back(Json{{"oid", jstr(*sp, "oid")}, {"prop", "InvertPhase"}, {"value", on}});
        } else {
            a.fail(Usage, "speaker settings: distance=CM, gain=DB, invert=on|off");
            return;
        }
    }
    for (const Json &j : calls)
        a.ipc.call("dspSet", j);
    finishSent(a, "Done.");
}

// loom muse src-rule ITEM [INPUT OUTPUT|default]: the sample rate conversion table
void museSrcRule(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "src", &it))
        return;
    const Json &rules = jget(*it, "rules");
    if (c.pos.size() == 1) {
        if (a.o.json) {
            a.printJson(rules);
            a.done(Ok);
            return;
        }
        if (rules.empty())
            a.out(a.dim("This device has no per-rate conversion table."));
        for (const auto &r : rules) {
            std::string out = "Default";
            for (const auto &o : jget(r, "options"))
                if (o["value"] == r["value"])
                    out = jstr(o, "label");
            std::string opts;
            for (const auto &o : jget(r, "options"))
                opts += (opts.empty() ? "" : " | ") + jstr(o, "label");
            a.out(fitCols(sanitize(jstr(r, "input")), 12) + "-> " + fitCols(sanitize(out), 12) + a.dim("(" + sanitize(opts) + ")"));
        }
        a.done(Ok);
        return;
    }
    if (c.pos.size() < 3) {
        a.fail(Usage, "needs INPUT OUTPUT|default");
        return;
    }
    const Json *rule = nullptr;
    for (const auto &r : rules)
        if (lower(jstr(r, "input")) == lower(c.pos[1]) || jstr(r, "oid") == c.pos[1] || lower(jstr(r, "input")) == lower(c.pos[1] + "khz"))
            rule = &r;
    if (!rule) {
        a.fail(Failed, "no rule for input rate '" + c.pos[1] + "'");
        return;
    }
    Json value;
    bool found = false;
    for (const auto &o : jget(*rule, "options")) {
        const std::string vs = o["value"].is_null() ? "default" : o["value"].dump();
        if (lower(jstr(o, "label")) == lower(c.pos[2]) || lower(vs) == lower(c.pos[2]) || lower(jstr(o, "label")) == lower(c.pos[2] + "khz")) {
            value = o["value"];
            found = true;
        }
    }
    if (!found) {
        std::string opts;
        for (const auto &o : jget(*rule, "options"))
            opts += (opts.empty() ? "" : ", ") + jstr(o, "label");
        a.fail(Usage, "OUTPUT is one of: " + opts);
        return;
    }
    a.ipc.call("dspSet", Json{{"oid", jstr(*rule, "oid")}, {"prop", "OutputSampleRate"}, {"value", value}});
    finishSent(a, "Done.");
}

// ---- headphone database ---------------------------------------------------------------------------------------------------------------

void headphoneSearch(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos[0], "headphoneEq", &it))
        return;
    Json args = Json{{"oid", jstr(*it, "subOid")}, {"query", c.pos[1]}};
    if (a.o.values.count("select"))
        args["vendor"] = a.o.value("select");
    a.ipc.call("dspHeadphoneBrowse", args);
    waitProp(a, "dspHeadphoneDb", [&a] { return !a.store.prop("dspHeadphoneDb").empty(); }, 8000, [&a, q = c.pos[1]](bool ok) {
        const Json db = a.store.prop("dspHeadphoneDb");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(db);
            a.done(Ok);
            return;
        }
        const Json &prods = jget(db, "products");
        if (prods.empty() && jget(db, "vendors").empty())
            a.out("No matches for \"" + sanitize(q) + "\".");
        for (const auto &v : jget(db, "vendors"))
            a.out(fitCols(jstr(v, "oid"), 8) + fitCols(sanitize(jstr(v, "name")), 30) + std::to_string(jint(v, "count")) + " preset(s)");
        for (const auto &p : prods) {
            a.out(fitCols(jstr(p, "oid"), 8) + sanitize(jstr(p, "vendor")) + " " + sanitize(jstr(p, "name")));
            for (const auto &pr : jget(p, "presets"))
                a.out("    " + fitCols(jstr(pr, "oid"), 8) + sanitize(jstr(pr, "author")) + "  " + sanitize(jstr(pr, "details")));
        }
        a.done(Ok);
    });
}

void headphoneStatus(ExtCtx &c)
{
    App &a = c.a;
    const Json *it = nullptr;
    if (!needItem(a, c.pos.empty() ? "headphoneEq" : c.pos[0], "headphoneEq", &it))
        return;
    if (a.o.json) {
        a.printJson(*it);
        a.done(Ok);
        return;
    }
    a.out(a.bold("Headphone EQ") + "  " + sanitize(jstr(*it, "loadStatus")) + a.dim("  " + std::to_string(jint(*it, "vendorCount")) + " manufacturers"));
    if (!jstr(*it, "loadErrorText").empty())
        a.out(sanitize(jstr(*it, "loadErrorText")));
    if (jget(*it, "selected").is_object()) {
        const Json &s = (*it)["selected"];
        a.out("Selected  " + sanitize(jstr(s, "vendor")) + " " + sanitize(jstr(s, "product")) + "  preset by " + sanitize(jstr(s, "author")));
        if (jbool(*it, "hasUpdate"))
            a.out("There's an updated version of this preset.");
    }
    if (!jstr(*it, "customUrl").empty())
        a.out("Custom repo  " + sanitize(jstr(*it, "customUrl")));
    a.done(Ok);
}

} // namespace

void extMuse(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"muse", "eq", "FILTER[:OPERATION]", "Show a parametric EQ: pre-gain, the bands and the frequency response graph (a Procedural EQ operation as PEQ:N).", "MU-52 MU-54 MU-55 MU-58 MU-65", 1, eqShow},
        {"muse", "eq-band", "FILTER[:OPERATION] add [TYPE] [frequency=HZ] [gain=DB] [q=Q] [slope=DB_PER_OCTAVE] | set N KEY=VALUE... | enable N | disable N | remove N --yes", "Add, change, enable, disable or remove an equalizer band (Peak/dip, Low shelf, High shelf, Low pass, High pass, Band pass, Band stop).", "MU-55 MU-56 MU-57 MU-58 MU-65", 3, eqBand},
        {"muse", "eq-gain", "FILTER[:OPERATION] DB", "Pre-gain of a parametric EQ (-12 to 12 dB).", "MU-54", 2, eqGain},
        {"muse", "eq-zoom", "FILTER[:OPERATION] MIN MAX | default", "The dB range of the EQ graph.", "MU-53", 2, eqZoom},
        {"muse", "eq-preset", "FILTER[:OPERATION] load|save|rename|delete|reset [NAME] [NEW_NAME]", "Save/load EQ: load a saved EQ preset, save the bands as one, rename, delete or reset.", "MU-59", 2, eqPreset},
        {"muse", "peq", "FILTER", "List the operations of a Procedural EQ with their parameters and channels.", "MU-61 MU-65 MU-66 MU-67 MU-69 MU-70 MU-71 MU-72", 1, peqShow},
        {"muse", "peq-add", "FILTER TYPE", "Add an operation (Parametric equalizer, Generic IIR filter, Mix, Mute channels, Volume, Delay, Invert phase).", "MU-62", 2, peqAdd},
        {"muse", "peq-op", "FILTER OPERATION enable|disable|remove|up|down", "Enable, disable, remove or move a Procedural EQ operation.", "MU-63 MU-64", 3, peqOp},
        {"muse", "peq-set", "FILTER OPERATION KEY=VALUE...", "Change an operation: A1 A2 B0 B1 B2 (Generic IIR), gain=DB (Volume), delay.CHANNEL=MS, channel.NAME=on|off (Apply to channels), mix.N.gain|invert|input|output=....", "MU-66 MU-67 MU-69 MU-70 MU-71", 3, peqSet},
        {"muse", "peq-mix", "FILTER OPERATION add INPUT OUTPUT [GAIN_DB] | remove N", "Add or remove a mixing rule of a Mix operation.", "MU-67 MU-68", 3, peqMix},
        {"muse", "control", "FILTER [LABEL [VALUE]]", "Show the controls of a filter, or change one (Audeze preset, Mix, Filter; Radiance measurement and target curve; crossfeed; Show all channels; ...).", "MU-72 MU-82 MU-83 MU-84 MU-85 MU-86", 1, museControl},
        {"muse", "speaker", "FILTER [CHANNEL distance=CM gain=DB invert=on|off]", "Show the speaker setup, or change one speaker's distance, gain and phase.", "MU-43 MU-44 MU-45", 1, museSpeaker},
        {"muse", "src-rule", "FILTER [INPUT OUTPUT|default]", "Show the sample rate conversion table, or choose the output rate of an input rate.", "MU-86", 1, museSrcRule},
        {"muse", "headphone-search", "FILTER TEXT [--select VENDOR_ID]", "Search the headphone database by model name or manufacturer.", "MU-75", 2, headphoneSearch},
        {"muse", "headphone-status", "[FILTER]", "Headphone EQ's load status, errors, the selected preset and the custom repository.", "MU-80", 0, headphoneStatus},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
