#include "Worker.h"

#include "base/Log.h"
#include "base/Loop.h"

#ifdef LOOM_OS9
#include <Gestalt.h>
#include <Multiprocessing.h>
#else
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#endif

namespace loom::base {

#ifdef LOOM_OS9

struct Worker::Task {
    Handler handler = nullptr;
    std::function<void(void *)> reply;
    std::unique_ptr<Loop::Source> wake;
    MPQueueID in = nullptr, out = nullptr, ended = nullptr;
    MPTaskID id = nullptr;
    MPRemoteContext context = kMPOwningProcessRemoteContext;
    volatile unsigned char quitting = 0;

    static OSStatus run(void *self)
    {
        Task &t = *static_cast<Task *>(self);
        for (;;) {
            void *message = nullptr, *b, *c;
            if (MPWaitOnQueue(t.in, &message, &b, &c, kDurationForever) != noErr || !message)
                return noErr;
            if (!t.quitting)
                t.handler(message);
            MPNotifyQueue(t.out, message, nullptr, nullptr);
            // At interrupt level (from Mac OS 9.1), like an Open Transport notifier: that is what signal() is made for.
            if (!t.quitting)
                MPRemoteCall(signal, self, t.context);
        }
    }
    static void *signal(void *self)
    {
        static_cast<Task *>(self)->wake->signal();
        return nullptr;
    }
    void drain()
    {
        // The task may well have the next message done before we are back here, so this could go on for as long as there is
        // work: after a while the rest waits for the loop's next round.
        const uint64_t until = Loop::nowUsec() + 15000;
        void *message, *b, *c;
        while (!quitting && MPWaitOnQueue(out, &message, &b, &c, kDurationImmediate) == noErr) {
            reply(message);
            if (Loop::nowUsec() >= until) {
                wake->signal();
                return;
            }
        }
    }
};

Worker::Worker(Handler handler, std::function<void(void *)> reply, size_t stackBytes) : m_task(std::make_unique<Task>())
{
    Task &t = *m_task;
    t.handler = handler;
    t.reply = std::move(reply);
    t.wake = std::make_unique<Loop::Source>([&t] { t.drain(); });
    long version = 0;
    if (Gestalt(gestaltSystemVersion, &version) == noErr && version >= 0x0910)
        t.context = kMPInterruptRemoteContext;
    OSStatus e = MPLibraryIsLoaded() ? noErr : -1;
    for (MPQueueID *q : {&t.in, &t.out, &t.ended})
        if (e == noErr)
            e = MPCreateQueue(q);
    if (e == noErr)
        e = MPCreateTask(Task::run, &t, stackBytes, t.ended, nullptr, nullptr, 0, &t.id);
    if (e != noErr) {
        t.id = nullptr;
        logWarning("no preemptive task: error {}", int(e));
    }
}

Worker::~Worker()
{
    Task &t = *m_task;
    void *a, *b, *c;
    if (t.id) {
        t.quitting = 1;
        MPNotifyQueue(t.in, nullptr, nullptr, nullptr);
        if (MPWaitOnQueue(t.ended, &a, &b, &c, 5000 * kDurationMillisecond) != noErr) {
            MPTerminateTask(t.id, noErr);
            MPWaitOnQueue(t.ended, &a, &b, &c, kDurationForever);   // the memory it uses goes away next
        }
    }
    for (MPQueueID q : {t.in, t.out, t.ended})
        if (q)
            MPDeleteQueue(q);
}

bool Worker::ok() const { return m_task->id != nullptr; }

void Worker::send(void *message)
{
    if (!ok() || MPNotifyQueue(m_task->in, message, nullptr, nullptr) != noErr)
        logWarning("a message to the task was lost");
}

#else

struct Worker::Task {
    Handler handler = nullptr;
    std::function<void(void *)> reply;
    std::mutex mutex;
    std::condition_variable some;
    std::deque<void *> in;
    bool quitting = false;
    Lifetime life;
    std::thread thread;
};

Worker::Worker(Handler handler, std::function<void(void *)> reply, size_t) : m_task(std::make_unique<Task>())
{
    Task &t = *m_task;
    t.handler = handler;
    t.reply = std::move(reply);
    t.thread = std::thread([&t, &loop = Loop::instance(), alive = t.life.guard()] {
        std::unique_lock lock(t.mutex);
        for (;;) {
            t.some.wait(lock, [&] { return t.quitting || !t.in.empty(); });
            if (t.quitting)
                return;
            void *message = t.in.front();
            t.in.pop_front();
            lock.unlock();
            t.handler(message);
            loop.post([&t, alive, message] {
                if (alive)
                    t.reply(message);
            });
            lock.lock();
        }
    });
}

Worker::~Worker()
{
    {
        const std::lock_guard lock(m_task->mutex);
        m_task->quitting = true;
    }
    m_task->some.notify_one();
    m_task->thread.join();
}

bool Worker::ok() const { return true; }

void Worker::send(void *message)
{
    {
        const std::lock_guard lock(m_task->mutex);
        m_task->in.push_back(message);
    }
    m_task->some.notify_one();
}

#endif

} // namespace loom::base
