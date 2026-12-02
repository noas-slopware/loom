// Metadata editors (album, track, artist, composition, genre, tag, playlist, station).
#include "App.h"

#include "base/Strings.h"

namespace loom::tui {

void App::openEditor(const std::string &kind, const std::string &oid)
{
    (void)kind;
    (void)oid;
    showMessage("Editing isn't available here yet.");
}

} // namespace loom::tui
