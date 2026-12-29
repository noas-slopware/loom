// Words for the backend's dates.
#pragma once

#include <string>

namespace loom::macos9 {

std::string dayText(const std::string &iso);   // "December 29"; empty: not a date
std::string dateText(const std::string &iso);  // "29 December 2026", as everywhere in Roon; else what it was given
std::string agoText(const std::string &iso);   // "Just now", "5 minutes ago", ..., "Dec 21", "Dec 21, 2025"
std::string dayAndTime(double ms);              // since 1970, in local time: "29 December 2026, 5:07 PM"

} // namespace loom::macos9
