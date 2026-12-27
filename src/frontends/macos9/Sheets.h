// Windows and dialogs that open when an answer of the backend is there: file info, lyrics and credits, deleting, sharing.
#pragma once

#include "base/Json.h"

#include <set>
#include <string>

namespace loom::macos9 {

using base::Json;

void sheetsChanged(const std::set<std::string> &names);
void shareItem(const std::string &kind, const std::string &oid, const Json &header);   // header: {title, subtitle}
bool openInBrowser(const std::string &url);
void copyText(const std::string &utf8);

} // namespace loom::macos9
