// Test hook next to LOOM_DRY_RUN: with LOOM_TEST_ZONE="Loom Test" too, the calls that touch nothing but the zone of that
// name go out, everything else stays refused. The zone is looked up by its name for every call: a cached id may be another
// zone's by then (the Core makes a zone anew when its device changes).
#pragma once

#include "ObjectGraph.h"

#include <string>
#include <vector>

namespace loom::intern2 {

struct TestZone {
    std::string name;          // empty: no test zone, nothing is allowed
    uint64_t dspConfig = 0;    // what GetDspConfig answered for its device
    uint64_t dspDevice = 0;    // the AudioDeviceCommonConfig that was asked
    uint64_t setup = 0;        // the copy of its device's settings that BeginSetup answered with

    // The one zone with that name and a single output, 0 when there is none, more than one, or it is grouped.
    uint64_t zone(const ObjectGraph &g) const;
    // The device of its output, 0 without one.
    uint64_t device(const ObjectGraph &g) const;
    // The AudioDeviceCommonConfig of that device.
    uint64_t deviceConfig(const ObjectGraph &g) const;
    // `profile`: the profile the calls are made for; plays go out only for one named "Loom ..." (history belongs to a profile).
    bool allows(const ObjectGraph &g, const Bytes &profile, uint64_t oid, const std::string &service, const std::string &method,
                const std::vector<std::string> &paramTypes, const Bytes &args) const;
};

} // namespace loom::intern2
