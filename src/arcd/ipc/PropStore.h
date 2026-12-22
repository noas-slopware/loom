// arcd's own props use loomd's store.
#pragma once

#include "daemon2/PropStore.h"

namespace arc::ipc {
using loom::base::Json;
using PropStore = loom::daemon2::PropStore;
} // namespace arc::ipc
