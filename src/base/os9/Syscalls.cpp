// The system calls newlib and Loom's shared code make, on the Mac OS 9 File Manager. Takes the place of libretro's
// syscalls.c, whose stat, rename, unlink and mkdir only fail.
// Paths look like "/Volume/Folder/File" in UTF-8; a relative path starts at the application's own folder. A ':' in a
// name is a '/' on the disk, as in Mac OS X.
#include "Syscalls.h"

#include "Job.h"
#include "base/Unicode.h"

#include <Carbon.h>
#include <UTCUtils.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <new>
#include <reent.h>
#include <string>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace {

constexpr int kFirstFd = 10;   // below: the console
constexpr uint32_t kMacToUnix = 2082844800u;   // 1904 to 1970, seconds

// File dates follow the system's own UTC clock, and that one keeps the time zone it found at startup. When the zone was
// changed since, it is off by this many seconds from ours.
SInt32 g_fileSkew;
SInt32 gmtDelta();
SInt16 g_log;

int toErrno(OSErr e)
{
    switch (e) {
    case noErr: return 0;
    case fnfErr: case dirNFErr: case nsvErr: return ENOENT;
    case dupFNErr: return EEXIST;
    case dskFulErr: return ENOSPC;
    case wPrErr: case vLckdErr: case permErr: case wrPermErr: case fLckdErr: case afpAccessDenied: return EACCES;
    case fBsyErr: case opWrErr: return EBUSY;
    case tmfoErr: return EMFILE;
    case rfNumErr: case fnOpnErr: return EBADF;
    case bdNamErr: case paramErr: return EINVAL;
    case memFullErr: return ENOMEM;
    default: return EIO;
    }
}

int fail(OSErr e)
{
    errno = toErrno(e);
    return -1;
}

// One path component, UTF-8 to the File Manager's UTF-16. False when it is longer than a name can be.
bool toName(const char *s, size_t n, HFSUniStr255 &out)
{
    out.length = 0;
    for (size_t i = 0; i < n;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int extra = c < 0x80 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        uint32_t cp = extra ? c & (0x3f >> extra) : c;
        for (int k = 1; k <= extra && i + size_t(k) < n; ++k)
            cp = cp << 6 | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3f);
        i += size_t(extra) + 1;
        if (out.length + (cp > 0xffff) >= 255)
            return false;
        if (cp > 0xffff) {
            cp -= 0x10000;
            out.unicode[out.length++] = UniChar(0xd800 + (cp >> 10));
            cp = 0xdc00 + (cp & 0x3ff);
        }
        out.unicode[out.length++] = UniChar(cp == ':' ? '/' : cp);
    }
    return true;
}

// And back. HFS Plus keeps names taken apart (one Korean syllable as two or three letters); everyone else expects them whole.
std::string fromName(const HFSUniStr255 &n)
{
    std::string s;
    for (UInt16 i = 0; i < n.length; ++i) {
        uint32_t cp = n.unicode[i] == '/' ? ':' : n.unicode[i];
        if (cp >= 0xd800 && cp < 0xdc00 && i + 1 < n.length)
            cp = 0x10000 + ((cp - 0xd800) << 10) + (n.unicode[++i] - 0xdc00);
        const int extra = cp < 0x80 ? 0 : cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
        s += char(extra == 0 ? cp : (0xf0 << (3 - extra) & 0xff) | cp >> 6 * extra);
        for (int k = extra - 1; k >= 0; --k)
            s += char(0x80 | (cp >> 6 * k & 0x3f));
    }
    return loom::base::normalizeNfc(s);
}

bool sameName(const HFSUniStr255 &a, const HFSUniStr255 &b)
{
    return a.length == b.length && !std::memcmp(a.unicode, b.unicode, a.length * sizeof(UniChar));
}

struct Found {
    FSRef parent, ref;
    HFSUniStr255 leaf;
    bool exists = false, hasParent = false;   // hasParent: only the last component may be missing
};

OSErr findPath(const char *path, Found &f)
{
    FSRef at;
    bool haveAt = false;
    if (*path != '/') {
        FSSpec here;
        const OSErr e = FSMakeFSSpec(0, 0, "\p:", &here);
        if (e != noErr)
            return e;
        if (const OSErr e2 = FSpMakeFSRef(&here, &at))
            return e2;
        haveAt = true;
    }
    f.exists = haveAt;
    f.ref = at;
    for (const char *p = path; *p;) {
        while (*p == '/')
            ++p;
        const char *end = p;
        while (*end && *end != '/')
            ++end;
        const size_t n = size_t(end - p);
        if (n == 0)
            break;
        if (n == 1 && *p == '.') {
            p = end;
            continue;
        }
        if (!f.exists && haveAt)
            return dirNFErr;   // something in the middle is missing
        if (!toName(p, n, f.leaf))
            return bdNamErr;
        if (!haveAt) {   // the volume
            f.exists = false;
            for (ItemCount i = 1;; ++i) {
                HFSUniStr255 name;
                if (const OSErr e = FSGetVolumeInfo(kFSInvalidVolumeRefNum, i, nullptr, 0, nullptr, &name, &f.ref))
                    return e;   // nsvErr after the last one
                if (sameName(name, f.leaf))
                    break;
            }
            haveAt = f.exists = true;
        } else {
            f.parent = f.ref;
            f.hasParent = true;
            const OSErr e = FSMakeFSRefUnicode(&f.parent, f.leaf.length, f.leaf.unicode, kTextEncodingUnknown, &f.ref);
            if (e != noErr && e != fnfErr)
                return e;
            f.exists = e == noErr;
        }
        p = end;
    }
    return f.exists ? noErr : fnfErr;
}

void fillStat(const FSCatalogInfo &c, struct stat *st)
{
    std::memset(st, 0, sizeof *st);
    const bool dir = c.nodeFlags & kFSNodeIsDirectoryMask;
    st->st_mode = dir ? S_IFDIR | 0755 : S_IFREG | ((c.nodeFlags & kFSNodeLockedMask) ? 0444 : 0644);
    st->st_ino = static_cast<ino_t>(c.nodeID);
    st->st_dev = static_cast<dev_t>(c.volume);
    st->st_nlink = 1;
    st->st_size = dir ? 0 : off_t(std::min<UInt64>(c.dataLogicalSize, 0x7fffffff));   // longer files are there, but don't open
    gmtDelta();   // keeps g_fileSkew fresh
    st->st_mtime = time_t(c.contentModDate.lowSeconds - kMacToUnix) - g_fileSkew;
    st->st_ctime = st->st_atime = st->st_mtime;
}

constexpr FSCatalogInfoBitmap kStatInfo = kFSCatInfoNodeFlags | kFSCatInfoNodeID | kFSCatInfoVolume | kFSCatInfoDataSizes | kFSCatInfoContentMod;

SInt32 gmtDelta()
{
    static UInt32 at;
    static SInt32 delta;
    static bool known;
    if (!known || TickCount() - at > 3600) {   // the Map or Date & Time control panel may change it
        MachineLocation l;
        ReadLocation(&l);
        SInt32 d = l.u.gmtDelta & 0xffffff;
        if (d & 0x800000)
            d |= SInt32(0xff000000);
        at = TickCount();
        if (!known || d != delta) {
            char tz[32];
            const SInt32 a = d < 0 ? -d : d;
            std::snprintf(tz, sizeof tz, "LOC%c%ld:%02ld", d < 0 ? '+' : '-', long(a / 3600), long(a / 60 % 60));
            setenv("TZ", tz, 1);
            tzset();
        }
        delta = d;
        known = true;
        UInt32 local;
        UTCDateTime utc;
        GetDateTime(&local);
        if (GetUTCDateTime(&utc, kUTCDefaultOptions) == noErr) {
            const SInt32 off = SInt32(utc.lowSeconds - (local - UInt32(d)));
            g_fileSkew = (off + (off < 0 ? -450 : 450)) / 900 * 900;   // zones are quarters of an hour; the two reads may straddle a second
        }
    }
    return delta;
}

// An off_t ends here, so a longer file is none that Loom can work with: it can't be opened, and none is written.
constexpr SInt64 kMostBytes = 0x7fffffff;

// Reads or writes a megabyte at a time, so that a job's turn can end in between.
template <typename Call>
ssize_t inPieces(size_t count, Call call)
{
    constexpr size_t kPiece = 1024 * 1024;
    size_t done = 0;
    do {
        if (!loom::base::os9::jobFileTurn()) {
            errno = ECANCELED;
            return -1;
        }
        const size_t n = std::min(count - done, kPiece);
        ByteCount now = 0;
        const OSErr e = call(done, n, &now);
        done += now;
        if (e != noErr)
            return done > 0 || e == eofErr ? ssize_t(done) : fail(e);
        if (now < n)
            break;
    } while (done < count);
    return ssize_t(done);
}

} // namespace

namespace loom::base::os9 {

bool fileDates(const char *path, time_t &created, time_t &modified)
{
    Found f;
    FSCatalogInfo c;
    if (findPath(path, f) != noErr || FSGetCatalogInfo(&f.ref, kFSCatInfoCreateDate | kFSCatInfoContentMod, &c, nullptr, nullptr, nullptr) != noErr)
        return false;
    gmtDelta();
    created = time_t(c.createDate.lowSeconds - kMacToUnix) - g_fileSkew;
    modified = time_t(c.contentModDate.lowSeconds - kMacToUnix) - g_fileSkew;
    return true;
}

bool logTo(const char *path)
{
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return false;
    g_log = SInt16(fd - kFirstFd);
    return true;
}

long timeZoneOffset() { return gmtDelta(); }

} // namespace loom::base::os9

extern "C" {

ssize_t _write_r(struct _reent *, int fd, const void *buf, size_t count)
{
    if (fd < kFirstFd && !g_log)
        return ssize_t(count);
    ByteCount done = 0;
    if (fd < kFirstFd) {
        const OSErr e = FSWriteFork(g_log, fsAtMark, 0, count, buf, &done);
        return e == noErr || done > 0 ? ssize_t(done) : fail(e);
    }
    const SInt16 fork = SInt16(fd - kFirstFd);
    if (SInt64 mark; FSGetForkPosition(fork, &mark) == noErr && mark + SInt64(count) > kMostBytes) {
        errno = EFBIG;
        return -1;
    }
    return inPieces(count, [&](size_t at, size_t n, ByteCount *now) { return FSWriteFork(fork, fsAtMark, 0, n, static_cast<const char *>(buf) + at, now); });
}

ssize_t _read_r(struct _reent *, int fd, void *buf, size_t count)
{
    if (fd < kFirstFd)
        return 0;
    return inPieces(count, [&](size_t at, size_t n, ByteCount *now) { return FSReadFork(SInt16(fd - kFirstFd), fsAtMark, 0, n, static_cast<char *>(buf) + at, now); });
}

ssize_t pread(int fd, void *buf, size_t count, off_t offset)
{
    const SInt16 fork = SInt16(fd - kFirstFd);
    SInt64 mark;
    if (const OSErr e = fd < kFirstFd ? OSErr(rfNumErr) : FSGetForkPosition(fork, &mark); e != noErr)
        return fail(e);
    const ssize_t done = inPieces(count, [&](size_t at, size_t n, ByteCount *now) { return FSReadFork(fork, fsFromStart, SInt64(offset) + at, n, static_cast<char *>(buf) + at, now); });
    const int why = errno;
    FSSetForkPosition(fork, fsFromStart, mark);   // pread leaves the file where it was
    errno = why;
    return done;
}

ssize_t sendfile(int out, int in, off_t *offset, size_t count)
{
    // A write that makes a file longer costs the File Manager as much as writing half a megabyte.
    constexpr size_t kMost = 512 * 1024, kLeast = 16 * 1024;
    size_t part = std::min(count, kMost);
    std::unique_ptr<char[]> buf;
    while (!(buf = std::unique_ptr<char[]>(new (std::nothrow) char[part])) && part > kLeast)
        part /= 2;
    if (!buf) {
        errno = ENOMEM;
        return -1;
    }
    const ssize_t got = pread(in, buf.get(), part, *offset);
    if (got <= 0)
        return got;
    for (ssize_t done = 0; done < got;) {
        const ssize_t n = _write_r(_REENT, out, buf.get() + done, size_t(got - done));
        if (n <= 0)
            return -1;
        done += n;
    }
    *offset += got;
    return got;
}

int _open_r(struct _reent *, const char *path, int flags, int)
{
    if (!loom::base::os9::jobFileTurn()) {
        errno = ECANCELED;
        return -1;
    }
    Found f;
    OSErr e = findPath(path, f);
    if (e == noErr && (flags & O_CREAT) && (flags & O_EXCL))
        return fail(dupFNErr);
    if (e == fnfErr && (flags & O_CREAT) && f.hasParent)
        e = FSCreateFileUnicode(&f.parent, f.leaf.length, f.leaf.unicode, kFSCatInfoNone, nullptr, &f.ref, nullptr);
    if (e != noErr)
        return fail(e);
    const int mode = flags & O_ACCMODE;
    SInt16 fork = 0;
    e = FSOpenFork(&f.ref, 0, nullptr, mode == O_RDONLY ? fsRdPerm : mode == O_WRONLY ? fsWrPerm : fsRdWrPerm, &fork);
    if (e != noErr)
        return fail(e);
    if (flags & O_TRUNC)
        FSSetForkSize(fork, fsFromStart, 0);
    if (SInt64 size; FSGetForkSize(fork, &size) == noErr && size > kMostBytes) {
        FSCloseFork(fork);
        errno = EOVERFLOW;
        return -1;
    }
    return fork + kFirstFd;
}

int _close_r(struct _reent *, int fd)
{
    if (fd < kFirstFd)
        return 0;
    const OSErr e = FSCloseFork(SInt16(fd - kFirstFd));
    return e == noErr ? 0 : fail(e);
}

off_t _lseek_r(struct _reent *, int fd, off_t offset, int whence)
{
    if (fd < kFirstFd) {
        errno = ESPIPE;
        return -1;
    }
    const SInt16 fork = SInt16(fd - kFirstFd);
    SInt64 size = 0, pos = 0;
    OSErr e = FSGetForkSize(fork, &size);
    if (e == noErr)
        e = FSGetForkPosition(fork, &pos);
    if (e != noErr)
        return fail(e);
    const SInt64 to = offset + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? pos : size);
    if (to < 0)
        return fail(paramErr);
    if (to > kMostBytes) {
        errno = EOVERFLOW;
        return -1;
    }
    if (to > size && (e = FSSetForkSize(fork, fsFromStart, to)))
        return fail(e);
    e = FSSetForkPosition(fork, fsFromStart, to);
    return e == noErr ? off_t(to) : fail(e);
}

int _fstat_r(struct _reent *, int fd, struct stat *st)
{
    if (fd < kFirstFd) {
        std::memset(st, 0, sizeof *st);
        st->st_mode = S_IFCHR | 0622;
        return 0;
    }
    FSRef ref;
    FSCatalogInfo c;
    OSErr e = FSGetForkCBInfo(SInt16(fd - kFirstFd), 0, nullptr, nullptr, nullptr, &ref, nullptr);
    if (e == noErr)
        e = FSGetCatalogInfo(&ref, kStatInfo, &c, nullptr, nullptr, nullptr);
    if (e != noErr)
        return fail(e);
    fillStat(c, st);
    SInt64 size;   // the catalog learns an open file's size late
    if (FSGetForkSize(SInt16(fd - kFirstFd), &size) == noErr)
        st->st_size = off_t(size);
    return 0;
}

int _stat_r(struct _reent *, const char *path, struct stat *st)
{
    if (!std::strcmp(path, "/")) {
        std::memset(st, 0, sizeof *st);
        st->st_mode = S_IFDIR | 0555;
        return 0;
    }
    Found f;
    FSCatalogInfo c;
    OSErr e = findPath(path, f);
    if (e == noErr)
        e = FSGetCatalogInfo(&f.ref, kStatInfo, &c, nullptr, nullptr, nullptr);
    if (e != noErr)
        return fail(e);
    fillStat(c, st);
    return 0;
}
int lstat(const char *path, struct stat *st) { return ::stat(path, st); }   // an alias is a file like any other

// "/" lists the volumes. The whole listing is read at once: an iterator of the File Manager skips entries when files are
// deleted on the way, which remove_all() does.
struct LoomDir {
    struct Entry {
        std::string name;
        ino_t node;
        bool folder;
    };
    std::vector<Entry> entries;
    size_t next = 0;
    dirent entry;
};

DIR *opendir(const char *path)
{
    auto dir = std::make_unique<LoomDir>();
    if (*path && path[std::strspn(path, "/")] == 0) {
        HFSUniStr255 name;
        for (ItemCount i = 1; FSGetVolumeInfo(kFSInvalidVolumeRefNum, i, nullptr, 0, nullptr, &name, nullptr) == noErr; ++i)
            dir->entries.push_back({fromName(name), 2, true});
        return dir.release();
    }
    Found f;
    FSCatalogInfo c;
    FSIterator it;
    OSErr e = findPath(path, f);
    if (e == noErr)
        e = FSGetCatalogInfo(&f.ref, kFSCatInfoNodeFlags, &c, nullptr, nullptr, nullptr);
    if (e == noErr && !(c.nodeFlags & kFSNodeIsDirectoryMask)) {
        errno = ENOTDIR;
        return nullptr;
    }
    if (e == noErr)
        e = FSOpenIterator(&f.ref, kFSIterateFlat, &it);
    if (e != noErr) {
        fail(e);
        return nullptr;
    }
    constexpr ItemCount kBatch = 16;   // many with one call, which file servers need
    const auto infos = std::make_unique<FSCatalogInfo[]>(kBatch);
    const auto names = std::make_unique<HFSUniStr255[]>(kBatch);
    while (e == noErr) {   // errFSNoMoreItems comes with the last ones
        ItemCount n = 0;
        e = FSGetCatalogInfoBulk(it, kBatch, &n, nullptr, kFSCatInfoNodeFlags | kFSCatInfoNodeID, infos.get(), nullptr, nullptr, names.get());
        for (ItemCount i = 0; i < n; ++i)
            dir->entries.push_back({fromName(names[i]), static_cast<ino_t>(infos[i].nodeID), (infos[i].nodeFlags & kFSNodeIsDirectoryMask) != 0});
    }
    FSCloseIterator(it);
    if (e != errFSNoMoreItems) {
        fail(e);
        return nullptr;
    }
    return dir.release();
}

dirent *readdir(DIR *dir)
{
    if (dir->next == dir->entries.size())
        return nullptr;
    const LoomDir::Entry &e = dir->entries[dir->next++];
    std::memcpy(dir->entry.d_name, e.name.c_str(), e.name.size() + 1);
    dir->entry.d_type = e.folder ? DT_DIR : DT_REG;
    dir->entry.d_ino = e.node;
    return &dir->entry;
}

int closedir(DIR *dir)
{
    delete dir;
    return 0;
}

int _mkdir_r(struct _reent *, const char *path, int)
{
    Found f;
    const OSErr e = findPath(path, f);
    if (e == noErr)
        return fail(dupFNErr);
    if (e != fnfErr || !f.hasParent)
        return fail(e);
    const OSErr e2 = FSCreateDirectoryUnicode(&f.parent, f.leaf.length, f.leaf.unicode, kFSCatInfoNone, nullptr, nullptr, nullptr, nullptr);
    return e2 == noErr ? 0 : fail(e2);
}
int mkdir(const char *path, mode_t mode) { return _mkdir_r(_REENT, path, int(mode)); }

int _unlink_r(struct _reent *, const char *path)
{
    Found f;
    OSErr e = findPath(path, f);
    if (e == noErr)
        e = FSDeleteObject(&f.ref);
    return e == noErr ? 0 : fail(e);
}

int _rename_r(struct _reent *, const char *from, const char *to)
{
    Found a, b;
    OSErr e = findPath(from, a);
    if (e != noErr)
        return fail(e);
    e = findPath(to, b);
    if (e == noErr) {
        if (FSCompareFSRefs(&a.ref, &b.ref) == noErr)
            return 0;
        // Swap the two files' contents, then drop the old one: `to` is never missing or half written.
        if (FSExchangeObjects(&a.ref, &b.ref) == noErr) {
            e = FSDeleteObject(&a.ref);
            return e == noErr ? 0 : fail(e);
        }
        e = FSDeleteObject(&b.ref);   // a volume that can't swap (some file servers)
        if (e != noErr)
            return fail(e);
    } else if (e != fnfErr || !b.hasParent) {
        return fail(e);
    }
    if (FSCompareFSRefs(&a.parent, &b.parent) != noErr) {
        FSRef moved;
        if ((e = FSMoveObject(&a.ref, &b.parent, &moved)) != noErr)
            return fail(e);
        a.ref = moved;
    }
    if (!sameName(a.leaf, b.leaf))
        e = FSRenameUnicode(&a.ref, b.leaf.length, b.leaf.unicode, kTextEncodingUnknown, nullptr);
    else
        e = noErr;
    return e == noErr ? 0 : fail(e);
}
int rename(const char *from, const char *to) { return _rename_r(_REENT, from, to); }

int _gettimeofday_r(struct _reent *, struct timeval *tv, void *)
{
    // The clock counts local time in whole seconds; Microseconds fills in the rest.
    static UInt32 lastSecs;
    static uint64_t secStart;
    UInt32 secs;
    GetDateTime(&secs);
    UnsignedWide us;
    Microseconds(&us);
    const uint64_t now = uint64_t(us.hi) << 32 | us.lo;
    if (secs != lastSecs) {
        // One second on: keep the phase we had, unless it is off (first call, long pause, clock set).
        const uint64_t next = secStart + 1000000;
        secStart = secs == lastSecs + 1 && next <= now && now - next < 1000000 ? next : now;
        lastSecs = secs;
    }
    const uint64_t part = now - secStart;
    if (tv) {
        tv->tv_sec = time_t(secs - kMacToUnix) - gmtDelta();
        tv->tv_usec = suseconds_t(part > 999999 ? 999999 : part);
    }
    return 0;
}

int fsync(int fd)
{
    if (fd < kFirstFd)
        return 0;
    const OSErr e = FSFlushFork(SInt16(fd - kFirstFd));
    return e == noErr ? 0 : fail(e);
}
int fdatasync(int fd) { return fsync(fd); }
int ftruncate(int fd, off_t size)
{
    const OSErr e = FSSetForkSize(SInt16(fd - kFirstFd), fsFromStart, size);
    return e == noErr ? 0 : fail(e);
}
int truncate(const char *path, off_t size)
{
    const int fd = ::open(path, O_WRONLY);
    if (fd < 0)
        return -1;
    const int r = ftruncate(fd, size);
    ::close(fd);
    return r;
}
int creat(const char *path, mode_t mode) { return ::open(path, O_WRONLY | O_CREAT | O_TRUNC, mode); }

// No users, permissions, links or other processes here.
int fchmod(int, mode_t) { return 0; }
int fchmodat(int, const char *, mode_t, int) { return 0; }
int chmod(const char *, mode_t) { return 0; }
int flock(int, int) { return 0; }
uid_t getuid(void) { return 0; }
uid_t geteuid(void) { return 0; }
// The name from the File Sharing control panel, a string of the System file.
int gethostname(char *name, size_t n)
{
    static const std::string mac = [] {
        char utf8[256] = {};
        if (const StringHandle h = GetString(-16413); h && *h && (*h)[0]) {
            Str255 s;
            BlockMoveData(*h, s, (*h)[0] + 1);
            if (const CFStringRef text = CFStringCreateWithPascalString(nullptr, s, CFStringEncoding(GetScriptManagerVariable(smSysScript)))) {
                CFStringGetCString(text, utf8, sizeof utf8, kCFStringEncodingUTF8);
                CFRelease(text);
            }
        }
        return std::string(*utf8 ? utf8 : "Macintosh");
    }();
    std::snprintf(name, n, "%s", mac.c_str());
    return 0;
}
ssize_t readlink(const char *, char *, size_t)
{
    errno = EINVAL;
    return -1;
}
char *realpath(const char *, char *) { return nullptr; }   // only ever asked about a link
int symlink(const char *, const char *)
{
    errno = EPERM;
    return -1;
}
int _link_r(struct _reent *, const char *, const char *)
{
    errno = EPERM;
    return -1;
}
int chdir(const char *)
{
    errno = ENOSYS;
    return -1;
}
char *getcwd(char *, size_t)
{
    errno = ENOSYS;
    return nullptr;
}
long pathconf(const char *, int) { return 1024; }
int _isatty_r(struct _reent *, int fd) { return fd < kFirstFd; }
int _fcntl_r(struct _reent *, int, int, int) { return 0; }
pid_t _getpid_r(struct _reent *) { return 42; }
int _kill_r(struct _reent *, pid_t pid, int signal)
{
    if (pid == 42) {   // abort() and the like: OS 9 would close the app without a word
        std::fprintf(stderr, "the C library stopped the program (signal %d)\n", signal);
        std::fflush(stderr);
        _exit(42);
    }
    errno = ESRCH;
    return -1;
}
int _fork_r(struct _reent *)
{
    errno = ENOSYS;
    return -1;
}
int _execve_r(struct _reent *, const char *, char *const *, char *const *)
{
    errno = ENOSYS;
    return -1;
}
int _wait_r(struct _reent *, int *)
{
    errno = ECHILD;
    return -1;
}
clock_t _times_r(struct _reent *, struct tms *)
{
    errno = ENOSYS;
    return clock_t(-1);
}
int _getentropy_r(struct _reent *, void *, size_t)
{
    errno = ENOSYS;
    return -1;
}
void *_sbrk_r(struct _reent *, ptrdiff_t)   // malloc is ours and never asks
{
    errno = ENOMEM;
    return reinterpret_cast<void *>(-1);
}
void _exit(int)
{
    ExitToShell();
    for (;;) {}
}

time_t timegm(struct tm *t)
{
    // Howard Hinnant's days_from_civil.
    const int m = t->tm_mon + 1;
    const int y = t->tm_year + 1900 - (m <= 2);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = unsigned((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + t->tm_mday - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (time_t(era) * 146097 + time_t(doe) - 719468) * 86400 + t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}

} // extern "C"
