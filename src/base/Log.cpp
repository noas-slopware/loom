#include "Log.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace loom::base {

namespace {

LogLevel levelFromEnv()
{
    const char *v = std::getenv("LOOM_LOG_LEVEL");
    if (!v)
        return LogLevel::Debug;
    if (!std::strcmp(v, "info")) return LogLevel::Info;
    if (!std::strcmp(v, "warning") || !std::strcmp(v, "warn")) return LogLevel::Warning;
    if (!std::strcmp(v, "error")) return LogLevel::Error;
    return LogLevel::Debug;
}

std::atomic<int> g_minimum{int(levelFromEnv())};

bool stderrIsJournal()
{
    static const bool journal = [] {
        const char *e = std::getenv("JOURNAL_STREAM");
        if (!e)
            return false;
        unsigned long long dev = 0, ino = 0;
        if (std::sscanf(e, "%llu:%llu", &dev, &ino) != 2)
            return false;
        struct stat st {};
        if (fstat(STDERR_FILENO, &st) < 0)
            return false;
        return st.st_dev == dev && st.st_ino == ino;
    }();
    return journal;
}

std::mutex g_writeMutex;

} // namespace

void setLogLevel(LogLevel minimum) { g_minimum = int(minimum); }

bool logEnabled(LogLevel level) { return int(level) <= g_minimum.load(); }

void logLine(LogLevel level, std::string_view message)
{
    std::string line;
    line.reserve(message.size() + 5);
    if (stderrIsJournal())
        line += std::format("<{}>", int(level));
    line.append(message);
    if (line.empty() || line.back() != '\n')
        line += '\n';
    std::lock_guard lock(g_writeMutex);
    std::fwrite(line.data(), 1, line.size(), stderr);
    std::fflush(stderr);
}

} // namespace loom::base
