// Transport, zone, endpoint and Roon Radio calls that loomd sends over the internal link (docs/roon-parity.md backend
// batches 2 and 3: Skip, Undo, per-output name / volume / standby, grouping and transfer, volume leveling, the radio
// recommendation), as pure builders like Calls.h. Signatures are Roon.Broker.Api's TypeDirectory strings; tst_intern2
// checks each one and its argument bytes.
#pragma once

#include "Calls.h"

namespace loom::intern2::calls {

// Zone::PlayPause(), Next(), Previous(), Suspend() (Stop: what the Core's own remotes send for it), SetLoop(LoopMode:
// Disabled 0, Loop 1, LoopOne 2), SetShuffle(bool): no callback. Zone::Seek(int seconds, ResultCallback).
Call zonePlayPause();
Call zoneNext();
Call zonePrevious();
Call zoneSuspend();
Call zoneSetLoop(int mode);
Call zoneSetShuffle(bool on);
Call zoneSeek(int seconds);
// Zone::Skip() / Zone::Undo(): no callback.
Call zoneSkip();
Call zoneUndo();
// Zone::SetVolumeLevelingTargetLevel(double) / SetVolumeLevelingDefaultAdjustment(double): no callback.
Call zoneSetLevelingTarget(double lufs);
Call zoneSetLevelingDefault(double db);
// Endpoint::SetName(string): no callback. "" clears the name.
Call endpointSetName(const std::string &name);
// Endpoint::IncrementVolumeDouble(double, ResultCallback) (an Incremental control) / SetVolumeDouble(double, ResultCallback).
Call endpointIncrementVolumeDouble(double step);
Call endpointSetVolumeDouble(double value);
// Endpoint::ToggleStandby() (no callback) / Endpoint::ConvenienceSwitch(ResultCallback).
Call endpointToggleStandby();
Call endpointConvenienceSwitch();
// Transport::LinkEndpoints(Zone, IEnumerable<Endpoint>, ResultCallback), UnlinkEndpoints(IEnumerable<Endpoint>,
// ResultCallback), Transfer(Zone from, Zone to, ResultCallback).
Call transportLinkEndpoints(uint64_t zone, const Oids &endpoints);
Call transportUnlinkEndpoints(const Oids &endpoints);
Call transportTransfer(uint64_t from, uint64_t to);
// Swim::UpcomingItemsQuery(ResultCallback<Query<TransportItem>>), AddToQueue / PickAnother(IList<TransportItem>, ResultCallback).
Call swimUpcomingItemsQuery();
Call swimAddToQueue(const Oids &items);
Call swimPickAnother(const Oids &items);

} // namespace loom::intern2::calls
