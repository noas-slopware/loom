#include "Loop.h"

#include "Log.h"

#include <systemd/sd-event.h>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

namespace loom::base {

namespace {

constexpr uint64_t kTimerAccuracyUsec = 1000;   // sd-event's default (0) would mean 250 ms of slack

struct Deferred {
    std::function<void()> fn;
    Guard guard;
    bool guarded = false;
};

void destroyDeferred(void *userdata)
{
    delete static_cast<Deferred *>(userdata);
}

// Shared by invokeLater (defer source) and Timer::singleShot (time source).
void runDeferred(sd_event_source *s, void *userdata)
{
    auto *d = static_cast<Deferred *>(userdata);
    std::function<void()> fn = std::move(d->fn);
    const bool skip = d->guarded && !d->guard;
    sd_event_source_disable_unref(s);   // frees d through the destroy callback
    if (!skip && fn)
        fn();
}

int onDefer(sd_event_source *s, void *userdata)
{
    runDeferred(s, userdata);
    return 0;
}

int onDeferTime(sd_event_source *s, uint64_t, void *userdata)
{
    runDeferred(s, userdata);
    return 0;
}

} // namespace

Loop &Loop::instance()
{
    thread_local Loop loop;
    return loop;
}

Loop::Loop()
{
    const int r = sd_event_default(&m_event);
    if (r < 0) {
        logError("loom: sd_event_default failed: {}", std::strerror(-r));
        return;
    }
    m_postFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (m_postFd >= 0) {
        sd_event_add_io(
            m_event, &m_postSource, m_postFd, EPOLLIN,
            [](sd_event_source *, int fd, uint32_t, void *userdata) -> int {
                uint64_t n = 0;
                while (::read(fd, &n, sizeof n) > 0) {
                }
                static_cast<Loop *>(userdata)->drainPosted();
                return 0;
            },
            this);
    }
}

Loop::~Loop()
{
    for (sd_event_source *s : m_signalSources)
        sd_event_source_disable_unref(s);
    if (m_postSource)
        sd_event_source_disable_unref(m_postSource);
    if (m_postFd >= 0)
        ::close(m_postFd);
    if (m_event)
        sd_event_unref(m_event);
}

int Loop::run()
{
    if (!m_event)
        return 1;
    const int r = sd_event_loop(m_event);
    return r < 0 ? 1 : r;
}

void Loop::quit(int code)
{
    if (m_event)
        sd_event_exit(m_event, code);
}

bool Loop::processEvents(int timeoutMs)
{
    if (!m_event)
        return false;
    const uint64_t timeout = timeoutMs < 0 ? UINT64_MAX : uint64_t(timeoutMs) * 1000;
    return sd_event_run(m_event, timeout) > 0;
}

void Loop::invokeLater(std::function<void()> fn, Guard guard)
{
    if (!m_event)
        return;
    auto *d = new Deferred{std::move(fn), std::move(guard), false};
    d->guarded = d->guard.isSet();
    sd_event_source *s = nullptr;
    if (sd_event_add_defer(m_event, &s, onDefer, d) < 0) {
        delete d;
        return;
    }
    sd_event_source_set_destroy_callback(s, destroyDeferred);
    sd_event_source_set_enabled(s, SD_EVENT_ONESHOT);
}

void Loop::post(std::function<void()> fn)
{
    {
        std::lock_guard lock(m_postMutex);
        m_posted.push_back(std::move(fn));
    }
    const uint64_t one = 1;
    if (m_postFd >= 0)
        (void)!::write(m_postFd, &one, sizeof one);
}

void Loop::drainPosted()
{
    std::vector<std::function<void()>> batch;
    {
        std::lock_guard lock(m_postMutex);
        batch.swap(m_posted);
    }
    for (auto &fn : batch)
        if (fn)
            fn();
}

void Loop::blockSignals(std::initializer_list<int> signals)
{
    sigset_t set;
    sigemptyset(&set);
    for (int sig : signals)
        sigaddset(&set, sig);
    pthread_sigmask(SIG_BLOCK, &set, nullptr);
}

void Loop::quitOnSignals(std::initializer_list<int> signals, std::function<bool(int)> hook)
{
    if (!m_event)
        return;
    m_signalHook = std::move(hook);
    for (int sig : signals) {
        sd_event_source *s = nullptr;
        const int r = sd_event_add_signal(
            m_event, &s, sig | SD_EVENT_SIGNAL_PROCMASK,
            [](sd_event_source *src, const struct signalfd_siginfo *si, void *userdata) -> int {
                auto *loop = static_cast<Loop *>(userdata);
                const int signo = int(si->ssi_signo);
                if (loop->m_signalHook && !loop->m_signalHook(signo))
                    return 0;
                sd_event_exit(sd_event_source_get_event(src), 0);
                return 0;
            },
            this);
        if (r < 0)
            logWarning("loom: cannot watch signal {}: {}", sig, std::strerror(-r));
        else
            m_signalSources.push_back(s);
    }
}

uint64_t Loop::nowUsec(clockid_t clock)
{
    timespec ts{};
    clock_gettime(clock, &ts);
    return uint64_t(ts.tv_sec) * 1000000ull + uint64_t(ts.tv_nsec) / 1000ull;
}

// ---- Timer ---------------------------------------------------------------------------------------

Timer::Timer(Loop &loop) : m_loop(loop) {}

Timer::Timer(std::function<void()> cb, Loop &loop) : m_loop(loop), m_cb(std::move(cb)) {}

Timer::~Timer()
{
    m_life.reset();
    if (m_source)
        sd_event_source_disable_unref(m_source);
}

void Timer::arm(uint64_t deadline)
{
    m_deadline = deadline;
    if (!m_source) {
        if (!m_loop.event()
            || sd_event_add_time(m_loop.event(), &m_source, m_clock, deadline, kTimerAccuracyUsec, onTime, this) < 0) {
            m_source = nullptr;
            m_active = false;
            return;
        }
    } else {
        sd_event_source_set_time(m_source, deadline);
    }
    sd_event_source_set_enabled(m_source, SD_EVENT_ONESHOT);
    m_active = true;
}

void Timer::start()
{
    arm(Loop::nowUsec(m_clock) + uint64_t(m_intervalMs) * 1000);
}

void Timer::stop()
{
    m_active = false;
    if (m_source)
        sd_event_source_set_enabled(m_source, SD_EVENT_OFF);
}

int Timer::remainingTime() const
{
    if (!m_active)
        return -1;
    const uint64_t now = Loop::nowUsec(m_clock);
    return m_deadline <= now ? 0 : int((m_deadline - now + 999) / 1000);
}

int Timer::onTime(sd_event_source *, uint64_t, void *userdata)
{
    auto *t = static_cast<Timer *>(userdata);
    if (t->m_singleShot) {
        t->m_active = false;
    } else {
        const uint64_t step = uint64_t(t->m_intervalMs) * 1000;
        const uint64_t now = Loop::nowUsec(t->m_clock);
        uint64_t next = t->m_deadline + step;
        if (next <= now)
            next = now + step;
        t->arm(next);
    }
    const Guard alive = t->m_life.guard();
    const std::function<void()> cb = t->m_cb;   // the Timer may die inside cb
    if (cb)
        cb();
    (void)alive;
    return 0;
}

void Timer::singleShot(int ms, std::function<void()> fn, Guard guard, Loop &loop)
{
    if (!loop.event())
        return;
    auto *d = new Deferred{std::move(fn), std::move(guard), false};
    d->guarded = d->guard.isSet();
    sd_event_source *s = nullptr;
    const uint64_t deadline = Loop::nowUsec() + uint64_t(ms < 0 ? 0 : ms) * 1000;
    if (sd_event_add_time(loop.event(), &s, CLOCK_MONOTONIC, deadline, kTimerAccuracyUsec, onDeferTime, d) < 0) {
        delete d;
        return;
    }
    sd_event_source_set_destroy_callback(s, destroyDeferred);
    sd_event_source_set_enabled(s, SD_EVENT_ONESHOT);
}

// ---- IoWatch -------------------------------------------------------------------------------------

IoWatch::IoWatch(int fd, uint32_t events, Callback cb, Loop &loop)
    : m_fd(fd), m_events(events), m_cb(std::move(cb))
{
    if (!loop.event() || fd < 0 || sd_event_add_io(loop.event(), &m_source, fd, events, onIo, this) < 0)
        m_source = nullptr;
}

IoWatch::~IoWatch()
{
    m_life.reset();
    if (m_source)
        sd_event_source_disable_unref(m_source);
}

void IoWatch::setEvents(uint32_t events)
{
    if (events == m_events)
        return;
    m_events = events;
    if (m_source)
        sd_event_source_set_io_events(m_source, events);
}

void IoWatch::setEnabled(bool on)
{
    if (m_source)
        sd_event_source_set_enabled(m_source, on ? SD_EVENT_ON : SD_EVENT_OFF);
}

int IoWatch::onIo(sd_event_source *, int, uint32_t revents, void *userdata)
{
    auto *w = static_cast<IoWatch *>(userdata);
    const Callback cb = w->m_cb;   // the watch may die inside cb
    if (cb)
        cb(revents);
    return 0;
}

} // namespace loom::base
