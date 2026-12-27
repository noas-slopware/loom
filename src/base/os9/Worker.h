// A task of its own for work that would hold up the whole Mac: a preemptive task of Multiprocessing Services, on the second
// processor when there is one. (On other systems a thread, for tests.)
//
// Main and task share nothing but messages. A message is a pointer, and whoever holds it owns what it points to: main until
// send(), the task until its handler returns, then main again in `reply`. The handler may use its message, its own statics
// and the calls that TN2006 lists as MP-safe: no Toolbox, no malloc or new, no exceptions, no errno, no logging.
#pragma once

#include <functional>
#include <memory>

namespace loom::base {

class Worker {
public:
    using Handler = void (*)(void *message);
    Worker(Handler handler, std::function<void(void *)> reply, size_t stackBytes = 64 * 1024);
    // Waits for the message being worked on, skips the others. No reply comes any more.
    ~Worker();
    Worker(const Worker &) = delete;
    Worker &operator=(const Worker &) = delete;

    bool ok() const;            // false: no task could be made
    void send(void *message);   // in order; every message comes back through `reply`, on the loop

private:
    struct Task;
    std::unique_ptr<Task> m_task;
};

} // namespace loom::base
