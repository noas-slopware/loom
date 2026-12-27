// Event loop over sd-event: the loop itself, timers, fd watches, deferred calls, cross-thread posts
// and SIGTERM/SIGINT. Every object here may be destroyed from inside its own callback.
#pragma once

#ifdef LOOM_OS9
#include "os9/Loop.h"   // the same classes for Mac OS 9
#else

#include "Signal.h"

#include <cstdint>
#include <ctime>
#include <functional>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <vector>

typedef struct sd_event sd_event;
typedef struct sd_event_source sd_event_source;

namespace loom::base {

class Loop {
public:
    // The calling thread's loop (sd_event_default), created on first use.
    static Loop &instance();

    Loop(const Loop &) = delete;
    Loop &operator=(const Loop &) = delete;
    ~Loop();

    sd_event *event() const { return m_event; }

    // Runs until quit(); returns the code given to quit(). Also sd_notify-friendly: nothing else.
    int run();
    void quit(int code = 0);
    // One iteration, waiting at most timeoutMs (-1 = forever). For tests: process what's ready.
    bool processEvents(int timeoutMs = 0);

    // Call fn on the next loop iteration, on this thread (QTimer::singleShot(0, ...)).
    void invokeLater(std::function<void()> fn, Guard guard = {});
    // Call fn on this loop's thread; callable from any thread (eventfd wakeup).
    void post(std::function<void()> fn);
    // QObject::deleteLater().
    template <typename T>
    void deleteLater(std::unique_ptr<T> p)
    {
        if (!p)
            return;
        T *raw = p.release();
        invokeLater([raw] { delete raw; });
    }

    // Block signals in this thread and every thread it starts from here on. quitOnSignals only covers its own thread: one
    // started before it would still take a process-wide SIGTERM and end the process. Call it before the first thread.
    static void blockSignals(std::initializer_list<int> signals);

    // Quit the loop on these signals (blocked and routed through the loop with
    // SD_EVENT_SIGNAL_PROCMASK); `hook` runs first and may veto by returning false.
    void quitOnSignals(std::initializer_list<int> signals, std::function<bool(int)> hook = {});

    // CLOCK_MONOTONIC unless another clock is named.
    static uint64_t nowUsec(clockid_t clock = CLOCK_MONOTONIC);
    static int64_t nowMs() { return int64_t(nowUsec() / 1000); }

private:
    Loop();
    void drainPosted();

    sd_event *m_event = nullptr;
    int m_postFd = -1;
    sd_event_source *m_postSource = nullptr;
    std::mutex m_postMutex;
    std::vector<std::function<void()>> m_posted;
    std::vector<sd_event_source *> m_signalSources;
    std::function<bool(int)> m_signalHook;
};

// QTimer: single-shot or repeating, millisecond intervals, 1 ms accuracy.
class Timer {
public:
    explicit Timer(Loop &loop = Loop::instance());
    explicit Timer(std::function<void()> cb, Loop &loop = Loop::instance());
    ~Timer();
    Timer(const Timer &) = delete;
    Timer &operator=(const Timer &) = delete;

    void setCallback(std::function<void()> cb) { m_cb = std::move(cb); }
    void setSingleShot(bool on) { m_singleShot = on; }
    bool isSingleShot() const { return m_singleShot; }
    void setInterval(int ms) { m_intervalMs = ms < 0 ? 0 : ms; }
    int interval() const { return m_intervalMs; }
    // CLOCK_MONOTONIC by default. CLOCK_BOOTTIME keeps counting through suspend, for deadlines that are wall
    // time (a key that expires): such a timer fires on resume if its deadline passed while asleep.
    // Set it before the first start().
    void setClock(clockid_t clock) { m_clock = clock; }

    void start();
    void start(int ms)
    {
        setInterval(ms);
        start();
    }
    void stop();
    bool isActive() const { return m_active; }
    // Milliseconds until it fires, -1 when inactive (QTimer::remainingTime).
    int remainingTime() const;

    // Fire-and-forget, skipped when guard is set and expired.
    static void singleShot(int ms, std::function<void()> fn, Guard guard = {}, Loop &loop = Loop::instance());

private:
    static int onTime(sd_event_source *s, uint64_t usec, void *userdata);
    void arm(uint64_t deadline);

    Loop &m_loop;
    sd_event_source *m_source = nullptr;
    std::function<void()> m_cb;
    int m_intervalMs = 0;
    bool m_singleShot = false;
    bool m_active = false;
    uint64_t m_deadline = 0;
    clockid_t m_clock = CLOCK_MONOTONIC;
    Lifetime m_life;
};

// A file descriptor watch (EPOLLIN / EPOLLOUT ...). The fd is not owned.
class IoWatch {
public:
    using Callback = std::function<void(uint32_t revents)>;
    IoWatch(int fd, uint32_t events, Callback cb, Loop &loop = Loop::instance());
    ~IoWatch();
    IoWatch(const IoWatch &) = delete;
    IoWatch &operator=(const IoWatch &) = delete;

    bool isValid() const { return m_source != nullptr; }
    int fd() const { return m_fd; }
    void setEvents(uint32_t events);
    uint32_t events() const { return m_events; }
    void setEnabled(bool on);

private:
    static int onIo(sd_event_source *s, int fd, uint32_t revents, void *userdata);

    int m_fd;
    uint32_t m_events;
    Callback m_cb;
    sd_event_source *m_source = nullptr;
    Lifetime m_life;
};

} // namespace loom::base

#endif // LOOM_OS9
