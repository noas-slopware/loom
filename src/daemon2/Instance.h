// One daemon per socket: a QLockFile-compatible lock file plus a probe connect, and the --quit and --replace options.
#pragma once

#include "base/Loop.h"

#include <string>

namespace loom::daemon2 {

// QLockFile(path) with staleLockTime 0 and tryLock(0): held until destroyed. A lock is stale when
// its holder (same host) is dead or runs another program; never by age.
class InstanceLock {
public:
    explicit InstanceLock(std::string path);
    ~InstanceLock();
    InstanceLock(const InstanceLock &) = delete;
    InstanceLock &operator=(const InstanceLock &) = delete;
    bool tryLock();
    bool isLocked() const { return m_fd >= 0; }

private:
    bool isStale() const;
    std::string m_path;
    int m_fd = -1;
};

// Whether this process may listen on `sockName`. `replace`: the daemon that listens there is asked to quit first.
// `quit`: it is asked to quit, and this process does not start (false).
bool claimSocket(loom::base::Loop &loop, const std::string &sockName, InstanceLock &lock, bool quit, bool replace);

} // namespace loom::daemon2
