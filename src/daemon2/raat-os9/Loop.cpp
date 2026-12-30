// raat-endpoint's loop.h on Loom's own loop: timers and deferred calls. The watched sockets are in Net.cpp.
#include "Net.h"

#include "base/Loop.h"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

using loom::base::Loop;
using loom::base::Timer;

namespace {

struct Pending {
    void (*fn)(void *);
    void *arg;
};

// Gone while the endpoint is off.
struct State {
    std::vector<ltimer_t *> timers;   // heap_idx: where in here
    std::vector<Pending> deferred;
    Timer tick;
    loom::base::Lifetime life;
};
std::unique_ptr<State> g;

ltimer_t *earliest()
{
    const auto it = std::min_element(g->timers.begin(), g->timers.end(), [](auto *a, auto *b) { return a->due_ms < b->due_ms; });
    return it == g->timers.end() ? nullptr : *it;
}

void arm()
{
    if (const ltimer_t *t = earliest())
        g->tick.start(int(std::clamp<int64_t>(t->due_ms - now_ms(), 0, 60000)));
    else
        g->tick.stop();
}

void runTimers()
{
    const auto alive = g->life.guard();
    const int64_t now = now_ms();
    for (size_t budget = g->timers.size() + 1; budget > 0; --budget) {   // a timer that repeats at once can't keep the loop
        ltimer_t *t = earliest();
        if (!t || t->due_ms > now)
            break;
        const int64_t repeat = t->repeat_ms;
        loop_timer_stop(t);
        if (repeat)
            loop_timer_start(t, repeat, repeat);
        t->cb(t);   // may stop or free it, or end it all
        if (!alive)
            return;
    }
    arm();
}

void runDeferred()
{
    while (g && !g->deferred.empty()) {
        const auto batch = std::exchange(g->deferred, {});
        for (const Pending &p : batch)
            p.fn(p.arg);
    }
}

} // namespace

int loop_init(void)
{
    g = std::make_unique<State>();
    g->tick.setSingleShot(true);
    g->tick.setCallback(runTimers);
    return 0;
}

void loop_run(void) {}   // Loom's loop runs it
void loop_stop(void) {}
void loop_run_pending(void) { runDeferred(); }

void loop_shutdown(void)
{
    runDeferred();
    if (g)
        for (ltimer_t *t : g->timers)
            t->heap_idx = -1;
    g.reset();
}

void loop_timer_init(ltimer_t *t, void (*cb)(ltimer_t *), void *ud) { *t = {0, 0, cb, ud, -1}; }

void loop_timer_stop(ltimer_t *t)
{
    if (!g || t->heap_idx < 0)
        return;
    g->timers.back()->heap_idx = t->heap_idx;
    g->timers[size_t(t->heap_idx)] = g->timers.back();
    g->timers.pop_back();
    t->heap_idx = -1;
}

void loop_timer_start(ltimer_t *t, int64_t timeout_ms, int64_t repeat_ms)
{
    if (!g)
        return;
    loop_timer_stop(t);
    t->due_ms = now_ms() + std::max<int64_t>(timeout_ms, 0);
    t->repeat_ms = std::max<int64_t>(repeat_ms, 0);
    t->heap_idx = int(g->timers.size());
    g->timers.push_back(t);
    arm();
}

void loop_defer(void (*fn)(void *), void *arg)
{
    if (!g)
        return;
    if (g->deferred.empty())
        Loop::instance().invokeLater(runDeferred, g->life.guard());
    g->deferred.push_back({fn, arg});
}
