// What an album has besides its page: its pictures and PDFs, its other versions and their groups. Also merging artists,
// composers and compositions.
#pragma once

#include "Menu.h"

#include <string>
#include <vector>

namespace loom::macos9 {

void albumPictures(const std::string &oid);
void showPicture(const std::string &key, const std::string &title, bool keep = false);   // large, in a window; `keep`: with Save and Copy
struct Picture {
    std::string key, title, about;
};
void showPictures(std::vector<Picture> all, size_t at);               // the same window, going through several
void albumVersions();                                                 // of the open album
void openVersions(const std::string &albumKey);                        // of that album, once its page is there
void discVersions(int disc, const std::string &albumKey);
Entries albumDocuments();                                             // of the open album

bool canMerge(const std::string &kind, size_t n);
void mergeItems(const std::string &kind, const std::vector<std::string> &oids);

} // namespace loom::macos9
