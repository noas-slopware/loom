#include "Job.h"

#include "../Job.h"
#include "../Log.h"
#include "../Loop.h"

#include <Carbon.h>
#include <Threads.h>

#include <algorithm>
#include <cerrno>
#include <cxxabi.h>
#include <exception>
#include <memory>
#include <utility>
#include <vector>

namespace loom::base {

namespace os9 {

// The C++ runtime keeps the exceptions being handled in one place, and every thread needs its own.
struct Exceptions {
    void *caught = nullptr;
    unsigned uncaught = 0;
};

struct Job {
    std::function<void()> body;
    std::function<void(const std::string &)> failed;
    ThreadID thread = kNoThreadID;
    Exceptions exceptions;
    uint64_t until = 0;    // its turn
    bool queued = false;   // the loop has a turn for it
    bool left = false;     // it gave the Mac back itself
    bool over = false;
};

} // namespace os9

namespace {

using os9::Exceptions;
using os9::Job;

// Nothing guards the end of a stack here. The most any job has used is 11 KB, an export (LOOM_STEP_TRACE builds log it).
constexpr Size kStack = 192 * 1024;
constexpr uint64_t kTurnUsec = 20000;

std::vector<std::unique_ptr<Job>> g_jobs;
Job *g_running = nullptr;
bool g_ending = false;

Exceptions &exceptions() { return *reinterpret_cast<Exceptions *>(abi::__cxa_get_globals()); }

#ifdef LOOM_STEP_TRACE
// Fills the free part of the stack, and later counts what is still as it was.
__attribute__((noinline)) ByteCount untouched(bool fill, unsigned char *end)
{
    constexpr unsigned char kPaint = 0xa7;
    unsigned char *const here = static_cast<unsigned char *>(__builtin_frame_address(0)) - 2048;
    volatile unsigned char *p = end;
    if (fill) {
        while (p < here)
            *p++ = kPaint;
        return 0;
    }
    while (p < here && *p == kPaint)
        ++p;
    return ByteCount(p - end);
}
#endif

pascal voidPtr threadBody(void *arg)
{
    Job &job = *static_cast<Job *>(arg);
#ifdef LOOM_STEP_TRACE
    ByteCount left = 0;
    ThreadCurrentStackSpace(job.thread, &left);
    unsigned char *const end = static_cast<unsigned char *>(__builtin_frame_address(0)) - left + 1024;
    untouched(true, end);
#endif
    std::string why;
    bool died = true;
    try {
        job.body();
        died = false;
    } catch (const std::exception &e) {
        why = e.what();
    } catch (...) {
        why = "unknown exception";
    }
    try {
        if (died)
            job.failed(why);
        job.body = nullptr;   // what they hold goes while the job's own exceptions are in place
        job.failed = nullptr;
    } catch (...) {
        logWarning("a job's end failed");
    }
#ifdef LOOM_STEP_TRACE
    logWarning("job: {} KB of its stack used", (long(kStack) - long(untouched(false, end))) / 1024);
#endif
    job.over = true;
    return nullptr;
}

void giveTurn(Job &job);

void queueTurn(Job &job)
{
    if (std::exchange(job.queued, true))
        return;
    Loop::instance().invokeLater([j = &job] {
        if (std::ranges::find(g_jobs, j, &std::unique_ptr<Job>::get) != g_jobs.end())
            giveTurn(*j);
    });
}

// On the loop's side. Returns when the job gives the Mac back.
void giveTurn(Job &job)
{
    job.queued = false;
    job.left = false;
    job.until = Loop::nowUsec() + kTurnUsec;
    const Exceptions mine = std::exchange(exceptions(), job.exceptions);
    const int err = errno;
    g_running = &job;
    SetThreadState(job.thread, kReadyThreadState, kNoThreadID);
    YieldToThread(job.thread);
    g_running = nullptr;
    errno = err;
    job.exceptions = std::exchange(exceptions(), mine);
    if (job.over)
        std::erase_if(g_jobs, [&](const auto &j) { return j.get() == &job; });
    else if (!job.left)   // something in the system let the other threads run
        queueTurn(job);
}

// On the job's side. It is stopped in between, so nothing in the system that yields to any thread gets to it.
void giveBack(Job &job)
{
    const int err = errno;
    job.left = true;
    SetThreadState(kCurrentThreadID, kStoppedThreadState, kApplicationThreadID);
    errno = err;
}

} // namespace

namespace os9 {

bool JobGate::wait()
{
    Job *const job = g_running;
    while (!m_open && !g_ending) {
        m_waiting = job;
        giveBack(*job);
        m_waiting = nullptr;
    }
    m_open = false;
    return !g_ending;
}

void JobGate::open()
{
    m_open = true;
    if (m_waiting)
        queueTurn(*m_waiting);
}

bool jobFileTurn()
{
    if (!g_running)
        return true;
    jobBreathe();
    return !g_ending;
}

void endJobs()
{
    g_ending = true;
    while (!g_jobs.empty())
        giveTurn(*g_jobs.front());
}

} // namespace os9

void startJob(std::function<void()> body, std::function<void(const std::string &)> failed)
{
    if (g_ending)
        return;
    auto job = std::make_unique<Job>();
    job->body = std::move(body);
    job->failed = std::move(failed);
    static const ThreadEntryUPP entry = NewThreadEntryUPP(threadBody);
    const OSErr e = NewThread(kCooperativeThread, entry, job.get(), kStack, kNewSuspend | kCreateIfNeeded, nullptr, &job->thread);
    if (e != noErr) {
        Loop::instance().invokeLater([failed = std::move(job->failed), e] { failed("no thread, error " + std::to_string(e)); });
        return;
    }
    g_jobs.push_back(std::move(job));
    queueTurn(*g_jobs.back());
}

void jobBreathe()
{
    if (!g_running || g_ending || Loop::nowUsec() < g_running->until)
        return;
    Job &job = *g_running;
    queueTurn(job);
    giveBack(job);
}

} // namespace loom::base
