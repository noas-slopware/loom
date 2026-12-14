// LiveSource without Qt: Roon's Device Setup dialog (dialog_audio_device_setup, device_setup.broo) and the device
// actions of Settings > Audio (settings_audio.broo): every AudioDeviceSetup field with Roon's labels and options, Load
// defaults, the bridged product, the vendor / product picker (dialog_device_picker), Scan for devices, Retry, Force Exit,
// HQPlayer Remove, the AirPlay code / password, the enable flow that identifies the product first, and the extra device
// facts the audio device list shows (status texts, HDMI, output, connection, uncertified, device info).
// See docs/ipc-protocol.md "Zone settings" and "Audio devices".
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "roon2/intern/DeviceCalls.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/Session.h"

#include "base/Log.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;

namespace {

bool endsWith(const std::string &s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string shortTypeOf(const RoonObject *o)
{
    const size_t p = o ? o->typeName.rfind('.') : std::string::npos;
    return !o ? std::string() : p == std::string::npos ? o->typeName : o->typeName.substr(p + 1);
}

bool isAudioDevice(const RoonObject *o) { return o && endsWith(o->typeName, "AudioDevice"); }

// The plain values of a DataList (ints, doubles, strings, enums).
ValueList listValues(const ObjectGraph &g, uint64_t oid)
{
    ValueList out;
    if (const RoonObject *l = g.object(oid))
        for (const Value &v : l->items)
            if (!v.isRef())
                out.push_back(v);
    return out;
}

std::string msText(double seconds)
{
    return loom::base::formatDoubleG(seconds * 1000.0, 10) + "ms";
}

Json option(const Json &value, const std::string &label)
{
    return Json::object({{"value", value}, {"label", label}});
}

// device_setup.broo:229-233.
std::string dsdStrategyLabel(const std::string &name)
{
    if (name == "ConvertToPcm") return "Convert to PCM";
    if (name == "EncapsulateDop") return "DSD over PCM v1.0 (DoP)";
    if (name == "EncapsulateDcs") return "Initial dCS method";
    return name;   // "Native", and anything newer as the Core names it
}

std::string dsdStrategyName(const Value &v)
{
    const auto &names = calls::dsdStrategyNames();
    const int i = v.toInt();
    return i >= 0 && size_t(i) < names.size() ? names[size_t(i)] : std::to_string(i);
}

// device_setup.broo:250-255: the labels only read as capabilities while exclusive mode is on (or forced); otherwise
// every entry reads "No MQA support".
std::string mqaLabel(const std::string &key, bool exclusive)
{
    if (!exclusive)
        return "No MQA support";
    if (key == "renderer") return "Renderer only";
    if (key == "core_decoder_and_renderer") return "Decoder and renderer";
    if (key == "core_decoder") return "Decoder only";
    return "No MQA support";
}

// device_setup.broo:391-417, 434-437, 760-762.
std::string squeezeboxLabel(const std::string &field, const std::string &key)
{
    static const std::vector<std::pair<const char *, const char *>> np{
        {"status_only", "Normal"}, {"elapsed", "Elapsed time"}, {"remaining", "Remaining time"}, {"artist", "Artist info"},
        {"clock", "Clock"}, {"vumeter_small", "Small VU meter"}, {"vumeter_small_elapsed", "Small VU meter + elapsed time"},
        {"vumeter_small_remaining", "Small VU meter + remaining time"}, {"vumeter_small_clock", "Small VU meter + clock"},
        {"spectrum_small", "Small Spectrum analyzer"}, {"spectrum_small_elapsed", "Small Spectrum analyzer + elapsed time"},
        {"spectrum_small_remaining", "Small Spectrum analyzer + remaining time"},
        {"spectrum_small_clock", "Small Spectrum analyzer + clock time"}, {"spectrum", "Spectrum analyzer"},
        {"spectrum_elapsed", "Spectrum analyzer + elapsed time"}, {"spectrum_remaining", "Spectrum analyzer + remaining time"},
        {"spectrum_artist", "Spectrum analyzer + artist info"}, {"spectrum_clock", "Spectrum analyzer + clock"}};
    static const std::vector<std::pair<const char *, const char *>> np2{
        {"spectrum", "Spectrum analyzer"}, {"analog_vumeter", "Analog VU meter"}, {"digital_vumeter", "Digital VU meter"},
        {"blank", "Blank screen"}};
    static const std::vector<std::pair<const char *, const char *>> standby{
        {"roon_icon", "Roon icon"}, {"roon_logo", "Roon logo"}, {"clock", "Clock"}, {"blank", "Blank screen"}};
    static const std::vector<std::pair<const char *, const char *>> mixing{
        {"none", "Channel mapping only"}, {"downmix_only", "Downmix as needed"}, {"downmix_and_upmix", "Downmix and Upmix"}};
    const auto &t = field == "squeezeboxNowPlayingDisplay" ? np : field == "squeezeboxNowPlayingDisplay2" ? np2
                  : field == "squeezeboxInactiveDisplay" ? standby : mixing;
    for (const auto &[k, l] : t)
        if (key == k)
            return l;
    return key;
}

// The volume control entry (device_setup.broo:289-296).
std::string volumeControlLabel(const RoonObject *vc)
{
    if (!vc)
        return {};
    const std::string type = vc->str("Type");
    if (type == "fixed") return "Fixed volume";
    if (type == "software") return "DSP volume";
    if (type == "device") return "Device volume";
    if (type == "os_mixer") return "OS Mixer";
    if (type == "other_device") return vc->str("DisplayName");
    if (type == "external") return vc->str("ExtensionDisplayName") + ": " + vc->str("DisplayName");
    if (type == "nadac") return "NADAC controls";
    return type;
}

// The Core replaces the AudioDeviceVolumeControl objects on ordinary setup updates. Their oids
// therefore change several times a second, which republishes Device Setup and rebuilds every
// dropdown. The choice value is the control's own identity, which stays the same across those
// replacements. Roon matches the current control the same way: type, device and display name.
std::string volumeControlKey(const RoonObject *vc)
{
    if (!vc)
        return {};
    return vc->str("Type") + "\n" + vc->str("DeviceUniqueId") + "\n" + vc->str("DisplayName") + "\n"
        + vc->str("ExtensionDisplayName");
}

uint64_t volumeControlOid(const ObjectGraph &g, const RoonObject *setup, const Json &value)
{
    if (!setup)
        return 0;
    const std::string want = value.is_string() ? value.get<std::string>() : std::string();
    const uint64_t asOid = loom::base::juint64(value);
    uint64_t matched = 0;
    for (const RoonObject *vc : g.resolveItems(g.object(setup->ref("SupportedVolumeControls")))) {
        if (!vc)
            continue;
        if (asOid && vc->oid == asOid)
            return vc->oid;
        if (!want.empty() && volumeControlKey(vc) == want)
            matched = vc->oid;
    }
    return matched;
}

// The labels, help texts and the advanced block of the dialog, in its order (device_setup.broo:194-763). Fields not in
// this list (the product, volume limits, auto standby) have their own rows.
struct FieldText { const char *key, *kind, *label, *help; bool advanced; };
const std::vector<FieldText> &fieldTexts()
{
    static const std::vector<FieldText> t{
        {"isPrivate", "switch", "Private zone",
         "Private zones can only be controlled from the machine where the audio hardware resides. They do not participate in grouped playback.", false},
        {"exclusiveMode", "switch", "Exclusive mode",
         "Roon will take full control of the playback device when music is playing. Other applications using the device will be interrupted. "
         "This allows Roon to get the highest sound quality from the Audio device.", false},
        {"dsdStrategy", "choice", "DSD playback strategy", "", false},
        {"mqaCapabilities", "choice", "MQA capabilities", "", false},
        {"volumeControl", "choice", "Volume control", "", false},
        {"resyncDelay", "choice", "Resync Delay",
         "This setting causes Roon to pre-roll a period of silence each time it switches formats. This gives hardware a chance to "
         "synchronize to the new format before the music starts.", false},
        {"externalSourceControls", "sources", "External source controls", "", false},
        {"airplayCompatMode", "switch", "Compatibility Mode", "May enable playback on some older AirPlay devices", true},
        {"squeezeboxNowPlayingDisplay", "choice", "Now playing display", "", true},
        {"squeezeboxNowPlayingDisplay2", "choice", "Now playing display(Second Screen)",
         "Use this setting to control the display behavior of your Squeezebox device.", true},
        {"squeezeboxInactiveDisplay", "choice", "Standby display", "", true},
        {"squeezeboxBrightness", "choice", "Display brightness",
         "Use this setting to control the brightness of your Squeezebox device's display.", true},
        {"squeezeboxTimeZone", "choice", "Time zone", "", true},
        {"squeezeboxUse24HourClock", "switch", "Use 24 hour clock format?", "", true},
        {"squeezeboxUseFlacCompression", "switch", "Use FLAC compression?", "", true},
        {"maxSampleRateMultiplier", "choice", "Max sample rate (PCM)", "", true},
        {"maxBitsPerSample", "choice", "Max bits per sample (PCM)", "", true},
        {"maxDsdSampleRateMultiplier", "choice", "Max sample rate (DSD)", "", true},
        {"raatSyncAdjustment", "number", "Zone grouping delay (ms)", "", true},
        {"raatClockMasterPriority", "choice", "Clock master priority", "", true},
        {"enableMqaCoreDecoder", "switch", "Enable MQA core decoder", "", true},
        {"raatDisableMqaDeviceSupport", "switch", "Disable MQA USB HID protocol", "", true},
        {"raatEventDrivenMode", "switch", "Enable event mode", "", true},
        {"raatIntegerMode", "switch", "Enable integer mode", "", true},
        {"raatForceMaxVolume", "switch", "Force max volume at playback start", "", true},
        {"raatUseMaxBufferSize", "switch", "Use maximum Buffer size", "", true},
        {"raatUsePowerOfTwoBufferSize", "switch", "Use power-of-2 Buffer sizes", "", true},
        {"raatNastyFormatProbe", "switch", "Work around devices that misreport capabilities", "", true},
        {"raatBufferSize", "choice", "Buffer size", "", true},
        {"devialetBufferSize", "choice", "Buffer size", "", true},
        {"outputChannels", "choice", "Channel layout", "", true},
        {"enableStereoChannelMapping", "switch", "Send stereo/mono content as ", "", true},
        {"swapRearAndSurroundChannels", "switch", "Swap rear and surround channels", "", true},
        {"outputMixing", "choice", "Multichannel mixing", "", true},
    };
    return t;
}

} // namespace

Json LiveSource2::deviceSetupFieldsJson(const RoonObject *s) const
{
    Json fields = Json::array();
    if (!s || !m_session)
        return fields;
    const ObjectGraph &g = m_session->graph();
    const bool exclusive = s->field("ExclusiveMode").toBool() || s->field("AlwaysExclusiveMode").toBool();
    for (const FieldText &ft : fieldTexts()) {
        const calls::SetupField *f = calls::setupField(ft.key);
        if (!f)
            continue;
        const std::string key = ft.key;
        // "External source controls" shows when the Core offers any (Transport.ExternalSourceControls), the rest by their flag.
        const RoonObject *tr = g.first("Transport");
        const RoonObject *available = tr ? g.object(tr->ref("ExternalSourceControls")) : nullptr;
        const bool supported = key == "externalSourceControls" ? (s->field(f->supports).toBool() && available && !g.resolveItems(available).empty())
                                                               : s->field(f->supports).toBool();
        if (!supported)
            continue;
        Json row = Json::object({{"key", key}, {"kind", std::string(ft.kind)}, {"label", std::string(ft.label)},
                                 {"help", std::string(ft.help)}, {"advanced", ft.advanced}});
        const Value &v = s->field(f->value);
        Json options = Json::array();
        auto valuesOf = [&](const char *member) { return f->supported ? listValues(g, s->ref(member)) : ValueList(); };
        if (key == "dsdStrategy") {
            row["value"] = dsdStrategyName(v);
            for (const Value &x : valuesOf(f->supported))
                options.push_back(option(dsdStrategyName(x), dsdStrategyLabel(dsdStrategyName(x))));
        } else if (key == "mqaCapabilities") {
            row["value"] = v.toString();
            for (const Value &x : valuesOf(f->supported))
                options.push_back(option(x.toString(), mqaLabel(x.toString(), exclusive)));
        } else if (key == "volumeControl") {
            // By ref: the value is the matching entry of the supported list (Roon's $findmatch: same Type and device).
            const RoonObject *cur = g.object(s->ref("VolumeControl"));
            std::string current;
            for (const RoonObject *vc : g.resolveItems(g.object(s->ref("SupportedVolumeControls")))) {
                const std::string key = volumeControlKey(vc);
                options.push_back(option(key, volumeControlLabel(vc)));
                if (cur && (vc->oid == cur->oid || volumeControlKey(vc) == volumeControlKey(cur)))
                    current = key;
            }
            row["value"] = current;
        } else if (key == "resyncDelay") {
            // device_setup.broo:305: Roon's fixed list, seconds, shown as milliseconds.
            row["value"] = v.toDouble();
            for (double x : {0.0, 0.05, 0.1, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0})
                options.push_back(option(x, msText(x)));
        } else if (key == "squeezeboxBrightness") {
            // device_setup.broo:452-455: -1 ("Blank", the display off), then 1 to 5.
            row["value"] = v.toInt();
            for (int x : {-1, 1, 2, 3, 4, 5})
                options.push_back(option(x, x == -1 ? std::string("Blank") : std::to_string(x)));
        } else if (key == "maxSampleRateMultiplier" || key == "maxDsdSampleRateMultiplier") {
            const bool dsd = key == "maxDsdSampleRateMultiplier";
            row["value"] = v.isValid() ? Json(v.toInt()) : Json(nullptr);
            for (const Value &x : valuesOf(f->supported)) {
                const int m = x.toInt();
                std::string label = "ERROR";
                if (!dsd && (m == 1 || m == 2 || m == 4 || m == 8 || m == 16))
                    label = std::format("Up to {}kHz", 48 * m);
                if (dsd && (m == 1 || m == 2 || m == 4 || m == 8))
                    label = std::format("Up to DSD{}", 64 * m);
                options.push_back(option(m, label));
            }
        } else if (key == "maxBitsPerSample") {
            row["value"] = v.isValid() ? Json(v.toInt()) : Json(nullptr);
            for (const Value &x : valuesOf(f->supported))
                options.push_back(option(x.toInt(), std::to_string(x.toInt())));
        } else if (key == "raatClockMasterPriority") {
            // device_setup.broo:577-584: "Default" (null), "1 (highest)", 2 to 9, "10 (lowest)".
            row["value"] = v.isValid() ? Json(v.toInt()) : Json(nullptr);
            options.push_back(option(nullptr, "Default"));
            for (int x = 1; x <= 10; ++x)
                options.push_back(option(x, x == 1 ? std::string("1 (highest)") : x == 10 ? std::string("10 (lowest)") : std::to_string(x)));
        } else if (key == "raatBufferSize" || key == "devialetBufferSize") {
            // device_setup.broo:685 / 700: "Default" (null), then RAAT's seconds x 1000 or Devialet's value, + "ms".
            const bool raat = key == "raatBufferSize";
            row["value"] = v.isValid() ? (raat ? Json(v.toDouble()) : Json(v.toInt())) : Json(nullptr);
            options.push_back(option(nullptr, "Default"));
            for (const Value &x : valuesOf(f->supported))
                options.push_back(raat ? option(x.toDouble(), msText(x.toDouble()))
                                       : option(x.toInt(), std::to_string(x.toInt()) + "ms"));
        } else if (key == "raatSyncAdjustment") {
            // A number field (placeholder "0.00"); an empty field sends null.
            row["value"] = v.isValid() ? Json(v.toDouble()) : Json(nullptr);
            row["placeholder"] = "0.00";
        } else if (key == "externalSourceControls") {
            Json set = Json::array();
            std::vector<uint64_t> setOids;
            for (const RoonObject *c : g.resolveItems(g.object(s->ref("ExternalSourceControls")))) {
                setOids.push_back(c->oid);
                set.push_back(Json::object({{"oid", std::to_string(c->oid)}, {"name", c->str("DisplayName")},
                                            {"extension", c->str("ExtensionDisplayName")}}));
            }
            row["value"] = set;
            // "Add external source control" menu: the Transport's entries not set yet, "<extension>: <name>".
            for (const RoonObject *c : g.resolveItems(available))
                if (std::find(setOids.begin(), setOids.end(), c->oid) == setOids.end())
                    options.push_back(option(std::to_string(c->oid), c->str("ExtensionDisplayName") + ": " + c->str("DisplayName")));
            row["addLabel"] = "Add external source control";
        } else if (key == "enableStereoChannelMapping") {
            row["value"] = v.toBool();
            row["label"] = "Send stereo/mono content as " + s->str("OutputChannels");
        } else if (std::string(ft.kind) == "switch") {
            row["value"] = v.toBool();
        } else {
            // Plain string lists: Squeezebox displays and time zone, channel layout, multichannel mixing.
            row["value"] = v.toString();
            for (const Value &x : valuesOf(f->supported)) {
                const std::string k = x.toString();
                const bool labelled = key == "squeezeboxNowPlayingDisplay" || key == "squeezeboxNowPlayingDisplay2"
                                   || key == "squeezeboxInactiveDisplay" || key == "outputMixing";
                options.push_back(option(k, labelled ? squeezeboxLabel(key, k) : k));
            }
        }
        if (std::string(ft.kind) == "choice" || key == "externalSourceControls")
            row["options"] = options;
        if (key == "exclusiveMode")
            row["locked"] = s->field("AlwaysExclusiveMode").toBool();
        fields.push_back(row);
    }
    return fields;
}

// ---- Settings > Audio: the extra facts of a device and of a RAAT server ---------------------------------------------

Json LiveSource2::audioDeviceExtras(const RoonObject *d, const std::string &deviceType) const
{
    Json x = Json::object();
    if (!d || !m_session)
        return x;
    const ObjectGraph &g = m_session->graph();
    x["endpointOid"] = d->ref("Endpoint") ? std::to_string(d->ref("Endpoint")) : std::string();
    x["productState"] = d->str("ProductState");
    x["productOid"] = d->ref("Product") ? std::to_string(d->ref("Product")) : std::string();
    if (const RoonObject *p = g.object(d->ref("Product")))
        x["productName"] = p->str("FriendlyName");
    // The status line (settings_audio.broo:512-517); RAAT server devices only, the others report no status.
    const std::string status = d->str("Status");
    const std::string err = d->str("ErrorMessage");
    std::string statusText;
    if (deviceType == "RaatServerAudioDevice") {
        if (status == "Disabled") statusText = "Disabled";
        else if (status == "Enabled") statusText = "Enabled";
        else if (status == "Enabling") statusText = "Enabling...";
        else if (status == "Failed")
            statusText = err == "DeviceInitFailed" ? std::string("Device initialization failed")
                       : err == "DeviceOpenFailed" ? std::string("Device not found")
                       : err == "InvalidConfig" ? std::string("Invalid configuration") : "Failed: " + err;
        else if (!status.empty()) statusText = "Unexpected: " + status;
        x["errorMessage"] = err;
        x["statusFailed"] = status == "Failed";
        // HDMI ports (settings_audio.broo:561): "Display connected" / "No display connected".
        x["isHdmiPort"] = d->field("IsHdmiPort").toBool();
        x["sinkConnected"] = d->field("IsSinkConnected").toBool();
        x["hdmiText"] = !d->field("IsHdmiPort").toBool() ? std::string()
                      : d->field("IsSinkConnected").toBool() ? std::string("Display connected") : std::string("No display connected");
        // The driver line (settings_audio.broo:576-590): the system output sentence, or the driver type.
        x["isSystemOutput"] = d->field("IsSystemOutput").toBool();
        const std::string sub = loom::base::toLowerAscii(d->str("Type"));
        std::string driver;
        if (sub.starts_with("asio")) driver = "ASIO";
        else if (sub.starts_with("wasapi")) driver = "WASAPI";
        else if (sub.starts_with("alsa")) driver = "ALSA";
        else if (sub.starts_with("coreaudio") || sub.starts_with("ios")) driver = "CoreAudio";
        else if (sub.starts_with("android")) driver = "Android";
        x["outputText"] = d->field("IsSystemOutput").toBool() ? std::string("Audio will play out the default device.") : driver;
    }
    x["statusText"] = statusText;
    x["outputName"] = d->str("OutputName");
    // The connection caption (settings_audio.broo:600-615).
    const std::string ip = d->str("IPAddress");
    std::string via;
    if (deviceType == "AirPlayAudioDevice")
        via = d->str("AirPlayVersion") == "2" ? "via AirPlay2" : "via AirPlay";
    else if (deviceType == "KefAudioDevice") via = "via KEF streaming";
    else if (deviceType == "SonosAudioDevice") via = "via Sonos streaming";
    else if (deviceType == "DevialetAudioDevice") via = "via Devialet AIR";
    else if (deviceType == "SongcastDirectAudioDevice") via = "via Linn streaming";
    else if (deviceType == "MeridianAudioDevice") via = "via Sooloos streaming";
    else if (deviceType == "CastAudioDevice") via = "via Chromecast streaming";
    else if (deviceType == "SqueezeboxAudioDevice") via = "via Squeezebox streaming";
    x["connectionText"] = via.empty() ? std::string() : deviceType == "AirPlayAudioDevice" && !ip.empty() ? ip + ", " + via : via;
    // AirPlay: what Enable needs first (ZN-118).
    if (deviceType == "AirPlayAudioDevice") {
        x["requiresPassword"] = d->field("RequiresPassword").toBool();
        x["requiresVerification"] = d->field("RequiresVerification").toBool();
        x["pinStarted"] = m_airplayPinStarted.contains(d->oid);
    }
    // Roon Ready: certification and Force Exit (ZN-104, ZN-109).
    if (deviceType == "RaatAudioDevice") {
        x["notCertified"] = d->field("IsNotCertified").toBool();
        x["supportsForceExit"] = d->field("SupportsForceExit").toBool();
    }
    // Which Settings > Audio section the device is listed in (ZN-113 to ZN-115): the RAAT servers' own, "Roon Ready",
    // "Roon Tested" (a networked device whose product is Roon Tested; inferred from Product.IsRoonTested), "Other network
    // devices", "Squeezebox", "HQPlayer".
    std::string section = "other";
    if (deviceType == "RaatServerAudioDevice") section = "raatServer";
    else if (deviceType == "RaatAudioDevice") section = "roonReady";
    else if (deviceType == "SqueezeboxAudioDevice") section = "squeezebox";
    else if (deviceType == "HQPlayerAudioDevice") section = "hqplayer";
    else if (const RoonObject *p = g.object(d->ref("Product")); p && p->field("IsRoonTested").toBool()) section = "roonTested";
    x["listSection"] = section;
    x["canRetry"] = deviceType == "RaatServerAudioDevice" && status == "Failed";
    x["canRemove"] = deviceType == "HQPlayerAudioDevice";
    // "Device setup" in the device menu (settings_audio.broo:110-133): RAAT server, Squeezebox, Devialet, Cast, Songcast
    // Direct, Meridian, AirPlay, HQPlayer, Sonos, KEF, RAAT; the menu itself only while enabled.
    static const std::vector<std::string> setupTypes{"RaatServerAudioDevice", "SqueezeboxAudioDevice", "DevialetAudioDevice", "CastAudioDevice",
                                                     "SongcastDirectAudioDevice", "MeridianAudioDevice", "AirPlayAudioDevice",
                                                     "HQPlayerAudioDevice", "SonosAudioDevice", "KefAudioDevice", "RaatAudioDevice"};
    x["supportsDeviceSetup"] = std::find(setupTypes.begin(), setupTypes.end(), deviceType) != setupTypes.end();
    // The device info popup (menu_audiodevice_info, settings.broo:5856).
    Json info = Json::object();
    info["version"] = deviceType == "DevialetAudioDevice" || deviceType == "SongcastDirectAudioDevice" ? std::string() : d->str("Version");
    info["raatVersion"] = d->str("RaatVersion");
    if (deviceType == "SongcastDirectAudioDevice") {
        info["serial"] = d->str("Serial");
        info["vendor"] = d->str("Vendor");
        info["model"] = d->str("Model");
        info["softwareVersion"] = d->str("Version");
        info["roomName"] = d->str("RoomName");
    }
    if (deviceType == "DevialetAudioDevice") {
        info["firmwareUpdateRecommended"] = d->field("FirmwareUpdateRecommended").toBool();
        info["firmwareText"] = d->field("FirmwareUpdateRecommended").toBool()
                                   ? std::string("Please update your Expert to the latest firmware version available from Devialet.") : std::string();
        const std::string mode = d->str("NetworkMode");
        info["networkMode"] = mode;
        info["networkText"] = mode.empty() ? std::string()
                            : loom::base::toLowerAscii(mode).find("wifi") != std::string::npos ? std::string("WiFi connection")
                                                                                                : std::string("Ethernet connection");
        const Value dbm = d->field("SignalStrengthDbM"), bars = d->field("SignalStrengthBars");
        info["signalText"] = dbm.isValid() && bars.isValid() ? std::format("{} dBm, {} bars", dbm.toInt(), bars.toInt()) : std::string();
    }
    // A ConfigUrl with __SELF__ points at the Core itself (brooexposure_RaatAudioDevice.property_get_config_url).
    std::string config = d->str("ConfigUrl");
    if (config.find("__SELF__") != std::string::npos)
        config = m_core.host.empty() ? std::string() : loom::base::replaceAll(config, "__SELF__", m_core.host);
    info["configUrl"] = config;
    x["deviceInfo"] = info;
    // Settings > Audio's "Device info" link: enabled RAAT devices with a version.
    x["hasDeviceInfo"] = deviceType == "RaatAudioDevice" && !d->str("Version").empty();
    return x;
}

Json LiveSource2::audioServerExtras(const RoonObject *srv) const
{
    Json x = Json::object();
    if (!srv || !m_session)
        return x;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    const Bytes mid = srv->field("MachineId").toByteArray();
    x["oid"] = std::to_string(srv->oid);
    x["machineId"] = loom::base::toHex(mid);
    // "Connected to Roon Server": the Core's own RAAT server (MachineId == the Broker's).
    x["isCore"] = broker && !mid.empty() && broker->field("MachineId").toByteArray() == mid;
    // "This PC": the RAAT server running on the machine loomd runs on (Roon compares with its own local broker; loomd has
    // none, so it compares the machine name).
    char host[256] = {};
    ::gethostname(host, sizeof host - 1);
    x["isThisMachine"] = !srv->str("MachineName").empty()
                      && loom::base::toLowerAscii(srv->str("MachineName")) == loom::base::toLowerAscii(std::string(host));
    x["configVersion"] = srv->field("ConfigVersion").toInt();
    // ZN-119: Roon's own RAAT config version is the constant 1 (settings: `$ctx.data.config_version > 1` shows
    // "Warning: The software running on this <device> is older than the software managing your Audio devices.").
    x["softwareOlder"] = srv->field("ConfigVersion").toInt() > 1;
    x["refreshing"] = m_raatRefreshing.contains(srv->oid);
    return x;
}

// ---- commands ---------------------------------------------------------------------------------------------------------

bool LiveSource2::handleDeviceSetupCommand(const std::string &command, const Json &args)
{
    using loom::base::jget;
    using loom::base::jhas;
    using loom::base::jstr;
    using loom::base::juint64;
    using loom::base::trimmed;
    static const std::set<std::string> mine{
        "zoneSetupSet", "zoneSetupRestoreDefaults", "zoneSetupIdentifyBridged", "zoneSetupVendors", "zoneSetupBeginDevice",
        "enableAudioDevice", "enableAudioDeviceAs", "retryAudioDevice", "forceExitAudioDevice", "removeAudioDevice",
        "airplayStartPin", "audioDeviceRefresh",
    };
    if (!mine.contains(command))
        return false;
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const auto alive = m_life.guard();
    auto send = [&](uint64_t target, const Call &c, const std::string &failed) {
        if (!c.reply) {
            m_session->callNoReply(target, c.service, c.method, c.types, c.args);
            m_audioDevicesTimer.start();
            return;
        }
        m_session->call(target, c.service, c.method, c.types, c.args, [this, alive, failed](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success && !failed.empty())
                m_roon.notify(loom::base::replaceAll(failed, "%1", r.status));
            m_coreSettingsTimer.start();
            m_audioDevicesTimer.start();
        }, 30000);
    };
    const RoonObject *dev = g.object(juint64(args, "oid"));
    const std::string devType = isAudioDevice(dev) ? shortTypeOf(dev) : std::string();

    if (command == "zoneSetupSet") {
        // {field, value}: one AudioDeviceSetup setter of the open Device Setup (setup.device.fields[].key).
        const calls::SetupField *f = calls::setupField(jstr(args, "field"));
        const RoonObject *s = m_setupOid ? g.object(m_setupOid) : nullptr;
        if (!f || !s || !s->field(f->supports).toBool())
            return true;
        Json value = jget(args, "value");
        // The published choice is the control's stable key. SetVolumeControl still takes the
        // current object id, which is looked up again here so a replaced object is not used.
        if (std::string(f->key) == "volumeControl") {
            const uint64_t oid = volumeControlOid(g, s, value);
            if (!oid) {
                m_roon.notify("Device setup: that volume control is no longer available.");
                return true;
            }
            value = std::to_string(oid);
        }
        const auto bytes = calls::setupArgs(f->arg, value);
        if (!bytes) {
            m_roon.notify(std::format("Device setup: {} needs another kind of value.", f->key));
            return true;
        }
        send(m_setupOid, calls::setupSet(*f, *bytes), "Roon couldn't change the device setting (%1).");
    } else if (command == "zoneSetupRestoreDefaults") {
        // "Load defaults" (device_setup.load_defaults).
        if (m_setupOid && m_setupKind == "device")
            send(m_setupOid, calls::setupRestoreDefaults(), "Roon couldn't load the defaults (%1).");
    } else if (command == "zoneSetupIdentifyBridged") {
        // {product}: the bridged device's product (null clears it).
        const RoonObject *p = g.object(juint64(args, "product"));
        const bool clear = jhas(args, "product") && jget(args, "product").is_null();
        if (m_setupOid && m_setupKind == "device" && (clear || (p && endsWith(p->typeName, ".Product"))))
            send(m_setupOid, calls::setupSetBridgedProduct(clear ? 0 : p->oid), "Roon couldn't identify the device (%1).");
    } else if (command == "zoneSetupVendors") {
        // dialog_device_picker's vendor grid: {filter?, device?, bridged?} -> zoneSetup.vendors.
        const RoonObject *t = g.first("Transport");
        const uint64_t deviceDb = t ? t->ref("DeviceDb") : 0;
        const RoonObject *ad = g.object(juint64(args, "device"));
        if (!deviceDb)
            return true;
        const Call c = calls::deviceDbGetVendors(m_session->remoting(), trimmed(jstr(args, "filter")), isAudioDevice(ad) ? ad->oid : 0,
                                                 loom::base::jbool(args, "bridged"));
        m_session->call(deviceDb, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            const uint64_t list = v.isRef() ? v.refOid() : 0;
            for (uint64_t o : std::exchange(m_vendorHeld, {}))
                m_session->release(o);
            if (!list) {
                m_vendors = Json::array();
                publishZoneSetup();
                return;
            }
            m_session->retain(list);
            m_vendorHeld.push_back(list);
            untilComplete([this, alive, list] {
                if (!alive)
                    return true;
                const ObjectGraph &gg = m_session->graph();
                Json rows = Json::array();
                bool complete = gg.object(list) != nullptr;
                for (const RoonObject *vd : gg.resolveItems(gg.object(list))) {
                    const std::string name = vd->str("FriendlyName").empty() ? vd->str("Name") : vd->str("FriendlyName");
                    if (name.empty()) {
                        complete = false;
                        continue;
                    }
                    rows.push_back(Json::object({{"oid", std::to_string(vd->oid)}, {"name", name},
                                                 {"image", imageKeyOf(gg, *vd, "Image")}}));
                }
                m_vendors = rows;
                publishZoneSetup();
                return complete;
            }, 10);
        }, 20000);
    } else if (command == "zoneSetupBeginDevice") {
        // Settings > Audio's "Device setup" on a device row: its endpoint's setup; a RAAT server device that is not
        // enabled is enabled first (device_setup.broo:3-19, show_device_settings).
        if (!dev)
            return true;
        if (const uint64_t ep = dev->ref("Endpoint")) {
            beginZoneSetup(ep, "device");
            return true;
        }
        if (devType != "RaatServerAudioDevice" || dev->field("IsEnabled").toBool())
            return true;
        const Call c = calls::deviceEnable(devType);
        m_session->call(dev->oid, c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (v.isRef())
                beginZoneSetup(v.refOid(), "device");
            else
                m_roon.notify(std::format("Couldn't enable audio device ({}).", r.status));
            m_audioDevicesTimer.start();
        }, 20000);
    } else if (command == "enableAudioDevice") {
        // {oid, password?}: AirPlay sends the code or password (null without); everything else Enable().
        if (devType.empty())
            return true;
        const bool airplay = devType == "AirPlayAudioDevice";
        std::optional<std::string> password;
        if (airplay && jhas(args, "password") && !jget(args, "password").is_null())
            password = jstr(args, "password");
        const bool verification = airplay && dev->field("RequiresVerification").toBool();
        const Call c = airplay ? calls::airplayEnable(password) : calls::deviceEnable(devType);
        const uint64_t oid = dev->oid;
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, oid, airplay, verification](const CallResult &r) {
            if (!alive)
                return;
            m_airplayPinStarted.erase(oid);
            if (airplay && r.status == "Unauthorized")
                m_roon.notify(verification ? "AirPlay code not accepted. Please try again." : "AirPlay password not accepted. Please try again.");
            else if (!r.success)
                m_roon.notify(std::format("Couldn't enable audio device ({}).", r.status));
            m_audioDevicesTimer.start();
        }, 30000);
    } else if (command == "enableAudioDeviceAs") {
        // {oid, product}: a device whose productState is "candidate_match" is identified, then enabled
        // (settings_audio.broo:654-680): BeginSetup, SetProduct, Commit, Enable. product null ("My device isn't here")
        // enables it as it is.
        if (devType.empty() || devType == "AirPlayAudioDevice")
            return true;
        const RoonObject *p = g.object(juint64(args, "product"));
        const uint64_t oid = dev->oid, product = p && endsWith(p->typeName, ".Product") ? p->oid : 0;
        const std::string type = devType;
        auto enable = [this, alive, oid, type] {
            const Call e = calls::deviceEnable(type);
            m_session->call(oid, e.service, e.method, e.types, e.args, [this, alive](const CallResult &r) {
                if (!alive)
                    return;
                if (!r.success)
                    m_roon.notify(std::format("Couldn't enable audio device ({}).", r.status));
                m_audioDevicesTimer.start();
            }, 30000);
        };
        if (!product) {
            enable();
            return true;
        }
        const Call b = calls::beginSetupPlain(type);
        m_session->call(oid, b.service, b.method, b.types, b.args, [this, alive, product, enable](const CallResult &r) {
            if (!alive)
                return;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef()) {
                loom::base::logWarning("loomd: begin_setup failed for device: {}", r.status);   // Roon only logs it too
                return;
            }
            const uint64_t setup = v.refOid();
            m_session->retain(setup);
            const Call sp = calls::setupSetProduct(product);
            m_session->call(setup, sp.service, sp.method, sp.types, sp.args, [this, alive, setup, enable](const CallResult &r2) {
                if (!alive)
                    return;
                if (!r2.success) {
                    m_session->release(setup);
                    m_roon.notify(std::format("Roon couldn't identify the device ({}).", r2.status));
                    return;
                }
                const Call cm = calls::setupCommit();
                m_session->call(setup, cm.service, cm.method, cm.types, cm.args, [this, alive, setup, enable](const CallResult &r3) {
                    if (!alive)
                        return;
                    m_session->release(setup);
                    if (r3.success)
                        enable();
                    else
                        m_roon.notify(std::format("Roon couldn't save the device settings ({}).", r3.status));
                }, 20000);
            }, 20000);
        }, 20000);
    } else if (command == "retryAudioDevice") {
        if (devType == "RaatServerAudioDevice")
            send(dev->oid, calls::raatServerDeviceRetry(), "Couldn't retry the audio device (%1).");
    } else if (command == "forceExitAudioDevice") {
        if (devType == "RaatAudioDevice" && dev->field("SupportsForceExit").toBool())
            send(dev->oid, calls::raatDeviceForceExit(), {});
    } else if (command == "removeAudioDevice") {
        // HQPlayer's "Remove" (the client ignores the result).
        if (devType == "HQPlayerAudioDevice")
            send(dev->oid, calls::hqplayerRemove(), {});
    } else if (command == "airplayStartPin") {
        // The device shows a code; row.pinStarted turns true when the Core says it did (then ask for the code).
        if (devType != "AirPlayAudioDevice")
            return true;
        const uint64_t oid = dev->oid;
        const Call c = calls::airplayStartPin();
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, oid](const CallResult &r) {
            if (!alive)
                return;
            const bool started = r.success && m_session->graph().decodeReturnValue(r.payload).toBool();
            if (started)
                m_airplayPinStarted.insert(oid);
            else
                m_roon.notify(std::format("Couldn't ask the AirPlay device for a code ({}).", r.status));
            m_audioDevicesTimer.start();
        }, 30000);
    } else if (command == "audioDeviceRefresh") {
        // "Scan for devices" on a RAAT server: {server}; groups[].refreshing while it runs ("Refreshing...").
        const RoonObject *srv = g.object(juint64(args, "server"));
        if (!srv || !endsWith(srv->typeName, ".RaatServer"))
            return true;
        const uint64_t oid = srv->oid;
        m_raatRefreshing.insert(oid);
        m_audioDevicesTimer.start();
        const Call c = calls::raatServerRefresh();
        m_session->call(oid, c.service, c.method, c.types, c.args, [this, alive, oid](const CallResult &r) {
            if (!alive)
                return;
            m_raatRefreshing.erase(oid);
            if (!r.success)
                m_roon.notify(std::format("Error refreshing device list: {}", r.status));
            m_audioDevicesTimer.start();
        }, 60000);
    }
    return true;
}

} // namespace loom::daemon2
