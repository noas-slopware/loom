// LiveSource2: import by copy (SH-84, SH-85, ST-64). Filled in below.
#include "LiveSource2.h"

namespace loom::daemon2 {

struct LiveSource2::ImportState {};

LiveSource2::ImportState &LiveSource2::importState()
{
    if (!m_import)
        m_import = std::make_shared<ImportState>();
    return *m_import;
}

bool LiveSource2::handleImportCommand(const std::string &, const Json &) { return false; }

} // namespace loom::daemon2
