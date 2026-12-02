#pragma once
// Test runs (--screenshot, --mock, --dry-run, a loomd-mock socket) never read or write the user's own state. Before anything
// resolves a folder they get a fresh tree under /tmp, removed again at exit:
//   XDG_CONFIG_HOME  settings (QSettings, KConfig, GLib); LOOM_TEST_CONFIG_HOME instead when a test keeps state across runs
//   LOOM_TEST_CACHE_DIR  Loom's own cache (covers: core/CacheLocation.h). XDG_CACHE_HOME / XDG_DATA_HOME stay: they also
//                        hold the user's fonts, themes, fontconfig cache and the shell's colours, which screenshots must use.
// Without a temp folder (disk full, quota) every one of them points at a place that cannot be written, so a test run still
// never falls through to the user's folders. A run killed before exit (timeout, SIGKILL) can't remove its tree, so the
// tree is named after its pid (/tmp/loom-test-<pid>-XXXXXX) and the next test run removes those whose process is gone.
// Shared by every GUI frontend; called first thing in main().

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <sys/stat.h>
#include <unistd.h>

namespace loom {

inline bool isTestRun(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a.rfind("--screenshot", 0) == 0 || a.rfind("--mock", 0) == 0 || a.rfind("--dry-run", 0) == 0
            || a.find("loomd-mock") != std::string::npos)
            return true;
    }
    return false;
}

inline std::string &testRunRoot()
{
    static std::string root;
    return root;
}

// Remove the trees of earlier test runs whose process no longer exists (only this user's, only /tmp/loom-test-<pid>-*).
inline void sweepDeadTestRuns()
{
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator("/tmp", ec)) {
        const std::string name = e.path().filename().string();
        if (name.rfind("loom-test-", 0) != 0)
            continue;
        const std::string rest = name.substr(10);
        const auto dash = rest.find('-');
        if (dash == std::string::npos || dash == 0 || rest.find_first_not_of("0123456789") != dash)
            continue;
        const long pid = std::strtol(rest.substr(0, dash).c_str(), nullptr, 10);
        if (pid <= 0 || (::kill(static_cast<pid_t>(pid), 0) == 0 || errno != ESRCH))
            continue;   // still running, or not ours to judge
        struct stat st {};
        if (::lstat(e.path().c_str(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == ::getuid()) {
            std::error_code rm;
            std::filesystem::remove_all(e.path(), rm);
        }
    }
}

inline void isolateTestRun(int argc, char **argv)
{
    if (!isTestRun(argc, argv))
        return;
    sweepDeadTestRuns();
    std::string tmplS = "/tmp/loom-test-" + std::to_string(::getpid()) + "-XXXXXX";
    const char *dir = ::mkdtemp(tmplS.data());
    const std::string root = dir ? std::string(dir) : std::string("/nonexistent/loom-test");
    if (dir) {
        testRunRoot() = root;
        std::atexit([] {
            const std::string &r = testRunRoot();
            std::error_code ec;
            if (r.rfind("/tmp/loom-test-", 0) == 0)
                std::filesystem::remove_all(r, ec);
        });
    }
    const char *keep = std::getenv("LOOM_TEST_CONFIG_HOME");
    ::setenv("XDG_CONFIG_HOME", keep && *keep ? keep : (root + "/config").c_str(), 1);
    ::setenv("LOOM_TEST_CACHE_DIR", (root + "/cache").c_str(), 1);
}

} // namespace loom
