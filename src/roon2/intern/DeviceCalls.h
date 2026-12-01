// Device Setup and the audio device list (Roon's dialog_audio_device_setup, device_setup.broo; Settings > Audio,
// settings_audio.broo): every AudioDeviceSetup setter as one table, and the device actions (Scan for devices, Retry,
// Force Exit, HQPlayer Remove, AirPlay StartPin / Enable(password), DeviceDb vendors and products). Pure builders: the
// signatures are Roon.Broker.Api.Remote/TypeDirectory.cs verbatim (tst_intern2 checks each one), the client's call
// sites are Roon.Client.BrooModels brooexposure_BROKERAudioDeviceSetup / brooexposure_*AudioDevice / brooexposure_RaatServer.
#pragma once

#include "Calls.h"

#include "base/Json.h"

#include <optional>
#include <string>
#include <vector>

namespace loom::intern2::calls {

// How a setter's one value goes on the wire.
enum class SetupArg {
    Bool,            // bool
    Int,             // int (Squeezebox_SetBrightness)
    NullableInt,     // int?: bool + value, null = Roon's "Default"
    Double,          // double (SetResyncDelay)
    NullableDouble,  // double?
    String,          // string
    DsdStrategy,     // Sooloos.Broker.Api.DsdStrategy (enum ConvertToPcm, EncapsulateDcs, EncapsulateDop, Native)
    Ref,             // a by-ref object (AudioDeviceVolumeControl): its oid
    RefList,         // IList<ExternalSourceControl>: the oids
};

// One AudioDeviceSetup field: the key loomd uses (zoneSetup.setup.device.<key>, zoneSetupSet {field: key}), the setter,
// its declared parameter type, and the members it reads: Supports* flag, current value, Supported* list (or null).
struct SetupField {
    const char *key;
    const char *method;
    const char *paramType;
    SetupArg arg;
    const char *supports;
    const char *value;
    const char *supported;
};
const std::vector<SetupField> &setupFields();
const SetupField *setupField(const std::string &key);

// The argument block for one setter from a JSON value (null for the nullable ones; a DsdStrategy by name or number;
// Ref an oid string or number; RefList an array of oids). nullopt when the value doesn't fit the type.
std::optional<Bytes> setupArgs(SetupArg arg, const loom::base::Json &value);
Call setupSet(const SetupField &f, const Bytes &args);

// DsdStrategy names in enum order, and back.
const std::vector<std::string> &dsdStrategyNames();

// AudioDeviceSetup::RestoreDefaults(ResultCallback) ("Load defaults"), SetBridgedProduct(Product, ResultCallback).
Call setupRestoreDefaults();
Call setupSetBridgedProduct(uint64_t product);

// <Type>AudioDevice::BeginSetup(ResultCallback<AudioDeviceSetup>): the full Device Setup dialog's begin_setup (no
// parameters; the Auto standby / Volume limits popups use the BeginSetupParameters overload, GapCalls beginSetup).
Call beginSetupPlain(const std::string &deviceType);

// <Type>AudioDevice::Enable(ResultCallback<Endpoint>) / Disable(ResultCallback); AirPlayAudioDevice::Enable(string
// password, ResultCallback<Endpoint>) (null password when none) and StartPin(ResultCallback<bool>).
Call deviceEnable(const std::string &deviceType);
Call deviceDisable(const std::string &deviceType);
Call airplayEnable(const std::optional<std::string> &password);
Call airplayStartPin();

// RaatServer::Refresh(ResultCallback) ("Scan for devices"), RaatServerAudioDevice::Retry(ResultCallback),
// RaatAudioDevice::ForceExit() (no callback), HQPlayerAudioDevice::Remove(ResultCallback).
Call raatServerRefresh();
Call raatServerDeviceRetry();
Call raatDeviceForceExit();
Call hqplayerRemove();

// DeviceDb::GetVendors(VendorCriteria, ResultCallback<DataList<Vendor>>) and GetProducts(ProductCriteria,
// ResultCallback<DataList<Product>>) the way dialog_device_picker fills them (settings_audio.broo:280-298): a text filter,
// the device to auto-detect matches for (AutodetectDevice, or AutodetectBridgedDevice for the bridged one), and for a
// vendor's page RequireVendors [vendor]. 0 = not set.
Call deviceDbGetVendors(Remoting &rem, const std::string &textFilter, uint64_t autodetect, bool bridged);
Call deviceDbGetProductsBy(Remoting &rem, const std::string &textFilter, uint64_t autodetect, bool bridged, uint64_t vendor);

} // namespace loom::intern2::calls
