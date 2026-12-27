// Navigation Services: which file, folder, or name for a new file.
#pragma once

#include <string>
#include <vector>

namespace loom::macos9 {

// Paths as the rest of Loom has them. Empty when nothing was chosen. `extensions` without dots; none: every file.
std::vector<std::string> chooseFiles(const std::string &message, const std::vector<std::string> &extensions, bool many);
std::string chooseFolder(const std::string &message);

} // namespace loom::macos9
