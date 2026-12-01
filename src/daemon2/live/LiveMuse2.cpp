// LiveSource2: MUSE (the per-endpoint DspConfig) and the signal path, the way the official client's
// settings_dsp page and win_signal_path popup read them. Everything is read from the retained
// object graph; every edit is one call on the object it belongs to and the new state comes back as
// object updates (nothing polls). See docs/ipc-protocol.md, "MUSE" and "Signal path".
// Port of src/daemon/LiveMuse.cpp.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "SignalPath2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"
#include "base/Unicode.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {

// ---- generic graph helpers ----------------------------------------------------------------

std::string shortType(const RoonObject *o)
{
    if (!o)
        return {};
    const std::string &t = o->typeName;
    const size_t i = t.rfind('.');
    return i == std::string::npos ? t : t.substr(i + 1);
}

// Plain values of a DataList<string|int|double> (refs are skipped).
ValueList valueList(const ObjectGraph &g, uint64_t oid)
{
    ValueList out;
    if (const RoonObject *l = g.object(oid))
        for (const Value &v : l->items)
            if (!v.isRef())
                out.push_back(v);
    return out;
}

std::vector<const RoonObject *> refList(const ObjectGraph &g, uint64_t oid)
{
    return g.resolveItems(g.object(oid));
}

std::string oidStr(uint64_t oid) { return std::to_string(oid); }

// The PropType and declared C# type of one member of an object's type ("double", "int?",
// "string", "AudezePreset"), for building Set<Prop>(<type>, ResultCallback) calls.
struct MemberInfo {
    bool found = false;
    PropType type = PropType::Int;
    std::string csType;
};
MemberInfo memberInfo(const ObjectGraph &g, const RoonObject *o, const std::string &prop)
{
    MemberInfo mi;
    const TypeDef *td = o ? g.type(o->typeId) : nullptr;
    if (!td)
        return mi;
    const auto found = std::find(td->memberNames.begin(), td->memberNames.end(), prop);
    if (found == td->memberNames.end())
        return mi;
    const size_t i = size_t(found - td->memberNames.begin());
    mi.found = true;
    mi.type = td->memberTypes.at(i);
    const std::string &full = td->memberFullNames.at(i);
    std::string t = full.substr(0, full.find(' '));   // section(' ', 0, 0)
    if (t.starts_with("Sooloos.Broker.Api."))
        t = t.substr(19);
    mi.csType = t;
    return mi;
}

Value fieldOr(const RoonObject *o, const char *name, const Value &def)
{
    if (!o)
        return def;
    const auto it = o->fields.find(name);
    return it == o->fields.end() || !it->second.isValid() ? def : it->second;
}
bool b(const RoonObject *o, const char *name) { return fieldOr(o, name, Value(false)).toBool(); }
double d(const RoonObject *o, const char *name, double def = 0) { return fieldOr(o, name, Value(def)).toDouble(); }
std::string s(const RoonObject *o, const char *name) { return fieldOr(o, name, Value(std::string())).toString(); }

// ---- labels (Roon's own wording, ui.broox settings_dsp / popups.broo) ----------------------

const std::map<std::string, std::string> &addTypeLabels()
{
    static const std::map<std::string, std::string> t{
        {"peq", "Procedural EQ"},
        {"parametric_equalizer", "Parametric EQ"},
        {"convolution", "Convolution"},
        {"audeze_presets", "Audeze presets"},
        {"audeze_spatializer", "Audeze room emulation"},
        {"speaker_setup", "Speaker setup"},
        {"bs2b", "Crossfeed"},
        {"radiance", "Radiance"},
        {"headroom_adjustment", "Headroom management"},
        {"sample_rate_conversion", "Sample rate conversion"},
        {"open_headphones", "Headphone EQ"},
    };
    return t;
}

std::string prettyKey(const std::string &key)
{
    std::string out = key;
    std::replace(out.begin(), out.end(), '_', ' ');
    if (!out.empty())
        out = loom::base::upperFirst(out);
    return out;
}

std::string optionLabel(const std::string &prop, const std::string &key)
{
    static const std::map<std::string, std::map<std::string, std::string>> t{
        {"SRCFilterType", {{"linear_phase", "Precise, linear phase"},
                           {"minimum_phase", "Precise, minimum phase"},
                           {"linear_phase_smooth", "Smooth, linear phase"},
                           {"minimum_phase_smooth", "Smooth, minimum phase"}}},
        {"DSDModulator", {{"order5", "5th order"},
                          {"order7", "7th order"},
                          {"clans_order5", "5th order (CLANS)"},
                          {"clans_order7", "7th order (CLANS)"}}},
        {"DsdToPcmFilter", {{"lowpass_24khz", "Conservative (24kHz Low pass filter)"},
                            {"lowpass_30khz", "Recommended (30kHz Low pass filter)"},
                            {"lowpass_50khz", "Permissive (50kHz Low pass filter)"},
                            {"none", "Unfiltered (Use with caution)"}}},
        {"SampleRateConversionMode", {{"none", "Disabled"},
                                      {"power_of_2_upsampling", "Max PCM rate (power of 2)"},
                                      {"max_sample_rate", "Max PCM rate"},
                                      {"dsd", "DSD"},
                                      {"custom", "Custom"}}},
        {"BS2BPreset", {{"default", "Default"},
                        {"cmoy", "Chu Moy's settings"},
                        {"meier", "Jan Meier's settings"},
                        {"custom", "Custom"}}},
        {"TargetCurve", {{"flat", "Flat"}, {"harman", "Harman"}}},
        {"AudezeFilterType", {{"lowlatency", "Audeze low-latency"},
                              {"linear", "Audeze linear"}}},
    };
    std::string v;
    if (const auto it = t.find(prop); it != t.end())
        if (const auto jt = it->second.find(key); jt != it->second.end())
            v = jt->second;
    return v.empty() ? prettyKey(key) : v;
}

std::string rateLabel(int64_t r)
{
    static const std::map<int64_t, std::string> t{
        {44100, "44.1kHz"}, {48000, "48kHz"}, {88200, "88.2kHz"},
        {96000, "96kHz"}, {176400, "176.4kHz"}, {192000, "192kHz"},
        {352800, "352.8kHz"}, {384000, "384kHz"}, {705600, "705.6kHz"},
        {768000, "768kHz"}, {2822400, "DSD64"}, {5644800, "DSD128"},
        {11289600, "DSD256"}, {22579200, "DSD512"}, {45158400, "DSD1024"},
        {3072000, "DSD64 x48"}, {6144000, "DSD128 x48"}, {12288000, "DSD256 x48"},
        {24576000, "DSD512 x48"}, {49152000, "DSD1024 x48"},
    };
    if (const auto it = t.find(r); it != t.end())
        return it->second;
    return loom::base::formatDoubleG(double(r) / 1000.0, 6) + "kHz";
}

// ---- control descriptors -----------------------------------------------------------------
// Frontends render these generically: {key, label, help, type: switch|number|choice, value,
// min, max, step, unit, options:[{value,label}], oid, prop}. Editing one sends
// call dspSet {oid, prop, value}.

Json ctlSwitch(uint64_t oid, const char *prop, const std::string &label, bool value, const std::string &help = {})
{
    Json m = Json::object();
    m["type"] = "switch";
    m["oid"] = oidStr(oid);
    m["prop"] = std::string(prop);
    m["label"] = label;
    m["help"] = help;
    m["value"] = value;
    return m;
}
Json ctlNumber(uint64_t oid, const char *prop, const std::string &label, double value, const Json &min, const Json &max,
               double step, const std::string &unit, const std::string &help = {})
{
    Json m = Json::object();
    m["type"] = "number";
    m["oid"] = oidStr(oid);
    m["prop"] = std::string(prop);
    m["label"] = label;
    m["help"] = help;
    m["value"] = value;
    m["min"] = min;
    m["max"] = max;
    m["step"] = step;
    m["unit"] = unit;
    return m;
}
Json ctlChoice(uint64_t oid, const char *prop, const std::string &label, const Json &value, const Json &options,
               const std::string &help = {})
{
    Json m = Json::object();
    m["type"] = "choice";
    m["oid"] = oidStr(oid);
    m["prop"] = std::string(prop);
    m["label"] = label;
    m["help"] = help;
    m["value"] = value;
    m["options"] = options;
    return m;
}
Json stringOptions(const ValueList &keys, const std::string &labelTable)
{
    Json out = Json::array();
    for (const Value &k : keys) {
        Json o = Json::object();
        o["value"] = k.toString();
        o["label"] = optionLabel(labelTable, k.toString());
        out.push_back(o);
    }
    return out;
}

// One DspConfigItem: which kind it is (the one non-null typed member) and its editor.
struct ItemKind { const char *field; const char *kind; const char *title; };
const std::vector<ItemKind> &itemKinds()
{
    static const std::vector<ItemKind> t{
        {"HeadroomAdjustment", "headroom", "Headroom management"},
        {"SampleRateConversion", "src", "Sample rate conversion"},
        {"BS2B", "crossfeed", "Crossfeed"},
        {"Radiance", "radiance", "Radiance"},
        {"SpeakerSetup", "speakerSetup", "Speaker setup"},
        {"Convolution", "convolution", "Convolution"},
        {"PEQ", "peq", "Procedural EQ"},
        {"ParametricEqualizer", "parametricEq", "Parametric EQ"},
        {"AudezePresets", "audezePresets", "Audeze presets"},
        {"AudezeSpatializer", "audezeSpatializer", "Audeze room emulation"},
        {"SonarworksSR", "sonarworks", "Sonarworks"},
        {"OpenHeadphoneDatabase", "headphoneEq", "Headphone EQ"},
    };
    return t;
}

Json decodeBands(const ObjectGraph &g, const Value &bands)
{
    Json out = Json::array();
    for (const Value &v : g.decodeInlineList(bands.toByteArray())) {
        Json band = Json::object();
        band["type"] = v["Type"].toString();
        band["q"] = v["Q"].toJson();
        band["gainDb"] = v["GainDb"].toJson();
        band["frequency"] = v["Frequency"].toJson();
        band["order"] = v["Order"].toJson();
        band["enabled"] = v["IsEnabled"].toBool();
        out.push_back(band);
    }
    return out;
}

Json specMap(const ObjectGraph &g, const Value &spec)
{
    Json m = Json::object();
    m["gainDb"] = spec["GainDb"].toDouble();
    m["yMinDb"] = spec["YAxisMinDb"].toJson();
    m["yMaxDb"] = spec["YAxisMaxDb"].toJson();
    m["bands"] = decodeBands(g, spec["Bands"]);
    return m;
}

Json channelList(const ObjectGraph &g, uint64_t listOid)
{
    Json out = Json::array();
    for (const RoonObject *c : refList(g, listOid)) {
        const Value &ch = c->field("Channel");
        Json row = Json::object();
        row["oid"] = oidStr(c->oid);
        row["name"] = ch["Name"].toString();
        row["channel"] = ch["Channel"].toInt();
        row["enabled"] = b(c, "IsEnabled");
        row["hidden"] = b(c, "IsHidden");
        out.push_back(row);
    }
    return out;
}

Json peqFilterMap(const ObjectGraph &g, const RoonObject *f)
{
    static const std::vector<std::pair<const char *, const char *>> kinds{
        {"ParametricEqualizer", "parametricEq"}, {"Delay", "delay"}, {"SOS", "sos"}, {"Remix", "remix"},
        {"Gain", "gain"}, {"InvertPhase", "invertPhase"}, {"Mute", "mute"},
    };
    static const std::map<std::string, std::string> titles{
        {"parametricEq", "Parametric equalizer"}, {"delay", "Delay"},
        {"sos", "Generic IIR filter"}, {"remix", "Mix"},
        {"gain", "Volume"}, {"invertPhase", "Invert phase"},
        {"mute", "Mute channels"},
    };
    Json m = Json::object();
    m["oid"] = oidStr(f->oid);
    m["enabled"] = b(f, "IsEnabled");
    for (const auto &[field, kind] : kinds) {
        const RoonObject *sub = g.object(f->ref(field));
        if (!sub)
            continue;
        const std::string k = kind;
        m["kind"] = k;
        {
            const auto tt = titles.find(k);
            m["title"] = tt == titles.end() ? std::string() : tt->second;
        }
        m["subOid"] = oidStr(sub->oid);
        m["channels"] = channelList(g, sub->ref("Channels"));
        if (k == "parametricEq") {
            m["spec"] = specMap(g, sub->field("Spec"));
        } else if (k == "sos") {
            for (const char *c : {"A1", "A2", "B0", "B1", "B2"})
                m[c] = d(sub, c);
        } else if (k == "gain") {
            m["gainDb"] = d(sub, "GainDb");
        } else if (k == "delay") {
            Json rules = Json::array();
            for (const RoonObject *r : refList(g, sub->ref("Rules"))) {
                const Value &ch = r->field("Channel");
                Json rule = Json::object();
                rule["oid"] = oidStr(r->oid);
                rule["name"] = ch["Name"].toJson();
                rule["hidden"] = b(r, "IsHidden");
                rule["delayMs"] = d(r, "DelayMs");
                rules.push_back(rule);
            }
            m["rules"] = rules;
        } else if (k == "remix") {
            Json rules = Json::array(), chans = Json::array();
            for (const RoonObject *r : refList(g, sub->ref("Rules"))) {
                Json rule = Json::object();
                rule["oid"] = oidStr(r->oid);
                rule["input"] = r->field("InputChannel")["Name"].toJson();
                rule["output"] = r->field("OutputChannel")["Name"].toJson();
                rule["gainDb"] = d(r, "GainDb");
                rule["invertPhase"] = b(r, "InvertPhase");
                rules.push_back(rule);
            }
            if (const RoonObject *chList = g.object(sub->ref("Channels")))
                for (const Value &c : chList->items) {
                    Json ch = Json::object();
                    ch["name"] = c["Name"].toJson();
                    ch["channel"] = c["Channel"].toJson();
                    chans.push_back(ch);
                }
            m["rules"] = rules;
            m["allChannels"] = chans;
        }
        break;
    }
    if (!m.contains("kind")) {
        m["kind"] = "unknown";
        m["title"] = "Unknown filter";
    }
    return m;
}

// Kind payload + controls for one item's typed sub-object.
void describeItem(const ObjectGraph &g, const std::string &kind, const RoonObject *o, Json &item)
{
    Json c = Json::array();
    if (kind == "headroom") {
        item["description"] =
            "Digital signal processing can result in audio samples that exceed the allowed range. When this happens, "
            "Roon clips outgoing samples to the allowed range, which distorts the audio. If you hear distortion, try "
            "creating some headroom by applying a small negative gain. Another way to combat clipping is to turn on volume leveling.";
        if (b(o, "SupportsGainDb"))
            c.push_back(ctlNumber(o->oid, "GainDb", "Headroom adjustment (dB)", d(o, "GainDb"), Json(d(o, "MinGainDb")),
                                  Json(d(o, "MaxGainDb")), d(o, "GainDbStep", 0.1), "dB", "If you're not sure, start with -3dB."));
        if (b(o, "SupportsClippingIndicator"))
            c.push_back(ctlSwitch(o->oid, "ClippingIndicator", "Show clipping indicator", b(o, "ClippingIndicator"),
                                  "The Signal path light will turn red when samples are clipped."));
    } else if (kind == "src") {
        if (b(o, "SupportsSampleRateConversionMode"))
            c.push_back(ctlChoice(o->oid, "SampleRateConversionMode", "Sample rate conversion", Json(s(o, "SampleRateConversionMode")),
                                  stringOptions(valueList(g, o->ref("SupportedSampleRateConversionModes")), "SampleRateConversionMode"),
                                  "Configure how Roon manages output sample rate."));
        if (b(o, "SupportsDsdOutputRate")) {
            Json opts = Json::array();
            for (const Value &r : valueList(g, o->ref("SupportedDsdOutputRates"))) {
                Json opt = Json::object();
                opt["value"] = r.toInt();
                opt["label"] = rateLabel(r.toLongLong());
                opts.push_back(opt);
            }
            c.push_back(ctlChoice(o->oid, "DsdOutputRate", "DSD sample rate", Json(fieldOr(o, "DsdOutputRate", Value(0)).toInt()), opts));
        }
        if (b(o, "SupportsSampleRateConversionRules") || s(o, "SampleRateConversionMode") == "custom") {
            Json rules = Json::array();
            for (const RoonObject *r : refList(g, o->ref("SampleRateConversionRules"))) {
                Json opts = Json::array();
                {
                    Json none = Json::object();
                    none["value"] = Json(nullptr);
                    none["label"] = "No change";
                    opts.push_back(none);
                }
                for (const Value &v : valueList(g, r->ref("SupportedOutputSampleRates"))) {
                    Json opt = Json::object();
                    opt["value"] = v.toInt();
                    opt["label"] = rateLabel(v.toLongLong());
                    opts.push_back(opt);
                }
                Json rule = Json::object();
                rule["oid"] = oidStr(r->oid);
                rule["input"] = rateLabel(fieldOr(r, "InputSampleRate", Value(0)).toLongLong());
                rule["value"] = r->field("OutputSampleRate").toJson();
                rule["options"] = opts;
                rules.push_back(rule);
            }
            item["rules"] = rules;   // rows: input -> dspSet {oid, prop "OutputSampleRate", value int|null}
        }
        if (b(o, "SupportsSRCFilterType"))
            c.push_back(ctlChoice(o->oid, "SRCFilterType", "Sample rate conversion filter", Json(s(o, "SRCFilterType")),
                                  stringOptions(valueList(g, o->ref("SupportedSRCFilterType")), "SRCFilterType"),
                                  "Choose your preferred filter."));
        if (b(o, "SupportsDSDModulator"))
            c.push_back(ctlChoice(o->oid, "DSDModulator", "Sigma Delta modulator", Json(s(o, "DSDModulator")),
                                  stringOptions(valueList(g, o->ref("SupportedDSDModulator")), "DSDModulator"),
                                  "The Sigma Delta modulator converts PCM to DSD."));
        if (b(o, "SupportsDsdOutputGainAdjustmentDb")) {
            Json opts = Json::array();
            for (const Value &v : valueList(g, o->ref("SupportedDsdOutputGainAdjustmentDb"))) {
                Json opt = Json::object();
                opt["value"] = v.toDouble();
                opt["label"] = std::format("{:.1f}dB", v.toDouble());
                opts.push_back(opt);
            }
            c.push_back(ctlChoice(o->oid, "DsdOutputGainAdjustmentDb", "SDM gain adjustment", Json(d(o, "DsdOutputGainAdjustmentDb")), opts,
                                  "Attenuate the signal entering the Sigma Delta modulator in order to manage instability."));
        }
        if (b(o, "SupportsParallelDSDModulator"))
            c.push_back(ctlSwitch(o->oid, "ParallelDSDModulator", "Parallelize Sigma-Delta modulator", b(o, "ParallelDSDModulator")));
        if (b(o, "SupportsAllowDSDProcessing"))
            c.push_back(ctlSwitch(o->oid, "AllowDSDProcessing", "Enable native DSD processing", b(o, "AllowDSDProcessing")));
        if (b(o, "SupportsDsdToPcmFilter"))
            c.push_back(ctlChoice(o->oid, "DsdToPcmFilter", "DSD to PCM filter", Json(s(o, "DsdToPcmFilter")),
                                  stringOptions(valueList(g, o->ref("SupportedDsdToPcmFilterValues")), "DsdToPcmFilter")));
        if (b(o, "SupportsDsdToPcmGain"))
            c.push_back(ctlNumber(o->oid, "DsdToPcmGain", "DSD to PCM Gain", d(o, "DsdToPcmGain"), Json(0), Json(12), 1, "dB"));
    } else if (kind == "crossfeed") {
        item["description"] =
            "Crossfeed makes headphone listening feel more like listening to speakers. It makes the largest impact on early "
            "stereo recordings where instruments are panned hard each side.";
        if (b(o, "SupportsPreset"))
            c.push_back(ctlChoice(o->oid, "Preset", "Preset", Json(s(o, "Preset")),
                                  stringOptions(valueList(g, o->ref("SupportedPresets")), "BS2BPreset"),
                                  "Select a preset or \"Custom\"."));
        const bool custom = !b(o, "SupportsPreset") || s(o, "Preset") == "custom";
        if (custom && b(o, "SupportsCutFrequency"))
            c.push_back(ctlNumber(o->oid, "CutFrequency", "Cut frequency (Hz)", d(o, "CutFrequency"), Json(d(o, "MinCutFrequency")),
                                  Json(d(o, "MaxCutFrequency")), 10, "Hz"));
        if (custom && b(o, "SupportsFeedLevelDb"))
            c.push_back(ctlNumber(o->oid, "FeedLevelDb", "Feed level (dB)", d(o, "FeedLevelDb"), Json(d(o, "MinFeedLevelDb")),
                                  Json(d(o, "MaxFeedLevelDb")), 0.5, "dB"));
    } else if (kind == "speakerSetup") {
        item["description"] =
            "Enter the distance from each speaker to your listening position. Delays are computed from the differences, "
            "so the farthest speaker gets none. Use \"Invert phase\" for speakers that are wired backwards.";
        Json speakers = Json::array();
        for (const RoonObject *r : refList(g, o->ref("Speakers"))) {
            Json sp = Json::object();
            sp["oid"] = oidStr(r->oid);
            sp["name"] = r->field("Channel")["Name"].toJson();
            sp["gainDb"] = d(r, "GainDb");
            sp["distanceCm"] = d(r, "DistanceCm");
            sp["delayMs"] = d(r, "ComputedDelayMs");
            sp["invertPhase"] = b(r, "InvertPhase");
            speakers.push_back(sp);
        }
        item["speakers"] = speakers;   // per row: dspSet {oid, "DistanceCm"|"GainDb"|"InvertPhase", value}
        if (b(o, "SupportsInvertPhase"))
            c.push_back(ctlSwitch(o->oid, "InvertPhase", "Invert phase for all channels", b(o, "InvertPhase"),
                                  "This should only be used if your system requires it."));
    } else if (kind == "convolution") {
        item["description"] =
            "Load an impulse response as a .wav file, or a .zip with a convolver config (.cfg) and its impulse responses. "
            "Roon picks the best match for the sample rate and channel layout of what's playing.";
        item["filterName"] = s(o, "FilterName");
        Json ext = Json::array();
        for (const char *e : {"zip", "wav", "flac", "aiff", "pcm", "dbl", "m4a"})
            ext.push_back(std::string(e));
        item["extensions"] = ext;
    } else if (kind == "radiance") {
        Json filters = Json::array();
        {
            Json none = Json::object();
            none["value"] = "";
            none["label"] = "None";
            filters.push_back(none);
        }
        for (const RoonObject *f : refList(g, o->ref("AvailableFilters"))) {
            Json flt = Json::object();
            flt["value"] = oidStr(f->oid);
            flt["label"] = std::format("{} \xC2\xB7 {}", s(f, "EndpointDisplayName"), s(f, "BrokerDisplayName"));
            filters.push_back(flt);
        }
        item["licensed"] = b(o, "IsLicensed");
        c.push_back(ctlChoice(o->oid, "Filter", "Choose your measurement", Json(o->ref("Filter") ? oidStr(o->ref("Filter")) : std::string()), filters,
                              "The first step is to measure your room. To get started, grab the Radiance App."));
        if (b(o, "SupportsTargetCurve"))
            c.push_back(ctlChoice(o->oid, "TargetCurve", "Target curve", Json(s(o, "TargetCurve")),
                                  stringOptions(valueList(g, o->ref("SupportedTargetCurves")), "TargetCurve")));
        if (b(o, "SupportsMix"))
            c.push_back(ctlNumber(o->oid, "Mix", "Mix", d(o, "Mix"), Json(0), Json(1), 0.05, std::string()));
    } else if (kind == "audezePresets") {
        if (b(o, "SupportsPreset")) {
            Json opts = Json::array();
            for (const RoonObject *p : refList(g, o->ref("SupportedPresets"))) {
                Json opt = Json::object();
                opt["value"] = oidStr(p->oid);
                opt["label"] = prettyKey(loom::base::toUpperAscii(loom::base::replaceAll(s(p, "PresetKey"), "audeze_", "")));
                opts.push_back(opt);
            }
            c.push_back(ctlChoice(o->oid, "Preset", "Headphones", Json(o->ref("Preset") ? oidStr(o->ref("Preset")) : std::string()), opts));
        }
        if (b(o, "SupportsMix"))
            c.push_back(ctlNumber(o->oid, "Mix", "Mix", d(o, "Mix"), Json(0), Json(1), 0.05, std::string(), "Controls the amount of preset applied."));
        if (b(o, "SupportsFilterType"))
            c.push_back(ctlChoice(o->oid, "FilterType", "Filter type", Json(s(o, "FilterType")),
                                  stringOptions(ValueList{Value(std::string("lowlatency")), Value(std::string("linear"))}, "AudezeFilterType")));
    } else if (kind == "parametricEq") {
        item["spec"] = specMap(g, o->field("Spec"));   // dspSetSpec {oid, spec}
    } else if (kind == "peq") {
        Json filters = Json::array();
        for (const RoonObject *f : refList(g, o->ref("Filters")))
            filters.push_back(peqFilterMap(g, f));
        Json add = Json::array();
        for (const Value &k : valueList(g, o->ref("AddFilterTypes"))) {
            static const std::map<std::string, std::string> lbl{
                {"parametric_equalizer", "Parametric equalizer"}, {"sos", "Generic IIR filter"},
                {"remix", "Mix"}, {"mute", "Mute channels"},
                {"gain", "Volume"}, {"delay", "Delay"},
                {"invert_phase", "Invert phase"}};
            const auto lt = lbl.find(k.toString());
            Json entry = Json::object();
            entry["value"] = k.toString();
            entry["label"] = lt == lbl.end() ? prettyKey(k.toString()) : lt->second;
            add.push_back(entry);
        }
        item["filters"] = filters;
        item["addFilterTypes"] = add;
        c.push_back(ctlSwitch(o->oid, "ShowAllChannels", "Show all channels", b(o, "ShowAllChannels")));
    } else if (kind == "headphoneEq") {
        item["loadStatus"] = s(o, "LoadStatus");
        // The database (700+ vendors) is browsed on demand: dspHeadphoneBrowse -> prop dspHeadphoneDb.
        item["vendorCount"] = int64_t(refList(g, o->ref("Vendors")).size());
        const RoonObject *sel = g.object(o->ref("SelectedPreset"));
        if (sel) {
            const RoonObject *prod = g.object(sel->ref("Product"));
            const RoonObject *vend = prod ? g.object(prod->ref("Vendor")) : nullptr;
            Json selected = Json::object();
            selected["oid"] = oidStr(sel->oid);
            selected["author"] = s(sel, "Author");
            selected["product"] = s(prod, "Name");
            selected["vendor"] = s(vend, "Name");
            item["selected"] = selected;
        }
        item["hasUpdate"] = o->ref("UpdatedPreset") != 0;
        item["customUrl"] = s(o, "CustomUrl");
    }
    item["controls"] = c;
}

// ---- signal path (popups.broo win_signal_path) ----------------------------------------------

const char *qualityKey(int q)
{
    static const char *names[] = {"Inactive", "LowQuality", "HighQuality", "Lossless", "Enhanced", "None"};
    return q >= 0 && q < 6 ? names[q] : "None";
}
std::string qualityLabel(int q)
{
    switch (q) {
    case 1: return "Lossy";
    case 2: return "High quality";
    case 3: return "Lossless";
    case 4: return "Enhanced";
    default: return {};
    }
}
std::string qualityTone(int q)
{
    switch (q) {
    case 1: return "yellow";
    case 2: return "green";
    case 3: return "purple";
    case 4: return "blue";
    default: return "off";
    }
}

struct StageText { const char *title; const char *learnMore; };
const std::map<std::string, StageText> &stageTexts()
{
    static const std::map<std::string, StageText> t{
        {"Source", {"Source", "Describes the file or streaming format, sample rate, bit-depth, and channel count of the source media."}},
        {"UpgradeBitDepth", {"Bit depth conversion", "If MUSE features like volume leveling, crossfade, sample conversion, and others are enabled, the stream is converted to 64bit floating point for the highest processing quality."}},
        {"VolumeNormalization", {"Volume leveling", "Volume leveling uses R128 data to adjust track volume, maintaining a consistent perceived loudness from track to track."}},
        {"CrossFade", {"Crossfade", "Crossfade overlaps adjacent tracks by a few seconds and smoothly fades from one to the next."}},
        {"SampleRateConversion", {"Sample rate conversion", "A sample rate converter is changing the sample rate of the audio stream, because of your Sample rate conversion settings or to stay compatible with your audio hardware."}},
        {"DsdSampleRateConversion", {"Sample rate conversion", "The sample rate of your audio is being adjusted."}},
        {"DsdToPcm", {"DSD to PCM conversion", "Audio is being converted from DSD to PCM."}},
        {"PcmToDsd", {"Sigma-Delta modulator", "Multi-bit audio is being modulated into a 1-bit DSD stream."}},
        {"DsdEncapsulate", {"Encapsulation", "DSD content is being encapsulated losslessly within a PCM stream as part of the communication with your DAC."}},
        {"MonoToStereo", {"Mono to stereo", "The audio stream is being losslessly converted from a mono stream to a stereo stream."}},
        {"Truncate", {"Bit depth conversion", "The bit-depth of the audio stream is being reduced before transmission to your audio hardware. The signal is dithered in this phase in order to maximize linearity."}},
        {"MQBPreserve", {"Preserve", ""}},
        {"MQBRestore", {"Bit depth conversion with restore", ""}},
        {"Dither", {"Dither", "The audio stream is dithered to eliminate artifacts that may result from prior Digital signal processing."}},
        {"DigitalVolume", {"DSP volume", "A digital volume adjustment has been applied to the audio stream"}},
        {"HeadroomGain", {"Headroom adjustment", "The audio stream has been attenuated to create headroom for DSP"}},
        {"AnalogVolume", {"Analog volume", "A Analog volume adjustment has been applied to the audio stream"}},
        {"Output", {"Output", "Describes the hardware and streaming technology that is used to render the audio stream"}},
        {"Convolution", {"Convolution filter", "The audio stream is being convolved with a filter."}},
        {"ParametricEQ", {"Parametric EQ", "Tailors the frequency response to the listener's preference using a parametric equalizer"}},
        {"ProceduralEQ", {"Procedural EQ", "Advanced DSP operations are being performed based on your settings."}},
        {"OpenHeadphones", {"Headphone EQ", "An EQ compensation curve to optimize your headphones"}},
        {"Loudness", {"Loudness", "Adjusts the amount of low and high frequency content to match the human ear's sensitivity at a given volume level."}},
        {"Upmixing", {"Upmixing", "The audio is being processed to utilize additional channels in the playback system."}},
        {"SpeakerPlacement", {"Speaker Placement", "Audio is being optimized to match the placement of your speakers."}},
        {"SpeakerSetup", {"Speaker settings", "Adjustments are being performed to compensate for characteristics of your speakers"}},
        {"ChannelMapping", {"Channel mapping", "Channels are being re-mapped so that channels in the source material are sent to the correct speakers"}},
        {"ChannelMixing", {"Remix channels", "Channels are being re-mixed because the source and playback configurations are different"}},
        {"Crossfeed", {"Crossfeed", "Crossfeed is being applied to enhance headphone listening."}},
        {"Amplifier", {"Amplifier", "The audio signal is being amplified."}},
        {"AudioDistribution", {"Audio distribution", "Audio is being distributed to multiple outputs"}},
        {"WirelessTransmission", {"Wireless connection", "The audio is being converted to a fixed sample rate for wireless inter-speaker transmission."}},
        {"WiredTransmission", {"Wired connection", "The audio is being converted to a fixed sample rate for wired inter-speaker transmission."}},
        {"InvertPhase", {"Invert phase", "The phase of the signal is being inverted."}},
        {"DownmixToMono", {"Mono", "The audio is being downmixed to a single channel."}},
        {"Raat", {"RAAT", "Roon Advanced Audio Transport (RAAT) is used to send audio to local outputs, networked outputs, and Roon Ready devices."}},
        {"HQPlayer", {"HQPlayer", "HQPlayer is an upsampling multi-channel audio player."}},
        {"DevialetAir", {"Devialet AIR", ""}},
        {"DSP", {"DSP", ""}},
        {"MQA", {"MQA", ""}},
        {"EQ", {"EQ", ""}},
        {"Balance", {"Balance", ""}},
        {"Delay", {"Delay", ""}},
        {"Wisa", {"WiSA", ""}},
        {"MultiBandEQ", {"EQ", ""}},
    };
    return t;
}

// OutputSignalPathElementType, wire = ordinal (Roon.Broker.Api/OutputSignalPathElementType.cs).
std::string outputTypeName(const Value &v)
{
    static const char *names[] = {
        "Meridian", "AirPlay", "Songcast", "RoonSpeakers", "Local_SharedMode_CoreAudio", "Local_ExclusiveMode_CoreAudio",
        "Local_SharedMode_Wasapi", "Local_ExclusiveMode_Wasapi", "Local_SharedMode_Android", "Local_ExclusiveMode_Android",
        "Local_Lossless", "Local_Asio", "Sonavox", "Raat", "Squeezebox", "Local_Alsa", "Local_Digital", "Local_Analog",
        "Local_Analog_Digital", "Local_Usb", "Local_Other", "HQPlayer", "Local_AES", "Local_I2S", "Sonos", "Local_Ravenna",
        "Local_Speakers", "Local_Headphones", "Local_BluOS", "Devialet", "Kef", "Local_CoreAudio_iOS", "SongcastDirect", "Cast",
        "Local_ExclusiveMode_Android_AA", "Local_SharedMode_Android_AA", "Bluetooth", "Local_MSB_ProISL"};
    // QVariant::toInt(&ok): numbers and bools convert, text only when it parses as an integer.
    bool ok = false;
    int i = 0;
    if (v.isNumber() || v.isBool()) {
        ok = true;
        i = v.toInt();
    } else if (v.isString() || v.isBytes()) {
        if (const auto p = loom::base::parseInt32(v.toString())) {
            ok = true;
            i = *p;
        }
    }
    if (ok && i >= 0 && i < int(std::size(names)))
        return names[i];
    return v.toString();
}

std::string outputTypeLabel(const std::string &t)
{
    static const std::map<std::string, std::string> m{
        {"Raat", "Roon Advanced Audio Transport"}, {"Local_Alsa", "ALSA"},
        {"Local_Lossless", "Direct"}, {"Local_Asio", "ASIO"},
        {"Local_Usb", "USB output"}, {"Local_Analog", "Analog output"},
        {"Local_Digital", "Digital output"}, {"Local_Analog_Digital", "Analog/Digital outputs"},
        {"Local_AES", "AES output"}, {"Local_I2S", "I2S output"},
        {"Local_Ravenna", "Ravenna"}, {"Local_Speakers", "Speakers"},
        {"Local_Headphones", "Headphones"}, {"Local_Other", "Device outputs"},
        {"Local_MSB_ProISL", "MSB ProISL output"},
        {"Local_SharedMode_Wasapi", "OS Mixer"}, {"Local_SharedMode_CoreAudio", "OS Mixer"},
        {"Local_ExclusiveMode_Wasapi", "WASAPI Exclusive mode"},
        {"Local_ExclusiveMode_CoreAudio", "CoreAudio Exclusive mode"},
        {"Local_SharedMode_Android", "OpenSL ES"}, {"Local_ExclusiveMode_Android", "OpenSL ES Exclusive mode"},
        {"Local_SharedMode_Android_AA", "AAudio"}, {"Local_ExclusiveMode_Android_AA", "AAudio Exclusive mode"},
        {"Meridian", "Meridian streaming"}, {"Songcast", "Songcast streaming"},
        {"HQPlayer", "HQPlayer streaming"}, {"AirPlay", "AirPlay streaming"},
        {"Devialet", "Devialet AIR"}, {"RoonSpeakers", "Private zone streaming"},
        {"Squeezebox", "Squeezebox streaming"}, {"Sonos", "Sonos"},
        {"Kef", "KEF"}, {"SongcastDirect", "Linn Streaming"},
        {"Cast", "Google Cast"}, {"Local_BluOS", "BluOS"},
        {"Bluetooth", "Bluetooth"},
    };
    const auto it = m.find(t);
    return it == m.end() ? t : it->second;
}

std::string fmtDb(double v)
{
    return std::format("{:.1f}dB", v);
}

std::string sourceSubtitle(const RoonObject *src, int quality)
{
    const int cs = fieldOr(src, "ContentSource", Value(0)).toInt();
    std::string prefix = (cs & 0x80) ? "TIDAL " : (cs & 0x100) ? "Qobuz " : (cs & 0x800) ? "KKBOX " : "";
    std::string out = prefix + loom::base::toUpperAscii(s(src, "Format"));
    const int64_t rate = fieldOr(src, "SampleRate", Value(0)).toLongLong();
    if (rate > 0)
        out += ' ' + rateLabel(rate);
    const int bits = fieldOr(src, "BitsPerSample", Value(0)).toInt();
    if (bits > 1 && quality == 3)
        out += std::format(" {}bit", bits);
    const int ch = fieldOr(src, "Channels", Value(0)).toInt();
    if (ch > 0)
        out += std::format(" {}ch", ch);
    const int kbps = fieldOr(src, "BitRate", Value(0)).toInt();
    if (kbps > 0 && quality != 3)
        out += std::format(" {}kbps", kbps);
    if (b(src, "IsDts"))
        out += " DTS";
    const int64_t mqa = fieldOr(src, "MQASampleRate", Value(0)).toLongLong();
    if (mqa > 0)
        out += ", MQA " + rateLabel(mqa);
    return loom::base::trimmed(out);
}

Json stageMap(const ObjectGraph &g, const RoonObject *el, bool firstOutput, bool &sawOutput, SpVars vars = {})
{
    const bool sawOutputBefore = sawOutput;
    const int q = fieldOr(el, "Quality", Value(0)).toInt();
    Json st = Json::object();
    st["uid"] = fieldOr(el, "UniqueId", Value(0)).toInt();
    st["quality"] = std::string(qualityKey(q));
    st["label"] = qualityLabel(q);
    st["tone"] = qualityTone(q);
    // The Qt object kept its fields in a QVariantHash (arbitrary order); sorted here so the first
    // object-typed member is the same every run.
    std::map<std::string, const Value *> sortedFields;
    for (const auto &[key, value] : el->fields)
        sortedFields.emplace(key, &value);
    for (const auto &[kind, valuePtr] : sortedFields) {
        if (!valuePtr->isRef())
            continue;
        const RoonObject *sub = g.object(valuePtr->refOid());
        if (!sub)
            continue;
        StageText t{nullptr, nullptr};
        if (const auto tt = stageTexts().find(kind); tt != stageTexts().end())
            t = tt->second;
        std::string title = t.title ? std::string(t.title) : kind;
        std::string sub_;
        auto fromTo = [&](const char *a, const char *b2, bool rates) {
            const int64_t f = fieldOr(sub, a, Value(0)).toLongLong(), to = fieldOr(sub, b2, Value(0)).toLongLong();
            return rates ? rateLabel(f) + " to " + rateLabel(to)
                         : std::format("{}bit to {}bit", f, to);
        };
        if (kind == "Source") sub_ = sourceSubtitle(sub, q);
        else if (kind == "UpgradeBitDepth" || kind == "Truncate") sub_ = fromTo("FromBitsPerSample", "ToBitsPerSample", false);
        else if (kind == "MQBRestore") sub_ = fromTo("FromBitsPerSample", "ToBitsPerSample", false) + " with MQA signaling";
        else if (kind == "MQBPreserve") sub_ = "MQA signaling";
        else if (kind == "VolumeNormalization" || kind == "HeadroomGain" || kind == "AnalogVolume") sub_ = fmtDb(d(sub, "GainDb"));
        else if (kind == "DigitalVolume") {
            if (s(sub, "SubType") == "leedh") title = "Leedh volume control";
            sub_ = fmtDb(d(sub, "GainDb"));
        }
        else if (kind == "CrossFade") sub_ = std::format("{}ms", fieldOr(sub, "Milliseconds", Value(0)).toInt());
        else if (kind == "SampleRateConversion" || kind == "DsdSampleRateConversion") sub_ = fromTo("FromSampleRate", "ToSampleRate", true);
        else if (kind == "DsdToPcm") sub_ = fromTo("FromSampleRate", "ToSampleRate", true) + " PCM";
        else if (kind == "PcmToDsd") sub_ = rateLabel(fieldOr(sub, "ToSampleRate", fieldOr(sub, "SampleRate", Value(0))).toLongLong());
        else if (kind == "DsdEncapsulate") sub_ = s(sub, "Method") == "dop" ? std::string("DSD over PCM v1.0 (DoP)") : s(sub, "Method");
        else if (kind == "Dither") sub_ = std::format("{}bit", fieldOr(sub, "SignificantBits", Value(0)).toInt());
        else if (kind == "Convolution") sub_ = std::format("{} paths, {} taps", fieldOr(sub, "PathCount", Value(0)).toInt(), fieldOr(sub, "TapCount", Value(0)).toInt());
        else if (kind == "ParametricEQ") {
            const int n = fieldOr(sub, "FilterCount", Value(0)).toInt();
            sub_ = !s(sub, "PresetName").empty() ? s(sub, "PresetName") : n == 1 ? std::string("1 band") : std::format("{} bands", n);
        }
        else if (kind == "ProceduralEQ") {
            const int n = fieldOr(sub, "FilterCount", Value(0)).toInt();
            sub_ = n == 1 ? std::string("1 operation") : std::format("{} operations", n);
        }
        else if (kind == "Output") {
            if (!sawOutput && firstOutput && !s(sub, "Model").empty())
                title = s(sub, "Model");
            sawOutput = true;
            sub_ = outputTypeLabel(outputTypeName(sub->field("OutputType")));
        }
        else if (kind == "Raat") {
            const RoonObject *dev = g.object(sub->ref("Device"));
            const std::string name = dev ? (s(dev, "DisplayName").empty() ? s(dev, "Name") : s(dev, "DisplayName")) : std::string();
            if (!name.empty())
                title = name;
            sub_ = "Roon Advanced Audio Transport";
        }
        else if (kind == "DSP") sub_ = s(sub, "SubType");
        else if (kind == "Amplifier") sub_ = s(sub, "Method");
        // Roon's own texts (win_signal_path, SignalPathTexts2.inc): the title (Output and RAAT keep the device names above),
        // the explanation, the subtitle where none was built above, and the bubble.
        vars.firstOutput = kind == "Output" && firstOutput && !sawOutputBefore;
        const SpTexts sp = signalPathTexts(g, *el, kind, sub, vars);
        if (sp.haveTitle && kind != "Output" && kind != "Raat")
            title = sp.title;
        if (sub_.empty() && sp.haveSubtitle)
            sub_ = sp.subtitle;
        st["kind"] = kind;
        st["title"] = title;
        st["subtitle"] = sub_;
        st["bubble"] = sp.bubble;
        st["learnMore"] = sp.haveExplanation ? sp.explanation
                        : t.learnMore && *t.learnMore ? std::string(t.learnMore)
                                                      : std::string("Unknown element in the Signal path. Check to make sure your software is up to date.");
        break;
    }
    if (!st.contains("kind")) {
        st["kind"] = "unknown";
        st["title"] = "Unknown filter";   // win_signal_path's title fall-through
        st["bubble"] = vars.last ? std::string("signal_path_default_output") : std::string();
        st["subtitle"] = "";
        st["learnMore"] = "Unknown element in the Signal path. Check to make sure your software is up to date.";
    }
    return st;
}

Json signalPathOf(const ObjectGraph &g, const RoonObject *sp)
{
    Json stages = Json::array();
    bool sawOutput = false;
    const auto elements = refList(g, sp ? sp->ref("Elements") : 0);
    bool sawMqa = false;
    for (const RoonObject *el : elements) {
        SpVars vars;
        vars.last = el == elements.back();
        vars.firstMqa = el->ref("MQA") && !sawMqa;
        if (el->ref("MQA"))
            sawMqa = true;
        stages.push_back(stageMap(g, el, true, sawOutput, vars));
    }
    const int q = fieldOr(sp, "Quality", Value(0)).toInt();
    Json m = Json::object();
    m["quality"] = std::string(qualityKey(q));
    m["label"] = qualityLabel(q);
    m["tone"] = qualityTone(q);
    m["clipping"] = b(sp, "IsClipping");
    m["processingSpeed"] = fieldOr(sp, "ProcessingSpeed", Value()).toJson();
    m["dropoutCount"] = fieldOr(sp, "DropoutCount", Value(0)).toInt();
    m["dropoutSeconds"] = d(sp, "DropoutSeconds");
    m["stages"] = stages;
    return m;
}

} // namespace

// ---- signal path -------------------------------------------------------------------------

void LiveSource2::publishSignalPath()
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon.setSignalPath(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zsp = g.object(zone->ref("SignalPath"));
    Json out = signalPathOf(g, zsp);
    out.erase("stages");
    Json endpoints = Json::array();
    bool clipping = false;
    for (const RoonObject *ep : refList(g, zone->ref("Endpoints"))) {
        const RoonObject *sp = g.object(ep->ref("SignalPath"));
        const bool avail = fieldOr(ep, "IsAvailable", Value(true)).toBool();
        Json e = signalPathOf(g, sp);
        e["id"] = oidStr(ep->oid);
        e["name"] = s(ep, "Name").empty() ? std::string("Unnamed") : s(ep, "Name");
        e["available"] = avail;
        const RoonObject *dev = g.object(ep->ref("Device"));
        const RoonObject *cc = dev ? g.object(dev->ref("CommonConfig")) : nullptr;
        e["supportsMuse"] = b(cc, "SupportsDspConfig");
        if (avail && sp && b(sp, "IsClipping"))
            clipping = true;
        endpoints.push_back(e);
    }
    out["clipping"] = clipping;
    if (clipping)
        out["tone"] = "red";
    const std::string q = loom::base::jstr(out, "quality");
    out["clickable"] = clipping || q == "LowQuality" || q == "HighQuality" || q == "Lossless" || q == "Enhanced";
    out["tooltip"] = clipping ? std::string("Clipping") : loom::base::jstr(out, "label");
    out["endpoints"] = endpoints;
    m_roon.setSignalPath(out);
}

// ---- MUSE model --------------------------------------------------------------------------

void LiveSource2::publishZoneDsp()
{
    publishSignalPath();
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon.setZoneDsp(Json::object());
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zone = internalZone();
    Json out = Json::object();
    // Endpoints of the zone that have a DspConfig (a grouped zone has one per endpoint).
    Json eps = Json::array();
    std::vector<const RoonObject *> zoneEndpoints;
    if (zone)
        zoneEndpoints = refList(g, zone->ref("Endpoints"));
    for (const RoonObject *ep : zoneEndpoints) {
        const RoonObject *dev = g.object(ep->ref("Device"));
        const RoonObject *cc = dev ? g.object(dev->ref("CommonConfig")) : nullptr;
        if (b(cc, "SupportsDspConfig")) {
            Json e = Json::object();
            e["oid"] = oidStr(ep->oid);
            e["name"] = s(ep, "Name");
            eps.push_back(e);
        }
    }
    out["endpoints"] = eps;
    out["endpoint"] = oidStr(m_dspEndpointOid);
    const RoonObject *cfg = m_dspConfigOid ? g.object(m_dspConfigOid) : nullptr;
    out["supported"] = !eps.empty();
    out["loading"] = m_dspLoading;
    if (!cfg || !cfg->loaded) {
        m_dspSubtree.clear();
        m_roon.setZoneDsp(out);
        return;
    }
    {
        const std::unordered_set<uint64_t> reach = g.reachableFrom({m_dspConfigOid});
        m_dspSubtree = std::set<uint64_t>(reach.begin(), reach.end());
    }

    const RoonObject *ap = g.object(cfg->ref("ActivePreset"));
    Json presets = Json::array();
    const RoonObject *presetBox = g.object(cfg->ref("DspPresets"));
    for (const RoonObject *p : refList(g, presetBox ? presetBox->ref("Presets") : 0)) {
        Json row = Json::object();
        row["oid"] = oidStr(p->oid);
        row["name"] = s(p, "Name");
        presets.push_back(row);
    }
    Json eqPresets = Json::array();
    const RoonObject *eqBox = g.object(cfg->ref("ParametricEqualizerPresets"));
    for (const RoonObject *p : refList(g, eqBox ? eqBox->ref("Presets") : 0)) {
        Json row = Json::object();
        row["oid"] = oidStr(p->oid);
        row["name"] = s(p, "Name");
        eqPresets.push_back(row);
    }
    Json addTypes = Json::array();
    for (const Value &k : valueList(g, cfg->ref("AddItemTypes"))) {
        const auto lt = addTypeLabels().find(k.toString());
        Json row = Json::object();
        row["value"] = k.toString();
        row["label"] = lt == addTypeLabels().end() ? prettyKey(k.toString()) : lt->second;
        addTypes.push_back(row);
    }

    Json config = Json::object();
    config["oid"] = oidStr(cfg->oid);
    config["isEnabled"] = b(cfg, "IsEnabled");
    config["supportsActivePreset"] = b(cfg, "SupportsActivePreset");
    if (ap) {
        Json apj = Json::object();
        apj["oid"] = oidStr(ap->oid);
        apj["name"] = s(ap, "Name");
        config["activePreset"] = apj;
    } else {
        config["activePreset"] = Json(nullptr);
    }
    config["activePresetIsModified"] = b(cfg, "ActivePresetIsModified");
    config["autoApply"] = b(cfg, "AutoApply");
    config["isApplyPending"] = b(cfg, "IsApplyPending");
    config["canBypass"] = b(cfg, "CanBypassFilters");
    config["canRestore"] = b(cfg, "CanRestoreFilters");
    config["isBypass"] = b(cfg, "IsBypassFilters");
    config["supportsOpenHeadphones"] = b(cfg, "SupportsOpenHeadphones");
    config["presets"] = presets;
    config["eqPresets"] = eqPresets;
    config["addTypes"] = addTypes;
    out["config"] = config;

    Json items = Json::array();
    for (const char *group : {"BeforeItems", "Items", "AfterItems"}) {
        const std::vector<const RoonObject *> list = refList(g, cfg->ref(group));
        const bool movable = std::strcmp(group, "Items") == 0;
        for (size_t i = 0; i < list.size(); ++i) {
            const RoonObject *it = list.at(i);
            Json item = Json::object();
            item["oid"] = oidStr(it->oid);
            item["enabled"] = b(it, "IsEnabled");
            item["canToggle"] = b(it, "SupportsSetEnabled");
            item["canRemove"] = b(it, "SupportsRemove");
            item["canMoveUp"] = movable && i > 0;
            item["canMoveDown"] = movable && i + 1 < list.size();
            item["group"] = std::strcmp(group, "BeforeItems") == 0 ? std::string("before")
                          : movable ? std::string("items") : std::string("after");
            std::string kind = "unknown", title = "Unknown filter";
            const RoonObject *sub = nullptr;
            for (const ItemKind &k : itemKinds()) {
                if (const uint64_t so = it->ref(k.field)) {
                    kind = k.kind;
                    title = k.title;
                    sub = g.object(so);
                    break;
                }
            }
            item["kind"] = kind;
            item["title"] = title;
            item["subOid"] = sub ? oidStr(sub->oid) : std::string();
            if (sub && sub->loaded)
                describeItem(g, kind, sub, item);
            else
                item["controls"] = Json::array();
            items.push_back(item);
        }
    }
    out["items"] = items;
    // Compatibility with the DMS plugin's mini state and older frontends.
    out["enabled"] = b(cfg, "IsEnabled") && !b(cfg, "IsBypassFilters");
    out["activePreset"] = ap ? s(ap, "Name") : std::string();
    out["presets"] = presets;
    m_roon.setZoneDsp(out);
}

void LiveSource2::loadZoneDsp()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zone = internalZone();
    uint64_t commonCfgOid = 0, endpointOid = 0, firstEp = 0, firstCc = 0;
    std::vector<const RoonObject *> zoneEndpoints;
    if (zone)
        zoneEndpoints = refList(g, zone->ref("Endpoints"));
    for (const RoonObject *ep : zoneEndpoints) {
        const RoonObject *dev = g.object(ep->ref("Device"));
        const RoonObject *cc = dev ? g.object(dev->ref("CommonConfig")) : nullptr;
        if (!b(cc, "SupportsDspConfig"))
            continue;
        if (!firstEp) {
            firstEp = ep->oid;
            firstCc = cc->oid;
        }
        if (ep->oid == m_dspEndpointOid) {
            endpointOid = ep->oid;
            commonCfgOid = cc->oid;
        }
    }
    if (!endpointOid) {
        endpointOid = firstEp;
        commonCfgOid = firstCc;
    }
    m_dspEndpointOid = endpointOid;
    if (!commonCfgOid) {
        if (m_dspConfigOid)
            m_session->release(m_dspConfigOid);
        m_dspConfigOid = 0;
        m_dspLoading = false;
        publishZoneDsp();
        return;
    }
    m_dspLoading = true;
    publishZoneDsp();
    const int seq = ++m_dspLoadSeq;
    const auto life = m_life.guard();
    m_session->call(commonCfgOid, "AudioDeviceCommonConfig", "GetDspConfig",
                    {"ResultCallback<DspConfig>"}, {}, [this, life, seq](const CallResult &r) {
        if (!life || seq != m_dspLoadSeq)
            return;
        m_dspLoading = false;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t oid = v.isRef() ? v.refOid() : 0;
        if (m_dspConfigOid && m_dspConfigOid != oid)
            m_session->release(m_dspConfigOid);
        if (oid && oid != m_dspConfigOid)
            m_session->retain(oid);
        m_dspConfigOid = oid;
        if (!r.success)
            m_roon.notify(std::format("Roon couldn't open MUSE for this zone ({}).", r.status));
        publishZoneDsp();
    }, 10000);
}

void LiveSource2::museFollowZone()
{
    const RoonObject *zone = internalZone();
    std::string key;
    if (zone) {
        key = std::to_string(zone->oid);
        for (const RoonObject *ep : refList(m_session->graph(), zone->ref("Endpoints")))
            key += ',' + std::to_string(ep->oid);
    }
    if (key == m_dspZoneKey)
        return;
    m_dspZoneKey = key;
    loadZoneDsp();
}

void LiveSource2::museObjectChanged(uint64_t oid, const std::string &type)
{
    if (type.ends_with(".Swim") || type.ends_with(".Queue"))
        publishRadio();
    if (m_dspSubtree.contains(oid) || type.ends_with(".DspConfig"))
        m_museTimer.start();
    else if (type.ends_with(".SignalPath") || loom::base::contains(type, "SignalPathElement"))
        m_signalPathTimer.start();
}

// ---- MUSE commands -----------------------------------------------------------------------

bool LiveSource2::handleMuseCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{
        "loadZoneDsp", "dspSelectEndpoint", "setDspEnabled",
        "loadDspPreset", "setDspItemEnabled", "dspSet",
        "dspApply", "dspSetAutoApply", "dspBypass", "dspRestore",
        "dspReset", "dspSaveActive", "dspRevert", "dspSavePreset",
        "dspRenamePreset", "dspDeletePreset", "dspAddItem", "dspRemoveItem",
        "dspMoveItem", "dspSetSpec", "dspEqLoadPreset", "dspEqReset",
        "dspEqSavePreset", "dspEqRenamePreset", "dspEqDeletePreset",
        "dspPeqAddFilter", "dspPeqRemoveFilter", "dspPeqMoveFilter",
        "dspRemixAddRule", "dspRemixRemoveRule", "dspConvolutionUpload",
        "dspConvolutionClear", "dspHeadphoneLoad", "dspHeadphoneSetPreset",
        "dspHeadphoneExport", "dspHeadphoneSetCustomUrl", "dspHeadphoneBrowse",
    };
    if (!mine.contains(command))
        return false;
    if (command == "loadZoneDsp") {
        loadZoneDsp();
        return true;
    }
    if (command == "dspSelectEndpoint") {
        m_dspEndpointOid = loom::base::juint64(args, "oid");
        loadZoneDsp();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready || !m_dspConfigOid)
        return true;
    const ObjectGraph &g = m_session->graph();
    const uint64_t cfg = m_dspConfigOid;
    const auto life = m_life.guard();
    auto done = [this, life](const std::string &what) {
        return [this, life, what](const CallResult &r) {
            if (!life)
                return;
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't {} ({}).", what, r.status));
            m_museTimer.start();
        };
    };
    // Only objects under the retained DspConfig may be addressed (never a released one).
    auto target = [&](const char *key) -> const RoonObject * {
        const uint64_t oid = loom::base::juint64(args, key);
        if (!oid || !m_dspSubtree.contains(oid))
            return nullptr;
        return g.object(oid);
    };
    auto cfgCall = [&](const char *method, const std::vector<std::string> &types, const Bytes &a, const std::string &what) {
        m_session->call(cfg, "DspConfig", method, types, a, done(what), 10000);
    };
    const std::string cb = "ResultCallback";

    if (command == "setDspEnabled") {
        cfgCall("SetEnabled", {"bool", cb}, Args().boolean(loom::base::jbool(args, "on")).data(), "change MUSE");
    } else if (command == "dspApply") {
        m_session->callNoReply(cfg, "DspConfig", "Apply", {}, {});
        m_museTimer.start();
    } else if (command == "dspSetAutoApply") {
        cfgCall("SetAutoApply", {"bool", cb}, Args().boolean(loom::base::jbool(args, "on")).data(), "change auto apply");
    } else if (command == "dspBypass") {
        cfgCall("BypassFilters", {cb}, {}, "bypass the filters");
    } else if (command == "dspRestore") {
        cfgCall("RestoreFilters", {cb}, {}, "restore the filters");
    } else if (command == "dspReset") {
        cfgCall("ResetToDefault", {cb}, {}, "reset MUSE");
    } else if (command == "dspSaveActive") {
        cfgCall("SaveToActivePreset", {cb}, {}, "save the preset");
    } else if (command == "dspRevert") {
        cfgCall("RevertToActivePreset", {cb}, {}, "revert the preset");
    } else if (command == "loadDspPreset") {
        if (const RoonObject *p = target("oid"))
            cfgCall("LoadPreset", {"DspPreset", cb}, Args().ref(p->oid).data(), "load the preset");
    } else if (command == "dspSavePreset") {
        const uint64_t box = g.object(cfg) ? g.object(cfg)->ref("DspPresets") : 0;
        const std::string name = loom::base::trimmed(loom::base::jstr(args, "name"));
        if (box && !name.empty())
            m_session->call(box, "DspPresets", "Save", {"DspConfig", "string", cb},
                            Args().ref(cfg).str(name).data(), done("save the preset"), 10000);
    } else if (command == "dspRenamePreset" || command == "dspDeletePreset"
               || command == "dspEqRenamePreset" || command == "dspEqDeletePreset") {
        const bool eq = command.starts_with("dspEq");
        const std::string boxField = eq ? "ParametricEqualizerPresets" : "DspPresets";
        const std::string presetType = eq ? "ParametricEqualizerPreset" : "DspPreset";
        const uint64_t box = g.object(cfg) ? g.object(cfg)->ref(boxField) : 0;
        const RoonObject *p = target("oid");
        if (box && p) {
            if (command.ends_with("RenamePreset"))
                m_session->call(box, boxField, "Rename", {presetType, "string", cb},
                                Args().ref(p->oid).str(loom::base::trimmed(loom::base::jstr(args, "name"))).data(), done("rename the preset"), 10000);
            else
                m_session->call(box, boxField, "Delete", {presetType, cb}, Args().ref(p->oid).data(), done("delete the preset"), 10000);
        }
    } else if (command == "setDspItemEnabled") {
        if (const RoonObject *it = target("oid"))
            m_session->call(it->oid, "DspConfigItem", "SetEnabled", {"bool", cb},
                            Args().boolean(loom::base::jbool(args, "on")).data(), done("change the filter"), 10000);
    } else if (command == "dspAddItem") {
        const std::string type = loom::base::jstr(args, "type");
        if (!type.empty())
            m_session->call(cfg, "DspConfig", "AddItem", {"string", "ResultCallback<DspConfigItem>"},
                            Args().str(type).data(), done("add the filter"), 10000);
    } else if (command == "dspRemoveItem" || command == "dspMoveItem") {
        const RoonObject *it = target("oid");
        const RoonObject *c = g.object(cfg);
        if (!it || !c)
            return true;
        if (command == "dspRemoveItem") {   // any group, when the item says it can go
            m_session->call(cfg, "DspConfig", "RemoveItems", {"IList<DspConfigItem>", cb},
                            Args().refCollection({it->oid}).data(), done("remove the filter"), 10000);
        } else {   // only the user list (Items) can be reordered
            std::vector<uint64_t> order;
            for (const RoonObject *x : refList(g, c->ref("Items")))
                order.push_back(x->oid);
            const auto found = std::find(order.begin(), order.end(), it->oid);
            const std::ptrdiff_t i = found == order.end() ? -1 : found - order.begin();
            const std::ptrdiff_t j = i + (loom::base::jstr(args, "dir") == "up" ? -1 : 1);
            if (i < 0 || j < 0 || j >= std::ptrdiff_t(order.size()))
                return true;
            std::swap(order[size_t(i)], order[size_t(j)]);
            m_session->call(cfg, "DspConfig", "ReorderItems", {"IList<DspConfigItem>", cb},
                            Args().refCollection(order).data(), done("move the filter"), 10000);
        }
    } else if (command == "dspSet") {
        // Generic Set<Prop>(<declared type>, ResultCallback) on any object under the config.
        // IsEnabled is set through SetEnabled.
        const RoonObject *o = target("oid");
        const std::string prop = loom::base::jstr(args, "prop");
        if (!o || prop.empty())
            return true;
        const MemberInfo mi = memberInfo(g, o, prop);
        if (!mi.found) {
            m_roon.notify(std::format("MUSE: {} has no setting {}.", shortType(o), prop));
            return true;
        }
        const Json &v = loom::base::jget(args, "value");
        Args a;
        switch (mi.type) {
        case PropType::Bool: a.boolean(loom::base::jbool(v)); break;
        case PropType::Double: a.f64(loom::base::jdouble(v)); break;
        case PropType::Int: a.integer(loom::base::jint(v)); break;
        case PropType::String: a.str(loom::base::jstr(v)); break;
        case PropType::NullableInt: a.raw(serializeValue(int(PropType::NullableInt), v.is_null() ? Value() : Value(loom::base::jint(v)))); break;
        case PropType::NullableDouble: a.raw(serializeValue(int(PropType::NullableDouble), v.is_null() ? Value() : Value(loom::base::jdouble(v)))); break;
        case PropType::Object: a.ref(loom::base::juint64(v)); break;
        default:
            m_roon.notify(std::format("MUSE: {}.{} can't be set from Loom yet.", shortType(o), prop));
            return true;
        }
        const std::string method = prop == "IsEnabled" ? std::string("SetEnabled") : "Set" + prop;
        m_session->call(o->oid, shortType(o), method, {mi.csType, cb}, a.data(), done(std::format("change {}", prop)), 10000);
    } else if (command == "dspSetSpec") {
        const RoonObject *o = target("oid");
        if (!o)
            return true;
        const Json spec = asObject(loom::base::jget(args, "spec"));
        BinaryWriter inner;
        const Json bands = asArray(loom::base::jget(spec, "bands"));
        inner.flexInt(int64_t(bands.size()));
        Remoting &rem = m_session->remoting();
        for (const Json &bv : bands) {
            const Json bm = asObject(bv);
            Fields f;
            f.emplace_back("Type", Value(loom::base::jstrOr(bm, "type", "equalize_frequency")));
            for (const auto &[key, member] : {std::pair{"q", "Q"}, std::pair{"gainDb", "GainDb"}, std::pair{"frequency", "Frequency"}})
                if (loom::base::jhas(bm, key) && !loom::base::jget(bm, key).is_null())
                    f.emplace_back(member, Value(loom::base::jdouble(loom::base::jget(bm, key))));
            if (loom::base::jhas(bm, "order") && !loom::base::jget(bm, "order").is_null())
                f.emplace_back("Order", Value(loom::base::jint(bm, "order")));
            f.emplace_back("IsEnabled", Value(loom::base::jboolOr(bm, "enabled", true)));
            inner.raw(buildStruct(rem, "Sooloos.Broker.Api.ParametricEqualizerBand", f));
        }
        BinaryWriter list;
        list.integer(int64_t(inner.size())).raw(inner.data());
        Fields sf;
        if (!loom::base::jget(spec, "yMinDb").is_null() && loom::base::jhas(spec, "yMinDb"))
            sf.emplace_back("YAxisMinDb", Value(loom::base::jdouble(spec, "yMinDb")));
        if (!loom::base::jget(spec, "yMaxDb").is_null() && loom::base::jhas(spec, "yMaxDb"))
            sf.emplace_back("YAxisMaxDb", Value(loom::base::jdouble(spec, "yMaxDb")));
        sf.emplace_back("GainDb", Value(loom::base::jdouble(spec, "gainDb")));
        sf.emplace_back("Bands", Value(list.data()));
        const Bytes specBytes = buildStruct(rem, "Sooloos.Broker.Api.ParametricEqualizerSpec", sf);
        m_session->call(o->oid, shortType(o), "SetSpec", {"ParametricEqualizerSpec", "bool", cb},
                        Args().raw(specBytes).boolean(loom::base::jboolOr(args, "apply", true)).data(), done("change the EQ"), 10000);
    } else if (command == "dspEqLoadPreset") {
        const RoonObject *o = target("oid");
        const RoonObject *p = g.object(loom::base::juint64(args, "preset"));
        if (o && p && m_dspSubtree.contains(p->oid))
            m_session->call(o->oid, shortType(o), "LoadPreset", {"ParametricEqualizerPreset", cb},
                            Args().ref(p->oid).data(), done("load the EQ preset"), 10000);
    } else if (command == "dspEqReset") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, shortType(o), "ResetToDefault", {cb}, {}, done("reset the EQ"), 10000);
    } else if (command == "dspEqSavePreset") {
        const RoonObject *o = target("oid");
        const uint64_t box = g.object(cfg) ? g.object(cfg)->ref("ParametricEqualizerPresets") : 0;
        const std::string name = loom::base::trimmed(loom::base::jstr(args, "name"));
        if (o && box && !name.empty())
            m_session->call(box, "ParametricEqualizerPresets", "Save", {"ParametricEqualizerConfig", "string", cb},
                            Args().ref(o->oid).str(name).data(), done("save the EQ preset"), 10000);
    } else if (command == "dspPeqAddFilter") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, "PEQItem", "AddFilter", {"string", "ResultCallback<PEQFilter>"},
                            Args().str(loom::base::jstr(args, "type")).data(), done("add the operation"), 10000);
    } else if (command == "dspPeqRemoveFilter" || command == "dspPeqMoveFilter") {
        const RoonObject *o = target("oid");
        const RoonObject *f = target("filter");
        if (!o || !f)
            return true;
        if (command == "dspPeqRemoveFilter") {
            m_session->call(o->oid, "PEQItem", "RemoveFilters", {"IList<PEQFilter>", cb},
                            Args().refCollection({f->oid}).data(), done("remove the operation"), 10000);
        } else {
            std::vector<uint64_t> order;
            for (const RoonObject *x : refList(g, o->ref("Filters")))
                order.push_back(x->oid);
            const auto found = std::find(order.begin(), order.end(), f->oid);
            const std::ptrdiff_t i = found == order.end() ? -1 : found - order.begin();
            const std::ptrdiff_t j = i + (loom::base::jstr(args, "dir") == "up" ? -1 : 1);
            if (i < 0 || j < 0 || j >= std::ptrdiff_t(order.size()))
                return true;
            std::swap(order[size_t(i)], order[size_t(j)]);
            m_session->call(o->oid, "PEQItem", "ReorderFilters", {"IList<PEQFilter>", cb},
                            Args().refCollection(order).data(), done("move the operation"), 10000);
        }
    } else if (command == "dspRemixAddRule") {
        const RoonObject *o = target("oid");   // the PEQRemix
        if (!o)
            return true;
        Remoting &rem = m_session->remoting();
        auto channel = [&](const Json &c) {
            Fields cf;
            cf.emplace_back("Name", Value(loom::base::jstr(c, "name")));
            cf.emplace_back("Channel", Value(loom::base::jint(c, "channel")));
            return buildStruct(rem, "Sooloos.Broker.Api.DspChannel", cf);
        };
        Fields createFields;
        createFields.emplace_back("InputChannel", Value(channel(asObject(loom::base::jget(args, "input")))));
        createFields.emplace_back("OutputChannel", Value(channel(asObject(loom::base::jget(args, "output")))));
        createFields.emplace_back("GainDb", Value(loom::base::jdouble(args, "gainDb")));
        const Bytes create = buildStruct(rem, "Sooloos.Broker.Api.PEQRemixRuleCreate", createFields);
        m_session->call(o->oid, "PEQRemix", "CreateRule", {"PEQRemixRuleCreate", cb},
                        Args().raw(create).data(), done("add the mixing rule"), 10000);
    } else if (command == "dspRemixRemoveRule") {
        const RoonObject *o = target("oid");
        const RoonObject *r = target("rule");
        if (o && r)
            m_session->call(o->oid, "PEQRemix", "RemoveRules", {"IList<PEQRemixRule>", cb},
                            Args().refCollection({r->oid}).data(), done("remove the mixing rule"), 10000);
    } else if (command == "dspConvolutionClear") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, "ConvolutionItem", "Clear", {cb}, {}, done("clear the filter"), 10000);
    } else if (command == "dspConvolutionUpload") {
        const RoonObject *o = target("oid");
        const std::string path = loom::base::jstr(args, "path");
        if (!o)
            return true;
        const auto file = loom::base::readFile(path);
        if (!file) {
            m_roon.notify(std::format("Couldn't read {}.", path));
            return true;
        }
        const Bytes &data = *file;
        const std::string name = path.substr(path.find_last_of('/') + 1);   // QFileInfo::fileName()
        auto parsed = [this, life](const CallResult &r) {
            if (!life)
                return;
            Json res = Json::object();
            if (r.success) {
                const Value m = m_session->graph().decodeReturnValue(r.payload);
                const bool ok = m["IsSuccess"].toBool();
                Json errs = Json::array();
                for (const Value &e : m_session->graph().decodeInlineList(m["Errors"].toByteArray())) {
                    Json err = Json::object();
                    err["file"] = e["FileName"].toJson();
                    err["line"] = e["LineNumber"].toJson();
                    err["error"] = e["ErrorKey"].toJson();
                    err["value"] = e["Value"].toJson();
                    errs.push_back(err);
                }
                res["ok"] = ok;
                res["errors"] = errs;
            } else {
                Json err = Json::object();
                err["error"] = r.status;
                Json errs = Json::array();
                errs.push_back(err);
                res["ok"] = false;
                res["errors"] = errs;
            }
            if (!loom::base::jbool(res, "ok"))
                m_roon.notify("Error loading convolution filter.");
            m_roon.setDspUploadResult(res);
            m_museTimer.start();
        };
        if (fieldOr(o, "SupportsChunkedFilterUpload", Value(false)).toBool() && data.size() > 512 * 1024) {
            const std::string id = loom::base::uuidV4();
            m_session->callNoReply(o->oid, "ConvolutionItem", "BeginUploadFilter", {"string", "string"},
                                   Args().str(id).str(name).data());
            for (size_t off = 0; off < data.size(); off += 256 * 1024)
                m_session->callNoReply(o->oid, "ConvolutionItem", "UploadFilterChunk", {"string", "byte[]"},
                                       Args().str(id).bytes(data.mid(off, 256 * 1024)).data());
            m_session->call(o->oid, "ConvolutionItem", "EndUploadFilter",
                            {"string", "ResultCallback<ConvolutionFilterParseResult>"}, Args().str(id).data(), parsed, 60000);
        } else {
            m_session->call(o->oid, "ConvolutionItem", "UploadFilter",
                            {"string", "byte[]", "ResultCallback<ConvolutionFilterParseResult>"},
                            Args().str(name).bytes(data).data(), parsed, 60000);
        }
    } else if (command == "dspHeadphoneBrowse") {
        // {oid: HeadphoneEqItem, vendor?: oid, query?: text}: no vendor/query -> the vendor list;
        // vendor -> its products; query -> products whose name matches (at most 100).
        const RoonObject *o = target("oid");
        if (!o)
            return true;
        const uint64_t vendor = loom::base::juint64(args, "vendor");
        const std::string query = loom::base::trimmed(loom::base::jstr(args, "query"));
        Json vendors = Json::array(), products = Json::array();
        auto productMap = [&](const RoonObject *p, const RoonObject *v) {
            Json presets = Json::array();
            for (const RoonObject *pr : refList(g, p->ref("Presets"))) {
                Json preset = Json::object();
                preset["oid"] = oidStr(pr->oid);
                preset["author"] = s(pr, "Author");
                preset["type"] = s(pr, "PresetType");
                preset["details"] = s(pr, "Details");
                presets.push_back(preset);
            }
            Json m = Json::object();
            m["oid"] = oidStr(p->oid);
            m["name"] = s(p, "Name");
            m["vendor"] = s(v, "Name");
            m["type"] = s(p, "Type");
            m["presets"] = presets;
            return m;
        };
        for (const RoonObject *v : refList(g, o->ref("Vendors"))) {
            const std::vector<const RoonObject *> prods = refList(g, v->ref("Products"));
            if (!vendor && query.empty()) {
                Json vj = Json::object();
                vj["oid"] = oidStr(v->oid);
                vj["name"] = s(v, "Name");
                vj["count"] = int64_t(prods.size());
                vendors.push_back(vj);
                continue;
            }
            if (vendor && v->oid != vendor)
                continue;
            for (const RoonObject *p : prods) {
                if (!query.empty() && !loom::base::containsCaseInsensitive(s(v, "Name") + ' ' + s(p, "Name"), query))
                    continue;
                if (products.size() < 100)
                    products.push_back(productMap(p, v));
            }
        }
        Json db = Json::object();
        db["vendor"] = oidStr(vendor);
        db["query"] = query;
        db["vendors"] = vendors;
        db["products"] = products;
        m_roon.setDspHeadphoneDb(db);
    } else if (command == "dspHeadphoneLoad") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, "HeadphoneEqItem", "Load", {cb}, {}, done("load the headphone database"), 30000);
    } else if (command == "dspHeadphoneSetPreset") {
        const RoonObject *o = target("oid");
        const uint64_t p = loom::base::juint64(args, "preset");
        if (o)
            m_session->call(o->oid, "HeadphoneEqItem", "SetPreset", {"OHDPreset", cb},
                            Args().ref(p).data(), done("pick the headphone preset"), 10000);
    } else if (command == "dspHeadphoneExport") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, "HeadphoneEqItem", "ExportToParametricEQ", {"string", cb},
                            Args().str(loom::base::jstr(args, "name")).data(), done("export to Parametric EQ"), 10000);
    } else if (command == "dspHeadphoneSetCustomUrl") {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, "HeadphoneEqItem", "SetCustomUrl", {"string", cb},
                            Args().str(loom::base::jstr(args, "url")).data(), done("set the custom repo"), 10000);
    }
    return true;
}

Json LiveSource2::museDump(uint64_t oid, int depth) const
{
    if (!m_session)
        return Json();
    std::function<Json(const Value &, int, std::set<uint64_t> &)> dump = [&](const Value &v, int dep, std::set<uint64_t> &seen) -> Json {
        const ObjectGraph &g = m_session->graph();
        if (!v.isRef())
            return v.isBytes() ? Json(loom::base::toHex(v.toByteArray())) : v.toJson();
        const uint64_t o2 = v.refOid();
        const RoonObject *o = g.object(o2);
        if (!o) {
            Json missing = Json::object();
            missing["_oid"] = std::to_string(o2);
            missing["_missing"] = true;
            return missing;
        }
        Json m = Json::object();
        m["_oid"] = std::to_string(o2);
        m["_type"] = shortType(o);
        m["_loaded"] = o->loaded;
        if (dep <= 0 || seen.contains(o2))
            return m;
        seen.insert(o2);
        if (o->isCollection) {
            Json items = Json::array();
            for (const Value &it : o->items)
                items.push_back(dump(it, dep - 1, seen));
            m["_items"] = items;
        }
        // Sorted, so the object that gets expanded first when two fields share one is the same every run.
        std::map<std::string, const Value *> sortedFields;
        for (const auto &[key, value] : o->fields)
            sortedFields.emplace(key, &value);
        for (const auto &[key, value] : sortedFields)
            m[key] = dump(*value, dep - 1, seen);
        return m;
    };
    std::set<uint64_t> seen;
    return dump(Value(ObjRef{oid}), depth, seen);
}

} // namespace loom::daemon2
