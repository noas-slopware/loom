// The table-driven subcommands (`loom <noun> <verb> [args]`): a verb is either a call to loomd
// (one call or a short sequence, with the arguments built from the positionals) or a reader that
// prints a prop. Verbs are looked up before the older hand-written commands, so a verb never
// changes what `loom <noun>` does without a verb.
#pragma once

#include "App.h"
#include "Help.h"

#include <vector>

namespace loom::cli {

// A verb written in C++ (Ext*.cpp): it parses its own positionals and options, talks to loomd with Flow.h's helpers and
// must end with a.done() / a.fail() / finishWith().
struct ExtCtx {
    App &a;
    std::vector<std::string> pos;
};
struct ExtVerb {
    const char *cmd;
    const char *sub;
    const char *usage;   // the arguments, for --help and the usage error
    const char *desc;
    const char *rows;    // parity rows this verb closes
    size_t minArgs;
    void (*fn)(ExtCtx &);
};
struct ExtNoun {
    const char *name;
    const char *summary;
};
// Every Ext table, in order (Ext.cpp).
const std::vector<ExtVerb> &extVerbs();
const std::vector<ExtNoun> &extNouns();

// Runs the verb `a.o.command a.o.args[0]` when there is one. Sets *handled; the return value is the
// exit code (Usage for a bad argument list).
int runVerb(App &a, bool *handled);

// The help of every noun that has verbs: legacy nouns get their verbs appended to usage / details,
// new nouns get an entry of their own.
void applyVerbHelp(std::vector<CommandHelp> &list);

} // namespace loom::cli
