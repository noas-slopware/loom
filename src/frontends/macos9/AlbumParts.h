// What an album has besides its page: its pictures and PDFs, its other versions and their groups. Also merging artists,
// composers and compositions.
#pragma once

#include "Menu.h"

#include <string>
#include <vector>

namespace loom::macos9 {

void albumPictures(const std::string &oid, const std::string &title);
void showPicture(const std::string &key, const std::string &title);   // large, in a window
void albumVersions();                                                 // of the open album
void discVersions(int disc, const std::string &albumKey);
Entries albumDocuments();                                             // of the open album

bool canMerge(const std::string &kind, size_t n);
void mergeItems(const std::string &kind, const std::vector<std::string> &oids);

} // namespace loom::macos9
