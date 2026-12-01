// Small texts Roon builds in its UI script that loomd hands to the frontends ready-made.
#pragma once

#include <string>
#include <vector>

namespace loom::daemon2 {

// translate_more_from_x (ui.broo:332-360, client 2.75 build 1728), the plain (not clickable) form: one name as it is,
// "A and B", "A, B, and C", four names as Roon writes them, more joined with ", ". Roon's four-name branch reads
// names[0], names[1], names[1], names[2] (ui.broo:355-358, both the plain and the clickable form), so the third name
// repeats the second and the fourth is never shown; kept as Roon draws it.
inline std::string moreFromNames(const std::vector<std::string> &names)
{
    switch (names.size()) {
    case 0:
        return {};
    case 1:
        return names[0];
    case 2:
        return names[0] + " and " + names[1];
    case 3:
        return names[0] + ", " + names[1] + ", and " + names[2];
    case 4:
        return names[0] + ", " + names[1] + ", " + names[1] + ", and " + names[2];
    default: {
        std::string out;
        for (size_t i = 0; i < names.size(); ++i)
            out += (i ? ", " : "") + names[i];
        return out;
    }
    }
}

} // namespace loom::daemon2
