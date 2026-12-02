// What the Ext*.cpp tables share: one registration function per file (Ext.cpp calls them).
#pragma once

#include "Flow.h"
#include "Verbs.h"

namespace loom::cli {

void extDevice(std::vector<ExtVerb> &out);
void extEdit(std::vector<ExtVerb> &out);
void extEdit2(std::vector<ExtVerb> &out);
void extView(std::vector<ExtVerb> &out);
void extMuse(std::vector<ExtVerb> &out);

} // namespace loom::cli
