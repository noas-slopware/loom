// What the Mac OS 9 system-call layer (Syscalls.cpp) offers beside the POSIX names.
#pragma once

#include <stdlib.h>
#include <sys/stat.h>

// Left out of newlib's headers for this target.
extern "C" int lstat(const char *path, struct stat *st);
extern "C" time_t timegm(struct tm *t);
inline int mkostemp(char *path, int) { return mkstemp(path); }

namespace loom::base::os9 {

// Where stdout and stderr go from now on; until then they are dropped.
bool logTo(const char *path);
// Local time minus UTC in seconds, from the Date & Time control panel.
long timeZoneOffset();

} // namespace loom::base::os9
