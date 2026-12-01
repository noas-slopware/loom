#include "LiveEditors2.h"

namespace loom::daemon2 {

bool EditorsImpl::handleIdentify(LiveSource2 &, const std::string &, const Json &)
{
    return false;
}

void EditorsImpl::clearIdentify(LiveSource2 &) {}

} // namespace loom::daemon2
