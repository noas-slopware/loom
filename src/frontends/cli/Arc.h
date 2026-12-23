// loom --arc: which commands ARC mode has. arcd (docs/arc-ipc.md) lacks what Roon ARC lacks; those verbs are left out of the
// help and refused before anything connects. ExtArc.cpp has the ones only ARC mode has.
#pragma once

#include "Verbs.h"

#include <string>
#include <vector>

namespace loom::cli {

// Set once by main, before the help is built.
void setArcMode(bool on);
bool arcMode();

// The loomd feature (docs/arc-ipc.md, the feature tables) that `loom COMMAND VERB` needs and arcd doesn't have, else "".
std::string arcMissing(const std::string &command, const std::string &verb);

// The verbs only ARC mode has; they win over loomd's of the same name (muse). The first verb of a noun is what the noun does
// without one.
const std::vector<ExtVerb> &arcVerbs();
const std::vector<ExtNoun> &arcNouns();
const ExtVerb *findArcVerb(const std::string &command, const std::string &verb);

// A help or message text with the daemon's name of this mode.
std::string forMode(std::string text);

} // namespace loom::cli
