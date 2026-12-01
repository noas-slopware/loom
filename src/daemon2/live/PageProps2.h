// The loomd2-only props of the parity batches 4 to 6 (docs/ipc-protocol.md "Library browsers", "Home", "Detail pages"), read and
// written by name: they are not seeded (the frozen Qt loomd never sends them), so they need no Controller accessor.
#pragma once

#include "daemon2/Controller.h"

#include "base/Json.h"

#include <string>

namespace loom::daemon2::live {

inline loom::base::Json pget(Controller &c, const std::string &name)
{
    const loom::base::Json &v = c.props().get(name);
    return v.is_null() ? loom::base::Json::object() : v;
}

inline void pset(Controller &c, const std::string &name, loom::base::Json v)
{
    c.props().set(name, std::move(v));
}

} // namespace loom::daemon2::live
