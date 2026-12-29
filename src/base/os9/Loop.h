// The event loop on Mac OS 9: the same classes as base/Loop.h over WaitNextEvent. One cooperative thread runs
// everything; nothing here blocks except WaitNextEvent, which gives the time to the other applications.
// Every object may be destroyed from inside its own callback, as in the Linux loop.
#pragma once

#include "../Signal.h"

#include <cstdint>
#include <ctime>
#include <functional>
#include <initializer_list>
#include <list>
#include <map>
#include <memory>
#include <utility>
#include <vector>

// newlib leaves these out for a target without POSIX timers. The Mac's clocks stop during sleep either way.
#ifndef CLOCK_REALTIME
#define CLOCK_REALTIME (clockid_t(1))
#endif
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC (clockid_t(4))
#endif
#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME (clockid_t(7))
#endif

struct EventRecord;

namespace loom::base {

class Loop {
public:
    static Loop &instance();
    Loop(const Loop &) = delete;
    Loop &operator=(const Loop &) = delete;
    ~Loop();

    int run();
    void quit(int code = 0);
    // One round: what is due and ready, then WaitNextEvent for at most timeoutMs (-1 = until something is due).
    bool processEvents(int timeoutMs = 0);

    void invokeLater(std::function<void()> fn, Guard guard = {});
    // How a job (../Job.h) hands something to the loop. Jobs never run at the same time as it, so nothing is locked.
    void post(std::function<void()> fn) { invokeLater(std::move(fn)); }
    template <typename T>
    void deleteLater(std::unique_ptr<T> p)
    {
        if (!p)
            return;
        T *raw = p.release();
        invokeLater([raw] { delete raw; });
    }

    static uint64_t nowUsec(clockid_t clock = CLOCK_MONOTONIC);
    static int64_t nowMs() { return int64_t(nowUsec() / 1000); }
#ifdef LOOM_STEP_TRACE
    static inline void (*afterStep)(const char *kind, const char *what) = nullptr;   // test builds look for damage
#endif

    // The application's handler for Mac events (mouse, keys, updates, high-level events).
    // For a dialog of the system that has its own event loop: what is due now, without looking for events.
    void runPending() { runReady(); }
    void setEventHandler(std::function<void(const EventRecord &)> fn) { m_onEvent = std::move(fn); }

    // Something an interrupt-level notifier marks ready. signal() is the only member such code may call: it stores a
    // byte and wakes the process, and allocates nothing.
    class Source {
    public:
        explicit Source(std::function<void()> fn, Loop &loop = Loop::instance());
        ~Source();
        Source(const Source &) = delete;
        Source &operator=(const Source &) = delete;
        void signal();

    private:
        friend class Loop;
        struct State {
            volatile unsigned char pending = 0;
            bool dead = false;
            std::function<void()> fn;
        };
        std::shared_ptr<State> m_state;
        Loop &m_loop;
    };

private:
    friend class Timer;
    struct Deferred {
        std::function<void()> fn;
        Guard guard;
        bool guarded;
    };
    using TimerKey = std::pair<uint64_t, uint32_t>;   // deadline, then start order

    Loop();
    bool runReady();
    TimerKey addTimer(uint64_t deadline, std::function<void()> fn);
    void removeTimer(const TimerKey &key) { m_timers.erase(key); }
    void waitForEvent(int timeoutMs);

    std::vector<Deferred> m_deferred;
    std::map<TimerKey, std::function<void()>> m_timers;
    std::vector<std::shared_ptr<Source::State>> m_sources;
    std::function<void(const EventRecord &)> m_onEvent;
    uint32_t m_timerSerial = 0;
    bool m_quit = false;
    int m_code = 0;
};

class Timer {
public:
    explicit Timer(Loop &loop = Loop::instance()) : m_loop(loop) {}
    explicit Timer(std::function<void()> cb, Loop &loop = Loop::instance()) : m_loop(loop), m_cb(std::move(cb)) {}
    ~Timer() { stop(); }
    Timer(const Timer &) = delete;
    Timer &operator=(const Timer &) = delete;

    void setCallback(std::function<void()> cb) { m_cb = std::move(cb); }
    void setSingleShot(bool on) { m_singleShot = on; }
    bool isSingleShot() const { return m_singleShot; }
    void setInterval(int ms) { m_intervalMs = ms < 0 ? 0 : ms; }
    int interval() const { return m_intervalMs; }
    void setClock(clockid_t) {}
    void start() { arm(Loop::nowUsec() + uint64_t(m_intervalMs) * 1000); }
    void start(int ms)
    {
        setInterval(ms);
        start();
    }
    void stop();
    bool isActive() const { return m_active; }
    int remainingTime() const;
    static void singleShot(int ms, std::function<void()> fn, Guard guard = {}, Loop &loop = Loop::instance());

private:
    void arm(uint64_t deadline);
    void fire();

    Loop &m_loop;
    std::function<void()> m_cb;
    int m_intervalMs = 0;
    bool m_singleShot = false;
    bool m_active = false;
    Loop::TimerKey m_key{};
};

} // namespace loom::base
