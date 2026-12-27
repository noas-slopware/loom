#include "JobSocket.h"

#include <cerrno>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace loom::base {

JobSocket::JobSocket() = default;

JobSocket::~JobSocket()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

bool JobSocket::connect(const std::string &host, const std::string &port)
{
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0)
        return false;
    for (addrinfo *a = res; a && m_fd < 0; a = a->ai_next) {
        m_fd = ::socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol);
        if (m_fd < 0)
            continue;
        const timeval limit{120, 0};
        ::setsockopt(m_fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
        ::setsockopt(m_fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);   // connect() too
        if (::connect(m_fd, a->ai_addr, a->ai_addrlen) != 0) {
            ::close(m_fd);
            m_fd = -1;
        }
    }
    ::freeaddrinfo(res);
    return m_fd >= 0;
}

bool JobSocket::send(std::string_view data)
{
    while (!data.empty()) {
        const ssize_t n = ::send(m_fd, data.data(), data.size(), MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        data.remove_prefix(size_t(n));
    }
    return true;
}

void JobSocket::finishSending() { ::shutdown(m_fd, SHUT_WR); }

long JobSocket::receive(char *to, size_t max)
{
    for (;;) {
        const ssize_t n = ::recv(m_fd, to, max, 0);
        if (n >= 0 || errno != EINTR)
            return n;
    }
}

} // namespace loom::base
