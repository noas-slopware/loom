#include "System.h"

#include "Log.h"
#include "Loop.h"
#include "Strings.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <format>
#include <map>
#include <memory>
#include <spawn.h>
#include <sys/epoll.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace loom::base {

// ---- random --------------------------------------------------------------------------------------

Bytes randomBytes(size_t n)
{
    Bytes out(n, '\0');
    size_t got = 0;
    while (got < n) {
        const ssize_t r = getrandom(out.data() + got, n - got, 0);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        got += size_t(r);
    }
    return out;
}

uint32_t randomUInt32()
{
    const Bytes b = randomBytes(4);
    uint32_t v;
    std::memcpy(&v, b.data(), 4);
    return v;
}

uint64_t randomUInt64()
{
    const Bytes b = randomBytes(8);
    uint64_t v;
    std::memcpy(&v, b.data(), 8);
    return v;
}

int64_t randomBounded(int64_t lo, int64_t hi)
{
    if (hi <= lo)
        return lo;
    const uint64_t range = uint64_t(hi - lo);
    const uint64_t limit = UINT64_MAX - UINT64_MAX % range;
    uint64_t v;
    do
        v = randomUInt64();
    while (v >= limit);
    return lo + int64_t(v % range);
}

std::string uuidV4()
{
    Bytes b = randomBytes(16);
    b[6] = char((uint8_t(b[6]) & 0x0f) | 0x40);
    b[8] = char((uint8_t(b[8]) & 0x3f) | 0x80);
    const std::string h = toHex(b);
    return h.substr(0, 8) + '-' + h.substr(8, 4) + '-' + h.substr(12, 4) + '-' + h.substr(16, 4) + '-' + h.substr(20);
}

// ---- time ----------------------------------------------------------------------------------------

int64_t currentMSecsSinceEpoch()
{
    timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

int64_t dotnetBinaryToMsSinceEpoch(uint64_t binary)
{
    const int64_t ticks = int64_t(binary & 0x3FFFFFFFFFFFFFFFull);
    return ticks > kDotnetEpochTicks ? (ticks - kDotnetEpochTicks) / 10000 : 0;
}

uint64_t msSinceEpochToDotnetBinary(int64_t ms)
{
    const int64_t ticks = ms * 10000 + kDotnetEpochTicks;
    return (uint64_t(ticks) & 0x3FFFFFFFFFFFFFFFull) | (1ull << 62);
}

// ---- dates ---------------------------------------------------------------------------------------

bool isLeapYear(int y)
{
    if (y < 1)
        ++y;   // QDate: there is no year 0, 1 BCE is -1 (and leap)
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

int daysInMonth(int y, int m)
{
    static constexpr int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12)
        return 0;
    return m == 2 && isLeapYear(y) ? 29 : days[m - 1];
}

bool Date::isValid() const
{
    return year != 0 && month >= 1 && month <= 12 && day >= 1 && day <= daysInMonth(year, month);
}

Date Date::currentDate()
{
    const time_t t = time(nullptr);
    tm local{};
    localtime_r(&t, &local);
    return {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday};
}

Date Date::fromIsoString(std::string_view s)
{
    // QDate::fromString(Qt::ISODate): yyyy-MM-dd, optionally followed by a non-digit (a time part).
    if (s.size() < 10 || s[4] != '-' || s[7] != '-' || (s.size() > 10 && isAsciiDigit(s[10])))
        return {};
    auto num = [&](size_t pos, size_t n) -> int {
        int v = 0;
        for (size_t i = pos; i < pos + n; ++i) {
            if (!isAsciiDigit(s[i]))
                return -1;
            v = v * 10 + (s[i] - '0');
        }
        return v;
    };
    const Date d{num(0, 4), num(5, 2), num(8, 2)};
    return d.isValid() ? d : Date{};
}

std::string Date::toIsoString() const
{
    if (!isValid() || year < 0 || year > 9999)
        return {};
    return std::format("{:04}-{:02}-{:02}", year, month, day);
}

Date Date::addYears(int n) const
{
    if (!isValid())
        return {};
    int y = year + n;
    if (year > 0 && y <= 0)
        --y;
    else if (year < 0 && y >= 0)
        ++y;
    Date d{y, month, day};
    if (d.day > daysInMonth(y, month))
        d.day = daysInMonth(y, month);
    return d.isValid() ? d : Date{};
}

int64_t Date::toJulianDay() const
{
    // Proleptic Gregorian, astronomical year numbering for years before 1 (QDate's -1 = 0 here).
    const int64_t y = year < 0 ? year + 1 : year;
    const int64_t a = (14 - month) / 12;
    const int64_t yy = y + 4800 - a;
    const int64_t mm = month + 12 * a - 3;
    return day + (153 * mm + 2) / 5 + 365 * yy + yy / 4 - yy / 100 + yy / 400 - 32045;
}

Date Date::fromJulianDay(int64_t jd)
{
    const int64_t a = jd + 32044;
    const int64_t b = (4 * a + 3) / 146097;
    const int64_t c = a - 146097 * b / 4;
    const int64_t d = (4 * c + 3) / 1461;
    const int64_t e = c - 1461 * d / 4;
    const int64_t m = (5 * e + 2) / 153;
    const int day = int(e - (153 * m + 2) / 5 + 1);
    const int month = int(m + 3 - 12 * (m / 10));
    int64_t year = 100 * b + d - 4800 + m / 10;
    if (year <= 0)
        --year;
    return {int(year), month, day};
}

Date Date::addDays(int64_t n) const
{
    if (!isValid())
        return {};
    return fromJulianDay(toJulianDay() + n);
}

// ---- files ---------------------------------------------------------------------------------------

std::optional<Bytes> readFile(const std::string &path)
{
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return std::nullopt;
    Bytes out;
    char buf[65536];
    for (;;) {
        const ssize_t r = ::read(fd, buf, sizeof buf);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            ::close(fd);
            return std::nullopt;
        }
        if (r == 0)
            break;
        out.append(buf, size_t(r));
    }
    ::close(fd);
    return out;
}

bool fileExists(const std::string &path)
{
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0;
}

bool isDirectory(const std::string &path)
{
    struct stat st {};
    return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::string dirName(const std::string &path)
{
    const size_t slash = path.find_last_of('/');
    if (slash == std::string::npos)
        return ".";
    if (slash == 0)
        return "/";
    return path.substr(0, slash);
}

bool mkpath(const std::string &dir, mode_t mode)
{
    if (dir.empty())
        return false;
    if (isDirectory(dir))
        return true;
    const std::string parent = dirName(dir);
    if (parent != dir && !isDirectory(parent) && !mkpath(parent, mode))
        return false;
    return ::mkdir(dir.c_str(), mode) == 0 || errno == EEXIST;
}

namespace {
mode_t currentUmask()
{
    // /proc/self/status has it without the racy umask(umask(x)) dance.
    if (const auto status = readFile("/proc/self/status")) {
        const size_t at = status->find("Umask:");
        if (at != std::string::npos)
            return mode_t(std::strtoul(status->c_str() + at + 6, nullptr, 8));
    }
    return 022;
}
} // namespace

bool writeFileAtomic(const std::string &pathIn, std::string_view data, std::optional<mode_t> mode, std::string *error)
{
    // A symlinked file stays a symlink: write its target, like QSaveFile (checked with QSettings).
    std::string path = pathIn;
    struct stat lst {};
    if (::lstat(pathIn.c_str(), &lst) == 0 && S_ISLNK(lst.st_mode)) {
        if (char *real = ::realpath(pathIn.c_str(), nullptr)) {
            path = real;
            std::free(real);
        }
    }
    auto fail = [&](const char *what) {
        if (error)
            *error = std::format("{}: {}", what, std::strerror(errno));
        return false;
    };
    mode_t finalMode;
    struct stat st {};
    if (mode)
        finalMode = *mode;
    else if (::stat(path.c_str(), &st) == 0)
        finalMode = st.st_mode & 07777;
    else
        finalMode = 0666 & ~currentUmask();

    std::string tmpl = path + ".XXXXXX";
    const int fd = mkostemp(tmpl.data(), O_CLOEXEC);
    if (fd < 0)
        return fail("cannot create temporary file");
    if (fchmod(fd, finalMode) < 0) {
        const int e = errno;
        ::close(fd);
        ::unlink(tmpl.c_str());
        errno = e;
        return fail("cannot set permissions");
    }
    size_t done = 0;
    while (done < data.size()) {
        const ssize_t w = ::write(fd, data.data() + done, data.size() - done);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            const int e = errno;
            ::close(fd);
            ::unlink(tmpl.c_str());
            errno = e;
            return fail("write failed");
        }
        done += size_t(w);
    }
    if (fdatasync(fd) < 0 || ::close(fd) < 0) {
        const int e = errno;
        ::unlink(tmpl.c_str());
        errno = e;
        return fail("sync failed");
    }
    if (::rename(tmpl.c_str(), path.c_str()) < 0) {
        const int e = errno;
        ::unlink(tmpl.c_str());
        errno = e;
        return fail("rename failed");
    }
    return true;
}

// ---- processes -----------------------------------------------------------------------------------

namespace {

struct Reaper {
    std::map<int, std::unique_ptr<IoWatch>> watches;   // pidfd -> watch
};

Reaper &reaper()
{
    thread_local Reaper r;
    return r;
}

void watchChild(pid_t pid)
{
    const int pidfd = int(syscall(SYS_pidfd_open, pid, 0));
    if (pidfd < 0) {
        // No pidfd (old kernel): reap whenever we can without blocking.
        Timer::singleShot(1000, [pid] {
            int st;
            waitpid(pid, &st, WNOHANG);
        });
        return;
    }
    reaper().watches[pidfd] = std::make_unique<IoWatch>(pidfd, EPOLLIN, [pidfd](uint32_t) {
        siginfo_t info{};
        waitid(P_PIDFD, id_t(pidfd), &info, WEXITED | WNOHANG);
        ::close(pidfd);
        reaper().watches.erase(pidfd);   // destroys this watch inside its own callback: allowed
    });
}

// Our AppImage's AppRun puts the bundled libraries and plugins on search paths (LD_LIBRARY_PATH and more). A program of
// the host, such as the browser behind xdg-open, must not load those: it gets our environment without the AppImage's entries.
std::vector<std::string> hostEnvironment(const std::string &appDir)
{
    std::vector<std::string> out;
    for (char **e = environ; e && *e; ++e) {
        const std::string var = *e;
        const size_t eq = var.find('=');
        if (eq == std::string::npos || var.find(appDir, eq + 1) == std::string::npos || var.compare(0, eq, "APPDIR") == 0) {
            out.push_back(var);
            continue;
        }
        std::string kept;
        for (size_t at = eq + 1; at <= var.size();) {
            const size_t end = std::min(var.find(':', at), var.size());
            const std::string entry = var.substr(at, end - at);
            if (!entry.empty() && entry != appDir && entry.rfind(appDir + "/", 0) != 0)
                kept += (kept.empty() ? "" : ":") + entry;
            at = end + 1;
        }
        if (!kept.empty())
            out.push_back(var.substr(0, eq + 1) + kept);
    }
    return out;
}

} // namespace

bool spawnDetached(const std::string &program, const std::vector<std::string> &args, pid_t *pidOut,
                   const std::string &workingDirectory)
{
    std::vector<char *> argv;
    argv.reserve(args.size() + 2);
    argv.push_back(const_cast<char *>(program.c_str()));
    for (const std::string &a : args)
        argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);

    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    sigset_t none;
    sigemptyset(&none);
    posix_spawnattr_setsigmask(&attr, &none);   // the loop blocks SIGTERM/SIGINT; the child must not inherit that
    sigset_t all;
    sigfillset(&all);
    posix_spawnattr_setsigdefault(&attr, &all);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (!workingDirectory.empty())
        posix_spawn_file_actions_addchdir_np(&actions, workingDirectory.c_str());

    std::vector<std::string> hostVars;
    std::vector<char *> hostEnv;
    if (const char *appDir = std::getenv("APPDIR"); appDir && *appDir && findExecutable(program).rfind(std::string(appDir) + "/", 0) != 0) {
        hostVars = hostEnvironment(appDir);
        for (std::string &v : hostVars)
            hostEnv.push_back(v.data());
        hostEnv.push_back(nullptr);
    }

    pid_t pid = 0;
    const int r = posix_spawnp(&pid, program.c_str(), &actions, &attr, argv.data(), hostEnv.empty() ? environ : hostEnv.data());
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attr);
    if (r != 0) {
        logWarning("loom: cannot start {}: {}", program, std::strerror(r));
        return false;
    }
    if (pidOut)
        *pidOut = pid;
    watchChild(pid);
    return true;
}

std::string findExecutable(const std::string &name, const std::vector<std::string> &dirs)
{
    if (name.empty())
        return {};
    if (name.find('/') != std::string::npos)
        return ::access(name.c_str(), X_OK) == 0 && !isDirectory(name) ? name : std::string();
    std::vector<std::string> search = dirs;
    if (search.empty())
        search = split(envString("PATH"), ':', true);
    for (const std::string &d : search) {
        const std::string p = d + '/' + name;
        if (::access(p.c_str(), X_OK) == 0 && !isDirectory(p))
            return p;
    }
    return {};
}

} // namespace loom::base
