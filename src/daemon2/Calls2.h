// What a frontend's `call` does (docs/ipc-protocol.md), for loomd's server and for a frontend with the backend in its own
// process (Mac OS 9).
#pragma once

#include "DaemonState.h"

#include "base/Json.h"

#include <string>

namespace loom::daemon2 {

void callMethod(DaemonState &state, DaemonCommands &commands, const std::string &method, const Json &args);

} // namespace loom::daemon2
