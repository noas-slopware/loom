#include "LiveEditors2.h"

namespace loom::daemon2 {

bool EditorsImpl::handleAlbumizer(LiveSource2 &, const std::string &, const Json &)
{
    return false;
}

void EditorsImpl::clearAlbumizer(LiveSource2 &) {}

} // namespace loom::daemon2
