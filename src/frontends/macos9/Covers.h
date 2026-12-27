// The Core's covers (JPEG, at the size they are shown in), decoded by a task of their own (base/os9/Worker.h): scrolling
// never waits for one, and a second processor has something to do.
#pragma once

#include "base/Bytes.h"
#include "base/Signal.h"
#include "base/os9/Worker.h"

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>

namespace loom::macos9 {

struct Cover {
    int width = 0, height = 0;
    std::unique_ptr<uint32_t[]> pixels;   // xRGB, row after row: what NewGWorldFromPtr takes for 32 bits. None: no picture
};

class CoverDecoder {
public:
    using Done = std::function<void(Cover)>;
    CoverDecoder();
    ~CoverDecoder();
    // Begun in order. `done` comes on the loop, never from in here, and not at all once the decoder is gone.
    void decode(loom::base::Bytes jpeg, Done done);

    struct Job;

private:
    void next();
    void finished(Job *job);

    struct Waiting {
        loom::base::Bytes jpeg;
        Done done;
    };
    std::deque<Waiting> m_waiting;
    // Two, so the task has its next one when it is through with the first. What they work in is kept for later covers.
    std::array<std::unique_ptr<Job>, 2> m_jobs;
    loom::base::Lifetime m_life;
    std::unique_ptr<loom::base::Worker> m_worker;   // first to go: it still uses the jobs
};

} // namespace loom::macos9
