// Usage texts of `loom` and every subcommand (also the source of the man page's command list).
#pragma once

#include <string>
#include <vector>

namespace loom::cli {

struct CommandHelp {
    const char *name;
    const char *usage;     // after "loom "
    const char *summary;   // one line
    const char *details;   // paragraphs, may be empty
};

const std::vector<CommandHelp> &commands();
const CommandHelp *findCommand(const std::string &name);
std::string globalHelp();
std::string commandHelp(const CommandHelp &c);

} // namespace loom::cli
