// Zones and audio devices: grouping, transfer, zone settings, device setup, displays, the sleep timer.
#pragma once

#include "FormRows.h"

namespace loom::macos9 {

void groupZones();
void transferZone();
void zoneSettings();
void setupEndpoint(const std::string &kind, const std::string &endpoint);   // "device", "volumeLimits", "autoStandby"
void deviceSetup();   // of the zone's first device
void sleepTimer();
std::vector<FormRow> audioRows(std::set<std::string> &open, const std::function<void()> &redo);   // Preferences > Audio
std::vector<FormRow> displayRows();
void displays();

} // namespace loom::macos9
