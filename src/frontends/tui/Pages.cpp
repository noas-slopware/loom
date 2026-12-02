// Detail pages that have no view of their own: composition, tag, playlist, mix, genre, station.
#include "App.h"

#include "base/Strings.h"

namespace loom::tui {

void App::openWork(const std::string &key)
{
    if (key.empty())
        return;
    m_ipc.call("openWork", Json{{"key", key}});
}

} // namespace loom::tui
