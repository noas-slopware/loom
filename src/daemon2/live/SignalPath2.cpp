// Roon's signal path texts (win_signal_path in the client's UI script): the stage titles, the "Learn more" explanations,
// the vendor DSP subtitles and the stage bubbles, as the generated rule tables in SignalPathTexts2.inc (made from the
// popup's disassembly, first match wins) and a small evaluator for them. LiveMuse2.cpp's stageMap() asks here.
#include "SignalPath2.h"

#include "SignalPathTexts2.inc"

#include <cmath>
#include <format>
#include <map>

namespace loom::daemon2 {

using loom::intern2::ObjectGraph;
using loom::intern2::RoonObject;
using loom::intern2::Value;

namespace {

struct Ctx {
    const ObjectGraph &g;
    const RoonObject &element;   // the SignalPathElement
    const std::string &kind;     // its member name: "DSP", "Output", ...
    const RoonObject *stage;     // the stage object
    const SpVars &vars;
};

// OutputSignalPathElementType ordinal -> name (Roon.Broker.Api/OutputSignalPathElementType.cs).
std::string outputTypeText(const Value &v)
{
    static const char *names[] = {
        "Meridian", "AirPlay", "Songcast", "RoonSpeakers", "Local_SharedMode_CoreAudio", "Local_ExclusiveMode_CoreAudio",
        "Local_SharedMode_Wasapi", "Local_ExclusiveMode_Wasapi", "Local_SharedMode_Android", "Local_ExclusiveMode_Android",
        "Local_Lossless", "Local_Asio", "Sonavox", "Raat", "Squeezebox", "Local_Alsa", "Local_Digital", "Local_Analog",
        "Local_Analog_Digital", "Local_Usb", "Local_Other", "HQPlayer", "Local_AES", "Local_I2S", "Sonos", "Local_Ravenna",
        "Local_Speakers", "Local_Headphones", "Local_BluOS", "Devialet", "Kef", "Local_CoreAudio_iOS", "SongcastDirect", "Cast",
        "Local_ExclusiveMode_Android_AA", "Local_SharedMode_Android_AA", "Bluetooth", "Local_MSB_ProISL"};
    if (v.isNumber()) {
        const int i = v.toInt();
        return i >= 0 && i < int(std::size(names)) ? names[i] : std::to_string(i);
    }
    return v.toString();
}

// A field path relative to the stage ("SubType", "Preset.Author") or another stage ("Output.OutputType"); "@Stage" is the
// element's own member. Missing -> invalid Value.
Value lookup(const Ctx &c, const std::string &path, bool *ok)
{
    *ok = true;
    std::vector<std::string> parts;
    for (size_t at = 0;;) {
        const size_t dot = path.find('.', at);
        parts.push_back(path.substr(at, dot == std::string::npos ? std::string::npos : dot - at));
        if (dot == std::string::npos)
            break;
        at = dot + 1;
    }
    if (parts.front().starts_with("@")) {
        const std::string member = parts.front().substr(1);
        return c.element.field(member);
    }
    const RoonObject *obj = c.stage;
    size_t i = 0;
    // "Stage.Field" when the first part names another element member.
    if (parts.size() > 1 && c.element.fields.contains(parts.front()) && parts.front() != c.kind) {
        obj = c.g.object(c.element.ref(parts.front()));
        i = 1;
    } else if (parts.size() > 1 && parts.front() == c.kind) {
        i = 1;
    }
    Value v;
    for (; i < parts.size(); ++i) {
        if (!obj)
            return {};
        v = obj->field(parts[i]);
        if (i + 1 < parts.size())
            obj = v.isRef() ? c.g.object(v.refOid()) : nullptr;
    }
    return v;
}

std::string text(const Ctx &, const std::string &field, const Value &v)
{
    if (field.ends_with("OutputType"))
        return outputTypeText(v);
    if (v.isBool())
        return v.toBool() ? "true" : "false";
    return v.toString();
}

bool truthy(const Value &v)
{
    if (!v.isValid())
        return false;
    if (v.isBool())
        return v.toBool();
    if (v.isNumber())
        return v.toDouble() != 0;
    if (v.isString() || v.isBytes())
        return !v.toString().empty();
    return true;
}

// One condition expression; *supported false for what the evaluator can't decide (endpoint paths, helper calls).
bool condition(const Ctx &c, std::string e, bool *supported)
{
    while (!e.empty() && e.front() == ' ')
        e.erase(0, 1);
    while (!e.empty() && e.back() == ' ')
        e.pop_back();
    if (e.find("||") != std::string::npos || e.starts_with("(") || e.find("endpoint.") != std::string::npos) {
        *supported = false;
        return false;
    }
    if (e.starts_with("$")) {
        const std::string var = e.substr(1);
        if (var == "is_first_output_element")
            return c.vars.firstOutput;
        if (var == "is_first_mqa_element")
            return c.vars.firstMqa;
        if (var == "lastitem")
            return c.vars.last;
        *supported = false;
        return false;
    }
    bool ok = true;
    for (const char *op : {"==", "!=", "<", ">"}) {
        const size_t at = e.find(op);
        if (at == std::string::npos)
            continue;
        const std::string a = e.substr(0, at), b = e.substr(at + std::string(op).size());
        const Value va = lookup(c, a, &ok);
        if (std::string(op) == "<" || std::string(op) == ">") {
            const Value vb = lookup(c, b, &ok);
            return std::string(op) == "<" ? va.toDouble() < vb.toDouble() : va.toDouble() > vb.toDouble();
        }
        const bool eq = b == "undef" ? !va.isValid() : (va.isValid() && text(c, a, va) == b);
        return std::string(op) == "==" ? eq : !eq;
    }
    if (e.starts_with("!"))
        return !truthy(lookup(c, e.substr(1), &ok));
    return truthy(lookup(c, e, &ok));
}

bool fieldTest(const Ctx &c, const char *field, const char *value, bool *supported)
{
    if (!field)
        return true;
    const std::string f = field;
    if (f == "@cond")
        return condition(c, value ? value : "", supported);
    if (f == "@all") {
        const std::string all = value ? value : "";
        for (size_t at = 0;;) {
            const size_t amp = all.find("&&", at);
            if (!condition(c, all.substr(at, amp == std::string::npos ? std::string::npos : amp - at), supported))
                return false;
            if (amp == std::string::npos)
                return true;
            at = amp + 2;
        }
    }
    bool ok = true;
    const Value v = lookup(c, f, &ok);
    const std::string want = value ? value : "";
    if (want == "@truthy")
        return truthy(v);
    if (want == "undef")
        return !v.isValid();
    return v.isValid() && text(c, f, v) == want;
}

std::string dbText(double v, bool plus)
{
    std::string s = std::format("{:.1f}", v);
    if (s == "-0.0")
        s = "0.0";
    return (plus && v >= 0 ? "+" : "") + s + "dB";
}

std::string rateText(int64_t hz, bool dsd)
{
    static const std::map<int64_t, const char *> pcm = {{44100, "44.1kHz"}, {48000, "48kHz"}, {88200, "88.2kHz"}, {96000, "96kHz"},
                                                        {176400, "176.4kHz"}, {192000, "192kHz"}, {352800, "352.8kHz"}, {384000, "384kHz"},
                                                        {705600, "705.6kHz"}, {768000, "768kHz"}};
    if (const auto it = pcm.find(hz); it != pcm.end())
        return it->second;
    if (dsd) {
        static const std::map<int64_t, const char *> d = {{2822400, "DSD64"}, {5644800, "DSD128"}, {11289600, "DSD256"},
                                                          {22579200, "DSD512"}, {45158400, "DSD1024"}, {3072000, "DSD64x48"},
                                                          {6144000, "DSD128x48"}, {12288000, "DSD256x48"}, {24576000, "DSD512x48"},
                                                          {49152000, "DSD1024x48"}};
        if (const auto it = d.find(hz); it != d.end())
            return it->second;
    } else if (hz > 1000000) {
        return std::format("{:.3f}MHz", double(hz) / 1e6);
    }
    return std::format("{}kHz", hz / 1000);
}

// The template's placeholders; *supported false when one needs what loomd doesn't evaluate.
std::string render(const Ctx &c, const std::string &t, bool *supported)
{
    std::string out;
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '\\' && i + 1 < t.size()) {
            out += t[++i];
            continue;
        }
        if (t[i] != '$' || i + 1 >= t.size() || t[i + 1] != '{') {
            out += t[i];
            continue;
        }
        const size_t end = t.find('}', i);
        if (end == std::string::npos) {
            *supported = false;
            return out;
        }
        const std::string ph = t.substr(i + 2, end - i - 2);
        i = end;
        bool ok = true;
        if (ph.starts_with("global:")) {
            if (ph.find("branding_product_radio") != std::string::npos)
                out += "Roon Radio";
            else if (ph.find("branding_product") != std::string::npos)
                out += "Roon";
            else
                *supported = false;
        } else if (ph.starts_with("call:")) {
            const size_t open = ph.find('('), close = ph.rfind(')');
            const std::string fn = ph.substr(5, open - 5), arg = open == std::string::npos ? std::string() : ph.substr(open + 1, close - open - 1);
            const Value v = lookup(c, arg, &ok);
            if (fn == "db_to_s" || fn == "db_to_s_with_plus")
                out += dbText(v.toDouble(), fn == "db_to_s_with_plus");
            else if (fn == "number_to_s_with_plus")
                out += (v.toDouble() >= 0 ? "+" : "") + std::format("{:.1f}", v.toDouble());
            else if (fn == "srate_to_s" || fn == "srate_to_s_no_dsd")
                out += rateText(v.toLongLong(), fn == "srate_to_s");
            else if (fn == "bits_to_s")
                out += v.toInt() == 64 ? std::string("64bit Float") : v.toInt() == 1 ? std::string("DSD") : std::format("{}bit", v.toInt());
            else
                *supported = false;
        } else if (ph.starts_with("if ") || ph.starts_with("endpoint.") || ph.starts_with("path:")) {
            *supported = false;
        } else {
            const Value v = lookup(c, ph, &ok);
            if (v.isNumber() && !v.isBool() && v.toDouble() != std::floor(v.toDouble()))
                out += std::format("{}", v.toDouble());
            else
                out += text(c, ph, v);
        }
    }
    return out;
}

template <size_t N>
bool evaluate(const SpRule (&rules)[N], const Ctx &c, std::string *out)
{
    for (const SpRule &r : rules) {
        if (r.stage && c.kind != r.stage)
            continue;
        bool supported = true;
        if (!fieldTest(c, r.field, r.value, &supported) || !supported)
            continue;
        if (!fieldTest(c, r.field2, r.value2, &supported) || !supported)
            continue;
        const std::string t = render(c, r.text ? r.text : "", &supported);
        if (!supported)
            return false;
        *out = t;
        return true;
    }
    return false;
}

} // namespace

SpTexts signalPathTexts(const ObjectGraph &g, const RoonObject &element, const std::string &kind, const RoonObject *stage, const SpVars &vars)
{
    const Ctx c{g, element, kind, stage, vars};
    SpTexts t;
    t.haveTitle = evaluate(kSpTitles, c, &t.title);
    t.haveExplanation = evaluate(kSpExplanations, c, &t.explanation);
    t.haveSubtitle = evaluate(kSpSubtitles, c, &t.subtitle);
    evaluate(kSpBubbles, c, &t.bubble);
    return t;
}

} // namespace loom::daemon2
