// What a job (../Job.h) is on Mac OS 9: a thread of the Thread Manager's. Only one thread runs at a time, and it runs until
// it gives the Mac back: at a file call or jobBreathe() once its turn is over, or when it waits at a JobGate.
#pragma once

namespace loom::base::os9 {

struct Job;

// Where a job waits for something the loop brings. Lives on the job's side; open() is for callbacks of the loop.
class JobGate {
public:
    JobGate() = default;
    JobGate(const JobGate &) = delete;
    JobGate &operator=(const JobGate &) = delete;
    bool wait();   // until open(), which may have come already. False: Loom quits, so give up. Only in a job.
    void open();

private:
    Job *m_waiting = nullptr;
    bool m_open = false;
};

// For the file calls: a job's turn may end here. False: Loom quits, and the job shall fail instead of going on.
bool jobFileTurn();

// Once the loop has ended and before the backend goes: every job ends, failing at its next wait or file call.
void endJobs();

} // namespace loom::base::os9
