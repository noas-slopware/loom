// The wider initial graph of the fake Core: everything loomd's publish functions read on connect
// (Settings pages, services, displays, audio devices, extensions, storage, updates, signal path,
// Roon Radio, the queue) so that they produce real values instead of empty props. Test data only:
// invented names, documentation IP ranges, no real account.
//
// What lives where:
//   - addCoreObjects() defines its own types and pushes objects with oids 2000-4999. The objects
//     nothing else points at are appended to rootRefs (the test hangs them off the root).
//   - A few of the objects it makes belong to services that setupScenario() defines (Library,
//     Transport, Zone, Endpoint, Profile). Their types lack members the daemon reads, so
//     extraMembers() lists what to add to those types and extraFields() the values for the
//     objects setupScenario pushes (Library 10, Transport 11, Zone 20, Endpoint 22, Profile 5).
//     Fields a type does not declare are dropped by FakeCore::pushObject, so addCoreObjects() is
//     safe even before setupScenario is changed; the props just stay empty until it is.
#pragma once

#include "FakeCore.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace loom::fake {

using SceneMembers = std::vector<std::pair<std::string, loom::intern2::PropType>>;
using SceneFields = std::vector<std::pair<std::string, loom::intern2::Value>>;

// Extra members for a type setupScenario defines: "Library", "Transport", "Zone", "Endpoint" or
// "Profile" (empty for any other name). Append them to the member list of its simpleType().
SceneMembers extraMembers(const std::string &shortType);
// The values of those members for the object setupScenario pushes (Library 10, Transport 11, Zone 20,
// Endpoint 22, Profile 5). Append them to the field list of its pushObject().
SceneFields extraFields(const std::string &shortType);

// Convenience: base + extraMembers(shortType) / base + extraFields(shortType).
SceneMembers membersWith(const std::string &shortType, SceneMembers base);
SceneFields fieldsWith(const std::string &shortType, SceneFields base);

// Defines the extra types, pushes the extra objects as part of the initial graph and the call
// handlers the daemon needs for them (Queue::GetItems, the extension Authorize / Pair calls), and
// appends the oid of every top-level object to rootRefs. Call it after setupScenario() has defined
// its types and pushed its objects, before the broker starts.
void addCoreObjects(FakeCore &core, std::vector<uint64_t> &rootRefs);

} // namespace loom::fake
