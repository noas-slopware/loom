// Long work beside the loop, written straight down: it may wait for files and sockets (JobSocket.h). It hands results back
// with Loop::post. A thread; on Mac OS 9, which has one processor's worth of time for everybody, a cooperative one that
// gives the Mac back every few milliseconds (os9/Job.cpp).
#pragma once

#include <functional>
#include <string>

namespace loom::base {

// `failed` gets what an exception that left `body` says, on the job's thread too.
void startJob(std::function<void()> body, std::function<void(const std::string &)> failed);

// For loops that compute for long without reading or writing a file: time for the others. Not inside a catch-less C library
// callback that can't be left and entered again; everything else is fine.
#ifdef LOOM_OS9
void jobBreathe();
#else
inline void jobBreathe() {}
#endif

} // namespace loom::base
