// Music in and out: copying files to the Core's library, exporting to a folder, Excel or Soundiiz.
#pragma once

#include "base/Json.h"

#include <set>
#include <string>
#include <vector>

namespace loom::macos9 {

using base::Json;

void importMusic(const std::vector<std::string> &paths);   // asks where to first
void chooseMusic(bool folder);
void transferChanged(const std::set<std::string> &names);   // duplicates found while importing

// `method` and `args`: the call that makes the list of files (itemExport, queueExport).
void exportItems(const std::string &kind, const std::string &title, const std::string &method, const Json &args);

} // namespace loom::macos9
