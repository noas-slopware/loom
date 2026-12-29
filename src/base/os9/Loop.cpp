#include "base/os9/Entropy.h"
#include "../Loop.h"

#include "../Log.h"

#include <Carbon.h>

#include <sys/time.h>

#include <algorithm>
#include <cstdio>

namespace loom::base {

namespace {
// How long callbacks may run before the other applications (and our own windows) get a turn.
constexpr uint64_t kSliceUsec = 30000;

// A WakeUpProcess that arrives while we run is forgotten: the next WaitNextEvent sleeps its full time (measured on
// 9.2.2). A notifier that fires between the last look at the sources and the sleep would be lost that way, so while one
// is unserved a Time Manager task repeats the wake. Nothing is armed the rest of the time.
constexpr long kRewakeMs = 5;
ProcessSerialNumber g_psn;

#ifdef LOOM_STEP_TRACE   // ms: test builds report every callback that keeps the Mac waiting longer
const char *g_what = "";   // the callback that runs
struct Step {
    const char *kind;
    uint64_t start = (g_what = "?", Loop::nowUsec());   // whoever knows its callback's name says it
    ~Step()
    {
        if (const uint64_t us = Loop::nowUsec() - start; us > LOOM_STEP_TRACE * 1000)
            logWarning("step: {} took {} ms ({})", kind, us / 1000, g_what);
        if (Loop::afterStep)
            Loop::afterStep(kind, g_what);
    }
};
#else
struct Step {
    const char *kind;
};
#endif
volatile unsigned char g_unserved, g_armed;
TMTask g_rewake;

void armRewake()
{
    if (g_armed)
        return;
    g_armed = 1;
    PrimeTime(reinterpret_cast<QElemPtr>(&g_rewake), kRewakeMs);
}

pascal void rewake(TMTaskPtr)
{
    g_armed = 0;
    if (g_unserved) {
        WakeUpProcess(&g_psn);
        armRewake();
    }
}
}

Loop &Loop::instance()
{
    static Loop loop;
    return loop;
}

Loop::Loop()
{
    GetCurrentProcess(&g_psn);
    g_rewake.tmAddr = NewTimerUPP(rewake);
    InsTime(reinterpret_cast<QElemPtr>(&g_rewake));
}

Loop::~Loop()
{
    g_unserved = 0;
    RmvTime(reinterpret_cast<QElemPtr>(&g_rewake));   // a task left behind would run in freed memory
}

uint64_t Loop::nowUsec(clockid_t clock)
{
    if (clock == CLOCK_REALTIME) {
        timeval tv{};
        gettimeofday(&tv, nullptr);
        return uint64_t(tv.tv_sec) * 1000000 + uint64_t(tv.tv_usec);
    }
    UnsignedWide us;
    Microseconds(&us);
    return (uint64_t(us.hi) << 32) | us.lo;
}

int Loop::run()
{
    m_quit = false;
    m_code = 0;
    while (!m_quit)
        processEvents(-1);
    return m_code;
}

void Loop::quit(int code)
{
    m_quit = true;
    m_code = code;
}

void Loop::invokeLater(std::function<void()> fn, Guard guard)
{
    const bool guarded = guard.isSet();
    m_deferred.push_back({std::move(fn), std::move(guard), guarded});
}

Loop::TimerKey Loop::addTimer(uint64_t deadline, std::function<void()> fn)
{
    const TimerKey key{deadline, ++m_timerSerial};
    m_timers.emplace(key, std::move(fn));
    return key;
}

bool Loop::runReady()
{
    const uint64_t end = nowUsec() + kSliceUsec;
    bool any = false;

    // Only what was queued before this round: a callback that queues itself again can't starve the events.
    std::vector<Deferred> batch;
    batch.swap(m_deferred);
    for (size_t i = 0; i < batch.size(); ++i) {
        if (nowUsec() >= end && i > 0) {   // the rest goes first next time
            m_deferred.insert(m_deferred.begin(), std::make_move_iterator(batch.begin() + long(i)), std::make_move_iterator(batch.end()));
            return true;
        }
        Deferred &d = batch[i];
        any = true;
        if (d.fn && !(d.guarded && !d.guard)) {
            const Step step{"queued call"};
#ifdef LOOM_STEP_TRACE
            g_what = d.fn.target_type().name();
#endif
            d.fn();
        }
        d.fn = nullptr;
    }

    const uint64_t due = nowUsec();
    while (!m_timers.empty() && m_timers.begin()->first.first <= due) {
        auto node = m_timers.extract(m_timers.begin());   // the callback may start, stop or destroy its Timer
        any = true;
        {
            const Step step{"timer"};
            node.mapped()();
        }
        if (nowUsec() >= end)
            return true;
    }

    g_unserved = 0;   // before the look: whoever signals from here on sets it again
    const auto sources = m_sources;   // callbacks add and remove sources
    for (const auto &s : sources) {
        if (s->dead || !s->pending)
            continue;
        s->pending = 0;   // before the call: a notifier that fires during it sets it again
        any = true;
        const auto fn = s->fn;
        const Step step{"network"};
#ifdef LOOM_STEP_TRACE
        g_what = fn.target_type().name();
#endif
        fn();
    }
    return any;
}

void Loop::waitForEvent(int timeoutMs)
{
    uint64_t waitUs = timeoutMs < 0 ? UINT64_MAX : uint64_t(timeoutMs) * 1000;
    if (!m_deferred.empty() || std::any_of(m_sources.begin(), m_sources.end(), [](const auto &s) { return s->pending != 0; }))
        waitUs = 0;
    if (!m_timers.empty()) {
        const uint64_t now = nowUsec(), t = m_timers.begin()->first.first;
        waitUs = std::min(waitUs, t > now ? t - now : 0);
    }
    // Rounded up to a tick (1/60 s), so a timer due in 3 ms doesn't spin.
    const uint64_t ticks = waitUs == UINT64_MAX ? 0x7fffffff : std::min<uint64_t>((waitUs * 6 + 99999) / 100000, 0x7fffffff);
    EventRecord ev;
    if (WaitNextEvent(everyEvent, &ev, UInt32(ticks), nullptr) || ev.what == nullEvent) {
        if (ev.what != nullEvent)
            entropyNote(UInt32(ev.message) ^ UInt32(ev.where.h) << 16 ^ UInt32(ev.where.v));
        if (m_onEvent) {
            const Step step{"event"};
#ifdef LOOM_STEP_TRACE
            static char what[60];
            std::snprintf(what, sizeof what, "kind %d, message %lx, at %d,%d", ev.what, static_cast<unsigned long>(ev.message), ev.where.h, ev.where.v);
            g_what = what;
#endif
            m_onEvent(ev);
        }
    }
}

bool Loop::processEvents(int timeoutMs)
{
    const bool any = runReady();
    if (!m_quit)
        waitForEvent(any ? 0 : timeoutMs);
    return any;
}

// ---- Source --------------------------------------------------------------------------------------

Loop::Source::Source(std::function<void()> fn, Loop &loop) : m_state(std::make_shared<State>()), m_loop(loop)
{
    m_state->fn = std::move(fn);
    m_loop.m_sources.push_back(m_state);
}

Loop::Source::~Source()
{
    m_state->dead = true;
    std::erase(m_loop.m_sources, m_state);
}

void Loop::Source::signal()
{
    entropyNote();
    m_state->pending = 1;
    g_unserved = 1;
    WakeUpProcess(&g_psn);
    armRewake();
}

// ---- Timer ---------------------------------------------------------------------------------------

void Timer::arm(uint64_t deadline)
{
    stop();
    m_key = m_loop.addTimer(deadline, [this] { fire(); });
    m_active = true;
}

void Timer::stop()
{
    if (m_active)
        m_loop.removeTimer(m_key);
    m_active = false;
}

void Timer::fire()
{
    m_active = false;
    if (!m_singleShot) {
        const uint64_t step = uint64_t(m_intervalMs) * 1000, now = Loop::nowUsec();
        const uint64_t next = m_key.first + step;
        arm(next <= now ? now + step : next);
    }
    const std::function<void()> cb = m_cb;   // the Timer may die inside cb
#ifdef LOOM_STEP_TRACE
    g_what = cb.target_type().name();
#endif
    if (cb)
        cb();
}

int Timer::remainingTime() const
{
    if (!m_active)
        return -1;
    const uint64_t now = Loop::nowUsec();
    return m_key.first <= now ? 0 : int((m_key.first - now + 999) / 1000);
}

void Timer::singleShot(int ms, std::function<void()> fn, Guard guard, Loop &loop)
{
    const bool guarded = guard.isSet();
    loop.addTimer(Loop::nowUsec() + uint64_t(ms < 0 ? 0 : ms) * 1000, [fn = std::move(fn), guard = std::move(guard), guarded] {
#ifdef LOOM_STEP_TRACE
        g_what = fn.target_type().name();
#endif
        if (fn && !(guarded && !guard))
            fn();
    });
}

} // namespace loom::base
