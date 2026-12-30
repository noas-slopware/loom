/* What raat-endpoint's sources take from Linux and Mac OS 9 doesn't have. Every file of the library is compiled with this header in
 * front (packaging/macos9/build.sh); the ones beside it have the names those files include. */
#ifndef RAAT_OS9_H
#define RAAT_OS9_H

#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The clock of the sound output, and of everything that is compared with it: UpTime, which a sound callback may ask too. */
int raat_clock_gettime(int clock, struct timespec *ts);
#undef CLOCK_REALTIME
#undef CLOCK_MONOTONIC
#define CLOCK_REALTIME 1
#define CLOCK_MONOTONIC 4
#define CLOCK_MONOTONIC_RAW 4
#define clock_gettime(c, ts) raat_clock_gettime(c, ts)

/* One lock for all of the library. Its other side is the sound callback, which can't wait: when the lock is held it leaves
 * its work to raat_unlock (Output.cpp). */
void raat_lock(void);
void raat_unlock(void);

int raat_close(int fd); /* a socket of Net.cpp, or a file */
#define close(fd) raat_close(fd)

#ifdef __cplusplus
}
#endif

#endif
