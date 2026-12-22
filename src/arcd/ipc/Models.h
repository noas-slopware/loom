// arcd's own models use loomd's store and row model.
#pragma once

#include "daemon2/Models.h"

namespace arc::ipc {
using loom::base::Json;
using loom::daemon2::Model;
using loom::daemon2::ModelStore;
using loom::daemon2::RowModel;
} // namespace arc::ipc
