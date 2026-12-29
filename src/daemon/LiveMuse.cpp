// LiveSource: MUSE (the per-endpoint DspConfig) and the signal path, the way the official client's
// settings_dsp page and win_signal_path popup read them. Everything is read from the retained
// object graph; every edit is one call on the object it belongs to and the new state comes back as
// object updates (nothing polls). See docs/ipc-protocol.md, "MUSE" and "Signal path".
#include "LiveSource.h"
#include "RoonController.h"

#include "intern/Args.h"
#include "intern/Session.h"
#include "intern/Wire.h"

#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QUuid>

namespace loom {

using namespace intern;

namespace {

// ---- generic graph helpers ----------------------------------------------------------------

QString shortType(const RoonObject *o)
{
    return o ? o->typeName.section(QLatin1Char('.'), -1) : QString();
}

// Plain values of a DataList<string|int|double> (refs are skipped).
QVariantList valueList(const ObjectGraph &g, quint64 oid)
{
    QVariantList out;
    if (const RoonObject *l = g.object(oid))
        for (const QVariant &v : l->items)
            if (v.metaType() != QMetaType::fromType<ObjRef>())
                out.append(v);
    return out;
}

QList<const RoonObject *> refList(const ObjectGraph &g, quint64 oid)
{
    return g.resolveItems(g.object(oid));
}

QString oidStr(quint64 oid) { return QString::number(oid); }

// The PropType and declared C# type of one member of an object's type ("double", "int?",
// "string", "AudezePreset"), for building Set<Prop>(<type>, ResultCallback) calls.
struct MemberInfo {
    bool found = false;
    PropType type = PropType::Int;
    QString csType;
};
MemberInfo memberInfo(const ObjectGraph &g, const RoonObject *o, const QString &prop)
{
    MemberInfo mi;
    const TypeDef *td = o ? g.type(o->typeId) : nullptr;
    if (!td)
        return mi;
    const qsizetype i = td->memberNames.indexOf(prop);
    if (i < 0)
        return mi;
    mi.found = true;
    mi.type = td->memberTypes.at(i);
    QString t = td->memberFullNames.at(i).section(QLatin1Char(' '), 0, 0);
    if (t.startsWith(QLatin1String("Sooloos.Broker.Api.")))
        t = t.mid(19);
    mi.csType = t;
    return mi;
}

QVariant fieldOr(const RoonObject *o, const char *name, const QVariant &def)
{
    if (!o)
        return def;
    const auto it = o->fields.constFind(QLatin1String(name));
    return it == o->fields.cend() || !it->isValid() ? def : *it;
}
bool b(const RoonObject *o, const char *name) { return fieldOr(o, name, false).toBool(); }
double d(const RoonObject *o, const char *name, double def = 0) { return fieldOr(o, name, def).toDouble(); }
QString s(const RoonObject *o, const char *name) { return fieldOr(o, name, QString()).toString(); }

// ---- labels (Roon's own wording, ui.broox settings_dsp / popups.broo) ----------------------

const QHash<QString, QString> &addTypeLabels()
{
    static const QHash<QString, QString> t{
        {QStringLiteral("peq"), QStringLiteral("Procedural EQ")},
        {QStringLiteral("parametric_equalizer"), QStringLiteral("Parametric EQ")},
        {QStringLiteral("convolution"), QStringLiteral("Convolution")},
        {QStringLiteral("audeze_presets"), QStringLiteral("Audeze presets")},
        {QStringLiteral("audeze_spatializer"), QStringLiteral("Audeze room emulation")},
        {QStringLiteral("speaker_setup"), QStringLiteral("Speaker setup")},
        {QStringLiteral("bs2b"), QStringLiteral("Crossfeed")},
        {QStringLiteral("radiance"), QStringLiteral("Radiance")},
        {QStringLiteral("headroom_adjustment"), QStringLiteral("Headroom management")},
        {QStringLiteral("sample_rate_conversion"), QStringLiteral("Sample rate conversion")},
        {QStringLiteral("open_headphones"), QStringLiteral("Headphone EQ")},
    };
    return t;
}

QString prettyKey(const QString &key)
{
    QString out = key;
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!out.isEmpty())
        out[0] = out[0].toUpper();
    return out;
}

QString optionLabel(const QString &prop, const QString &key)
{
    static const QHash<QString, QHash<QString, QString>> t{
        {QStringLiteral("SRCFilterType"), {{QStringLiteral("linear_phase"), QStringLiteral("Precise, linear phase")},
                                           {QStringLiteral("minimum_phase"), QStringLiteral("Precise, minimum phase")},
                                           {QStringLiteral("linear_phase_smooth"), QStringLiteral("Smooth, linear phase")},
                                           {QStringLiteral("minimum_phase_smooth"), QStringLiteral("Smooth, minimum phase")}}},
        {QStringLiteral("DSDModulator"), {{QStringLiteral("order5"), QStringLiteral("5th order")},
                                          {QStringLiteral("order7"), QStringLiteral("7th order")},
                                          {QStringLiteral("clans_order5"), QStringLiteral("5th order (CLANS)")},
                                          {QStringLiteral("clans_order7"), QStringLiteral("7th order (CLANS)")}}},
        {QStringLiteral("DsdToPcmFilter"), {{QStringLiteral("lowpass_24khz"), QStringLiteral("Conservative (24kHz Low pass filter)")},
                                            {QStringLiteral("lowpass_30khz"), QStringLiteral("Recommended (30kHz Low pass filter)")},
                                            {QStringLiteral("lowpass_50khz"), QStringLiteral("Permissive (50kHz Low pass filter)")},
                                            {QStringLiteral("none"), QStringLiteral("Unfiltered (Use with caution)")}}},
        {QStringLiteral("SampleRateConversionMode"), {{QStringLiteral("none"), QStringLiteral("Disabled")},
                                                      {QStringLiteral("power_of_2_upsampling"), QStringLiteral("Max PCM rate (power of 2)")},
                                                      {QStringLiteral("max_sample_rate"), QStringLiteral("Max PCM rate")},
                                                      {QStringLiteral("dsd"), QStringLiteral("DSD")},
                                                      {QStringLiteral("custom"), QStringLiteral("Custom")}}},
        {QStringLiteral("BS2BPreset"), {{QStringLiteral("default"), QStringLiteral("Default")},
                                        {QStringLiteral("cmoy"), QStringLiteral("Chu Moy's settings")},
                                        {QStringLiteral("meier"), QStringLiteral("Jan Meier's settings")},
                                        {QStringLiteral("custom"), QStringLiteral("Custom")}}},
        {QStringLiteral("TargetCurve"), {{QStringLiteral("flat"), QStringLiteral("Flat")}, {QStringLiteral("harman"), QStringLiteral("Harman")}}},
        {QStringLiteral("AudezeFilterType"), {{QStringLiteral("lowlatency"), QStringLiteral("Audeze low-latency")},
                                              {QStringLiteral("linear"), QStringLiteral("Audeze linear")}}},
    };
    const QString v = t.value(prop).value(key);
    return v.isEmpty() ? prettyKey(key) : v;
}

QString rateLabel(qint64 r)
{
    static const QHash<qint64, QString> t{
        {44100, QStringLiteral("44.1kHz")}, {48000, QStringLiteral("48kHz")}, {88200, QStringLiteral("88.2kHz")},
        {96000, QStringLiteral("96kHz")}, {176400, QStringLiteral("176.4kHz")}, {192000, QStringLiteral("192kHz")},
        {352800, QStringLiteral("352.8kHz")}, {384000, QStringLiteral("384kHz")}, {705600, QStringLiteral("705.6kHz")},
        {768000, QStringLiteral("768kHz")}, {2822400, QStringLiteral("DSD64")}, {5644800, QStringLiteral("DSD128")},
        {11289600, QStringLiteral("DSD256")}, {22579200, QStringLiteral("DSD512")}, {45158400, QStringLiteral("DSD1024")},
        {3072000, QStringLiteral("DSD64 x48")}, {6144000, QStringLiteral("DSD128 x48")}, {12288000, QStringLiteral("DSD256 x48")},
        {24576000, QStringLiteral("DSD512 x48")}, {49152000, QStringLiteral("DSD1024 x48")},
    };
    if (const auto it = t.constFind(r); it != t.cend())
        return *it;
    return QString::number(double(r) / 1000.0, 'g', 6) + QStringLiteral("kHz");
}

// ---- control descriptors -----------------------------------------------------------------
// Frontends render these generically: {key, label, help, type: switch|number|choice, value,
// min, max, step, unit, options:[{value,label}], oid, prop}. Editing one sends
// call dspSet {oid, prop, value}.

QVariantMap ctlSwitch(quint64 oid, const char *prop, const QString &label, bool value, const QString &help = {})
{
    return {{QStringLiteral("type"), QStringLiteral("switch")}, {QStringLiteral("oid"), oidStr(oid)},
            {QStringLiteral("prop"), QLatin1String(prop)}, {QStringLiteral("label"), label},
            {QStringLiteral("help"), help}, {QStringLiteral("value"), value}};
}
QVariantMap ctlNumber(quint64 oid, const char *prop, const QString &label, double value, const QVariant &min,
                      const QVariant &max, double step, const QString &unit, const QString &help = {})
{
    return {{QStringLiteral("type"), QStringLiteral("number")}, {QStringLiteral("oid"), oidStr(oid)},
            {QStringLiteral("prop"), QLatin1String(prop)}, {QStringLiteral("label"), label},
            {QStringLiteral("help"), help}, {QStringLiteral("value"), value}, {QStringLiteral("min"), min},
            {QStringLiteral("max"), max}, {QStringLiteral("step"), step}, {QStringLiteral("unit"), unit}};
}
QVariantMap ctlChoice(quint64 oid, const char *prop, const QString &label, const QVariant &value,
                      const QVariantList &options, const QString &help = {})
{
    return {{QStringLiteral("type"), QStringLiteral("choice")}, {QStringLiteral("oid"), oidStr(oid)},
            {QStringLiteral("prop"), QLatin1String(prop)}, {QStringLiteral("label"), label},
            {QStringLiteral("help"), help}, {QStringLiteral("value"), value}, {QStringLiteral("options"), options}};
}
QVariantList stringOptions(const QVariantList &keys, const QString &labelTable)
{
    QVariantList out;
    for (const QVariant &k : keys)
        out.append(QVariantMap{{QStringLiteral("value"), k.toString()}, {QStringLiteral("label"), optionLabel(labelTable, k.toString())}});
    return out;
}

// One DspConfigItem: which kind it is (the one non-null typed member) and its editor.
struct ItemKind { const char *field; const char *kind; const char *title; };
const QList<ItemKind> &itemKinds()
{
    static const QList<ItemKind> t{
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

QVariantList decodeBands(const ObjectGraph &g, const QVariant &bands)
{
    QVariantList out;
    for (const QVariant &v : g.decodeInlineList(bands.toByteArray())) {
        const QVariantMap m = v.toMap();
        out.append(QVariantMap{{QStringLiteral("type"), m.value(QStringLiteral("Type")).toString()},
                               {QStringLiteral("q"), m.value(QStringLiteral("Q"))},
                               {QStringLiteral("gainDb"), m.value(QStringLiteral("GainDb"))},
                               {QStringLiteral("frequency"), m.value(QStringLiteral("Frequency"))},
                               {QStringLiteral("order"), m.value(QStringLiteral("Order"))},
                               {QStringLiteral("enabled"), m.value(QStringLiteral("IsEnabled"), false).toBool()}});
    }
    return out;
}

QVariantMap specMap(const ObjectGraph &g, const QVariant &spec)
{
    const QVariantMap m = spec.toMap();
    return {{QStringLiteral("gainDb"), m.value(QStringLiteral("GainDb"), 0.0).toDouble()},
            {QStringLiteral("yMinDb"), m.value(QStringLiteral("YAxisMinDb"))},
            {QStringLiteral("yMaxDb"), m.value(QStringLiteral("YAxisMaxDb"))},
            {QStringLiteral("bands"), decodeBands(g, m.value(QStringLiteral("Bands")))}};
}

QVariantList channelList(const ObjectGraph &g, quint64 listOid)
{
    QVariantList out;
    for (const RoonObject *c : refList(g, listOid)) {
        const QVariantMap ch = fieldOr(c, "Channel", QVariantMap()).toMap();
        out.append(QVariantMap{{QStringLiteral("oid"), oidStr(c->oid)},
                               {QStringLiteral("name"), ch.value(QStringLiteral("Name")).toString()},
                               {QStringLiteral("channel"), ch.value(QStringLiteral("Channel"), 0).toInt()},
                               {QStringLiteral("enabled"), b(c, "IsEnabled")},
                               {QStringLiteral("hidden"), b(c, "IsHidden")}});
    }
    return out;
}

QVariantMap peqFilterMap(const ObjectGraph &g, const RoonObject *f)
{
    static const QList<std::pair<const char *, const char *>> kinds{
        {"ParametricEqualizer", "parametricEq"}, {"Delay", "delay"}, {"SOS", "sos"}, {"Remix", "remix"},
        {"Gain", "gain"}, {"InvertPhase", "invertPhase"}, {"Mute", "mute"},
    };
    static const QHash<QString, QString> titles{
        {QStringLiteral("parametricEq"), QStringLiteral("Parametric equalizer")}, {QStringLiteral("delay"), QStringLiteral("Delay")},
        {QStringLiteral("sos"), QStringLiteral("Generic IIR filter")}, {QStringLiteral("remix"), QStringLiteral("Mix")},
        {QStringLiteral("gain"), QStringLiteral("Volume")}, {QStringLiteral("invertPhase"), QStringLiteral("Invert phase")},
        {QStringLiteral("mute"), QStringLiteral("Mute channels")},
    };
    QVariantMap m{{QStringLiteral("oid"), oidStr(f->oid)}, {QStringLiteral("enabled"), b(f, "IsEnabled")}};
    for (const auto &[field, kind] : kinds) {
        const RoonObject *sub = g.object(f->ref(QLatin1String(field)));
        if (!sub)
            continue;
        const QString k = QLatin1String(kind);
        m.insert(QStringLiteral("kind"), k);
        m.insert(QStringLiteral("title"), titles.value(k));
        m.insert(QStringLiteral("subOid"), oidStr(sub->oid));
        m.insert(QStringLiteral("channels"), channelList(g, sub->ref(QStringLiteral("Channels"))));
        if (k == QLatin1String("parametricEq")) {
            m.insert(QStringLiteral("spec"), specMap(g, sub->field(QStringLiteral("Spec"))));
        } else if (k == QLatin1String("sos")) {
            for (const char *c : {"A1", "A2", "B0", "B1", "B2"})
                m.insert(QLatin1String(c), d(sub, c));
        } else if (k == QLatin1String("gain")) {
            m.insert(QStringLiteral("gainDb"), d(sub, "GainDb"));
        } else if (k == QLatin1String("delay")) {
            QVariantList rules;
            for (const RoonObject *r : refList(g, sub->ref(QStringLiteral("Rules")))) {
                const QVariantMap ch = fieldOr(r, "Channel", QVariantMap()).toMap();
                rules.append(QVariantMap{{QStringLiteral("oid"), oidStr(r->oid)}, {QStringLiteral("name"), ch.value(QStringLiteral("Name"))},
                                         {QStringLiteral("hidden"), b(r, "IsHidden")}, {QStringLiteral("delayMs"), d(r, "DelayMs")}});
            }
            m.insert(QStringLiteral("rules"), rules);
        } else if (k == QLatin1String("remix")) {
            QVariantList rules, chans;
            for (const RoonObject *r : refList(g, sub->ref(QStringLiteral("Rules"))))
                rules.append(QVariantMap{{QStringLiteral("oid"), oidStr(r->oid)},
                                         {QStringLiteral("input"), fieldOr(r, "InputChannel", QVariantMap()).toMap().value(QStringLiteral("Name"))},
                                         {QStringLiteral("output"), fieldOr(r, "OutputChannel", QVariantMap()).toMap().value(QStringLiteral("Name"))},
                                         {QStringLiteral("gainDb"), d(r, "GainDb")}, {QStringLiteral("invertPhase"), b(r, "InvertPhase")}});
            for (const QVariant &c : g.object(sub->ref(QStringLiteral("Channels"))) ? g.object(sub->ref(QStringLiteral("Channels")))->items : QVariantList())
                chans.append(QVariantMap{{QStringLiteral("name"), c.toMap().value(QStringLiteral("Name"))},
                                         {QStringLiteral("channel"), c.toMap().value(QStringLiteral("Channel"))}});
            m.insert(QStringLiteral("rules"), rules);
            m.insert(QStringLiteral("allChannels"), chans);
        }
        break;
    }
    if (!m.contains(QStringLiteral("kind"))) {
        m.insert(QStringLiteral("kind"), QStringLiteral("unknown"));
        m.insert(QStringLiteral("title"), QStringLiteral("Unknown filter"));
    }
    return m;
}

// Kind payload + controls for one item's typed sub-object.
void describeItem(const ObjectGraph &g, const QString &kind, const RoonObject *o, QVariantMap &item)
{
    QVariantList c;
    if (kind == QLatin1String("headroom")) {
        item.insert(QStringLiteral("description"), QStringLiteral(
            "Digital signal processing can result in audio samples that exceed the allowed range. When this happens, "
            "Roon clips outgoing samples to the allowed range, which distorts the audio. If you hear distortion, try "
            "creating some headroom by applying a small negative gain. Another way to combat clipping is to turn on volume leveling."));
        if (b(o, "SupportsGainDb"))
            c << ctlNumber(o->oid, "GainDb", QStringLiteral("Headroom adjustment (dB)"), d(o, "GainDb"), d(o, "MinGainDb"),
                           d(o, "MaxGainDb"), d(o, "GainDbStep", 0.1), QStringLiteral("dB"), QStringLiteral("If you're not sure, start with -3dB."));
        if (b(o, "SupportsClippingIndicator"))
            c << ctlSwitch(o->oid, "ClippingIndicator", QStringLiteral("Show clipping indicator"), b(o, "ClippingIndicator"),
                           QStringLiteral("The Signal path light will turn red when samples are clipped."));
    } else if (kind == QLatin1String("src")) {
        if (b(o, "SupportsSampleRateConversionMode"))
            c << ctlChoice(o->oid, "SampleRateConversionMode", QStringLiteral("Sample rate conversion"), s(o, "SampleRateConversionMode"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedSampleRateConversionModes"))), QStringLiteral("SampleRateConversionMode")),
                           QStringLiteral("Configure how Roon manages output sample rate."));
        if (b(o, "SupportsDsdOutputRate")) {
            QVariantList opts;
            for (const QVariant &r : valueList(g, o->ref(QStringLiteral("SupportedDsdOutputRates"))))
                opts.append(QVariantMap{{QStringLiteral("value"), r.toInt()}, {QStringLiteral("label"), rateLabel(r.toLongLong())}});
            c << ctlChoice(o->oid, "DsdOutputRate", QStringLiteral("DSD sample rate"), fieldOr(o, "DsdOutputRate", 0).toInt(), opts);
        }
        if (b(o, "SupportsSampleRateConversionRules") || s(o, "SampleRateConversionMode") == QLatin1String("custom")) {
            QVariantList rules;
            for (const RoonObject *r : refList(g, o->ref(QStringLiteral("SampleRateConversionRules")))) {
                QVariantList opts{QVariantMap{{QStringLiteral("value"), QVariant()}, {QStringLiteral("label"), QStringLiteral("No change")}}};
                for (const QVariant &v : valueList(g, r->ref(QStringLiteral("SupportedOutputSampleRates"))))
                    opts.append(QVariantMap{{QStringLiteral("value"), v.toInt()}, {QStringLiteral("label"), rateLabel(v.toLongLong())}});
                rules.append(QVariantMap{{QStringLiteral("oid"), oidStr(r->oid)}, {QStringLiteral("input"), rateLabel(fieldOr(r, "InputSampleRate", 0).toLongLong())},
                                         {QStringLiteral("value"), r->field(QStringLiteral("OutputSampleRate"))}, {QStringLiteral("options"), opts}});
            }
            item.insert(QStringLiteral("rules"), rules);   // rows: input -> dspSet {oid, prop "OutputSampleRate", value int|null}
        }
        if (b(o, "SupportsSRCFilterType"))
            c << ctlChoice(o->oid, "SRCFilterType", QStringLiteral("Sample rate conversion filter"), s(o, "SRCFilterType"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedSRCFilterType"))), QStringLiteral("SRCFilterType")),
                           QStringLiteral("Choose your preferred filter."));
        if (b(o, "SupportsDSDModulator"))
            c << ctlChoice(o->oid, "DSDModulator", QStringLiteral("Sigma Delta modulator"), s(o, "DSDModulator"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedDSDModulator"))), QStringLiteral("DSDModulator")),
                           QStringLiteral("The Sigma Delta modulator converts PCM to DSD."));
        if (b(o, "SupportsDsdOutputGainAdjustmentDb")) {
            QVariantList opts;
            for (const QVariant &v : valueList(g, o->ref(QStringLiteral("SupportedDsdOutputGainAdjustmentDb"))))
                opts.append(QVariantMap{{QStringLiteral("value"), v.toDouble()}, {QStringLiteral("label"), QString::number(v.toDouble(), 'f', 1) + QStringLiteral("dB")}});
            c << ctlChoice(o->oid, "DsdOutputGainAdjustmentDb", QStringLiteral("SDM gain adjustment"), d(o, "DsdOutputGainAdjustmentDb"), opts,
                           QStringLiteral("Attenuate the signal entering the Sigma Delta modulator in order to manage instability."));
        }
        if (b(o, "SupportsParallelDSDModulator"))
            c << ctlSwitch(o->oid, "ParallelDSDModulator", QStringLiteral("Parallelize Sigma-Delta modulator"), b(o, "ParallelDSDModulator"));
        if (b(o, "SupportsAllowDSDProcessing"))
            c << ctlSwitch(o->oid, "AllowDSDProcessing", QStringLiteral("Enable native DSD processing"), b(o, "AllowDSDProcessing"));
        if (b(o, "SupportsDsdToPcmFilter"))
            c << ctlChoice(o->oid, "DsdToPcmFilter", QStringLiteral("DSD to PCM filter"), s(o, "DsdToPcmFilter"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedDsdToPcmFilterValues"))), QStringLiteral("DsdToPcmFilter")));
        if (b(o, "SupportsDsdToPcmGain"))
            c << ctlNumber(o->oid, "DsdToPcmGain", QStringLiteral("DSD to PCM Gain"), d(o, "DsdToPcmGain"), 0, 12, 1, QStringLiteral("dB"));
    } else if (kind == QLatin1String("crossfeed")) {
        item.insert(QStringLiteral("description"), QStringLiteral(
            "Crossfeed makes headphone listening feel more like listening to speakers. It makes the largest impact on early "
            "stereo recordings where instruments are panned hard each side."));
        if (b(o, "SupportsPreset"))
            c << ctlChoice(o->oid, "Preset", QStringLiteral("Preset"), s(o, "Preset"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedPresets"))), QStringLiteral("BS2BPreset")),
                           QStringLiteral("Select a preset or \"Custom\"."));
        const bool custom = !b(o, "SupportsPreset") || s(o, "Preset") == QLatin1String("custom");
        if (custom && b(o, "SupportsCutFrequency"))
            c << ctlNumber(o->oid, "CutFrequency", QStringLiteral("Cut frequency (Hz)"), d(o, "CutFrequency"), d(o, "MinCutFrequency"),
                           d(o, "MaxCutFrequency"), 10, QStringLiteral("Hz"));
        if (custom && b(o, "SupportsFeedLevelDb"))
            c << ctlNumber(o->oid, "FeedLevelDb", QStringLiteral("Feed level (dB)"), d(o, "FeedLevelDb"), d(o, "MinFeedLevelDb"),
                           d(o, "MaxFeedLevelDb"), 0.5, QStringLiteral("dB"));
    } else if (kind == QLatin1String("speakerSetup")) {
        item.insert(QStringLiteral("description"), QStringLiteral(
            "Enter the distance from each speaker to your listening position. Delays are computed from the differences, "
            "so the farthest speaker gets none. Use \"Invert phase\" for speakers that are wired backwards."));
        QVariantList speakers;
        for (const RoonObject *r : refList(g, o->ref(QStringLiteral("Speakers"))))
            speakers.append(QVariantMap{{QStringLiteral("oid"), oidStr(r->oid)},
                                        {QStringLiteral("name"), fieldOr(r, "Channel", QVariantMap()).toMap().value(QStringLiteral("Name"))},
                                        {QStringLiteral("gainDb"), d(r, "GainDb")}, {QStringLiteral("distanceCm"), d(r, "DistanceCm")},
                                        {QStringLiteral("delayMs"), d(r, "ComputedDelayMs")}, {QStringLiteral("invertPhase"), b(r, "InvertPhase")}});
        item.insert(QStringLiteral("speakers"), speakers);   // per row: dspSet {oid, "DistanceCm"|"GainDb"|"InvertPhase", value}
        if (b(o, "SupportsInvertPhase"))
            c << ctlSwitch(o->oid, "InvertPhase", QStringLiteral("Invert phase for all channels"), b(o, "InvertPhase"),
                           QStringLiteral("This should only be used if your system requires it."));
    } else if (kind == QLatin1String("convolution")) {
        item.insert(QStringLiteral("description"), QStringLiteral(
            "Load an impulse response as a .wav file, or a .zip with a convolver config (.cfg) and its impulse responses. "
            "Roon picks the best match for the sample rate and channel layout of what's playing."));
        item.insert(QStringLiteral("filterName"), s(o, "FilterName"));
        item.insert(QStringLiteral("extensions"), QStringList{QStringLiteral("zip"), QStringLiteral("wav"), QStringLiteral("flac"),
                                                             QStringLiteral("aiff"), QStringLiteral("pcm"), QStringLiteral("dbl"), QStringLiteral("m4a")});
    } else if (kind == QLatin1String("radiance")) {
        QVariantList filters{QVariantMap{{QStringLiteral("value"), QString()}, {QStringLiteral("label"), QStringLiteral("None")}}};
        for (const RoonObject *f : refList(g, o->ref(QStringLiteral("AvailableFilters"))))
            filters.append(QVariantMap{{QStringLiteral("value"), oidStr(f->oid)},
                                       {QStringLiteral("label"), QStringLiteral("%1 · %2").arg(s(f, "EndpointDisplayName"), s(f, "BrokerDisplayName"))}});
        item.insert(QStringLiteral("licensed"), b(o, "IsLicensed"));
        c << ctlChoice(o->oid, "Filter", QStringLiteral("Choose your measurement"), o->ref(QStringLiteral("Filter")) ? oidStr(o->ref(QStringLiteral("Filter"))) : QString(), filters,
                       QStringLiteral("The first step is to measure your room. To get started, grab the Radiance App."));
        if (b(o, "SupportsTargetCurve"))
            c << ctlChoice(o->oid, "TargetCurve", QStringLiteral("Target curve"), s(o, "TargetCurve"),
                           stringOptions(valueList(g, o->ref(QStringLiteral("SupportedTargetCurves"))), QStringLiteral("TargetCurve")));
        if (b(o, "SupportsMix"))
            c << ctlNumber(o->oid, "Mix", QStringLiteral("Mix"), d(o, "Mix"), 0, 1, 0.05, QString());
    } else if (kind == QLatin1String("audezePresets")) {
        if (b(o, "SupportsPreset")) {
            QVariantList opts;
            for (const RoonObject *p : refList(g, o->ref(QStringLiteral("SupportedPresets"))))
                opts.append(QVariantMap{{QStringLiteral("value"), oidStr(p->oid)}, {QStringLiteral("label"), prettyKey(s(p, "PresetKey").remove(QStringLiteral("audeze_")).toUpper())}});
            c << ctlChoice(o->oid, "Preset", QStringLiteral("Headphones"), o->ref(QStringLiteral("Preset")) ? oidStr(o->ref(QStringLiteral("Preset"))) : QString(), opts);
        }
        if (b(o, "SupportsMix"))
            c << ctlNumber(o->oid, "Mix", QStringLiteral("Mix"), d(o, "Mix"), 0, 100, 5, QStringLiteral("%"), QStringLiteral("Controls the amount of preset applied."));
        if (b(o, "SupportsFilterType"))
            c << ctlChoice(o->oid, "FilterType", QStringLiteral("Filter type"), s(o, "FilterType"),
                           stringOptions({QStringLiteral("lowlatency"), QStringLiteral("linear")}, QStringLiteral("AudezeFilterType")));
    } else if (kind == QLatin1String("parametricEq")) {
        item.insert(QStringLiteral("spec"), specMap(g, o->field(QStringLiteral("Spec"))));   // dspSetSpec {oid, spec}
    } else if (kind == QLatin1String("peq")) {
        QVariantList filters;
        for (const RoonObject *f : refList(g, o->ref(QStringLiteral("Filters"))))
            filters.append(peqFilterMap(g, f));
        QVariantList add;
        for (const QVariant &k : valueList(g, o->ref(QStringLiteral("AddFilterTypes")))) {
            static const QHash<QString, QString> lbl{
                {QStringLiteral("parametric_equalizer"), QStringLiteral("Parametric equalizer")}, {QStringLiteral("sos"), QStringLiteral("Generic IIR filter")},
                {QStringLiteral("remix"), QStringLiteral("Mix")}, {QStringLiteral("mute"), QStringLiteral("Mute channels")},
                {QStringLiteral("gain"), QStringLiteral("Volume")}, {QStringLiteral("delay"), QStringLiteral("Delay")},
                {QStringLiteral("invert_phase"), QStringLiteral("Invert phase")}};
            add.append(QVariantMap{{QStringLiteral("value"), k.toString()}, {QStringLiteral("label"), lbl.value(k.toString(), prettyKey(k.toString()))}});
        }
        item.insert(QStringLiteral("filters"), filters);
        item.insert(QStringLiteral("addFilterTypes"), add);
        c << ctlSwitch(o->oid, "ShowAllChannels", QStringLiteral("Show all channels"), b(o, "ShowAllChannels"));
    } else if (kind == QLatin1String("headphoneEq")) {
        item.insert(QStringLiteral("loadStatus"), s(o, "LoadStatus"));
        // The database (700+ vendors) is browsed on demand: dspHeadphoneBrowse -> prop dspHeadphoneDb.
        item.insert(QStringLiteral("vendorCount"), refList(g, o->ref(QStringLiteral("Vendors"))).size());
        const RoonObject *sel = g.object(o->ref(QStringLiteral("SelectedPreset")));
        if (sel) {
            const RoonObject *prod = g.object(sel->ref(QStringLiteral("Product")));
            const RoonObject *vend = prod ? g.object(prod->ref(QStringLiteral("Vendor"))) : nullptr;
            item.insert(QStringLiteral("selected"), QVariantMap{{QStringLiteral("oid"), oidStr(sel->oid)}, {QStringLiteral("author"), s(sel, "Author")},
                                                                 {QStringLiteral("product"), s(prod, "Name")}, {QStringLiteral("vendor"), s(vend, "Name")}});
        }
        item.insert(QStringLiteral("hasUpdate"), o->ref(QStringLiteral("UpdatedPreset")) != 0);
        item.insert(QStringLiteral("customUrl"), s(o, "CustomUrl"));
    }
    item.insert(QStringLiteral("controls"), c);
}

// ---- signal path (popups.broo win_signal_path) ----------------------------------------------

const char *qualityKey(int q)
{
    static const char *names[] = {"Inactive", "LowQuality", "HighQuality", "Lossless", "Enhanced", "None"};
    return q >= 0 && q < 6 ? names[q] : "None";
}
QString qualityLabel(int q)
{
    switch (q) {
    case 1: return QStringLiteral("Lossy");
    case 2: return QStringLiteral("High quality");
    case 3: return QStringLiteral("Lossless");
    case 4: return QStringLiteral("Enhanced");
    default: return {};
    }
}
QString qualityTone(int q)
{
    switch (q) {
    case 1: return QStringLiteral("yellow");
    case 2: return QStringLiteral("green");
    case 3: return QStringLiteral("purple");
    case 4: return QStringLiteral("blue");
    default: return QStringLiteral("off");
    }
}

struct StageText { const char *title; const char *learnMore; };
const QHash<QString, StageText> &stageTexts()
{
    static const QHash<QString, StageText> t{
        {QStringLiteral("Source"), {"Source", "Describes the file or streaming format, sample rate, bit-depth, and channel count of the source media."}},
        {QStringLiteral("UpgradeBitDepth"), {"Bit depth conversion", "If MUSE features like volume leveling, crossfade, sample conversion, and others are enabled, the stream is converted to 64bit floating point for the highest processing quality."}},
        {QStringLiteral("VolumeNormalization"), {"Volume leveling", "Volume leveling uses R128 data to adjust track volume, maintaining a consistent perceived loudness from track to track."}},
        {QStringLiteral("CrossFade"), {"Crossfade", "Crossfade overlaps adjacent tracks by a few seconds and smoothly fades from one to the next."}},
        {QStringLiteral("SampleRateConversion"), {"Sample rate conversion", "A sample rate converter is changing the sample rate of the audio stream, because of your Sample rate conversion settings or to stay compatible with your audio hardware."}},
        {QStringLiteral("DsdSampleRateConversion"), {"Sample rate conversion", "The sample rate of your audio is being adjusted."}},
        {QStringLiteral("DsdToPcm"), {"DSD to PCM conversion", "Audio is being converted from DSD to PCM."}},
        {QStringLiteral("PcmToDsd"), {"Sigma-Delta modulator", "Multi-bit audio is being modulated into a 1-bit DSD stream."}},
        {QStringLiteral("DsdEncapsulate"), {"Encapsulation", "DSD content is being encapsulated losslessly within a PCM stream as part of the communication with your DAC."}},
        {QStringLiteral("MonoToStereo"), {"Mono to stereo", "The audio stream is being losslessly converted from a mono stream to a stereo stream."}},
        {QStringLiteral("Truncate"), {"Bit depth conversion", "The bit-depth of the audio stream is being reduced before transmission to your audio hardware. The signal is dithered in this phase in order to maximize linearity."}},
        {QStringLiteral("MQBPreserve"), {"Preserve", ""}},
        {QStringLiteral("MQBRestore"), {"Bit depth conversion with restore", ""}},
        {QStringLiteral("Dither"), {"Dither", "The audio stream is dithered to eliminate artifacts that may result from prior Digital signal processing."}},
        {QStringLiteral("DigitalVolume"), {"DSP volume", "A digital volume adjustment has been applied to the audio stream"}},
        {QStringLiteral("HeadroomGain"), {"Headroom adjustment", "The audio stream has been attenuated to create headroom for DSP"}},
        {QStringLiteral("AnalogVolume"), {"Analog volume", "A Analog volume adjustment has been applied to the audio stream"}},
        {QStringLiteral("Output"), {"Output", "Describes the hardware and streaming technology that is used to render the audio stream"}},
        {QStringLiteral("Convolution"), {"Convolution filter", "The audio stream is being convolved with a filter."}},
        {QStringLiteral("ParametricEQ"), {"Parametric EQ", "Tailors the frequency response to the listener's preference using a parametric equalizer"}},
        {QStringLiteral("ProceduralEQ"), {"Procedural EQ", "Advanced DSP operations are being performed based on your settings."}},
        {QStringLiteral("OpenHeadphones"), {"Headphone EQ", "An EQ compensation curve to optimize your headphones"}},
        {QStringLiteral("Loudness"), {"Loudness", "Adjusts the amount of low and high frequency content to match the human ear's sensitivity at a given volume level."}},
        {QStringLiteral("Upmixing"), {"Upmixing", "The audio is being processed to utilize additional channels in the playback system."}},
        {QStringLiteral("SpeakerPlacement"), {"Speaker Placement", "Audio is being optimized to match the placement of your speakers."}},
        {QStringLiteral("SpeakerSetup"), {"Speaker settings", "Adjustments are being performed to compensate for characteristics of your speakers"}},
        {QStringLiteral("ChannelMapping"), {"Channel mapping", "Channels are being re-mapped so that channels in the source material are sent to the correct speakers"}},
        {QStringLiteral("ChannelMixing"), {"Remix channels", "Channels are being re-mixed because the source and playback configurations are different"}},
        {QStringLiteral("Crossfeed"), {"Crossfeed", "Crossfeed is being applied to enhance headphone listening."}},
        {QStringLiteral("Amplifier"), {"Amplifier", "The audio signal is being amplified."}},
        {QStringLiteral("AudioDistribution"), {"Audio distribution", "Audio is being distributed to multiple outputs"}},
        {QStringLiteral("WirelessTransmission"), {"Wireless connection", "The audio is being converted to a fixed sample rate for wireless inter-speaker transmission."}},
        {QStringLiteral("WiredTransmission"), {"Wired connection", "The audio is being converted to a fixed sample rate for wired inter-speaker transmission."}},
        {QStringLiteral("InvertPhase"), {"Invert phase", "The phase of the signal is being inverted."}},
        {QStringLiteral("DownmixToMono"), {"Mono", "The audio is being downmixed to a single channel."}},
        {QStringLiteral("Raat"), {"RAAT", "Roon Advanced Audio Transport (RAAT) is used to send audio to local outputs, networked outputs, and Roon Ready devices."}},
        {QStringLiteral("HQPlayer"), {"HQPlayer", "HQPlayer is an upsampling multi-channel audio player."}},
        {QStringLiteral("DevialetAir"), {"Devialet AIR", ""}},
        {QStringLiteral("DSP"), {"DSP", ""}},
        {QStringLiteral("MQA"), {"MQA", ""}},
        {QStringLiteral("EQ"), {"EQ", ""}},
        {QStringLiteral("Balance"), {"Balance", ""}},
        {QStringLiteral("Delay"), {"Delay", ""}},
        {QStringLiteral("Wisa"), {"WiSA", ""}},
        {QStringLiteral("MultiBandEQ"), {"EQ", ""}},
    };
    return t;
}

// OutputSignalPathElementType, wire = ordinal (Roon.Broker.Api/OutputSignalPathElementType.cs).
QString outputTypeName(const QVariant &v)
{
    static const char *names[] = {
        "Meridian", "AirPlay", "Songcast", "RoonSpeakers", "Local_SharedMode_CoreAudio", "Local_ExclusiveMode_CoreAudio",
        "Local_SharedMode_Wasapi", "Local_ExclusiveMode_Wasapi", "Local_SharedMode_Android", "Local_ExclusiveMode_Android",
        "Local_Lossless", "Local_Asio", "Sonavox", "Raat", "Squeezebox", "Local_Alsa", "Local_Digital", "Local_Analog",
        "Local_Analog_Digital", "Local_Usb", "Local_Other", "HQPlayer", "Local_AES", "Local_I2S", "Sonos", "Local_Ravenna",
        "Local_Speakers", "Local_Headphones", "Local_BluOS", "Devialet", "Kef", "Local_CoreAudio_iOS", "SongcastDirect", "Cast",
        "Local_ExclusiveMode_Android_AA", "Local_SharedMode_Android_AA", "Bluetooth", "Local_MSB_ProISL"};
    bool ok = false;
    const int i = v.toInt(&ok);
    if (ok && i >= 0 && i < int(std::size(names)))
        return QLatin1String(names[i]);
    return v.toString();
}

QString outputTypeLabel(const QString &t)
{
    static const QHash<QString, QString> m{
        {QStringLiteral("Raat"), QStringLiteral("Roon Advanced Audio Transport")}, {QStringLiteral("Local_Alsa"), QStringLiteral("ALSA")},
        {QStringLiteral("Local_Lossless"), QStringLiteral("Direct")}, {QStringLiteral("Local_Asio"), QStringLiteral("ASIO")},
        {QStringLiteral("Local_Usb"), QStringLiteral("USB output")}, {QStringLiteral("Local_Analog"), QStringLiteral("Analog output")},
        {QStringLiteral("Local_Digital"), QStringLiteral("Digital output")}, {QStringLiteral("Local_Analog_Digital"), QStringLiteral("Analog/Digital outputs")},
        {QStringLiteral("Local_AES"), QStringLiteral("AES output")}, {QStringLiteral("Local_I2S"), QStringLiteral("I2S output")},
        {QStringLiteral("Local_Ravenna"), QStringLiteral("Ravenna")}, {QStringLiteral("Local_Speakers"), QStringLiteral("Speakers")},
        {QStringLiteral("Local_Headphones"), QStringLiteral("Headphones")}, {QStringLiteral("Local_Other"), QStringLiteral("Device outputs")},
        {QStringLiteral("Local_MSB_ProISL"), QStringLiteral("MSB ProISL output")},
        {QStringLiteral("Local_SharedMode_Wasapi"), QStringLiteral("OS Mixer")}, {QStringLiteral("Local_SharedMode_CoreAudio"), QStringLiteral("OS Mixer")},
        {QStringLiteral("Local_ExclusiveMode_Wasapi"), QStringLiteral("WASAPI Exclusive mode")},
        {QStringLiteral("Local_ExclusiveMode_CoreAudio"), QStringLiteral("CoreAudio Exclusive mode")},
        {QStringLiteral("Local_SharedMode_Android"), QStringLiteral("OpenSL ES")}, {QStringLiteral("Local_ExclusiveMode_Android"), QStringLiteral("OpenSL ES Exclusive mode")},
        {QStringLiteral("Local_SharedMode_Android_AA"), QStringLiteral("AAudio")}, {QStringLiteral("Local_ExclusiveMode_Android_AA"), QStringLiteral("AAudio Exclusive mode")},
        {QStringLiteral("Meridian"), QStringLiteral("Meridian streaming")}, {QStringLiteral("Songcast"), QStringLiteral("Songcast streaming")},
        {QStringLiteral("HQPlayer"), QStringLiteral("HQPlayer streaming")}, {QStringLiteral("AirPlay"), QStringLiteral("AirPlay streaming")},
        {QStringLiteral("Devialet"), QStringLiteral("Devialet AIR")}, {QStringLiteral("RoonSpeakers"), QStringLiteral("Private zone streaming")},
        {QStringLiteral("Squeezebox"), QStringLiteral("Squeezebox streaming")}, {QStringLiteral("Sonos"), QStringLiteral("Sonos")},
        {QStringLiteral("Kef"), QStringLiteral("KEF")}, {QStringLiteral("SongcastDirect"), QStringLiteral("Linn Streaming")},
        {QStringLiteral("Cast"), QStringLiteral("Google Cast")}, {QStringLiteral("Local_BluOS"), QStringLiteral("BluOS")},
        {QStringLiteral("Bluetooth"), QStringLiteral("Bluetooth")},
    };
    return m.value(t, t);
}

QString fmtDb(double v)
{
    return QString::number(v, 'f', 1) + QStringLiteral("dB");
}

QString sourceSubtitle(const RoonObject *src, int quality)
{
    QStringList parts;
    const int cs = fieldOr(src, "ContentSource", 0).toInt();
    QString prefix = (cs & 0x80) ? QStringLiteral("TIDAL ") : (cs & 0x100) ? QStringLiteral("Qobuz ") : (cs & 0x800) ? QStringLiteral("KKBOX ") : QString();
    QString out = prefix + s(src, "Format").toUpper();
    const qint64 rate = fieldOr(src, "SampleRate", 0).toLongLong();
    if (rate > 0)
        out += QLatin1Char(' ') + rateLabel(rate);
    const int bits = fieldOr(src, "BitsPerSample", 0).toInt();
    if (bits > 1 && quality == 3)
        out += QStringLiteral(" %1bit").arg(bits);
    const int ch = fieldOr(src, "Channels", 0).toInt();
    if (ch > 0)
        out += QStringLiteral(" %1ch").arg(ch);
    const int kbps = fieldOr(src, "BitRate", 0).toInt();
    if (kbps > 0 && quality != 3)
        out += QStringLiteral(" %1kbps").arg(kbps);
    if (b(src, "IsDts"))
        out += QStringLiteral(" DTS");
    const qint64 mqa = fieldOr(src, "MQASampleRate", 0).toLongLong();
    if (mqa > 0)
        out += QStringLiteral(", MQA ") + rateLabel(mqa);
    return out.trimmed();
}

QVariantMap stageMap(const ObjectGraph &g, const RoonObject *el, bool firstOutput, bool &sawOutput)
{
    const int q = fieldOr(el, "Quality", 0).toInt();
    QVariantMap st{{QStringLiteral("uid"), fieldOr(el, "UniqueId", 0).toInt()}, {QStringLiteral("quality"), QLatin1String(qualityKey(q))},
                   {QStringLiteral("label"), qualityLabel(q)}, {QStringLiteral("tone"), qualityTone(q)}};
    for (auto it = el->fields.cbegin(); it != el->fields.cend(); ++it) {
        if (it.value().metaType() != QMetaType::fromType<ObjRef>())
            continue;
        const RoonObject *sub = g.object(it.value().value<ObjRef>().oid);
        if (!sub)
            continue;
        const QString kind = it.key();
        const StageText t = stageTexts().value(kind, StageText{nullptr, nullptr});
        QString title = t.title ? QString::fromLatin1(t.title) : kind;
        QString sub_;
        auto fromTo = [&](const char *a, const char *b2, bool rates) {
            const qint64 f = fieldOr(sub, a, 0).toLongLong(), to = fieldOr(sub, b2, 0).toLongLong();
            return rates ? rateLabel(f) + QStringLiteral(" to ") + rateLabel(to)
                         : QStringLiteral("%1bit to %2bit").arg(f).arg(to);
        };
        if (kind == QLatin1String("Source")) sub_ = sourceSubtitle(sub, q);
        else if (kind == QLatin1String("UpgradeBitDepth") || kind == QLatin1String("Truncate")) sub_ = fromTo("FromBitsPerSample", "ToBitsPerSample", false);
        else if (kind == QLatin1String("MQBRestore")) sub_ = fromTo("FromBitsPerSample", "ToBitsPerSample", false) + QStringLiteral(" with MQA signaling");
        else if (kind == QLatin1String("MQBPreserve")) sub_ = QStringLiteral("MQA signaling");
        else if (kind == QLatin1String("VolumeNormalization") || kind == QLatin1String("HeadroomGain") || kind == QLatin1String("AnalogVolume")) sub_ = fmtDb(d(sub, "GainDb"));
        else if (kind == QLatin1String("DigitalVolume")) {
            if (s(sub, "SubType") == QLatin1String("leedh")) title = QStringLiteral("Leedh volume control");
            sub_ = fmtDb(d(sub, "GainDb"));
        }
        else if (kind == QLatin1String("CrossFade")) sub_ = QStringLiteral("%1ms").arg(fieldOr(sub, "Milliseconds", 0).toInt());
        else if (kind == QLatin1String("SampleRateConversion") || kind == QLatin1String("DsdSampleRateConversion")) sub_ = fromTo("FromSampleRate", "ToSampleRate", true);
        else if (kind == QLatin1String("DsdToPcm")) sub_ = fromTo("FromSampleRate", "ToSampleRate", true) + QStringLiteral(" PCM");
        else if (kind == QLatin1String("PcmToDsd")) sub_ = rateLabel(fieldOr(sub, "ToSampleRate", fieldOr(sub, "SampleRate", 0)).toLongLong());
        else if (kind == QLatin1String("DsdEncapsulate")) sub_ = s(sub, "Method") == QLatin1String("dop") ? QStringLiteral("DSD over PCM v1.0 (DoP)") : s(sub, "Method");
        else if (kind == QLatin1String("Dither")) sub_ = QStringLiteral("%1bit").arg(fieldOr(sub, "SignificantBits", 0).toInt());
        else if (kind == QLatin1String("Convolution")) sub_ = QStringLiteral("%1 paths, %2 taps").arg(fieldOr(sub, "PathCount", 0).toInt()).arg(fieldOr(sub, "TapCount", 0).toInt());
        else if (kind == QLatin1String("ParametricEQ")) {
            const int n = fieldOr(sub, "FilterCount", 0).toInt();
            sub_ = !s(sub, "PresetName").isEmpty() ? s(sub, "PresetName") : n == 1 ? QStringLiteral("1 band") : QStringLiteral("%1 bands").arg(n);
        }
        else if (kind == QLatin1String("ProceduralEQ")) {
            const int n = fieldOr(sub, "FilterCount", 0).toInt();
            sub_ = n == 1 ? QStringLiteral("1 operation") : QStringLiteral("%1 operations").arg(n);
        }
        else if (kind == QLatin1String("Output")) {
            if (!sawOutput && firstOutput && !s(sub, "Model").isEmpty())
                title = s(sub, "Model");
            sawOutput = true;
            sub_ = outputTypeLabel(outputTypeName(sub->field(QStringLiteral("OutputType"))));
        }
        else if (kind == QLatin1String("Raat")) {
            const RoonObject *dev = g.object(sub->ref(QStringLiteral("Device")));
            const QString name = dev ? (s(dev, "DisplayName").isEmpty() ? s(dev, "Name") : s(dev, "DisplayName")) : QString();
            if (!name.isEmpty())
                title = name;
            sub_ = QStringLiteral("Roon Advanced Audio Transport");
        }
        else if (kind == QLatin1String("DSP")) sub_ = s(sub, "SubType");
        else if (kind == QLatin1String("Amplifier")) sub_ = s(sub, "Method");
        st.insert(QStringLiteral("kind"), kind);
        st.insert(QStringLiteral("title"), title);
        st.insert(QStringLiteral("subtitle"), sub_);
        st.insert(QStringLiteral("learnMore"), t.learnMore && *t.learnMore ? QString::fromLatin1(t.learnMore)
                                                                            : QStringLiteral("Unknown element in the Signal path. Check to make sure your software is up to date."));
        break;
    }
    if (!st.contains(QStringLiteral("kind"))) {
        st.insert(QStringLiteral("kind"), QStringLiteral("unknown"));
        st.insert(QStringLiteral("title"), QStringLiteral("Unknown element"));
        st.insert(QStringLiteral("subtitle"), QString());
        st.insert(QStringLiteral("learnMore"), QStringLiteral("Unknown element in the Signal path. Check to make sure your software is up to date."));
    }
    return st;
}

QVariantMap signalPathOf(const ObjectGraph &g, const RoonObject *sp)
{
    QVariantList stages;
    bool sawOutput = false;
    for (const RoonObject *el : refList(g, sp ? sp->ref(QStringLiteral("Elements")) : 0))
        stages.append(stageMap(g, el, true, sawOutput));
    const int q = fieldOr(sp, "Quality", 0).toInt();
    return {{QStringLiteral("quality"), QLatin1String(qualityKey(q))}, {QStringLiteral("label"), qualityLabel(q)},
            {QStringLiteral("tone"), qualityTone(q)}, {QStringLiteral("clipping"), b(sp, "IsClipping")},
            {QStringLiteral("processingSpeed"), fieldOr(sp, "ProcessingSpeed", QVariant())},
            {QStringLiteral("dropoutCount"), fieldOr(sp, "DropoutCount", 0).toInt()},
            {QStringLiteral("dropoutSeconds"), d(sp, "DropoutSeconds")}, {QStringLiteral("stages"), stages}};
}

} // namespace

// ---- signal path -------------------------------------------------------------------------

void LiveSource::publishSignalPath()
{
    const RoonObject *zone = internalZone();
    if (!zone) {
        m_roon->setSignalPath({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zsp = g.object(zone->ref(QStringLiteral("SignalPath")));
    QVariantMap out = signalPathOf(g, zsp);
    out.remove(QStringLiteral("stages"));
    QVariantList endpoints;
    bool clipping = false;
    for (const RoonObject *ep : refList(g, zone->ref(QStringLiteral("Endpoints")))) {
        const RoonObject *sp = g.object(ep->ref(QStringLiteral("SignalPath")));
        const bool avail = fieldOr(ep, "IsAvailable", true).toBool();
        QVariantMap e = signalPathOf(g, sp);
        e.insert(QStringLiteral("id"), oidStr(ep->oid));
        e.insert(QStringLiteral("name"), s(ep, "Name").isEmpty() ? QStringLiteral("Unnamed") : s(ep, "Name"));
        e.insert(QStringLiteral("available"), avail);
        const RoonObject *dev = g.object(ep->ref(QStringLiteral("Device")));
        const RoonObject *cc = dev ? g.object(dev->ref(QStringLiteral("CommonConfig"))) : nullptr;
        e.insert(QStringLiteral("supportsMuse"), b(cc, "SupportsDspConfig"));
        if (avail && sp && b(sp, "IsClipping"))
            clipping = true;
        endpoints.append(e);
    }
    out.insert(QStringLiteral("clipping"), clipping);
    if (clipping)
        out.insert(QStringLiteral("tone"), QStringLiteral("red"));
    const QString q = out.value(QStringLiteral("quality")).toString();
    out.insert(QStringLiteral("clickable"), clipping || q == QLatin1String("LowQuality") || q == QLatin1String("HighQuality")
                                                || q == QLatin1String("Lossless") || q == QLatin1String("Enhanced"));
    out.insert(QStringLiteral("tooltip"), clipping ? QStringLiteral("Clipping") : out.value(QStringLiteral("label")).toString());
    out.insert(QStringLiteral("endpoints"), endpoints);
    m_roon->setSignalPath(out);
}

// ---- MUSE model --------------------------------------------------------------------------

void LiveSource::publishZoneDsp()
{
    publishSignalPath();
    if (!m_session || m_session->state() != Session::State::Ready) {
        m_roon->setZoneDsp({});
        return;
    }
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zone = internalZone();
    QVariantMap out;
    // Endpoints of the zone that have a DspConfig (a grouped zone has one per endpoint).
    QVariantList eps;
    for (const RoonObject *ep : zone ? refList(g, zone->ref(QStringLiteral("Endpoints"))) : QList<const RoonObject *>()) {
        const RoonObject *dev = g.object(ep->ref(QStringLiteral("Device")));
        const RoonObject *cc = dev ? g.object(dev->ref(QStringLiteral("CommonConfig"))) : nullptr;
        if (b(cc, "SupportsDspConfig"))
            eps.append(QVariantMap{{QStringLiteral("oid"), oidStr(ep->oid)}, {QStringLiteral("name"), s(ep, "Name")}});
    }
    out.insert(QStringLiteral("endpoints"), eps);
    out.insert(QStringLiteral("endpoint"), oidStr(m_dspEndpointOid));
    const RoonObject *cfg = m_dspConfigOid ? g.object(m_dspConfigOid) : nullptr;
    out.insert(QStringLiteral("supported"), !eps.isEmpty());
    out.insert(QStringLiteral("loading"), m_dspLoading);
    if (!cfg || !cfg->loaded) {
        m_dspSubtree.clear();
        m_roon->setZoneDsp(out);
        return;
    }
    m_dspSubtree = g.reachableFrom({m_dspConfigOid});

    const RoonObject *ap = g.object(cfg->ref(QStringLiteral("ActivePreset")));
    QVariantList presets;
    const RoonObject *presetBox = g.object(cfg->ref(QStringLiteral("DspPresets")));
    for (const RoonObject *p : refList(g, presetBox ? presetBox->ref(QStringLiteral("Presets")) : 0))
        presets.append(QVariantMap{{QStringLiteral("oid"), oidStr(p->oid)}, {QStringLiteral("name"), s(p, "Name")}});
    QVariantList eqPresets;
    const RoonObject *eqBox = g.object(cfg->ref(QStringLiteral("ParametricEqualizerPresets")));
    for (const RoonObject *p : refList(g, eqBox ? eqBox->ref(QStringLiteral("Presets")) : 0))
        eqPresets.append(QVariantMap{{QStringLiteral("oid"), oidStr(p->oid)}, {QStringLiteral("name"), s(p, "Name")}});
    QVariantList addTypes;
    for (const QVariant &k : valueList(g, cfg->ref(QStringLiteral("AddItemTypes"))))
        addTypes.append(QVariantMap{{QStringLiteral("value"), k.toString()},
                                    {QStringLiteral("label"), addTypeLabels().value(k.toString(), prettyKey(k.toString()))}});

    out.insert(QStringLiteral("config"), QVariantMap{
        {QStringLiteral("oid"), oidStr(cfg->oid)},
        {QStringLiteral("isEnabled"), b(cfg, "IsEnabled")},
        {QStringLiteral("supportsActivePreset"), b(cfg, "SupportsActivePreset")},
        {QStringLiteral("activePreset"), ap ? QVariant(QVariantMap{{QStringLiteral("oid"), oidStr(ap->oid)}, {QStringLiteral("name"), s(ap, "Name")}}) : QVariant()},
        {QStringLiteral("activePresetIsModified"), b(cfg, "ActivePresetIsModified")},
        {QStringLiteral("autoApply"), b(cfg, "AutoApply")},
        {QStringLiteral("isApplyPending"), b(cfg, "IsApplyPending")},
        {QStringLiteral("canBypass"), b(cfg, "CanBypassFilters")},
        {QStringLiteral("canRestore"), b(cfg, "CanRestoreFilters")},
        {QStringLiteral("isBypass"), b(cfg, "IsBypassFilters")},
        {QStringLiteral("supportsOpenHeadphones"), b(cfg, "SupportsOpenHeadphones")},
        {QStringLiteral("presets"), presets},
        {QStringLiteral("eqPresets"), eqPresets},
        {QStringLiteral("addTypes"), addTypes},
    });

    QVariantList items;
    for (const char *group : {"BeforeItems", "Items", "AfterItems"}) {
        const QList<const RoonObject *> list = refList(g, cfg->ref(QLatin1String(group)));
        const bool movable = qstrcmp(group, "Items") == 0;
        for (qsizetype i = 0; i < list.size(); ++i) {
            const RoonObject *it = list.at(i);
            QVariantMap item{{QStringLiteral("oid"), oidStr(it->oid)},
                             {QStringLiteral("group"), QString::fromLatin1(group).chopped(5).toLower().replace(QStringLiteral("item"), QString())},
                             {QStringLiteral("enabled"), b(it, "IsEnabled")},
                             {QStringLiteral("canToggle"), b(it, "SupportsSetEnabled")},
                             {QStringLiteral("canRemove"), b(it, "SupportsRemove")},
                             {QStringLiteral("canMoveUp"), movable && i > 0},
                             {QStringLiteral("canMoveDown"), movable && i + 1 < list.size()}};
            item[QStringLiteral("group")] = qstrcmp(group, "BeforeItems") == 0 ? QStringLiteral("before")
                                          : movable ? QStringLiteral("items") : QStringLiteral("after");
            QString kind = QStringLiteral("unknown"), title = QStringLiteral("Unknown filter");
            const RoonObject *sub = nullptr;
            for (const ItemKind &k : itemKinds()) {
                if (const quint64 so = it->ref(QLatin1String(k.field))) {
                    kind = QLatin1String(k.kind);
                    title = QLatin1String(k.title);
                    sub = g.object(so);
                    break;
                }
            }
            item.insert(QStringLiteral("kind"), kind);
            item.insert(QStringLiteral("title"), title);
            item.insert(QStringLiteral("subOid"), sub ? oidStr(sub->oid) : QString());
            if (sub && sub->loaded)
                describeItem(g, kind, sub, item);
            else
                item.insert(QStringLiteral("controls"), QVariantList());
            items.append(item);
        }
    }
    out.insert(QStringLiteral("items"), items);
    // Compatibility with the DMS plugin's mini state and older frontends.
    out.insert(QStringLiteral("enabled"), b(cfg, "IsEnabled") && !b(cfg, "IsBypassFilters"));
    out.insert(QStringLiteral("activePreset"), ap ? s(ap, "Name") : QString());
    out.insert(QStringLiteral("presets"), presets);
    m_roon->setZoneDsp(out);
}

void LiveSource::loadZoneDsp()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zone = internalZone();
    quint64 commonCfgOid = 0, endpointOid = 0, firstEp = 0, firstCc = 0;
    for (const RoonObject *ep : zone ? refList(g, zone->ref(QStringLiteral("Endpoints"))) : QList<const RoonObject *>()) {
        const RoonObject *dev = g.object(ep->ref(QStringLiteral("Device")));
        const RoonObject *cc = dev ? g.object(dev->ref(QStringLiteral("CommonConfig"))) : nullptr;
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
    QPointer<LiveSource> self(this);
    m_session->call(commonCfgOid, QStringLiteral("AudioDeviceCommonConfig"), QStringLiteral("GetDspConfig"),
                    {QStringLiteral("ResultCallback<DspConfig>")}, {}, [self, seq](const CallResult &r) {
        if (!self || seq != self->m_dspLoadSeq)
            return;
        self->m_dspLoading = false;
        const QVariant v = r.success ? self->m_session->graph().decodeReturnValue(r.payload) : QVariant();
        const quint64 oid = v.metaType() == QMetaType::fromType<ObjRef>() ? v.value<ObjRef>().oid : 0;
        if (self->m_dspConfigOid && self->m_dspConfigOid != oid)
            self->m_session->release(self->m_dspConfigOid);
        if (oid && oid != self->m_dspConfigOid)
            self->m_session->retain(oid);
        self->m_dspConfigOid = oid;
        if (!r.success)
            self->m_roon->notify(QStringLiteral("Roon couldn't open MUSE for this zone (%1).").arg(r.status));
        self->publishZoneDsp();
    }, 10000);
}

void LiveSource::museFollowZone()
{
    const RoonObject *zone = internalZone();
    QString key;
    if (zone) {
        key = QString::number(zone->oid);
        for (const RoonObject *ep : refList(m_session->graph(), zone->ref(QStringLiteral("Endpoints"))))
            key += QLatin1Char(',') + QString::number(ep->oid);
    }
    if (key == m_dspZoneKey)
        return;
    m_dspZoneKey = key;
    loadZoneDsp();
}

void LiveSource::museObjectChanged(quint64 oid, const QString &type)
{
    if (type.endsWith(QLatin1String(".Swim")) || type.endsWith(QLatin1String(".Queue")))
        publishRadio();
    if (m_dspSubtree.contains(oid) || type.endsWith(QLatin1String(".DspConfig")))
        m_museTimer.start();
    else if (type.endsWith(QLatin1String(".SignalPath")) || type.contains(QLatin1String("SignalPathElement")))
        m_signalPathTimer.start();
}

// ---- MUSE commands -----------------------------------------------------------------------

bool LiveSource::handleMuseCommand(const QString &command, const QVariantMap &args)
{
    static const QSet<QString> mine{
        QStringLiteral("loadZoneDsp"), QStringLiteral("dspSelectEndpoint"), QStringLiteral("setDspEnabled"),
        QStringLiteral("loadDspPreset"), QStringLiteral("setDspItemEnabled"), QStringLiteral("dspSet"),
        QStringLiteral("dspApply"), QStringLiteral("dspSetAutoApply"), QStringLiteral("dspBypass"), QStringLiteral("dspRestore"),
        QStringLiteral("dspReset"), QStringLiteral("dspSaveActive"), QStringLiteral("dspRevert"), QStringLiteral("dspSavePreset"),
        QStringLiteral("dspRenamePreset"), QStringLiteral("dspDeletePreset"), QStringLiteral("dspAddItem"), QStringLiteral("dspRemoveItem"),
        QStringLiteral("dspMoveItem"), QStringLiteral("dspSetSpec"), QStringLiteral("dspEqLoadPreset"), QStringLiteral("dspEqReset"),
        QStringLiteral("dspEqSavePreset"), QStringLiteral("dspEqRenamePreset"), QStringLiteral("dspEqDeletePreset"),
        QStringLiteral("dspPeqAddFilter"), QStringLiteral("dspPeqRemoveFilter"), QStringLiteral("dspPeqMoveFilter"),
        QStringLiteral("dspRemixAddRule"), QStringLiteral("dspRemixRemoveRule"), QStringLiteral("dspConvolutionUpload"),
        QStringLiteral("dspConvolutionClear"), QStringLiteral("dspHeadphoneLoad"), QStringLiteral("dspHeadphoneSetPreset"),
        QStringLiteral("dspHeadphoneExport"), QStringLiteral("dspHeadphoneSetCustomUrl"), QStringLiteral("dspHeadphoneBrowse"),
    };
    if (!mine.contains(command))
        return false;
    if (command == QLatin1String("loadZoneDsp")) {
        loadZoneDsp();
        return true;
    }
    if (command == QLatin1String("dspSelectEndpoint")) {
        m_dspEndpointOid = args.value(QStringLiteral("oid")).toULongLong();
        loadZoneDsp();
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready || !m_dspConfigOid)
        return true;
    const ObjectGraph &g = m_session->graph();
    const quint64 cfg = m_dspConfigOid;
    QPointer<LiveSource> self(this);
    auto done = [self](const QString &what) {
        return [self, what](const CallResult &r) {
            if (!self)
                return;
            if (!r.success)
                self->m_roon->notify(QStringLiteral("Roon couldn't %1 (%2).").arg(what, r.status));
            self->m_museTimer.start();
        };
    };
    // Only objects under the retained DspConfig may be addressed (never a released one).
    auto target = [&](const char *key) -> const RoonObject * {
        const quint64 oid = args.value(QLatin1String(key)).toULongLong();
        if (!oid || !m_dspSubtree.contains(oid))
            return nullptr;
        return g.object(oid);
    };
    auto cfgCall = [&](const char *method, const QStringList &types, const QByteArray &a, const QString &what) {
        m_session->call(cfg, QStringLiteral("DspConfig"), QLatin1String(method), types, a, done(what), 10000);
    };
    const QString cb = QStringLiteral("ResultCallback");

    if (command == QLatin1String("setDspEnabled")) {
        cfgCall("SetEnabled", {QStringLiteral("bool"), cb}, Args().boolean(args.value(QStringLiteral("on")).toBool()).data(), QStringLiteral("change MUSE"));
    } else if (command == QLatin1String("dspApply")) {
        m_session->callNoReply(cfg, QStringLiteral("DspConfig"), QStringLiteral("Apply"), {}, {});
        m_museTimer.start();
    } else if (command == QLatin1String("dspSetAutoApply")) {
        cfgCall("SetAutoApply", {QStringLiteral("bool"), cb}, Args().boolean(args.value(QStringLiteral("on")).toBool()).data(), QStringLiteral("change auto apply"));
    } else if (command == QLatin1String("dspBypass")) {
        cfgCall("BypassFilters", {cb}, {}, QStringLiteral("bypass the filters"));
    } else if (command == QLatin1String("dspRestore")) {
        cfgCall("RestoreFilters", {cb}, {}, QStringLiteral("restore the filters"));
    } else if (command == QLatin1String("dspReset")) {
        cfgCall("ResetToDefault", {cb}, {}, QStringLiteral("reset MUSE"));
    } else if (command == QLatin1String("dspSaveActive")) {
        cfgCall("SaveToActivePreset", {cb}, {}, QStringLiteral("save the preset"));
    } else if (command == QLatin1String("dspRevert")) {
        cfgCall("RevertToActivePreset", {cb}, {}, QStringLiteral("revert the preset"));
    } else if (command == QLatin1String("loadDspPreset")) {
        if (const RoonObject *p = target("oid"))
            cfgCall("LoadPreset", {QStringLiteral("DspPreset"), cb}, Args().ref(p->oid).data(), QStringLiteral("load the preset"));
    } else if (command == QLatin1String("dspSavePreset")) {
        const quint64 box = g.object(cfg) ? g.object(cfg)->ref(QStringLiteral("DspPresets")) : 0;
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (box && !name.isEmpty())
            m_session->call(box, QStringLiteral("DspPresets"), QStringLiteral("Save"), {QStringLiteral("DspConfig"), QStringLiteral("string"), cb},
                            Args().ref(cfg).str(name).data(), done(QStringLiteral("save the preset")), 10000);
    } else if (command == QLatin1String("dspRenamePreset") || command == QLatin1String("dspDeletePreset")
               || command == QLatin1String("dspEqRenamePreset") || command == QLatin1String("dspEqDeletePreset")) {
        const bool eq = command.startsWith(QLatin1String("dspEq"));
        const QString boxField = eq ? QStringLiteral("ParametricEqualizerPresets") : QStringLiteral("DspPresets");
        const QString presetType = eq ? QStringLiteral("ParametricEqualizerPreset") : QStringLiteral("DspPreset");
        const quint64 box = g.object(cfg) ? g.object(cfg)->ref(boxField) : 0;
        const RoonObject *p = target("oid");
        if (box && p) {
            if (command.endsWith(QLatin1String("RenamePreset")))
                m_session->call(box, boxField, QStringLiteral("Rename"), {presetType, QStringLiteral("string"), cb},
                                Args().ref(p->oid).str(args.value(QStringLiteral("name")).toString().trimmed()).data(), done(QStringLiteral("rename the preset")), 10000);
            else
                m_session->call(box, boxField, QStringLiteral("Delete"), {presetType, cb}, Args().ref(p->oid).data(), done(QStringLiteral("delete the preset")), 10000);
        }
    } else if (command == QLatin1String("setDspItemEnabled")) {
        if (const RoonObject *it = target("oid"))
            m_session->call(it->oid, QStringLiteral("DspConfigItem"), QStringLiteral("SetEnabled"), {QStringLiteral("bool"), cb},
                            Args().boolean(args.value(QStringLiteral("on")).toBool()).data(), done(QStringLiteral("change the filter")), 10000);
    } else if (command == QLatin1String("dspAddItem")) {
        const QString type = args.value(QStringLiteral("type")).toString();
        if (!type.isEmpty())
            m_session->call(cfg, QStringLiteral("DspConfig"), QStringLiteral("AddItem"), {QStringLiteral("string"), QStringLiteral("ResultCallback<DspConfigItem>")},
                            Args().str(type).data(), done(QStringLiteral("add the filter")), 10000);
    } else if (command == QLatin1String("dspRemoveItem") || command == QLatin1String("dspMoveItem")) {
        const RoonObject *it = target("oid");
        const RoonObject *c = g.object(cfg);
        if (!it || !c)
            return true;
        if (command == QLatin1String("dspRemoveItem")) {   // any group, when the item says it can go
            m_session->call(cfg, QStringLiteral("DspConfig"), QStringLiteral("RemoveItems"), {QStringLiteral("IList<DspConfigItem>"), cb},
                            Args().refCollection({it->oid}).data(), done(QStringLiteral("remove the filter")), 10000);
        } else {   // only the user list (Items) can be reordered
            QList<quint64> order;
            for (const RoonObject *x : refList(g, c->ref(QStringLiteral("Items"))))
                order.append(x->oid);
            const qsizetype i = order.indexOf(it->oid);
            const qsizetype j = i + (args.value(QStringLiteral("dir")).toString() == QLatin1String("up") ? -1 : 1);
            if (i < 0 || j < 0 || j >= order.size())
                return true;
            order.swapItemsAt(i, j);
            m_session->call(cfg, QStringLiteral("DspConfig"), QStringLiteral("ReorderItems"), {QStringLiteral("IList<DspConfigItem>"), cb},
                            Args().refCollection(order).data(), done(QStringLiteral("move the filter")), 10000);
        }
    } else if (command == QLatin1String("dspSet")) {
        // Generic Set<Prop>(<declared type>, ResultCallback) on any object under the config.
        // IsEnabled is set through SetEnabled.
        const RoonObject *o = target("oid");
        QString prop = args.value(QStringLiteral("prop")).toString();
        if (!o || prop.isEmpty())
            return true;
        const MemberInfo mi = memberInfo(g, o, prop);
        if (!mi.found) {
            m_roon->notify(QStringLiteral("MUSE: %1 has no setting %2.").arg(shortType(o), prop));
            return true;
        }
        const QVariant v = args.value(QStringLiteral("value"));
        Args a;
        switch (mi.type) {
        case PropType::Bool: a.boolean(v.toBool()); break;
        case PropType::Double: a.f64(v.toDouble()); break;
        case PropType::Int: a.integer(v.toInt()); break;
        case PropType::String: a.str(v.toString()); break;
        case PropType::NullableInt: a.raw(serializeValue(int(PropType::NullableInt), v.isNull() || !v.isValid() ? QVariant() : QVariant(v.toInt()))); break;
        case PropType::NullableDouble: a.raw(serializeValue(int(PropType::NullableDouble), v.isNull() || !v.isValid() ? QVariant() : QVariant(v.toDouble()))); break;
        case PropType::Object: a.ref(v.toULongLong()); break;
        default:
            m_roon->notify(QStringLiteral("MUSE: %1.%2 can't be set from Loom yet.").arg(shortType(o), prop));
            return true;
        }
        const QString method = prop == QLatin1String("IsEnabled") ? QStringLiteral("SetEnabled") : QStringLiteral("Set") + prop;
        m_session->call(o->oid, shortType(o), method, {mi.csType, cb}, a.data(), done(QStringLiteral("change %1").arg(prop)), 10000);
    } else if (command == QLatin1String("dspSetSpec")) {
        const RoonObject *o = target("oid");
        if (!o)
            return true;
        const QVariantMap spec = args.value(QStringLiteral("spec")).toMap();
        BinaryWriter inner;
        const QVariantList bands = spec.value(QStringLiteral("bands")).toList();
        inner.flexInt(bands.size());
        Remoting &rem = m_session->remoting();
        for (const QVariant &bv : bands) {
            const QVariantMap bm = bv.toMap();
            QList<std::pair<QString, QVariant>> f{{QStringLiteral("Type"), bm.value(QStringLiteral("type"), QStringLiteral("equalize_frequency")).toString()}};
            for (const auto &[key, member] : {std::pair{"q", "Q"}, std::pair{"gainDb", "GainDb"}, std::pair{"frequency", "Frequency"}})
                if (bm.contains(QLatin1String(key)) && !bm.value(QLatin1String(key)).isNull())
                    f.append({QLatin1String(member), bm.value(QLatin1String(key)).toDouble()});
            if (bm.contains(QStringLiteral("order")) && !bm.value(QStringLiteral("order")).isNull())
                f.append({QStringLiteral("Order"), bm.value(QStringLiteral("order")).toInt()});
            f.append({QStringLiteral("IsEnabled"), bm.value(QStringLiteral("enabled"), true).toBool()});
            inner.raw(buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.ParametricEqualizerBand"), f));
        }
        BinaryWriter list;
        list.integer(inner.size()).raw(inner.data());
        QList<std::pair<QString, QVariant>> sf;
        if (!spec.value(QStringLiteral("yMinDb")).isNull() && spec.contains(QStringLiteral("yMinDb")))
            sf.append({QStringLiteral("YAxisMinDb"), spec.value(QStringLiteral("yMinDb")).toDouble()});
        if (!spec.value(QStringLiteral("yMaxDb")).isNull() && spec.contains(QStringLiteral("yMaxDb")))
            sf.append({QStringLiteral("YAxisMaxDb"), spec.value(QStringLiteral("yMaxDb")).toDouble()});
        sf.append({QStringLiteral("GainDb"), spec.value(QStringLiteral("gainDb"), 0.0).toDouble()});
        sf.append({QStringLiteral("Bands"), list.data()});
        const QByteArray specBytes = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.ParametricEqualizerSpec"), sf);
        m_session->call(o->oid, shortType(o), QStringLiteral("SetSpec"), {QStringLiteral("ParametricEqualizerSpec"), QStringLiteral("bool"), cb},
                        Args().raw(specBytes).boolean(args.value(QStringLiteral("apply"), true).toBool()).data(), done(QStringLiteral("change the EQ")), 10000);
    } else if (command == QLatin1String("dspEqLoadPreset")) {
        const RoonObject *o = target("oid");
        const RoonObject *p = g.object(args.value(QStringLiteral("preset")).toULongLong());
        if (o && p && m_dspSubtree.contains(p->oid))
            m_session->call(o->oid, shortType(o), QStringLiteral("LoadPreset"), {QStringLiteral("ParametricEqualizerPreset"), cb},
                            Args().ref(p->oid).data(), done(QStringLiteral("load the EQ preset")), 10000);
    } else if (command == QLatin1String("dspEqReset")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, shortType(o), QStringLiteral("ResetToDefault"), {cb}, {}, done(QStringLiteral("reset the EQ")), 10000);
    } else if (command == QLatin1String("dspEqSavePreset")) {
        const RoonObject *o = target("oid");
        const quint64 box = g.object(cfg) ? g.object(cfg)->ref(QStringLiteral("ParametricEqualizerPresets")) : 0;
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (o && box && !name.isEmpty())
            m_session->call(box, QStringLiteral("ParametricEqualizerPresets"), QStringLiteral("Save"), {QStringLiteral("ParametricEqualizerConfig"), QStringLiteral("string"), cb},
                            Args().ref(o->oid).str(name).data(), done(QStringLiteral("save the EQ preset")), 10000);
    } else if (command == QLatin1String("dspPeqAddFilter")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, QStringLiteral("PEQItem"), QStringLiteral("AddFilter"), {QStringLiteral("string"), QStringLiteral("ResultCallback<PEQFilter>")},
                            Args().str(args.value(QStringLiteral("type")).toString()).data(), done(QStringLiteral("add the operation")), 10000);
    } else if (command == QLatin1String("dspPeqRemoveFilter") || command == QLatin1String("dspPeqMoveFilter")) {
        const RoonObject *o = target("oid");
        const RoonObject *f = target("filter");
        if (!o || !f)
            return true;
        if (command == QLatin1String("dspPeqRemoveFilter")) {
            m_session->call(o->oid, QStringLiteral("PEQItem"), QStringLiteral("RemoveFilters"), {QStringLiteral("IList<PEQFilter>"), cb},
                            Args().refCollection({f->oid}).data(), done(QStringLiteral("remove the operation")), 10000);
        } else {
            QList<quint64> order;
            for (const RoonObject *x : refList(g, o->ref(QStringLiteral("Filters"))))
                order.append(x->oid);
            const qsizetype i = order.indexOf(f->oid);
            const qsizetype j = i + (args.value(QStringLiteral("dir")).toString() == QLatin1String("up") ? -1 : 1);
            if (i < 0 || j < 0 || j >= order.size())
                return true;
            order.swapItemsAt(i, j);
            m_session->call(o->oid, QStringLiteral("PEQItem"), QStringLiteral("ReorderFilters"), {QStringLiteral("IList<PEQFilter>"), cb},
                            Args().refCollection(order).data(), done(QStringLiteral("move the operation")), 10000);
        }
    } else if (command == QLatin1String("dspRemixAddRule")) {
        const RoonObject *o = target("oid");   // the PEQRemix
        if (!o)
            return true;
        Remoting &rem = m_session->remoting();
        auto channel = [&](const QVariantMap &c) {
            return buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.DspChannel"),
                               {{QStringLiteral("Name"), c.value(QStringLiteral("name")).toString()}, {QStringLiteral("Channel"), c.value(QStringLiteral("channel")).toInt()}});
        };
        const QByteArray create = buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.PEQRemixRuleCreate"), {
            {QStringLiteral("InputChannel"), channel(args.value(QStringLiteral("input")).toMap())},
            {QStringLiteral("OutputChannel"), channel(args.value(QStringLiteral("output")).toMap())},
            {QStringLiteral("GainDb"), args.value(QStringLiteral("gainDb"), 0.0).toDouble()},
        });
        m_session->call(o->oid, QStringLiteral("PEQRemix"), QStringLiteral("CreateRule"), {QStringLiteral("PEQRemixRuleCreate"), cb},
                        Args().raw(create).data(), done(QStringLiteral("add the mixing rule")), 10000);
    } else if (command == QLatin1String("dspRemixRemoveRule")) {
        const RoonObject *o = target("oid");
        const RoonObject *r = target("rule");
        if (o && r)
            m_session->call(o->oid, QStringLiteral("PEQRemix"), QStringLiteral("RemoveRules"), {QStringLiteral("IList<PEQRemixRule>"), cb},
                            Args().refCollection({r->oid}).data(), done(QStringLiteral("remove the mixing rule")), 10000);
    } else if (command == QLatin1String("dspConvolutionClear")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, QStringLiteral("ConvolutionItem"), QStringLiteral("Clear"), {cb}, {}, done(QStringLiteral("clear the filter")), 10000);
    } else if (command == QLatin1String("dspConvolutionUpload")) {
        const RoonObject *o = target("oid");
        QFile f(args.value(QStringLiteral("path")).toString());
        if (!o)
            return true;
        if (!f.open(QIODevice::ReadOnly)) {
            m_roon->notify(QStringLiteral("Couldn't read %1.").arg(f.fileName()));
            return true;
        }
        const QByteArray data = f.readAll();
        const QString name = QFileInfo(f.fileName()).fileName();
        auto parsed = [self](const CallResult &r) {
            if (!self)
                return;
            QVariantMap res;
            if (r.success) {
                const QVariantMap m = self->m_session->graph().decodeReturnValue(r.payload).toMap();
                const bool ok = m.value(QStringLiteral("IsSuccess")).toBool();
                QVariantList errs;
                for (const QVariant &e : self->m_session->graph().decodeInlineList(m.value(QStringLiteral("Errors")).toByteArray())) {
                    const QVariantMap em = e.toMap();
                    errs.append(QVariantMap{{QStringLiteral("file"), em.value(QStringLiteral("FileName"))}, {QStringLiteral("line"), em.value(QStringLiteral("LineNumber"))},
                                            {QStringLiteral("error"), em.value(QStringLiteral("ErrorKey"))}, {QStringLiteral("value"), em.value(QStringLiteral("Value"))}});
                }
                res = {{QStringLiteral("ok"), ok}, {QStringLiteral("errors"), errs}};
            } else {
                res = {{QStringLiteral("ok"), false}, {QStringLiteral("errors"), QVariantList{QVariantMap{{QStringLiteral("error"), r.status}}}}};
            }
            if (!res.value(QStringLiteral("ok")).toBool())
                self->m_roon->notify(QStringLiteral("Error loading convolution filter."));
            self->m_roon->setDspUploadResult(res);
            self->m_museTimer.start();
        };
        if (fieldOr(o, "SupportsChunkedFilterUpload", false).toBool() && data.size() > 512 * 1024) {
            const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            m_session->callNoReply(o->oid, QStringLiteral("ConvolutionItem"), QStringLiteral("BeginUploadFilter"), {QStringLiteral("string"), QStringLiteral("string")},
                                   Args().str(id).str(name).data());
            for (qsizetype off = 0; off < data.size(); off += 256 * 1024)
                m_session->callNoReply(o->oid, QStringLiteral("ConvolutionItem"), QStringLiteral("UploadFilterChunk"), {QStringLiteral("string"), QStringLiteral("byte[]")},
                                       Args().str(id).bytes(data.mid(off, 256 * 1024)).data());
            m_session->call(o->oid, QStringLiteral("ConvolutionItem"), QStringLiteral("EndUploadFilter"),
                            {QStringLiteral("string"), QStringLiteral("ResultCallback<ConvolutionFilterParseResult>")}, Args().str(id).data(), parsed, 60000);
        } else {
            m_session->call(o->oid, QStringLiteral("ConvolutionItem"), QStringLiteral("UploadFilter"),
                            {QStringLiteral("string"), QStringLiteral("byte[]"), QStringLiteral("ResultCallback<ConvolutionFilterParseResult>")},
                            Args().str(name).bytes(data).data(), parsed, 60000);
        }
    } else if (command == QLatin1String("dspHeadphoneBrowse")) {
        // {oid: HeadphoneEqItem, vendor?: oid, query?: text}: no vendor/query -> the vendor list;
        // vendor -> its products; query -> products whose name matches (at most 100).
        const RoonObject *o = target("oid");
        if (!o)
            return true;
        const quint64 vendor = args.value(QStringLiteral("vendor")).toULongLong();
        const QString query = args.value(QStringLiteral("query")).toString().trimmed();
        QVariantList vendors, products;
        auto productMap = [&](const RoonObject *p, const RoonObject *v) {
            QVariantList presets;
            for (const RoonObject *pr : refList(g, p->ref(QStringLiteral("Presets"))))
                presets.append(QVariantMap{{QStringLiteral("oid"), oidStr(pr->oid)}, {QStringLiteral("author"), s(pr, "Author")},
                                           {QStringLiteral("type"), s(pr, "PresetType")}, {QStringLiteral("details"), s(pr, "Details")}});
            return QVariantMap{{QStringLiteral("oid"), oidStr(p->oid)}, {QStringLiteral("name"), s(p, "Name")},
                               {QStringLiteral("vendor"), s(v, "Name")}, {QStringLiteral("type"), s(p, "Type")}, {QStringLiteral("presets"), presets}};
        };
        for (const RoonObject *v : refList(g, o->ref(QStringLiteral("Vendors")))) {
            const QList<const RoonObject *> prods = refList(g, v->ref(QStringLiteral("Products")));
            if (!vendor && query.isEmpty()) {
                vendors.append(QVariantMap{{QStringLiteral("oid"), oidStr(v->oid)}, {QStringLiteral("name"), s(v, "Name")}, {QStringLiteral("count"), prods.size()}});
                continue;
            }
            if (vendor && v->oid != vendor)
                continue;
            for (const RoonObject *p : prods) {
                if (!query.isEmpty() && !(s(v, "Name") + QLatin1Char(' ') + s(p, "Name")).contains(query, Qt::CaseInsensitive))
                    continue;
                if (products.size() < 100)
                    products.append(productMap(p, v));
            }
        }
        m_roon->setDspHeadphoneDb({{QStringLiteral("vendor"), oidStr(vendor)}, {QStringLiteral("query"), query},
                                   {QStringLiteral("vendors"), vendors}, {QStringLiteral("products"), products}});
    } else if (command == QLatin1String("dspHeadphoneLoad")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, QStringLiteral("HeadphoneEqItem"), QStringLiteral("Load"), {cb}, {}, done(QStringLiteral("load the headphone database")), 30000);
    } else if (command == QLatin1String("dspHeadphoneSetPreset")) {
        const RoonObject *o = target("oid");
        const quint64 p = args.value(QStringLiteral("preset")).toULongLong();
        if (o)
            m_session->call(o->oid, QStringLiteral("HeadphoneEqItem"), QStringLiteral("SetPreset"), {QStringLiteral("OHDPreset"), cb},
                            Args().ref(p).data(), done(QStringLiteral("pick the headphone preset")), 10000);
    } else if (command == QLatin1String("dspHeadphoneExport")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, QStringLiteral("HeadphoneEqItem"), QStringLiteral("ExportToParametricEQ"), {QStringLiteral("string"), cb},
                            Args().str(args.value(QStringLiteral("name")).toString()).data(), done(QStringLiteral("export to Parametric EQ")), 10000);
    } else if (command == QLatin1String("dspHeadphoneSetCustomUrl")) {
        if (const RoonObject *o = target("oid"))
            m_session->call(o->oid, QStringLiteral("HeadphoneEqItem"), QStringLiteral("SetCustomUrl"), {QStringLiteral("string"), cb},
                            Args().str(args.value(QStringLiteral("url")).toString()).data(), done(QStringLiteral("set the custom repo")), 10000);
    }
    return true;
}

QVariant LiveSource::museDump(quint64 oid, int depth) const
{
    if (!m_session)
        return {};
    std::function<QVariant(const QVariant &, int, QSet<quint64> &)> dump = [&](const QVariant &v, int dep, QSet<quint64> &seen) -> QVariant {
        const ObjectGraph &g = m_session->graph();
        if (v.metaType() != QMetaType::fromType<ObjRef>())
            return v.metaType() == QMetaType::fromType<QByteArray>() ? QVariant(QString::fromLatin1(v.toByteArray().toHex())) : v;
        const quint64 o2 = v.value<ObjRef>().oid;
        const RoonObject *o = g.object(o2);
        if (!o)
            return QVariantMap{{QStringLiteral("_oid"), QString::number(o2)}, {QStringLiteral("_missing"), true}};
        QVariantMap m{{QStringLiteral("_oid"), QString::number(o2)}, {QStringLiteral("_type"), shortType(o)}, {QStringLiteral("_loaded"), o->loaded}};
        if (dep <= 0 || seen.contains(o2))
            return m;
        seen.insert(o2);
        if (o->isCollection) {
            QVariantList items;
            for (const QVariant &it : o->items)
                items.append(dump(it, dep - 1, seen));
            m.insert(QStringLiteral("_items"), items);
        }
        for (auto it = o->fields.cbegin(); it != o->fields.cend(); ++it)
            m.insert(it.key(), dump(it.value(), dep - 1, seen));
        return m;
    };
    QSet<quint64> seen;
    return dump(QVariant::fromValue(ObjRef{oid}), depth, seen);
}

} // namespace loom
