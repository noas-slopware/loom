#include "Daemon2.h"

#include "DaemonServer2.h"
#include "Ipc.h"
#include "MprisService2.h"
#include "RaatEndpointManager2.h"

#include "base/JsonWriter.h"
#include "base/Log.h"
#include "base/Loop.h"
#include "base/Paths.h"
#include "base/PeerExe.h"
#include "base/Socket.h"
#include "base/Strings.h"
#include "base/System.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <format>
#include <poll.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::base;

// ---- command line --------------------------------------------------------------------------------

Options parseOptions(const std::vector<std::string> &args)
{
    Options o;
    std::vector<std::string> unknown;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string &a = args[i];
        if (a == "--")
            break;   // the rest is positional (ignored)
        if (a.starts_with("--")) {
            std::string name = a.substr(2), value;
            const size_t eq = name.find('=');
            const bool hasValue = eq != std::string::npos;
            if (hasValue) {
                value = name.substr(eq + 1);
                name.resize(eq);
            }
            if (name == "socket") {
                if (!hasValue) {
                    if (i + 1 >= args.size()) {
                        o.error = "Missing value after '--socket'.";
                        return o;
                    }
                    value = args[++i];
                }
                o.socket = value;
            } else if (hasValue && (name == "help" || name == "help-all" || name == "version" || name == "dry-run" || name == "quit" || name == "replace")) {
                o.error = std::format("Unexpected value after '--{}'.", name);
                return o;
            } else if (name == "help") {
                o.help = true;
            } else if (name == "help-all") {
                o.helpAll = true;
            } else if (name == "version") {
                o.version = true;
            } else if (name == "dry-run") {
                o.dryRun = true;
            } else if (name == "quit") {
                o.quit = true;
            } else if (name == "replace") {
                o.replace = true;
            } else {
                unknown.push_back(name);
            }
        } else if (a.size() > 1 && a[0] == '-') {
            // Compacted short options (QCommandLineParser::ParseAsCompactedShortOptions).
            for (const char c : a.substr(1)) {
                if (c == 'h' || c == '?')
                    o.help = true;
                else if (c == 'v')
                    o.version = true;
                else
                    unknown.push_back(std::string(1, c));
            }
        }
    }
    if (unknown.size() == 1)
        o.error = std::format("Unknown option '{}'.", unknown.front());
    else if (unknown.size() > 1)
        o.error = std::format("Unknown options: {}.", join(unknown, ", "));
    return o;
}

std::string helpText(const std::string &program, bool)
{
    // --help-all: Qt adds its generic options (--qmljsdebugger, which loomd never had a use for).
    return "Usage: " + program + " [options]\n"
           "Loom headless Roon backend daemon.\n"
           "\n"
           "Options:\n"
           "  -h, --help       Displays help on commandline options.\n"
           "  --help-all       Displays help, including generic Qt options.\n"
           "  -v, --version    Displays version information.\n"
           "  --socket <name>  IPC socket name (default: codes.noa.Loomd-<uid>).\n"
           "  --dry-run        Read-only mode: log mutating Core calls instead of sending\n"
           "                   them.\n"
           "  --quit           Stop a running loomd instance.\n"
           "  --replace        Stop a running loomd instance, then start in its place.\n";
}

// ---- migration -----------------------------------------------------------------------------------

namespace {
// QFile::copy: only when the target doesn't exist; the copy gets the source's permissions.
void copyFile(const std::string &from, const std::string &to)
{
    const auto data = readFile(from);
    if (!data)
        return;
    struct stat st {};
    std::optional<mode_t> mode;
    if (::stat(from.c_str(), &st) == 0)
        mode = st.st_mode & 07777;
    writeFileAtomic(to, *data, mode);
}
} // namespace

void migrateFromDuxRoon()
{
    const std::string cfgDir = paths::configHome() + "/noa.codes";
    const std::string oldCfg = cfgDir + "/DuxRoon.conf";
    const std::string newCfg = cfgDir + "/Loom.conf";
    if (fileExists(oldCfg) && !fileExists(newCfg)) {
        mkpath(cfgDir);
        copyFile(oldCfg, newCfg);
    }
    // The extension link keeps pairing.json in ~/.local/state/<app>: DuxRoon's in .../DuxRoon,
    // Loom's in .../Loom.
    const std::string stateBase = paths::stateHome();
    const std::string oldPairing = stateBase + "/DuxRoon/pairing.json";
    const std::string newStateDir = stateBase + "/Loom";
    const std::string newPairing = newStateDir + "/pairing.json";
    if (fileExists(oldPairing) && !fileExists(newPairing)) {
        mkpath(newStateDir);
        copyFile(oldPairing, newPairing);
    }
}

// ---- single instance -----------------------------------------------------------------------------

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

// ---- main ----------------------------------------------------------------------------------------

namespace {

// Nothing to do yet: phase 2b's LiveSource takes its place.
struct NoCommands : DaemonCommands {
    void chooseSort(const std::string &, const std::string &) override {}
    void setTagsView(const Json &) override {}
    void setFolderView(const Json &) override {}
    void refreshShelves() override {}
    void setPref(const std::string &, const Json &) override {}
    bool applySetting(const std::string &, const Json &) override { return false; }
    void setAutoApproveExtensions(bool) override {}
    void setManualCoreHost(const std::string &) override {}
};

} // namespace

int runDaemon(int argc, char **argv, const std::string &version, const SourceFactory &makeSource)
{
    migrateFromDuxRoon();

    std::vector<std::string> args(argv + 1, argv + argc);
    const Options opt = parseOptions(args);
    if (!opt.error.empty()) {
        std::fprintf(stderr, "Loom: %s\n", opt.error.c_str());
        return 1;
    }
    if (opt.help || opt.helpAll) {
        std::fputs(helpText(argc > 0 ? argv[0] : "loomd", opt.helpAll).c_str(), stdout);
        return 0;
    }
    if (opt.version) {
        std::printf("Loom %s\n", version.c_str());
        return 0;
    }

    if (opt.dryRun) {
        ::setenv("LOOM_DRY_RUN", "1", 1);
        ::setenv("LOOM_NO_PUBLIC", "1", 1);
    }

    const std::string sockName = !opt.socket.empty() ? ipc::socketPath(opt.socket) : ipc::daemonSocketName();

    // Single instance per socket. The lock closes the race where several frontends spawn loomd at
    // once; the probe handles --quit and an instance that predates the lock.
    Loop &loop = Loop::instance();
    // --replace (a frontend found the running loomd's program replaced on disk, base/PeerExe.h): ask it to quit and wait
    // for it to exit, which frees its lock and socket, then start as usual. The wait is on a pidfd, capped at 15 s.
    if (opt.replace && !opt.quit) {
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
    InstanceLock instanceLock(sockName + ".lock");
    const bool haveLock = instanceLock.tryLock();
    {
        UnixConnection probe(loop);
        if (probe.connectToPath(sockName)) {
            if (opt.quit) {
                probe.write(dumpJsonQtCompact(Json{{"cmd", "quit"}}) + "\n");
                const int64_t until = Loop::nowMs() + 300;
                while (probe.bytesToWrite() > 0 && Loop::nowMs() < until)
                    loop.processEvents(10);
            }
            return 0;
        }
        if (opt.quit || !haveLock)
            return 0;
    }
    // One loomd per identity, too. The state dir holds the pairing token (pairing.json) the Core knows this loomd by; a
    // second loomd on another socket with the same dirs registers with the same token and the Core boots each in turn
    // ("booting client with duplicate token"), so the user's loomd reconnects every second. Several test instances stay
    // possible with their own XDG dirs.
    loom::base::mkpath(loom::base::paths::stateDir(), 0700);
    InstanceLock identityLock(loom::base::paths::stateDir() + "/loomd.lock");
    if (!identityLock.tryLock()) {
        std::fprintf(stderr, "loomd: another loomd already runs with %s (the same Core identity); not starting a second one\n",
                     loom::base::paths::stateDir().c_str());
        return 1;
    }

    initCollation();
    DaemonState state;
    state.applicationVersion = version;
    std::unique_ptr<DaemonSource> source = makeSource ? makeSource(state) : nullptr;
    NoCommands noCommands;
    DaemonCommands &commands = source ? source->commands() : noCommands;
    RaatEndpointManager2 raat(state);
    MprisService2 mpris(state);
    DaemonServer2 server(state, commands, version);

    if (!server.listen(sockName)) {
        std::fprintf(stderr, "loomd: failed to listen on %s\n", sockName.c_str());
        return 1;
    }
    // QCoreApplication::aboutToQuit (stop RAAT, give the Core its pages and queries back, close the
    // links), run while the loop still turns: the objects shutdown hands to deleteLater (the closed
    // session, its socket) are deleted on the next turns, then the loop quits. Qt deleted them with
    // the application; a loop that had already quit would leave them to leak.
    bool stopping = false;
    auto stop = [&] {
        if (stopping)
            return;
        stopping = true;
        raat.stop();
        if (source)
            source->shutdown();
        loop.invokeLater([&loop] { loop.invokeLater([&loop] { loop.quit(); }); });
    };
    server.quitRequested.connect(stop);
    loop.quitOnSignals({SIGINT, SIGTERM}, [&](int) {
        stop();
        return false;   // quit after the deferred deletes, above
    });

    raat.startIfEnabled();
    if (source)
        source->start();
    const int rc = loop.run();
    if (!stopping) {
        raat.stop();
        if (source)
            source->shutdown();
    }
    return rc;
}

} // namespace loom::daemon2
