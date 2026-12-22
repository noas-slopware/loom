#include "Instance.h"

#include "base/JsonWriter.h"
#include "base/PeerExe.h"
#include "base/Socket.h"
#include "base/Strings.h"
#include "base/System.h"

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <format>
#include <poll.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::base;

namespace {
std::string hostName()
{
    char buf[256] = {};
    gethostname(buf, sizeof buf - 1);
    return buf;
}
std::string processName(pid_t pid)
{
    char buf[4096];
    const std::string link = std::format("/proc/{}/exe", pid);
    const ssize_t n = ::readlink(link.c_str(), buf, sizeof buf - 1);
    if (n <= 0)
        return {};
    std::string path(buf, size_t(n));
    if (path.ends_with(" (deleted)"))
        path.resize(path.size() - 10);
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
} // namespace

InstanceLock::InstanceLock(std::string path)
    : m_path(std::move(path))
{
}

InstanceLock::~InstanceLock()
{
    if (m_fd >= 0) {
        ::unlink(m_path.c_str());
        ::close(m_fd);
    }
}

bool InstanceLock::tryLock()
{
    if (m_fd >= 0)
        return true;
    for (int attempt = 0; attempt < 2; ++attempt) {
        const int fd = ::open(m_path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd >= 0) {
            // What Qt 6.12's QLockFile writes: pid, executable name, host name, machine id, boot id.
            std::string machineId, bootId;
            if (auto m = readFile("/etc/machine-id"))
                machineId = std::string(trimmedAscii(*m));
            if (auto b = readFile("/proc/sys/kernel/random/boot_id"))
                bootId = std::string(trimmedAscii(*b));
            const std::string info =
                std::format("{}\n{}\n{}\n{}\n{}\n", getpid(), processName(getpid()), hostName(), machineId, bootId);
            (void)!::write(fd, info.data(), info.size());
            flock(fd, LOCK_EX | LOCK_NB);
            fdatasync(fd);
            m_fd = fd;
            return true;
        }
        if (errno != EEXIST || !isStale())
            return false;
        ::unlink(m_path.c_str());   // stale: take it over once
    }
    return false;
}

bool InstanceLock::isStale() const
{
    const auto content = readFile(m_path);
    if (!content)
        return false;
    const auto lines = split(*content, '\n');
    if (lines.size() >= 3 && lines[2] == hostName()) {
        const auto pid = parseInt64(lines[0]);
        if (pid && *pid > 0 && ::kill(pid_t(*pid), 0) < 0 && errno == ESRCH)
            return true;   // its owner is dead
        const std::string name = pid && *pid > 0 ? processName(pid_t(*pid)) : std::string();
        if (!name.empty() && name != lines[1])
            return true;   // the pid was reused by another program
    }
    return false;   // staleLockTime 0: never stale by age
}

bool claimSocket(Loop &loop, const std::string &sockName, InstanceLock &lock, bool quit, bool replace)
{
    // Single instance per socket. The lock closes the race where several frontends spawn loomd at
    // once; the probe handles --quit and an instance that predates the lock.
    // --replace (a frontend found the running loomd's program replaced on disk, base/PeerExe.h): ask it to quit and wait
    // for it to exit, which frees its lock and socket, then start as usual. The wait is on a pidfd, capped at 15 s.
    if (replace && !quit) {
        UnixConnection probe(loop);
        if (probe.connectToPath(sockName)) {
            const pid_t old = loom::base::peerPid(probe.fd());
            const int pidfd = old > 0 ? int(::syscall(SYS_pidfd_open, old, 0)) : -1;
            probe.write(dumpJsonQtCompact(Json{{"cmd", "quit"}}) + "\n");
            const int64_t until = Loop::nowMs() + 300;
            while (probe.bytesToWrite() > 0 && Loop::nowMs() < until)
                loop.processEvents(10);
            if (pidfd >= 0) {
                pollfd p{pidfd, POLLIN, 0};
                while (::poll(&p, 1, 15000) < 0 && errno == EINTR) {
                }
                ::close(pidfd);
            }
        }
    }
    const bool haveLock = lock.tryLock();
    {
        UnixConnection probe(loop);
        if (probe.connectToPath(sockName)) {
            if (quit) {
                probe.write(dumpJsonQtCompact(Json{{"cmd", "quit"}}) + "\n");
                const int64_t until = Loop::nowMs() + 300;
                while (probe.bytesToWrite() > 0 && Loop::nowMs() < until)
                    loop.processEvents(10);
            }
            return false;
        }
        if (quit || !haveLock)
            return false;
    }
    return true;
}

} // namespace loom::daemon2
