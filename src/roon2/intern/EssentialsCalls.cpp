#include "EssentialsCalls.h"

#include "Args.h"

namespace loom::intern2::calls {

Call getDropsTrack(const std::string &roonTrackId)
{
    return {"Library", "GetDropsTrack", {"string", "ResultCallback<TrackLite>"}, Args().str(roonTrackId).data(), true};
}

Call setListenLaterOne(const Bytes &profile, const std::string &base, uint64_t oid, int state)
{
    return {"Library", "SetListenLaterState", {"Sooid", base, "ListenLaterState", "ResultCallback"},
            Args().sooid(profile).ref(oid).enumValue(state).data(), true};
}

} // namespace loom::intern2::calls
