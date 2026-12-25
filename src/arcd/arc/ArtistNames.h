// The artist line of an album, with the names the artists themselves have.
//
// The Core picks an artist's name with its native-name rule (山田花子 as soon as Japanese is on), but an album's artist line is
// a finished text per language, picked strictly by the order of the list: "Taro Suzuki / Hanako Yamada" while English is first. The
// same artist would have two names. Here a name in the line that is exactly one of that artist's other names (by id, asked
// from the Core once per language) becomes the name the artist has everywhere else. A credit the release words itself
// ("Duo feat. Sato Jiro", a unit's own name) is no such name and stays.
#pragma once

#include "base/Json.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace arc {

using loom::base::Json;

class ArtistNames {
public:
    struct Names {
        std::string name;                // what the artist is called with the user's languages
        std::set<std::string> others;    // in one of those languages alone
    };
    // The artists in `value` (at any depth) whose names are needed for a line and not known yet.
    std::set<std::string> unknown(const Json &value, const std::vector<std::string> &languages) const;
    void learn(const std::vector<std::string> &languages, const std::string &id, Names names);
    // Rewrites every albumArtist and albumArtistWithLinks in `value`.
    void apply(Json &value, const std::vector<std::string> &languages) const;

    // `line` with the other names of `artists` replaced; whole names only.
    static std::string rename(const std::string &line, const std::vector<Names> &artists);

private:
    static std::string key(const std::vector<std::string> &languages);
    std::map<std::string, std::map<std::string, Names>> m_known;   // languages -> artist id -> names
};

} // namespace arc
