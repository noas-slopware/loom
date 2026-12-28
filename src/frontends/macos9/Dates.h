// Words for the backend's dates.
#pragma once

#include <string>

namespace loom::macos9 {

std::string dayText(const std::string &iso);   // "December 29"; empty: not a date
std::string agoText(const std::string &iso);   // "Just now", "5 minutes ago", ..., "Dec 21", "Dec 21, 2025"

} // namespace loom::macos9
