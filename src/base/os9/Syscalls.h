// What the Mac OS 9 system-call layer (Syscalls.cpp) offers beside the POSIX names.
#pragma once

#include <stdlib.h>
#include <sys/stat.h>

#include <string>

struct FSRef;

// Left out of newlib's headers for this target.
extern "C" int lstat(const char *path, struct stat *st);
extern "C" time_t timegm(struct tm *t);
extern "C" ssize_t pread(int fd, void *buf, size_t count, off_t offset);
inline int mkostemp(char *path, int) { return mkstemp(path); }

namespace loom::base::os9 {

// The path of a file or folder that the system named, empty when it is gone.
std::string pathOf(FSRef ref);
// Where stdout and stderr go from now on; until then they are dropped.
bool logTo(const char *path);
// When a file was made and last changed. False when there is none.
bool fileDates(const char *path, time_t &created, time_t &modified);
// Local time minus UTC in seconds, from the Date & Time control panel.
long timeZoneOffset();

} // namespace loom::base::os9
