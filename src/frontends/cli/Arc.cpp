#include "Arc.h"

#include "base/Backend.h"

#include <sstream>

namespace loom::cli {

namespace {
bool g_arc = false;

struct Rule {
    const char *command;
    const char *verbs;   // "*": all of them, except the ones named in `keep`
    const char *feature;
    const char *keep = "";
};
const Rule kRules[] = {
    {"alerts", "*", "coreMessages"},
    {"messages", "*", "coreMessages"},
    {"audio", "*", "audioDevices"},
    {"display", "*", "audioDevices"},
    {"backup", "*", "coreAdmin"},
    {"storage", "*", "coreAdmin"},
    {"extension", "*", "coreAdmin"},
    {"bookmark", "*", "bookmarks"},
    {"discover", "*", "discover"},
    {"merge", "*", "metadataEdit"},
    {"edit", "*", "metadataEdit", "rating"},
    {"import", "*", "files"},
    {"export", "*", "files"},
    {"core", "*", "coreAdmin", "list choose library status"},
    {"library", "analysis cleanup genre-map genre-mappings maintenance", "coreAdmin"},
    {"library", "unmerge unmerge-list", "metadataEdit"},
    {"library", "import-settings skipped skipped-export", "files"},
    {"listen-later", "prefs threshold", "coreAdmin"},
    {"artist", "concerts hidden-essentials hide-essentials show-all-essentials show-essentials", "essentials"},
    {"artist", "find", "metadataEdit"},
    {"genre", "edit", "metadataEdit"},
    {"item", "report-junk", "metadataEdit"},
    {"history", "*", "history"},
    {"home", "listening-details", "listeningDetails"},
    {"play", "undo", "playUndo"},
    {"queue", "skip undo", "playUndo"},
    {"queue", "parts part-play", "queueParts"},
    {"playlist", "improve improve-save", "playlistTools"},
    {"profile", "delete edit new scrobble-radio", "profileEdit"},
    {"radio", "add-station edit-station library-station new-station", "liveRadioEdit"},
    {"share", "card card-lyrics open", "shareCards"},
    {"view", "smart-create smart-edit smart-show smart-update", "smartPlaylists"},
    {"muse", "*", "zoneDsp"},
    {"zone", "auto-standby device device-defaults device-identify device-identify-bridged device-products device-set device-vendors setup "
             "volume-limits volume-limits-reset", "audioDevices"},
    {"zone", "candidates crossfade group icon leveling leveling-default leveling-target rename rename-output settings sleep sleep-status "
             "standby transfer ungroup", "zones"},
};

bool lists(const char *words, const std::string &word)
{
    std::istringstream in(words);
    for (std::string w; in >> w;)
        if (w == word)
            return true;
    return false;
}
} // namespace

void setArcMode(bool on) { g_arc = on; }
bool arcMode() { return g_arc; }

std::string arcMissing(const std::string &command, const std::string &verb)
{
    for (const Rule &r : kRules)
        if (command == r.command && (std::string(r.verbs) == "*" ? !lists(r.keep, verb) && (!verb.empty() || !*r.keep) : lists(r.verbs, verb)))
            return r.feature;
    return {};
}

const ExtVerb *findArcVerb(const std::string &command, const std::string &verb)
{
    for (const ExtVerb &e : arcVerbs())
        if (command == e.cmd && (verb.empty() || verb == e.sub))
            return &e;
    return nullptr;
}

std::string forMode(std::string text)
{
    if (!g_arc)
        return text;
    for (size_t at = 0; (at = text.find("loomd", at)) != std::string::npos; at += 4)
        text.replace(at, 5, "arcd");
    for (size_t at = 0; (at = text.find("loom ", at)) != std::string::npos; at += 11)
        text.replace(at, 5, "loom --arc ");
    return text;
}

} // namespace loom::cli
