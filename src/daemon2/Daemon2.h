// loomd's main without Qt (src/daemon/main.cpp): the same command line (--socket <name>,
// --dry-run, --quit, --replace, -h/--help, --help-all, -v/--version), the DuxRoon -> Loom settings
// migration, one instance per socket (a QLockFile-compatible "<socket>.lock" plus a probe
// connect), SIGINT/SIGTERM quit, and the services wired around a DaemonSource.
#pragma once

#include "DaemonState.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace loom::daemon2 {

using SourceFactory = std::function<std::unique_ptr<DaemonSource>(DaemonState &)>;

struct Options {
    std::string socket;   // as given; "" = default
    bool dryRun = false;
    bool quit = false;
    bool replace = false;   // stop the loomd on this socket, wait for it to exit, then start (a frontend's upgrade restart)
    bool help = false, helpAll = false, version = false;
    std::string error;    // QCommandLineParser's message for a bad command line
};
// QCommandLineParser::process's parsing of loomd's options (pure; tests call it).
Options parseOptions(const std::vector<std::string> &args);
std::string helpText(const std::string &program, bool all);

// main(): returns the exit code.
int runDaemon(int argc, char **argv, const std::string &version, const SourceFactory &makeSource);

// migrateFromDuxRoon(): copy DuxRoon.conf to Loom.conf and the old pairing file, when the new one is missing.
void migrateFromDuxRoon();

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

} // namespace loom::daemon2
