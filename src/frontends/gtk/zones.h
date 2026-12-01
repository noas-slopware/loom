// Roon's zone surfaces (popups.broo, device_setup.broo, settings_audio.broo): the zone picker's rows, Zone grouping with
// "Why?" and Zone info, Transfer zone, the sleep timer, the volume popup, Device setup and its device picker, the
// Device info popup. player.cpp keeps the buttons that open them.
#pragma once

#include "json.h"

#include <gtk/gtk.h>

#include <string>
#include <vector>

namespace loom::gtk {

// popup_zone_picker: fills `box` (inside `popover`) with the zone rows and the footer (Pause all, Group).
void fillZonePicker(GtkWidget *box, GtkWidget *popover);
// popup_zone_volume: fills `box` (inside `popover`) for the selected zone.
void fillVolumePopup(GtkWidget *box, GtkWidget *popover);
// dialog_group_zones for the selected zone.
void openGroupZones();
// win_group_endpoint_unavailable: the zones that can't join (zone ids).
void openGroupWhy(const std::vector<std::string> &zoneIds);
// win_endpoint_description: Zone info of a zone (zone id).
void openZoneInfo(const std::string &zoneId);
// dialog_zone_settings with the volume limits tip (popup_zone_volume_limits_tip) on the first Volume Limits button.
void openZoneSettingsWithLimitsTip();
// dialog_audio_device_setup on an endpoint of the selected zone (zoneSetupBegin {kind: "device"}).
void openDeviceSetupFor(const std::string &endpointOid);
// The same dialog on a Settings > Audio device row (zoneSetupBeginDevice {oid}); endpointOid is the row's endpoint.
void openDeviceSetupForDevice(const std::string &deviceOid, const std::string &endpointOid);
// Zone menu "Device setup": one endpoint opens Device setup, several open "Choose a zone" first.
void openZoneDeviceSetup();
// dialog_device_picker ("Find your device"): bridged picks the bridged product; enableDeviceOid set = the enable flow
// ("Enable this device", "My device isn't here").
void openDevicePicker(bool bridged, const std::string &enableDeviceOid = {}, const std::string &deviceName = {});
// menu_audiodevice_info for an audioDevices row (or a zone endpoint's device, found by its oid).
void openDeviceInfo(JsonObject *device);
JsonObject *audioDeviceByOid(const std::string &deviceOid);
// The volume OSD (volume_feedback_panel) after a volume key or mute: what = "level" | "up" | "down" | "mute".
void showVolumeOsd(const std::string &what);
// Settings > Audio: the audio device groups (pages/settings_audio.cpp).
void buildAudioDevicesPage(GtkWidget *preferencesPage);
// A zone's icon (Roon's zone_<key>_icon) as a symbolic icon name.
const char *zoneIconName(const std::string &iconKey);

} // namespace loom::gtk
