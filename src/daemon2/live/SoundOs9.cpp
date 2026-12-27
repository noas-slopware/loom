// SoundOutput on Mac OS 9: none yet, so Year On Record stays silent there.
#include "Soundtrack2.h"

namespace loom::daemon2 {

std::unique_ptr<SoundOutput> SoundOutput::open(int, int, int, base::Loop &) { return nullptr; }

} // namespace loom::daemon2
