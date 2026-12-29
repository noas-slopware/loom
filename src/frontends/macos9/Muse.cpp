#include "Muse.h"

#include "App.h"
#include "FormRows.h"
#include "Files.h"
#include "Sheets.h"
#include "Text.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace loom::macos9 {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using RowKind = FormRow::Kind;

namespace {

const int kListWidth = 180;

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
void setValue(const std::string &oid, const std::string &prop, const Json &value) { call("dspSet", Json{{"oid", oid}, {"prop", prop}, {"value", value}}); }
const Json &dsp() { return Backend::get().prop("zoneDsp"); }
std::string named(const Json &j, const char *otherwise) { return jstr(j, "name").empty() ? otherwise : jstr(j, "name"); }

// ---- the parametric equalizer

struct BandType {
    const char *id, *label, *help;
    bool gain, q;
};
// In the order of Roon's type picker, with its descriptions.
const BandType kTypes[] = {
    {"equalize_frequency", "Peak/dip", "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters.", true, true},
    {"high_shelf", "High shelf", "Adjust the loudness of high frequencies, without adjusting lower frequencies.", true, true},
    {"low_shelf", "Low shelf", "Adjust the loudness of low frequencies, without adjusting higher frequencies.", true, true},
    {"high_pass", "High pass", "Preserve high frequencies and attenuate low frequencies.", false, false},
    {"low_pass", "Low pass", "Preserve low frequencies and attenuate high frequencies.", false, false},
    {"band_pass", "Band pass", "Preserve a segment of the frequency range while attenuating higher and lower frequencies.", false, true},
    {"band_stop", "Band stop", "Severely attenuate part of the frequency range, without affecting higher or lower frequencies. Steep band-stop filters are sometimes referred to as \"notch\" filters.", false, true},
};

int typeIndex(const std::string &id)
{
    for (size_t i = 0; i < std::size(kTypes); ++i)
        if (id == kTypes[i].id)
            return int(i);
    return 0;
}

const double kLowest = 20, kHighest = 22000;

// What a band does to each frequency, as |b0 + b1 z + b2 z²| / |a0 + a1 z + a2 z²| (the Audio EQ Cookbook).
struct Curve {
    double order = 0, f0 = 0;   // the passes: Butterworth
    bool low = false;
    double a0 = 1, a1 = 0, a2 = 0, b0 = 1, b1 = 0, b2 = 0;

    explicit Curve(const Json &band)
    {
        const std::string type = jstr(band, "type");
        f0 = std::clamp(jdouble(band, "frequency"), kLowest, kHighest);
        if (type == "low_pass" || type == "high_pass") {
            order = std::clamp(jint(band, "order"), 1, 6);
            low = type == "low_pass";
            return;
        }
        const double w0 = 2 * std::numbers::pi * f0 / 96000, c = std::cos(w0), alpha = std::sin(w0) / (2 * std::max(0.01, jdouble(band, "q")));
        const double A = std::pow(10, jdouble(band, "gainDb") / 40), beta = 2 * std::sqrt(A) * alpha;
        a1 = b1 = -2 * c;
        a0 = 1 + alpha;
        a2 = 1 - alpha;
        if (type == "band_stop") {
            b2 = 1;
        } else if (type == "band_pass") {
            b0 = alpha;
            b1 = 0;
            b2 = -alpha;
        } else if (type == "low_shelf" || type == "high_shelf") {
            const double s = type == "low_shelf" ? 1 : -1;   // the one is the other with the sign of the cosine turned
            b0 = A * ((A + 1) - s * (A - 1) * c + beta);
            b1 = s * 2 * A * ((A - 1) - s * (A + 1) * c);
            b2 = A * ((A + 1) - s * (A - 1) * c - beta);
            a0 = (A + 1) + s * (A - 1) * c + beta;
            a1 = s * -2 * ((A - 1) + s * (A + 1) * c);
            a2 = (A + 1) + s * (A - 1) * c - beta;
        } else {
            b0 = 1 + alpha * A;
            b2 = 1 - alpha * A;
            a0 = 1 + alpha / A;
            a2 = 1 - alpha / A;
        }
    }
    double at(double f) const
    {
        if (order > 0)
            return -10 * std::log10(1 + std::pow(low ? f / f0 : f0 / f, 2 * order));
        const double w = 2 * std::numbers::pi * f / 96000, c = std::cos(w), s = std::sin(w), c2 = 2 * c * c - 1, s2 = 2 * s * c;
        const double nr = b0 + b1 * c + b2 * c2, ni = b1 * s + b2 * s2, dr = a0 + a1 * c + a2 * c2, di = a1 * s + a2 * s2;
        return 10 * std::log10(std::max(1e-12, (nr * nr + ni * ni) / std::max(1e-12, dr * dr + di * di)));
    }
};

struct Graph {
    Rect r;
    double least, most;

    Graph(const Rect &all, const Json &spec) : r(rect(all.left + 26, all.top + 1, all.right - 1, all.bottom - 13))
    {
        double loudest = 0;
        for (const Json &b : asArray(jget(spec, "bands")))
            if (jbool(b, "enabled"))
                loudest = std::max(loudest, std::abs(jdouble(b, "gainDb")));
        most = loudest > 10 ? 24 : 12;
        least = -most;
        if (jget(spec, "yMinDb").is_number() && jget(spec, "yMaxDb").is_number() && jdouble(spec, "yMaxDb") - jdouble(spec, "yMinDb") >= 2) {
            least = jdouble(spec, "yMinDb");
            most = jdouble(spec, "yMaxDb");
        }
    }
    int x(double f) const { return r.left + int(widthOf(r) * std::log(std::clamp(f, kLowest, kHighest) / kLowest) / std::log(kHighest / kLowest)); }
    int y(double db) const { return r.bottom - 1 - int((heightOf(r) - 1) * (std::clamp(db, least, most) - least) / (most - least)); }
    double frequency(int h) const { return std::clamp(kLowest * std::pow(kHighest / kLowest, double(h - r.left) / widthOf(r)), kLowest, kHighest); }
    double gain(int v) const { return std::clamp(least + (most - least) * (r.bottom - 1 - v) / (heightOf(r) - 1), least, most); }
    Point dot(const Json &band) const { return {short(y(kTypes[typeIndex(jstr(band, "type"))].gain ? jdouble(band, "gainDb") : 0)), short(x(jdouble(band, "frequency")))}; }

    void paint(const Json &spec) const
    {
        const Rect frame = inset(r, -1, -1);
        NormalizeThemeDrawingState();
        EraseRect(&r);
        const RGBColor grid = {0xDDDD, 0xDDDD, 0xDDDD}, text = {0x5555, 0x5555, 0x5555}, line = {0x3333, 0x3333, 0x9999};
        const Clip clip(rect(r.left - 26, r.top - 1, r.right + 1, r.bottom + 13));
        for (const auto &[f, name] : {std::pair{50.0, "50"}, {100.0, "100"}, {200.0, "200"}, {500.0, "500"}, {1000.0, "1k"}, {2000.0, "2k"}, {5000.0, "5k"}, {10000.0, "10k"}}) {
            RGBForeColor(&grid);
            MoveTo(short(x(f)), r.top);
            LineTo(short(x(f)), short(r.bottom - 1));
        }
        const double step = most - least > 30 ? 12 : 6;
        for (double db = std::ceil(least / step) * step; db <= most; db += step) {
            RGBForeColor(&grid);
            MoveTo(r.left, short(y(db)));
            LineTo(short(r.right - 1), short(y(db)));
        }
        ForeColor(blackColor);
        FrameRect(&frame);
        SetThemeBackground(kThemeBrushDialogBackgroundActive, 32, true);
        RGBForeColor(&text);
        for (const auto &[f, name] : {std::pair{100.0, "100"}, {1000.0, "1k"}, {10000.0, "10k"}})
            drawText(name, box(x(f) - 20, r.bottom + 1, 40, 12), kThemeSmallSystemFont, teCenter);
        for (double db = std::ceil(least / step) * step; db <= most; db += step)
            drawText(std::format("{:+.0f}", db), box(r.left - 27, std::clamp(y(db) - 6, r.top - 1, r.bottom - 11), 23, 12), kThemeSmallSystemFont, teFlushRight);
        std::vector<Curve> curves;
        for (const Json &b : asArray(jget(spec, "bands")))
            if (jbool(b, "enabled"))
                curves.emplace_back(b);
        const Clip in(r);
        RGBForeColor(&line);
        PenSize(1, 2);
        for (int h = r.left; h < r.right + 3; h += 3) {
            double db = jdouble(spec, "gainDb");
            for (const Curve &c : curves)
                db += c.at(frequency(h));
            h == r.left ? MoveTo(short(h), short(y(db))) : LineTo(short(h), short(y(db)));
        }
        PenNormal();
        int n = 0;
        for (const Json &b : asArray(jget(spec, "bands"))) {
            const Point p = dot(b);
            const Rect o = box(p.h - 6, p.v - 6, 13, 13);
            ForeColor(whiteColor);
            PaintOval(&o);
            RGBForeColor(jbool(b, "enabled") ? &line : &text);
            FrameOval(&o);
            drawText(std::to_string(++n), o, kThemeSmallSystemFont, teCenter);
        }
        ForeColor(blackColor);
    }
};

void sendSpec(const std::string &oid, Json spec)
{
    spec["gainDb"] = std::clamp(jdouble(spec, "gainDb"), -12.0, 12.0);   // Roon's limits
    for (Json &b : spec["bands"]) {
        b["frequency"] = std::clamp(jdouble(b, "frequency"), kLowest, kHighest);
        // Only what the type has; one that was made another type starts from Roon's values.
        const BandType &t = kTypes[typeIndex(jstr(b, "type"))];
        b["gainDb"] = t.gain ? Json(std::clamp(jdouble(b, "gainDb"), -24.0, 24.0)) : Json();
        b["q"] = t.q ? Json(jget(b, "q").is_number() ? std::clamp(jdouble(b, "q"), 0.01, 100.0) : 1.0) : Json();
        b["order"] = t.q ? Json() : Json(std::clamp(jint(b, "order"), 1, 6));
    }
    call("dspSetSpec", Json{{"oid", oid}, {"spec", std::move(spec)}, {"apply", true}});
}

void addSpec(std::vector<FormRow> &rows, const std::string &oid, const Json &given)
{
    Json spec = given;
    if (!jget(spec, "bands").is_array())
        spec["bands"] = Json::array();
    const auto shown = std::make_shared<Json>(spec);
    rows.push_back({.kind = RowKind::Picture, .id = "graph" + oid, .height = 150, .paint = [shown](const Rect &r) { Graph(r, *shown).paint(*shown); },
                    .press = [shown, oid](const Rect &r, Point p, const std::function<void()> &redraw) {
                        // A band's number can be dragged: to the side its frequency, up and down its gain.
                        Json &bands = (*shown)["bands"];
                        const Graph g(r, *shown);
                        int at = -1;
                        for (size_t i = 0; i < bands.size(); ++i)
                            if (const Point d = g.dot(bands[i]); std::abs(d.h - p.h) < 9 && std::abs(d.v - p.v) < 9)
                                at = int(i);
                        if (at < 0)
                            return;
                        Json &b = bands[size_t(at)];
                        Point last = p;
                        bool moved = false;
                        while (StillDown()) {
                            GetMouse(&p);
                            if (p.h == last.h && p.v == last.v)
                                continue;
                            last = p;
                            moved = true;
                            b["frequency"] = std::round(g.frequency(p.h));
                            if (kTypes[typeIndex(jstr(b, "type"))].gain)
                                b["gainDb"] = std::round(g.gain(p.v) * 10) / 10;
                            redraw();
                        }
                        if (moved)
                            sendSpec(oid, *shown);
                    }});
    // What the graph shows, up and down: a part of the settings, so other clients show the same.
    const Graph now(rect(0, 0, 100, 100), spec);
    const double span = now.most - now.least;
    const auto range = [oid, spec](double to) {
        return [oid, spec, to] {
            Json s = spec;
            s["yMaxDb"] = to;
            s["yMinDb"] = -to;
            sendSpec(oid, s);
        };
    };
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Zoom In", range(std::max(3.0, span / 4)), span > 6}, {"Zoom Out", range(std::min(48.0, span)), span < 96}}});
    rows.push_back(number("pre" + oid, "Pre-gain", jdouble(spec, "gainDb"), -12, 12, "dB", [oid, spec](double v) {
        Json s = spec;
        s["gainDb"] = v;
        sendSpec(oid, s);
    }));
    std::vector<std::string> types;
    for (const BandType &t : kTypes)
        types.emplace_back(t.label);
    for (size_t i = 0; i < spec["bands"].size(); ++i) {
        const Json &b = spec["bands"][i];
        const std::string id = oid + "." + std::to_string(i);
        const int type = typeIndex(jstr(b, "type"));
        const auto edit = [oid, spec, i](const char *key, const Json &v) {
            Json s = spec;
            s["bands"][i][key] = v;
            sendSpec(oid, s);
        };
        rows.push_back(head("Band " + std::to_string(i + 1)));
        rows.push_back(check("Enabled", jbool(b, "enabled"), [edit](bool on) { edit("enabled", on); }));
        rows.push_back({.kind = RowKind::Choice, .id = "type" + id, .label = "Type", .help = kTypes[type].help, .options = types, .current = type, .chosen = [edit](int t) { edit("type", kTypes[t].id); }});
        rows.push_back(number("f" + id, "Frequency", jdouble(b, "frequency"), kLowest, kHighest, "Hz", [edit](double v) { edit("frequency", v); }));
        if (kTypes[type].gain)
            rows.push_back(number("g" + id, "Gain", jdouble(b, "gainDb"), -24, 24, "dB", [edit](double v) { edit("gainDb", v); }));
        if (kTypes[type].q)
            rows.push_back(number("q" + id, "Q", jdouble(b, "q"), 0.01, 100, "", [edit](double v) { edit("q", v); }));
        else
            rows.push_back({.kind = RowKind::Choice, .id = "o" + id, .label = "Slope", .options = {"6 dB/octave", "12 dB/octave", "18 dB/octave", "24 dB/octave", "30 dB/octave", "36 dB/octave"},
                            .current = std::clamp(jint(b, "order"), 1, 6) - 1, .chosen = [edit](int o) { edit("order", o + 1); }});
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Remove Band…", [oid, spec, i] {
                                                               ask("Are you sure you want to remove this band?", "All changes to this band will be lost.", {{"Cancel"}, {"Remove", [oid, spec, i] {
                                                                   Json s = spec;
                                                                   s["bands"].erase(i);
                                                                   sendSpec(oid, s);
                                                               }}});
                                                           }}}});
    }
    if (spec["bands"].empty())
        rows.push_back(note("Click Add Band to add a band."));
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Add Band", {}, true, [oid, spec] {
                                                           Entries out;
                                                           for (const BandType &t : kTypes)
                                                               out.push_back({.text = t.label, .run = [oid, spec, &t] {
                                                                                  Json s = spec;
                                                                                  s["bands"].push_back(Json{{"type", t.id}, {"frequency", 1000}, {"gainDb", t.gain ? Json(0) : Json()}, {"q", t.q ? Json(1) : Json()}, {"order", t.q ? Json() : Json(1)}, {"enabled", true}});
                                                                                  sendSpec(oid, s);
                                                                              }});
                                                           return out;
                                                       }}}});
}

// ---- what a filter's controls are

void addControl(std::vector<FormRow> &rows, const Json &c)
{
    const std::string oid = jstr(c, "oid"), prop = jstr(c, "prop"), type = jstr(c, "type");
    if (!jstr(c, "section").empty())
        rows.push_back(head(jstr(c, "section"), jstr(c, "sectionHelp")));
    FormRow row{.id = oid + prop, .label = jstr(c, "label"), .help = jstr(c, "help")};
    row.enabled = !jget(c, "sensitive").is_boolean() || jbool(c, "sensitive");
    if (type == "switch") {
        row.kind = RowKind::Check;
        row.on = jbool(c, "value");
        row.toggled = [oid, prop](bool on) { setValue(oid, prop, on); };
    } else if (type == "number") {
        const double by = jbool(c, "percent") ? 100 : 1;
        row.kind = by > 1 ? RowKind::Slide : RowKind::Number;
        row.value = jdouble(c, "value") * by;
        row.least = jdouble(c, "min") * by;
        row.most = jdouble(c, "max") * by;
        row.step = by > 1 ? 1 : jdouble(c, "step");
        row.unit = by > 1 ? "%" : jstr(c, "unit");
        if (const std::string twice = " (" + row.unit + ")"; row.label.ends_with(twice))
            row.label.resize(row.label.size() - twice.size());   // it is behind the field
        if (const std::string range = jstr(c, "rangeHint"); !range.empty())
            row.help += (row.help.empty() ? "" : "\n") + range;
        if (!jstr(c, "minLabel").empty())
            row.label += " (" + jstr(c, "minLabel") + " to " + jstr(c, "maxLabel") + ")";
        row.set = [oid, prop, by](double v) { setValue(oid, prop, v / by); };
    } else if (type == "choice") {
        row.kind = RowKind::Choice;
        Json values = Json::array();
        std::string series;
        for (const Json &o : asArray(jget(c, "options"))) {
            if (const std::string s = jstr(o, "series"); !s.empty() && s != series) {
                series = s;
                row.options.push_back("\t" + s);   // a title among them
                values.push_back(nullptr);
            }
            if (jget(o, "value") == jget(c, "value"))
                row.current = int(row.options.size());
            row.options.push_back(jstr(o, "label"));
            values.push_back(jget(o, "value"));
        }
        row.chosen = [oid, prop, values](int i) { setValue(oid, prop, values[size_t(i)]); };
    } else {
        return;
    }
    rows.push_back(std::move(row));
}

void mixingRule(const std::string &sub, const Json &channels)
{
    struct Rule {
        Json from, to;
        double gain = 0;
    };
    const auto st = std::make_shared<Rule>(channels[0], channels[0]);
    std::vector<Option> all;
    for (const Json &c : channels)
        all.push_back({jstr(c, "name"), c});
    showForm("Add Mixing Rule", 380, 160, {}, [st, all](FormDialog &d) {
        const auto pick = [st, &d](Json Rule::*which) {
            return [st, &d, which](const Json &v) {
                (*st).*which = v;
                d.redo();
            };
        };
        return std::vector<FormRow>{choice("from", "Input channel", all, st->from, pick(&Rule::from)), choice("to", "Output channel", all, st->to, pick(&Rule::to)),
                     number("gain", "Gain", st->gain, 0, 0, "dB", [st](double v) { st->gain = v; })};
    }, [st, sub](FormDialog &d) {
        d.button("Add", [st, sub] {
            const auto channel = [](const Json &c) { return Json{{"name", jstr(c, "name")}, {"channel", jget(c, "channel")}}; };
            call("dspRemixAddRule", Json{{"oid", sub}, {"input", channel(st->from)}, {"output", channel(st->to)}, {"gainDb", st->gain}});
            return true;
        });
        d.cancelButton();
    });
}

// One step of a procedural equalizer.
void addOperation(std::vector<FormRow> &rows, const std::string &peq, const Json &op, bool allChannels, size_t at, size_t count)
{
    static const std::pair<const char *, const char *> names[] = {{"parametricEq", "Parametric equalizer"}, {"sos", "Generic IIR filter"}, {"mute", "Mute channels"}, {"gain", "Volume"},
                                                                  {"delay", "Delay"}, {"remix", "Mix"}, {"invertPhase", "Invert phase"}};
    const std::string kind = jstr(op, "kind"), oid = jstr(op, "oid"), sub = jstr(op, "subOid").empty() ? oid : jstr(op, "subOid");
    const auto name = std::find_if(std::begin(names), std::end(names), [&](const auto &n) { return kind == n.first; });
    rows.push_back(head(std::to_string(at + 1) + ". " + (name == std::end(names) ? "Unknown filter" : name->second)));
    rows.push_back(check("Enabled", jbool(op, "enabled"), [oid](bool on) { setValue(oid, "IsEnabled", on); }));
    if (kind == "parametricEq") {
        addSpec(rows, sub, jget(op, "spec"));
    } else if (kind == "sos") {
        for (const char *k : {"A1", "A2", "B0", "B1", "B2"})
            rows.push_back(number(sub + k, k, jdouble(op, k), 0, 0, "", [sub, k](double v) { setValue(sub, k, v); }));
    } else if (kind == "gain") {
        rows.push_back(number(oid + "gain", "Volume", jdouble(op, "gainDb"), 0, 0, "dB", [sub](double v) { setValue(sub, "GainDb", v); }));
    } else if (kind == "delay") {
        for (const Json &r : asArray(jget(op, "rules")))
            if (allChannels || !jbool(r, "hidden"))
                rows.push_back(number(jstr(r, "oid"), jstr(r, "name"), jdouble(r, "delayMs"), 0, 0, "ms", [o = jstr(r, "oid")](double v) { setValue(o, "DelayMs", v); }));
    } else if (kind == "remix") {
        const Json channels = asArray(jget(op, "allChannels"));
        std::vector<std::string> list;
        for (const Json &c : channels)
            list.push_back(jstr(c, "name"));
        for (const Json &r : asArray(jget(op, "rules"))) {
            const std::string o = jstr(r, "oid");
            const auto side = [&](const char *label, const char *key, const char *prop) {
                const int now = int(std::find(list.begin(), list.end(), jstr(r, key)) - list.begin());
                rows.push_back({.kind = RowKind::Choice, .id = o + prop, .label = label, .options = list, .current = now < int(list.size()) ? now : -1, .chosen = [o, prop, channels](int i) {
                                    const Json &c = channels[size_t(i)];
                                    setValue(o, prop, Json{{"name", jstr(c, "name")}, {"channel", jget(c, "channel")}});
                                }});
            };
            side("From", "input", "InputChannel");
            side("To", "output", "OutputChannel");
            rows.push_back(number(o + "gain", "Gain", jdouble(r, "gainDb"), 0, 0, "dB", [o](double v) { setValue(o, "GainDb", v); }));
            rows.push_back(check("Invert phase", jbool(r, "invertPhase"), [o](bool on) { setValue(o, "InvertPhase", on); }));
            rows.push_back({.kind = RowKind::Buttons, .actions = {{"Remove Rule", [sub, o] { call("dspRemixRemoveRule", Json{{"oid", sub}, {"rule", o}}); }}}});
        }
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Add Mixing Rule…", [sub, channels] { mixingRule(sub, channels); }, !channels.empty()}}});
    }
    bool first = true;
    for (const Json &c : asArray(jget(op, "channels")))
        if (allChannels || !jbool(c, "hidden")) {
            if (std::exchange(first, false))
                rows.push_back(note("Apply to channels:"));
            rows.push_back(check(jstr(c, "name").empty() ? "Channel " + std::to_string(jint(c, "channel")) : jstr(c, "name"), jbool(c, "enabled"), [o = jstr(c, "oid")](bool on) { setValue(o, "IsEnabled", on); }));
        }
    const auto move = [peq, oid](const char *dir) { return [peq, oid, dir] { call("dspPeqMoveFilter", Json{{"oid", peq}, {"filter", oid}, {"dir", dir}}); }; };
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Move Up", move("up"), at > 0}, {"Move Down", move("down"), at + 1 < count},
                                                       {"Remove", [peq, oid] { call("dspPeqRemoveFilter", Json{{"oid", peq}, {"filter", oid}}); }}}});
}

// Load, save, rename and delete, for the chain's presets and the equalizer's.
Entries presetMenu(const Json &presets, std::function<void(const std::string &oid, const std::string &name)> load, std::function<void(const std::string &)> save, const char *rename, const char *remove)
{
    Entries out, names, gone;
    // Asks first when another preset is called so already.
    const auto named = [all = asArray(presets)](const std::string &n, const std::string &but, const std::function<void()> &then) {
        const std::string low = base::toLowerAscii(n);
        if (std::none_of(all.begin(), all.end(), [&](const Json &p) { return jstr(p, "oid") != but && base::toLowerAscii(jstr(p, "name")) == low; }))
            return then();
        ask("There is already a preset with this name.", "Are you sure you want to replace it?", {{"Cancel"}, {"Replace", then}});
    };
    for (const Json &p : asArray(presets)) {
        const std::string oid = jstr(p, "oid"), name = jstr(p, "name");
        out.push_back({.text = name, .run = [load, oid, name] { load(oid, name); }});
        names.push_back({.text = name, .run = [oid, name, rename, named] {
                             askText("Rename Preset", "Name:", name, "Rename", [oid, rename, named](const std::string &n) { named(n, oid, [oid, rename, n] { call(rename, Json{{"oid", oid}, {"name", n}}); }); });
                         }});
        gone.push_back({.text = name, .run = [oid, name, remove] {
                            ask("Delete the preset \"" + name + "\"?", "You can't undo this.", {{"Cancel"}, {"Delete", [oid, remove] { call(remove, Json{{"oid", oid}}); }}});
                        }});
    }
    if (!out.empty())
        out.push_back(line());
    out.push_back({.text = "Save as Preset…", .run = [save, named] { askText("Save Preset", "Name:", "", "Save", [save, named](const std::string &n) { named(n, "", [save, n] { save(n); }); }); }});
    out.push_back({.text = "Rename", .enabled = !names.empty(), .sub = names});
    out.push_back({.text = "Delete", .enabled = !gone.empty(), .sub = gone});
    return out;
}

struct Pick {
    std::string name, note, oid;
};

// Hundreds of them: a list to look through, not a menu.
void pickOne(const std::string &title, const std::string &none, std::vector<Pick> from, std::function<void(const std::string &oid)> chosen)
{
    std::stable_sort(from.begin(), from.end(), [](const Pick &a, const Pick &b) { return base::toLowerAscii(a.name) < base::toLowerAscii(b.name); });
    const auto all = std::make_shared<const std::vector<Pick>>(std::move(from));
    const auto shown = std::make_shared<std::vector<std::string>>();
    auto d = std::make_unique<Dialog>(title, 320, 300);
    Dialog *raw = d.get();
    auto *label = raw->add<Label>(kThemeSystemFont, teFlushRight);
    label->set("Find:");
    auto *find = raw->add<TextField>();
    auto *list = raw->add<CheckList>();
    list->empty = none;
    list->picked = [](int) {};   // the line that is chosen is seen
    raw->button("Choose", [=] {
        const int i = list->current();
        if (i < 0 || size_t(i) >= shown->size())
            return false;
        chosen((*shown)[size_t(i)]);
        return true;
    });
    raw->cancelButton();
    raw->framed = {list};
    raw->arrange = [=](Rect r) {
        label->place(rect(r.left, r.top + 2, r.left + 40, r.top + 18));
        find->place(rect(r.left + 46, r.top, r.right, r.top + 22));
        list->place(rect(r.left, r.top + 32, r.right, r.bottom));
    };
    const auto fill = [=] {
        const std::string q = base::toLowerAscii(base::trimmed(find->text()));
        std::vector<CheckList::Line> lines;
        shown->clear();
        for (const Pick &p : *all)
            if (q.empty() || base::toLowerAscii(p.name).find(q) != std::string::npos) {
                lines.push_back({p.name, p.note, -1});
                shown->push_back(p.oid);
            }
        list->set(std::move(lines));
        list->setCurrent(0);
        list->scrollTo(0);
        raw->enableDefault(!shown->empty());
    };
    find->changed = fill;
    fill();
    App::get().show(std::move(d));
    raw->focus(find);
}

} // namespace

MuseWindow::MuseWindow(const Rect &where) : Window(Kind::Document, "MUSE", where)
{
    minWidth = 520;
    minHeight = 260;
    m_list = add<CheckList>();
    m_list->picked = [this](int i) {
        const std::string now = i > 0 && size_t(i) <= m_items.size() ? m_items[size_t(i) - 1] : std::string();
        if (now == m_shown)
            return;
        m_form->commit();
        m_shown = now;
        m_product = -1;
        m_form->restart();
        refresh();
        for (const Json &it : asArray(jget(dsp(), "items")))
            if (jstr(it, "oid") == now && jstr(it, "kind") == "headphoneEq")
                call("dspHeadphoneLoad", Json{{"oid", jstr(it, "subOid")}});
    };
    m_list->toggle = [this](int i) {
        if (i > 0 && size_t(i) <= m_items.size())
            for (const Json &it : asArray(jget(dsp(), "items")))
                if (jstr(it, "oid") == m_items[size_t(i) - 1])
                    call("setDspItemEnabled", Json{{"oid", jstr(it, "oid")}, {"on", !jbool(it, "enabled")}});
    };
    m_add = add<Button>("Add Filter", [this] { addFilter(); });
    m_add->help = "Adds another step to the sound of this zone.";
    m_form = add<Form>();
    focus(m_list);
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) {
        for (const char *p : {"zoneDsp", "dspUploadResult", "dspHeadphoneDb", "currentZone", "signalPath"})
            if (names.contains(p)) {
                refresh();
                break;
            }
    });
    call("loadZoneDsp");
    refresh();
}

void MuseWindow::refresh()
{
    const Json &d = dsp(), &config = jget(d, "config");
    const bool there = jbool(d, "supported") && !jbool(d, "loading") && config.is_object();
    std::vector<CheckList::Line> lines = {{jstr(App::get().zone(), "name").empty() ? "No Zone" : jstr(App::get().zone(), "name"), "", -1}};
    const std::vector<std::string> before = std::exchange(m_items, {});
    Json shown;
    if (there)
        for (const char *group : {"before", "items", "after"})
            for (const Json &it : asArray(jget(d, "items")))
                if (jstr(it, "group") == group) {
                    m_items.push_back(jstr(it, "oid"));
                    lines.push_back({jstr(it, "title").empty() ? "Unknown filter" : jstr(it, "title"), "", jbool(it, "enabled") ? 1 : 0, jbool(it, "canToggle")});
                    if (m_items.back() == m_shown)
                        shown = it;
                }
    if (!shown.is_object())
        m_shown.clear();
    m_list->set(std::move(lines));
    m_list->setCurrent(shown.is_object() ? int(std::find(m_items.begin(), m_items.end(), m_shown) - m_items.begin()) + 1 : 0);
    m_add->enable(there && !asArray(jget(config, "addTypes")).empty());
    if (there)
        m_form->set(shown.is_object() ? filter(shown) : general());
    else
        m_form->set({note(jbool(d, "loading") ? "Loading…" : jstr(App::get().zone(), "id").empty() ? "No zone selected." : "MUSE is not available for this zone.")});
    if (!there || m_adding.empty())
        return;
    if (m_adding != jstr(App::get().zone(), "id"))
        m_adding.clear();
    else if (m_items.size() > before.size())
        for (size_t i = 0; i < m_items.size(); ++i)
            if (std::find(before.begin(), before.end(), m_items[i]) == before.end()) {
                m_adding.clear();
                m_list->picked(int(i) + 1);
                return;
            }
}

void MuseWindow::addFilter()
{
    Entries types;
    for (const Json &t : asArray(jget(jget(dsp(), "config"), "addTypes")))
        types.push_back({.text = jstr(t, "label").empty() ? "Unknown filter" : jstr(t, "label"), .run = [this, v = jstr(t, "value")] {
            m_adding = jstr(App::get().zone(), "id");
            call("dspAddItem", Json{{"type", v}});
        }});
    const Port in(port());
    Point at = {m_add->frame.top, m_add->frame.left};
    LocalToGlobal(&at);
    popUpMenu(at, types);
}

std::vector<FormRow> MuseWindow::general() const
{
    const Json &d = dsp(), &c = jget(d, "config");
    std::vector<FormRow> rows;
    if (const Json ends = asArray(jget(d, "endpoints")); ends.size() > 1) {
        FormRow which{.kind = RowKind::Choice, .id = "endpoint", .label = "Grouped zone"};
        Json oids = Json::array();
        for (const Json &e : ends) {
            if (jstr(e, "oid") == jstr(d, "endpoint")) {
                which.current = int(oids.size());
                which.help = jstr(e, "device");
            }
            oids.push_back(jstr(e, "oid"));
            which.options.push_back(named(e, "Unnamed"));
        }
        which.chosen = [oids](int i) { call("dspSelectEndpoint", Json{{"oid", oids[size_t(i)]}}); };
        const std::string name = which.current >= 0 ? jstr(ends[size_t(which.current)], "name") : "";
        rows.push_back(std::move(which));
        rows.push_back({.kind = RowKind::Text, .id = "name", .label = "Name", .text = name, .entered = [oid = jstr(d, "endpoint")](const std::string &n) { call("dspRenameEndpoint", Json{{"oid", oid}, {"name", base::trimmed(n)}}); }});
    }
    rows.push_back(check("Enable MUSE", jbool(c, "isEnabled"), [](bool on) { call("setDspEnabled", Json{{"on", on}}); }));
    if (jbool(c, "canBypass") || jbool(c, "canRestore"))
        rows.push_back(check("Bypass all filters", jbool(c, "isBypass"), [](bool on) { call(on ? "dspBypass" : "dspRestore"); }));
    rows.push_back(check("Automatically apply settings", jbool(c, "autoApply"), [](bool on) { call("dspSetAutoApply", Json{{"on", on}}); }));
    if (jbool(c, "isApplyPending"))
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Apply Changes", [] { call("dspApply"); }}}});
    rows.push_back(head("Preset"));
    const Json &active = jget(c, "activePreset");
    const bool changed = jbool(c, "activePresetIsModified");
    rows.push_back(note(jstr(active, "name").empty() ? "No preset set." : jstr(active, "name") + (changed ? " (modified)" : "")));
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Presets", {}, true, [changed, some = !jstr(active, "name").empty()] {
                                                            return presetMenu(jget(jget(dsp(), "config"), "presets"), [changed, some](const std::string &oid, const std::string &name) {
                                                                if (some && !changed)   // nothing would be lost
                                                                    return call("loadDspPreset", Json{{"oid", oid}});
                                                                ask("Load the preset \"" + name + "\"?", "This will replace the configuration for MUSE with the selected preset. It cannot be undone.",
                                                                    {{"Cancel"}, {"Load", [oid] { call("loadDspPreset", Json{{"oid", oid}}); }}});
                                                            }, [](const std::string &n) { call("dspSavePreset", Json{{"name", n}}); }, "dspRenamePreset", "dspDeletePreset");
                                                        }},
                                                       {"Save", [] { call("dspSaveActive"); }, changed}, {"Revert", [] { call("dspRevert"); }, changed}}});
    rows.push_back(head("Signal path"));
    const std::string path = jstr(Backend::get().prop("signalPath"), "label");
    rows.push_back(note(path.empty() ? "Nothing is playing." : path));
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Show Signal Path", [] { App::get().showInfo("signalPath"); }}, {"Reset to Default…", [] {
                                                            ask("Reset MUSE?", "This will reset MUSE for this zone back to the default settings. It cannot be undone.", {{"Cancel"}, {"Reset", [] { call("dspReset"); }}});
                                                        }}}});
    return rows;
}

void MuseWindow::headphones(std::vector<FormRow> &rows, const Json &item)
{
    const std::string sub = jstr(item, "subOid");
    if (!jstr(item, "loadErrorText").empty())
        rows.push_back(note(jstr(item, "loadErrorText")));
    else if (jstr(item, "loadStatus") == "IsLoading")
        rows.push_back(note("Loading the database…"));
    const Json &preset = jget(item, "selected"), &update = jget(item, "updatedPreset");
    const std::string maker = jstr(preset, "vendor"), author = jstr(preset, "author"), now = maker + (maker.empty() ? "" : " ") + jstr(preset, "product");
    rows.push_back(head("Selected preset"));
    rows.push_back(note(!preset.is_object() ? "None" : now + (author.empty() ? "" : "\nPreset created by " + author)));
    if (!jstr(update, "oid").empty()) {
        rows.push_back(note("There's an updated version of this preset."));
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Update", [sub, oid = jstr(update, "oid")] { call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", oid}}); }}}});
    }
    rows.push_back({.kind = RowKind::Buttons, .actions = {{"Clear", [sub] { call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", nullptr}}); }, preset.is_object()},
                                                       {"Export to Parametric EQ…", [sub, now = author + (author.empty() ? "" : " - ") + jstr(preset, "product")] {
                                                            askText("Export to Parametric EQ", "Name:", now, "Export", [sub](const std::string &n) {
                                                                const std::string name = base::trimmed(n), low = base::toLowerAscii(name);
                                                                const auto send = [sub, name] { call("dspHeadphoneExport", Json{{"oid", sub}, {"name", name}}); };
                                                                const Json have = asArray(jget(jget(dsp(), "config"), "eqPresets"));
                                                                if (std::none_of(have.begin(), have.end(), [&](const Json &p) { return base::toLowerAscii(jstr(p, "name")) == low; }))
                                                                    return send();
                                                                ask("There is already a preset with this name.", "Are you sure you want to replace it?", {{"Cancel"}, {"Replace", send}});
                                                            });
                                                        }, preset.is_object()}}});
    rows.push_back(head("Find your headphones", std::to_string(jint(item, "vendorCount")) + " manufacturers in the open headphone database."));
    rows.push_back({.kind = RowKind::Text, .id = "search", .label = "Search", .text = jstr(Backend::get().prop("dspHeadphoneDb"), "query"), .entered = [this, sub](const std::string &q) {
                        m_product = -1;
                        call("dspHeadphoneBrowse", Json{{"oid", sub}, {"query", base::trimmed(q)}});
                    }});
    const Json &db = Backend::get().prop("dspHeadphoneDb");
    const Json vendors = asArray(jget(db, "vendors")), products = asArray(jget(db, "products"));
    if (!vendors.empty()) {
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Choose Manufacturer…", [this, sub] {
                                                               std::vector<Pick> from;
                                                               for (const Json &x : asArray(jget(Backend::get().prop("dspHeadphoneDb"), "vendors")))
                                                                   from.push_back({jstr(x, "name"), counted(jint(x, "count"), "model"), jstr(x, "oid")});
                                                               if (from.empty())   // the click ended a search, and that found models
                                                                   return;
                                                               pickOne("Choose Manufacturer", "No manufacturer is called that", std::move(from), [this, sub](const std::string &oid) {
                                                                   m_product = -1;
                                                                   call("dspHeadphoneBrowse", Json{{"oid", sub}, {"vendor", oid}});
                                                               });
                                                           }}}});
    }
    if (const std::string q = jstr(db, "query"); !q.empty() && products.empty() && vendors.empty() && !jbool(db, "loading"))
        rows.push_back(note("No matches for “" + q + "”."));
    if (!products.empty()) {
        m_product = std::clamp(m_product, 0, int(products.size()) - 1);
        const Json &now = products[size_t(m_product)];
        rows.push_back({.kind = RowKind::Fact, .label = "Model", .text = jstr(now, "vendor") + " " + jstr(now, "name")});
        if (products.size() > 1)
            rows.push_back({.kind = RowKind::Buttons, .actions = {{"Choose Model…", [this] {
                                                                   std::vector<Pick> from;
                                                                   for (const Json &x : asArray(jget(Backend::get().prop("dspHeadphoneDb"), "products")))
                                                                       from.push_back({jstr(x, "vendor") + " " + jstr(x, "name"), counted(jint(x, "count"), "preset"), jstr(x, "oid")});
                                                                   if (from.empty())   // or manufacturers
                                                                       return;
                                                                   pickOne("Choose Model", "No model is called that", std::move(from), [this](const std::string &oid) {
                                                                       const Json have = asArray(jget(Backend::get().prop("dspHeadphoneDb"), "products"));
                                                                       for (size_t i = 0; i < have.size(); ++i)
                                                                           if (jstr(have[i], "oid") == oid)
                                                                               m_product = int(i);
                                                                       refresh();
                                                                   });
                                                               }}}});
        if (asArray(jget(products[size_t(m_product)], "presets")).empty())
            rows.push_back(note("No presets found for this headphone model."));
        for (const Json &x : asArray(jget(products[size_t(m_product)], "presets"))) {
            const std::string type = jstr(x, "type") == "parametric_eq" ? "Parametric EQ" : jstr(x, "type");
            rows.push_back(note(jstr(x, "author") + (type.empty() ? "" : ", " + type) + (jstr(x, "details").empty() ? "" : "\n" + jstr(x, "details"))));
            rows.push_back({.kind = RowKind::Buttons, .actions = {{"Use This Preset", [sub, oid = jstr(x, "oid")] { call("dspHeadphoneSetPreset", Json{{"oid", sub}, {"preset", oid}}); }}}});
        }
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"All Manufacturers", [this, sub] {
                                                               m_product = -1;
                                                               call("dspHeadphoneBrowse", Json{{"oid", sub}});
                                                           }}}});
    }
    rows.push_back(note("Distributed by OPRA from Roon."));
    rows.push_back(head("Custom repository"));
    rows.push_back({.kind = RowKind::Text, .id = "url", .label = "Address", .text = jstr(item, "customUrl"), .entered = [sub](const std::string &u) { call("dspHeadphoneSetCustomUrl", Json{{"oid", sub}, {"url", base::trimmed(u)}}); }});
    if (!jstr(item, "customUrl").empty())
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Clear Custom Repository", [sub] { call("dspHeadphoneSetCustomUrl", Json{{"oid", sub}, {"url", ""}}); }}}});
}

std::vector<FormRow> MuseWindow::filter(const Json &it)
{
    const std::string oid = jstr(it, "oid"), sub = jstr(it, "subOid"), kind = jstr(it, "kind");
    std::vector<FormRow> rows = {head(jstr(it, "title").empty() ? "Unknown filter" : jstr(it, "title"))};
    if (!jstr(it, "description").empty())
        rows.push_back(note(jstr(it, "description")));
    FormRow links{.kind = RowKind::Buttons};
    for (const Json &l : asArray(jget(it, "descriptionLinks")))
        links.actions.push_back({"Open " + jstr(l, "url"), [url = jstr(l, "url")] { openInBrowser(url); }});
    if (!links.actions.empty())
        rows.push_back(std::move(links));
    if (jbool(it, "canToggle"))
        rows.push_back(check("Enabled", jbool(it, "enabled"), [oid](bool on) { call("setDspItemEnabled", Json{{"oid", oid}, {"on", on}}); }));
    if (kind == "radiance" && !jbool(it, "licensed"))
        rows.push_back(note("Radiance needs a license. Get the Radiance App to set it up."));
    bool allChannels = false;
    for (const Json &c : asArray(jget(it, "controls"))) {
        addControl(rows, c);
        allChannels = allChannels || (jstr(c, "prop") == "ShowAllChannels" && jbool(c, "value"));
    }
    if (kind == "src" && !asArray(jget(it, "rules")).empty()) {
        rows.push_back(head("Output sample rate by input rate"));
        for (const Json &r : asArray(jget(it, "rules"))) {
            FormRow rate{.kind = RowKind::Choice, .id = jstr(r, "oid"), .label = jstr(r, "input")};
            Json values = Json::array();
            const Json options = asArray(jget(r, "options"));
            const auto option = [&](const std::string &label, const Json &v) {
                if (v == jget(r, "value"))
                    rate.current = int(values.size());
                rate.options.push_back(label);
                values.push_back(v);
            };
            if (std::none_of(options.begin(), options.end(), [](const Json &o) { return o.is_object() && jget(o, "value").is_null(); }))
                option("Default", nullptr);
            for (const Json &o : options)
                o.is_object() ? option(jstr(o, "label"), jget(o, "value")) : option(o.dump() + " Hz", o);
            rate.chosen = [r = jstr(r, "oid"), values](int i) { setValue(r, "OutputSampleRate", values[size_t(i)]); };
            rows.push_back(std::move(rate));
        }
    } else if (kind == "speakerSetup") {
        const Json controls = asArray(jget(it, "controls"));
        const bool inverts = std::any_of(controls.begin(), controls.end(), [](const Json &c) { return jstr(c, "prop") == "InvertPhase"; });
        for (const Json &s : asArray(jget(it, "speakers"))) {
            const std::string o = jstr(s, "oid");
            rows.push_back(head(jstr(s, "name")));
            FormRow far = number(o + "far", "Distance", jdouble(s, "distanceCm"), 0, 0, "cm", [o](double v) { setValue(o, "DistanceCm", v); });
            far.help = std::format("{:.2f} ms delay", jdouble(s, "delayMs"));
            rows.push_back(std::move(far));
            rows.push_back(number(o + "gain", "Gain", jdouble(s, "gainDb"), 0, 0, "dB", [o](double v) { setValue(o, "GainDb", v); }));
            if (inverts)
                rows.push_back(check("Invert phase", jbool(s, "invertPhase"), [o](bool on) { setValue(o, "InvertPhase", on); }));
        }
    } else if (kind == "convolution") {
        rows.push_back(head("Currently selected filter"));
        rows.push_back(note(!jstr(it, "filterLabel").empty() ? jstr(it, "filterLabel") : jstr(it, "filterName").empty() ? "(none)" : jstr(it, "filterName")));
        std::vector<std::string> kinds;
        for (const Json &e : asArray(jget(it, "extensions")))
            if (e.is_string()) {
                std::string x = base::toLowerAscii(e.get<std::string>());
                kinds.push_back(x.starts_with('.') ? x.substr(1) : x);
            }
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Choose File…", [sub, kinds] {
                                                               if (const auto files = chooseFiles("Choose a convolution filter.", kinds, false); !files.empty())
                                                                   call("dspConvolutionUpload", Json{{"oid", sub}, {"path", files.front()}});
                                                           }},
                                                          {"Clear", [sub] { call("dspConvolutionClear", Json{{"oid", sub}}); }, !jstr(it, "filterName").empty()}}});
        for (const Json &e : asArray(jget(Backend::get().prop("dspUploadResult"), "errors")))
            rows.push_back(note((jstr(e, "file").empty() ? "" : jstr(e, "file") + (jint(e, "line") ? ", line " + std::to_string(jint(e, "line")) : "") + ": ") + jstr(e, "text")));
    } else if (kind == "parametricEq") {
        addSpec(rows, sub, jget(it, "spec"));
        rows.push_back(head("Equalizer presets"));
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Presets", {}, true, [sub] {
                                                                return presetMenu(jget(jget(dsp(), "config"), "eqPresets"), [sub](const std::string &o, const std::string &) { call("dspEqLoadPreset", Json{{"oid", sub}, {"preset", o}}); },
                                                                                  [sub](const std::string &n) { call("dspEqSavePreset", Json{{"oid", sub}, {"name", n}}); }, "dspEqRenamePreset", "dspEqDeletePreset");
                                                            }},
                                                           {"Reset Equalizer", [sub] { call("dspEqReset", Json{{"oid", sub}}); }}}});
    } else if (kind == "peq") {
        const Json ops = asArray(jget(it, "filters"));
        for (size_t i = 0; i < ops.size(); ++i)
            addOperation(rows, sub, ops[i], allChannels, i, ops.size());
        rows.push_back(head("Operations"));
        if (ops.empty())
            rows.push_back(note("No operations yet."));
        rows.push_back({.kind = RowKind::Buttons, .actions = {{"Add Operation", {}, true, [sub, types = asArray(jget(it, "addFilterTypes"))] {
                                                               Entries out;
                                                               for (const Json &t : types)
                                                                   out.push_back({.text = jstr(t, "label"), .run = [sub, v = jstr(t, "value")] { call("dspPeqAddFilter", Json{{"oid", sub}, {"type", v}}); }});
                                                               return out;
                                                           }}}});
    } else if (kind == "headphoneEq") {
        headphones(rows, it);
    }
    static const std::set<std::string> known = {"src", "speakerSetup", "convolution", "parametricEq", "peq", "headphoneEq", "radiance"};
    if (asArray(jget(it, "controls")).empty() && !known.contains(kind)) {
        rows.push_back(head("Precision audio control", "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more."));
        rows.push_back(note("No system is perfect. No room is perfect. No content is perfect. Roon offers a suite of algorithms that can be used to help all of them reach their full potential."));
    }
    FormRow place{.kind = RowKind::Buttons};
    const auto move = [oid](const char *dir) { return [oid, dir] { call("dspMoveItem", Json{{"oid", oid}, {"dir", dir}}); }; };
    if (jbool(it, "canMoveUp") || jbool(it, "canMoveDown")) {
        place.actions.push_back({"Move Up", move("up"), jbool(it, "canMoveUp")});
        place.actions.push_back({"Move Down", move("down"), jbool(it, "canMoveDown")});
    }
    if (jbool(it, "canRemove"))
        place.actions.push_back({"Remove Filter", [oid] { call("dspRemoveItem", Json{{"oid", oid}}); }});
    if (!place.actions.empty()) {
        rows.push_back(head("In the chain"));
        rows.push_back(std::move(place));
    }
    return rows;
}

void MuseWindow::layout()
{
    const Rect r = size();
    m_list->place(rect(12, 12, 12 + kListWidth, r.bottom - 44));
    m_add->place(box(12, r.bottom - 32, m_add->width(), 20));
    m_form->place(rect(12 + kListWidth + 12, 1, r.right, r.bottom - 15));
}

void MuseWindow::background()
{
    const Rect all = size();
    SetThemeBackground(active() ? kThemeBrushDialogBackgroundActive : kThemeBrushDialogBackgroundInactive, 32, true);
    EraseRect(&all);
    DrawThemeListBoxFrame(&m_list->frame, active() ? kThemeStateActive : kThemeStateInactive);
}

} // namespace loom::macos9
