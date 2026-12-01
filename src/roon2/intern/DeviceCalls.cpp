#include "DeviceCalls.h"

#include "Wire.h"

#include <algorithm>

namespace loom::intern2::calls {

using loom::base::Json;

namespace {

const std::string kRes = "ResultCallback";
const std::string kApi = "Sooloos.Broker.Api.";

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args,
        bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

// A struct's IList<T> member of refs: integer(bodyLen) + flexInt(count) + flexLong(oid)* (the framing of the other
// IList members loomd sends, GapCalls memberList; the same bytes as an IList<T> call argument).
Bytes refListMember(const std::vector<uint64_t> &oids)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(oids.size()));
    for (uint64_t o : oids)
        inner.flexLong(o);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

} // namespace

const std::vector<SetupField> &setupFields()
{
    using A = SetupArg;
    // Roon.Broker.Api/AudioDeviceSetup.cs, in its own order.
    static const std::vector<SetupField> t{
        {"isPrivate", "SetIsPrivate", "bool", A::Bool, "SupportsIsPrivate", "IsPrivate", nullptr},
        {"exclusiveMode", "SetExclusiveMode", "bool", A::Bool, "SupportsExclusiveMode", "ExclusiveMode", nullptr},
        {"dsdStrategy", "SetDsdStrategy", "DsdStrategy", A::DsdStrategy, "SupportsDsdStrategy", "DsdStrategy", "SupportedDsdStrategies"},
        {"volumeControl", "SetVolumeControl", "AudioDeviceVolumeControl", A::Ref, "SupportsVolumeControl", "VolumeControl", "SupportedVolumeControls"},
        {"maxSampleRateMultiplier", "SetMaxSampleRateMultiplier", "int?", A::NullableInt, "SupportsMaxSampleRateMultiplier",
         "MaxSampleRateMultiplier", "SupportedMaxSampleRateMultipliers"},
        {"maxDsdSampleRateMultiplier", "SetMaxDsdSampleRateMultiplier", "int?", A::NullableInt, "SupportsMaxDsdSampleRateMultiplier",
         "MaxDsdSampleRateMultiplier", "SupportedMaxDsdSampleRateMultipliers"},
        {"maxBitsPerSample", "SetMaxBitsPerSample", "int?", A::NullableInt, "SupportsMaxBitsPerSample", "MaxBitsPerSample", "SupportedMaxBitsPerSample"},
        {"resyncDelay", "SetResyncDelay", "double", A::Double, "SupportsResyncDelay", "ResyncDelay", nullptr},
        {"airplayCompatMode", "AirPlay_SetIsCompatMode", "bool", A::Bool, "AirPlay_SupportsCompatMode", "AirPlay_IsCompatMode", nullptr},
        {"squeezeboxNowPlayingDisplay", "Squeezebox_SetNowPlayingDisplay", "string", A::String, "Squeezebox_SupportsNowPlayingDisplay",
         "Squeezebox_NowPlayingDisplay", "Squeezebox_SupportedNowPlayingDisplayValues"},
        {"squeezeboxNowPlayingDisplay2", "Squeezebox_SetNowPlayingDisplay2", "string", A::String, "Squeezebox_SupportsNowPlayingDisplay2",
         "Squeezebox_NowPlayingDisplay2", "Squeezebox_SupportedNowPlayingDisplay2Values"},
        {"squeezeboxInactiveDisplay", "Squeezebox_SetInactiveDisplay", "string", A::String, "Squeezebox_SupportsInactiveDisplay",
         "Squeezebox_InactiveDisplay", "Squeezebox_SupportedInactiveDisplayValues"},
        {"squeezeboxTimeZone", "Squeezebox_SetTimeZone", "string", A::String, "Squeezebox_SupportsTimeZone", "Squeezebox_TimeZone",
         "Squeezebox_SupportedTimeZoneValues"},
        {"squeezeboxUse24HourClock", "Squeezebox_SetUse24HourClock", "bool", A::Bool, "Squeezebox_SupportsUse24HourClock",
         "Squeezebox_Use24HourClock", nullptr},
        {"squeezeboxUseFlacCompression", "Squeezebox_SetUseFlacCompression", "bool", A::Bool, "Squeezebox_SupportsUseFlacCompression",
         "Squeezebox_UseFlacCompression", nullptr},
        {"squeezeboxBrightness", "Squeezebox_SetBrightness", "int", A::Int, "Squeezebox_SupportsBrightness", "Squeezebox_Brightness", nullptr},
        {"devialetBufferSize", "Devialet_SetBufferSize", "int?", A::NullableInt, "Devialet_SupportsBufferSize", "Devialet_BufferSize",
         "Devialet_SupportedBufferSizes"},
        {"raatClockMasterPriority", "RAAT_SetClockMasterPriority", "int?", A::NullableInt, "RAAT_SupportsClockMasterPriority",
         "RAAT_ClockMasterPriority", nullptr},
        {"raatSyncAdjustment", "RAAT_SetSyncAdjustment", "double?", A::NullableDouble, "RAAT_SupportsSyncAdjustment", "RAAT_SyncAdjustment", nullptr},
        {"raatForceMaxVolume", "RAAT_SetForceMaxVolume", "bool", A::Bool, "RAAT_SupportsForceMaxVolume", "RAAT_ForceMaxVolume", nullptr},
        {"raatDisableMqaDeviceSupport", "RAAT_SetDisableMQADeviceSupport", "bool", A::Bool, "RAAT_SupportsDisableMQADeviceSupport",
         "RAAT_DisableMQADeviceSupport", nullptr},
        {"raatIntegerMode", "RAAT_SetIntegerMode", "bool", A::Bool, "RAAT_SupportsIntegerMode", "RAAT_IntegerMode", nullptr},
        {"raatNastyFormatProbe", "RAAT_SetNastyFormatProbe", "bool", A::Bool, "RAAT_SupportsNastyFormatProbe", "RAAT_NastyFormatProbe", nullptr},
        {"raatEventDrivenMode", "RAAT_SetEventDrivenMode", "bool", A::Bool, "RAAT_SupportsEventDrivenMode", "RAAT_EventDrivenMode", nullptr},
        {"raatBufferSize", "RAAT_SetBufferSize", "double?", A::NullableDouble, "RAAT_SupportsBufferSize", "RAAT_BufferSize", "RAAT_SupportedBufferSizes"},
        {"raatUseMaxBufferSize", "RAAT_SetUseMaxBufferSize", "bool", A::Bool, "RAAT_SupportsUseMaxBufferSize", "RAAT_UseMaxBufferSize", nullptr},
        {"raatUsePowerOfTwoBufferSize", "RAAT_SetUsePowerOfTwoBufferSize", "bool", A::Bool, "RAAT_SupportsUsePowerOfTwoBufferSize",
         "RAAT_UsePowerOfTwoBufferSize", nullptr},
        {"externalSourceControls", "SetExternalSourceControls", "IList<ExternalSourceControl>", A::RefList, "SupportsExternalSourceControls",
         "ExternalSourceControls", nullptr},
        {"outputChannels", "SetOutputChannels", "string", A::String, "SupportsOutputChannels", "OutputChannels", "SupportedOutputChannels"},
        {"swapRearAndSurroundChannels", "SetSwapRearAndSurroundChannels", "bool", A::Bool, "SupportsSwapRearAndSurroundChannels",
         "SwapRearAndSurroundChannels", nullptr},
        {"enableStereoChannelMapping", "SetEnableStereoChannelMapping", "bool", A::Bool, "SupportsEnableStereoChannelMapping",
         "EnableStereoChannelMapping", nullptr},
        {"outputMixing", "SetOutputMixing", "string", A::String, "SupportsOutputMixing", "OutputMixing", "SupportedOutputMixing"},
        {"mqaCapabilities", "SetMQACapabilities", "string", A::String, "SupportsMQACapabilities", "MQACapabilities", "SupportedMQACapabilities"},
        {"enableMqaCoreDecoder", "SetEnableMQACoreDecoder", "bool", A::Bool, "SupportsEnableMQACoreDecoder", "EnableMQACoreDecoder", nullptr},
        {"autoSleepSeconds", "SetAutoSleepSeconds", "int?", A::NullableInt, "SupportsAutoSleepSeconds", "AutoSleepSeconds",
         "SupportedAutoSleepSecondsValues"},
    };
    return t;
}

const SetupField *setupField(const std::string &key)
{
    for (const SetupField &f : setupFields())
        if (key == f.key)
            return &f;
    return nullptr;
}

const std::vector<std::string> &dsdStrategyNames()
{
    static const std::vector<std::string> n{"ConvertToPcm", "EncapsulateDcs", "EncapsulateDop", "Native"};
    return n;
}

std::optional<Bytes> setupArgs(SetupArg arg, const Json &v)
{
    using loom::base::jbool;
    using loom::base::jdouble;
    using loom::base::jint;
    using loom::base::jstr;
    using loom::base::juint64;
    BinaryWriter w;
    switch (arg) {
    case SetupArg::Bool:
        if (!v.is_boolean())
            return std::nullopt;
        w.boolean(v.get<bool>());
        break;
    case SetupArg::Int:
        if (!v.is_number())
            return std::nullopt;
        w.integer(jint(v));
        break;
    case SetupArg::NullableInt:
        if (v.is_null())
            w.boolean(false);
        else if (v.is_number())
            w.boolean(true).integer(jint(v));
        else
            return std::nullopt;
        break;
    case SetupArg::Double:
        if (!v.is_number())
            return std::nullopt;
        w.f64(jdouble(v));
        break;
    case SetupArg::NullableDouble:
        if (v.is_null())
            w.boolean(false);
        else if (v.is_number())
            w.boolean(true).f64(jdouble(v));
        else
            return std::nullopt;
        break;
    case SetupArg::String:
        if (!v.is_string())
            return std::nullopt;
        w.string(jstr(v));
        break;
    case SetupArg::DsdStrategy: {
        const auto &names = dsdStrategyNames();
        int e = -1;
        if (v.is_string()) {
            const auto it = std::find(names.begin(), names.end(), jstr(v));
            e = it == names.end() ? -1 : int(it - names.begin());
        } else if (v.is_number()) {
            e = jint(v);
        }
        if (e < 0 || e >= int(names.size()))
            return std::nullopt;
        w.flexInt(e);
        break;
    }
    case SetupArg::Ref: {
        const uint64_t oid = juint64(v);
        if (!oid)
            return std::nullopt;
        w.flexLong(oid);
        break;
    }
    case SetupArg::RefList: {
        if (!v.is_array())
            return std::nullopt;
        std::vector<uint64_t> oids;
        for (const Json &x : v)
            if (const uint64_t o = juint64(x))
                oids.push_back(o);
        return Args().refCollection(oids).data();
    }
    }
    return w.data();
}

Call setupSet(const SetupField &f, const Bytes &args)
{
    return mk("AudioDeviceSetup", f.method, {f.paramType, kRes}, args);
}

Call setupRestoreDefaults() { return mk("AudioDeviceSetup", "RestoreDefaults", {kRes}, {}); }
Call setupSetBridgedProduct(uint64_t product)
{
    return mk("AudioDeviceSetup", "SetBridgedProduct", {"Product", kRes}, Args().ref(product).data());
}

Call beginSetupPlain(const std::string &deviceType)
{
    return mk(deviceType, "BeginSetup", {"ResultCallback<AudioDeviceSetup>"}, {});
}

Call deviceEnable(const std::string &deviceType) { return mk(deviceType, "Enable", {"ResultCallback<Endpoint>"}, {}); }
Call deviceDisable(const std::string &deviceType) { return mk(deviceType, "Disable", {kRes}, {}); }
Call airplayEnable(const std::optional<std::string> &password)
{
    Args a;
    if (password)
        a.str(*password);
    else
        a.nullStr();
    return mk("AirPlayAudioDevice", "Enable", {"string", "ResultCallback<Endpoint>"}, a.data());
}
Call airplayStartPin() { return mk("AirPlayAudioDevice", "StartPin", {"ResultCallback<bool>"}, {}); }

Call raatServerRefresh() { return mk("RaatServer", "Refresh", {kRes}, {}); }
Call raatServerDeviceRetry() { return mk("RaatServerAudioDevice", "Retry", {kRes}, {}); }
Call raatDeviceForceExit() { return mk("RaatAudioDevice", "ForceExit", {}, {}, false); }
Call hqplayerRemove() { return mk("HQPlayerAudioDevice", "Remove", {kRes}, {}); }

Call deviceDbGetVendors(Remoting &rem, const std::string &textFilter, uint64_t autodetect, bool bridged)
{
    Fields f;
    if (autodetect)
        f.push_back({bridged ? "AutodetectBridgedDevice" : "AutodetectDevice", Value(uint64_t(autodetect))});
    f.push_back({"TextFilter", textFilter});
    return mk("DeviceDb", "GetVendors", {"VendorCriteria", "ResultCallback<DataList<Vendor>>"},
              buildStruct(rem, kApi + "VendorCriteria", f));
}

Call deviceDbGetProductsBy(Remoting &rem, const std::string &textFilter, uint64_t autodetect, bool bridged, uint64_t vendor)
{
    Fields f;
    if (autodetect)
        f.push_back({bridged ? "AutodetectBridgedDevice" : "AutodetectDevice", Value(uint64_t(autodetect))});
    f.push_back({"TextFilter", textFilter});
    if (vendor)
        f.push_back({"RequireVendors", Value(refListMember({vendor}))});
    return mk("DeviceDb", "GetProducts", {"ProductCriteria", "ResultCallback<DataList<Product>>"},
              buildStruct(rem, kApi + "ProductCriteria", f));
}

} // namespace loom::intern2::calls
