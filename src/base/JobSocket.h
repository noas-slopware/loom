// A TCP connection for a job (Job.h): every call waits, for at most two minutes without a sign of the other side.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#ifdef LOOM_OS9
#include <memory>
#endif

namespace loom::base {

class JobSocket {
public:
    JobSocket();
    ~JobSocket();
    JobSocket(const JobSocket &) = delete;
    JobSocket &operator=(const JobSocket &) = delete;

    bool connect(const std::string &host, const std::string &port);   // a number
    bool send(std::string_view data);                                 // all of it
    void finishSending();                                             // the request is out; the answer is still to come
    long receive(char *to, size_t max);                               // 0: the other side is done, -1: it broke

private:
#ifdef LOOM_OS9
    struct State;
    std::unique_ptr<State> m;
#else
    int m_fd = -1;
#endif
};

} // namespace loom::base
