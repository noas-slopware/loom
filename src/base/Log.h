// stderr logging, journald-friendly: when stderr is the journal (JOURNAL_STREAM matches), every line
// gets its syslog priority prefix ("<4>..."), so `journalctl -p warning` works; otherwise plain lines.
// Minimum level from LOOM_LOG_LEVEL (debug|info|warning|error), default debug like qDebug.
#pragma once

#include <format>
#include <string>
#include <string_view>

namespace loom::base {

enum class LogLevel { Debug = 7, Info = 6, Warning = 4, Error = 3 };

void setLogLevel(LogLevel minimum);
bool logEnabled(LogLevel level);
void logLine(LogLevel level, std::string_view message);

template <typename... A>
void logDebug(std::format_string<A...> fmt, A &&...args)
{
    if (logEnabled(LogLevel::Debug))
        logLine(LogLevel::Debug, std::format(fmt, std::forward<A>(args)...));
}
template <typename... A>
void logInfo(std::format_string<A...> fmt, A &&...args)
{
    if (logEnabled(LogLevel::Info))
        logLine(LogLevel::Info, std::format(fmt, std::forward<A>(args)...));
}
template <typename... A>
void logWarning(std::format_string<A...> fmt, A &&...args)
{
    if (logEnabled(LogLevel::Warning))
        logLine(LogLevel::Warning, std::format(fmt, std::forward<A>(args)...));
}
template <typename... A>
void logError(std::format_string<A...> fmt, A &&...args)
{
    if (logEnabled(LogLevel::Error))
        logLine(LogLevel::Error, std::format(fmt, std::forward<A>(args)...));
}

} // namespace loom::base
