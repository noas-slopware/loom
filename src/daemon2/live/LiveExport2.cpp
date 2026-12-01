// LiveSource2: export to a folder (ED-136). Filled in below.
#include "LiveSource2.h"

namespace loom::daemon2 {

struct LiveSource2::ExportState {};

LiveSource2::ExportState &LiveSource2::exportState()
{
    if (!m_export)
        m_export = std::make_shared<ExportState>();
    return *m_export;
}

bool LiveSource2::handleExportCommand(const std::string &, const Json &) { return false; }

} // namespace loom::daemon2
