// Small system services: randomness, UUIDs, clocks and .NET DateTime, calendar dates (QDate),
// files (QSaveFile-style atomic writes), detached processes (QProcess::startDetached).
#pragma once

#include "Bytes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <vector>

namespace loom::base {

// ---- random --------------------------------------------------------------------------------------
Bytes randomBytes(size_t n);   // getrandom(), the kernel CSPRNG (QRandomGenerator::system())
uint32_t randomUInt32();
uint64_t randomUInt64();
// Uniform in [lo, hi).
int64_t randomBounded(int64_t lo, int64_t hi);
// "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx", lower case (QUuid::createUuid().toString(WithoutBraces)).
std::string uuidV4();

// ---- time ----------------------------------------------------------------------------------------
int64_t currentMSecsSinceEpoch();   // QDateTime::currentMSecsSinceEpoch()
// .NET DateTime.ToBinary (Kind in the top 2 bits, 100 ns ticks since 0001-01-01) -> ms since the Unix
// epoch; 0 for anything at or before the epoch (what LiveStorage / LiveDiscover do today).
int64_t dotnetBinaryToMsSinceEpoch(uint64_t binary);
// ms since the epoch -> DateTime.ToBinary with Kind = Utc (1).
uint64_t msSinceEpochToDotnetBinary(int64_t ms);
constexpr int64_t kDotnetEpochTicks = 621355968000000000LL;

// ---- calendar dates (QDate subset) ---------------------------------------------------------------
struct Date {
    int year = 0, month = 0, day = 0;   // all 0 = invalid, like QDate()

    bool isValid() const;
    static Date currentDate();                              // local time zone
    static Date fromIsoString(std::string_view s);         // QDate::fromString(s, Qt::ISODate)
    std::string toIsoString() const;                        // "yyyy-MM-dd", "" when invalid
    Date addYears(int n) const;                             // Feb 29 -> Feb 28 when needed
    Date addDays(int64_t n) const;
    int64_t toJulianDay() const;
    static Date fromJulianDay(int64_t jd);
    auto operator<=>(const Date &) const = default;
};
bool isLeapYear(int year);
int daysInMonth(int year, int month);

// ---- files ---------------------------------------------------------------------------------------
std::optional<Bytes> readFile(const std::string &path);
bool fileExists(const std::string &path);
bool isDirectory(const std::string &path);
// QDir().mkpath(): every missing component, mode for the new ones.
bool mkpath(const std::string &dir, mode_t mode = 0755);
std::string dirName(const std::string &path);
// QSaveFile: write a temp file next to `path` (its target when it is a symlink, which stays one),
// fdatasync, rename over it. The mode is `mode` when
// given, else the existing file's, else 0666 & ~umask.
bool writeFileAtomic(const std::string &path, std::string_view data, std::optional<mode_t> mode = std::nullopt,
                     std::string *error = nullptr);

// ---- processes -----------------------------------------------------------------------------------
// QProcess::startDetached(): posix_spawnp in a new session, stdio inherited. The child is reaped
// through a pidfd on the calling thread's Loop, so it never lingers as a zombie.
bool spawnDetached(const std::string &program, const std::vector<std::string> &args, pid_t *pid = nullptr,
                   const std::string &workingDirectory = {});
// Runs a program to its end; true when it exits with 0. For a worker thread, never the loop's.
bool runProgram(const std::string &program, const std::vector<std::string> &args);
// QStandardPaths::findExecutable(): the first executable `name` on $PATH (or in `dirs`), "" if none.
std::string findExecutable(const std::string &name, const std::vector<std::string> &dirs = {});

} // namespace loom::base
