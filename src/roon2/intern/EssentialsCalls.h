// Calls of the Essentials deck (Roon.Client.BrooModels DropsDeckCard: Resolve / ToggleListenLater) and of the people
// browser the editors' artist picker pages through (VirtualPeopleBrowser). Signatures as Roon.Broker.Api has them.
#pragma once

#include "Calls.h"

namespace loom::intern2::calls {

// Library::GetDropsTrack(string roonTrackId, ResultCallback<TrackLite>): a Drop's track in the library or the catalog.
Call getDropsTrack(const std::string &roonTrackId);
// Since Roon 1732 with the Drop's own track, too. An older Core answers MissingMethod: ask with the first form then.
Call getDropsTrack(const std::string &roonTrackId, const std::string &dropTrackId);
// Library::SetListenLaterState(Sooid, TrackBase | AlbumBase, ListenLaterState, ResultCallback) for one object
// (`base` "TrackBase" or "AlbumBase"; state 1 Pending = add, 0 None = remove).
Call setListenLaterOne(const Bytes &profile, const std::string &base, uint64_t oid, int state);

} // namespace loom::intern2::calls
