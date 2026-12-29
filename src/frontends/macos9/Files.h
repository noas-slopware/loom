// Navigation Services: which file, folder, or name for a new file.
#pragma once

#include <MacTypes.h>

#include <string>
#include <vector>

namespace loom::macos9 {

// Paths as the rest of Loom has them. Empty when nothing was chosen. `extensions` without dots; none: every file.
std::vector<std::string> chooseFiles(const std::string &message, const std::vector<std::string> &extensions, bool many);
std::string chooseFolder(const std::string &message);
std::string macPath(std::string path);   // to show: "Disk:Folder:File"
// Asks where, then writes. `name` in Mac Roman, at most 31 characters. False: it didn't work, and the user knows why; a
// cancelled dialog is fine.
bool saveFile(const std::string &message, const std::string &name, const std::string &bytes, OSType type, OSType creator);

} // namespace loom::macos9
