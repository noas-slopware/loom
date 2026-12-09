// Whether the loomd at the other end of a connected Unix socket still runs the program installed at its path (header-only,
// POSIX only, so the Qt, GTK and Qt-free clients can all include it).
//
// A frontend starts loomd detached and loomd never exits with its last client, so after a package upgrade the old loomd
// keeps serving the new frontends until logout: the fixes of the new version never reach them (issue #9 was still
// "empty" for a reporter on beta 3). Every beta reports the same version string, so the hello cannot tell them apart;
// the peer's executable can. A package manager replaces the file (a new inode: /proc/<pid>/exe reads "... (deleted)"),
// an AppImage's mount goes away (the path is gone).
#pragma once

#include <climits>
#include <cstdio>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace loom::base {

// The peer's pid (SO_PEERCRED), 0 when unknown (or in another pid namespace).
inline pid_t peerPid(int fd)
{
    ucred cr{};
    socklen_t len = sizeof cr;
    if (fd < 0 || ::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &len) != 0)
        return 0;
    return cr.pid > 0 ? cr.pid : 0;
}

// True when the peer's executable is no longer the file at its path. False whenever that can't be read (another user's
// process, another pid namespace): only a loomd known to be outdated is replaced.
inline bool peerExecutableReplaced(int fd)
{
    const pid_t pid = peerPid(fd);
    if (pid <= 0)
        return false;
    char link[64];
    std::snprintf(link, sizeof link, "/proc/%d/exe", int(pid));
    struct stat running {};
    if (::stat(link, &running) != 0)
        return false;
    char buf[PATH_MAX];
    const ssize_t n = ::readlink(link, buf, sizeof buf - 1);
    if (n <= 0)
        return false;
    std::string path(buf, size_t(n));
    static const std::string kDeleted = " (deleted)";
    if (path.size() > kDeleted.size() && path.compare(path.size() - kDeleted.size(), kDeleted.size(), kDeleted) == 0)
        return true;
    struct stat onDisk {};
    if (::stat(path.c_str(), &onDisk) != 0)
        return true;
    return running.st_dev != onDisk.st_dev || running.st_ino != onDisk.st_ino;
}

} // namespace loom::base
