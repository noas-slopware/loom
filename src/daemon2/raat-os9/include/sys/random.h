#ifndef RAAT_OS9_RANDOM_H
#define RAAT_OS9_RANDOM_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C"
#endif
ssize_t getrandom(void *buf, size_t n, unsigned flags);
#endif
