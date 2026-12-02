// What the Ext*.cpp tables share: one registration function per file (Ext.cpp calls them).
#pragma once

#include "Flow.h"
#include "Verbs.h"

namespace loom::cli {

void extDevice(std::vector<ExtVerb> &out);

} // namespace loom::cli
