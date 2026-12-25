#include "TransportCalls.h"

namespace loom::intern2::calls {

namespace {

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args, bool reply = true)
{
    return {service, method, std::move(types), args, reply};
}

} // namespace

Call zonePlayPause() { return mk("Zone", "PlayPause", {}, {}, false); }
Call zoneNext() { return mk("Zone", "Next", {}, {}, false); }
Call zonePrevious() { return mk("Zone", "Previous", {}, {}, false); }
Call zoneSuspend() { return mk("Zone", "Suspend", {}, {}, false); }
Call zoneSetLoop(int mode) { return mk("Zone", "SetLoop", {"LoopMode"}, Args().enumValue(mode).data(), false); }
Call zoneSetShuffle(bool on) { return mk("Zone", "SetShuffle", {"bool"}, Args().boolean(on).data(), false); }
Call zoneSeek(int seconds) { return mk("Zone", "Seek", {"int", "ResultCallback"}, Args().integer(seconds).data()); }
Call zoneSkip() { return mk("Zone", "Skip", {}, {}, false); }
Call zoneUndo() { return mk("Zone", "Undo", {}, {}, false); }
Call zoneSetLevelingTarget(double lufs) { return mk("Zone", "SetVolumeLevelingTargetLevel", {"double"}, Args().f64(lufs).data(), false); }
Call zoneSetLevelingDefault(double db) { return mk("Zone", "SetVolumeLevelingDefaultAdjustment", {"double"}, Args().f64(db).data(), false); }
Call endpointSetName(const std::string &name) { return mk("Endpoint", "SetName", {"string"}, Args().str(name).data(), false); }
Call endpointIncrementVolumeDouble(double step)
{
    return mk("Endpoint", "IncrementVolumeDouble", {"double", "ResultCallback"}, Args().f64(step).data());
}
Call endpointSetVolumeDouble(double value) { return mk("Endpoint", "SetVolumeDouble", {"double", "ResultCallback"}, Args().f64(value).data()); }
Call endpointToggleStandby() { return mk("Endpoint", "ToggleStandby", {}, {}, false); }
Call endpointConvenienceSwitch() { return mk("Endpoint", "ConvenienceSwitch", {"ResultCallback"}, {}); }
Call transportLinkEndpoints(uint64_t zone, const Oids &endpoints)
{
    return mk("Transport", "LinkEndpoints", {"Zone", "IEnumerable<Endpoint>", "ResultCallback"}, Args().ref(zone).refCollection(endpoints).data());
}
Call transportUnlinkEndpoints(const Oids &endpoints)
{
    return mk("Transport", "UnlinkEndpoints", {"IEnumerable<Endpoint>", "ResultCallback"}, Args().refCollection(endpoints).data());
}
Call transportTransfer(uint64_t from, uint64_t to)
{
    return mk("Transport", "Transfer", {"Zone", "Zone", "ResultCallback"}, Args().ref(from).ref(to).data());
}
Call swimUpcomingItemsQuery() { return mk("Swim", "UpcomingItemsQuery", {"ResultCallback<Query<TransportItem>>"}, {}); }
Call swimAddToQueue(const Oids &items) { return mk("Swim", "AddToQueue", {"IList<TransportItem>", "ResultCallback"}, Args().refCollection(items).data()); }
Call swimPickAnother(const Oids &items) { return mk("Swim", "PickAnother", {"IList<TransportItem>", "ResultCallback"}, Args().refCollection(items).data()); }

} // namespace loom::intern2::calls
