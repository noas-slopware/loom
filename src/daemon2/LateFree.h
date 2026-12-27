// Frees big JSON values in turns of the loop: a composer's page has some 100,000 pieces, and an old computer needs a tenth of
// a second for them.
#pragma once

#include "base/Json.h"
#include "base/Loop.h"

#include <vector>

namespace loom::daemon2 {

class LateFree {
public:
    explicit LateFree(loom::base::Loop &loop = loom::base::Loop::instance());
    // A value that isn't needed any more; a small one goes at once.
    void later(loom::base::Json value);

private:
    void some();
    std::vector<loom::base::Json> m_values;
    loom::base::Timer m_timer;
};

} // namespace loom::daemon2
