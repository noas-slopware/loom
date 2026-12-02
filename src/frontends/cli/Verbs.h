// The table-driven subcommands (`loom <noun> <verb> [args]`): a verb is either a call to loomd
// (one call or a short sequence, with the arguments built from the positionals) or a reader that
// prints a prop. Verbs are looked up before the older hand-written commands, so a verb never
// changes what `loom <noun>` does without a verb.
#pragma once

#include "App.h"
#include "Help.h"

#include <vector>

namespace loom::cli {

// Runs the verb `a.o.command a.o.args[0]` when there is one. Sets *handled; the return value is the
// exit code (Usage for a bad argument list).
int runVerb(App &a, bool *handled);

// The help of every noun that has verbs: legacy nouns get their verbs appended to usage / details,
// new nouns get an entry of their own.
void applyVerbHelp(std::vector<CommandHelp> &list);

} // namespace loom::cli
