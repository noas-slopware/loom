/* One thread. The mutexes keep the sound callback out (raat_os9.h). */
#ifndef RAAT_OS9_PTHREAD_H
#define RAAT_OS9_PTHREAD_H

#include "raat_os9.h"
#include <errno.h>

#define pthread_t raat_pthread_t
#define pthread_mutex_t raat_pthread_mutex_t
#define pthread_cond_t raat_pthread_cond_t
typedef int raat_pthread_t;
typedef int raat_pthread_mutex_t;
typedef int raat_pthread_cond_t;
#undef PTHREAD_MUTEX_INITIALIZER
#undef PTHREAD_COND_INITIALIZER
#define PTHREAD_MUTEX_INITIALIZER 0
#define PTHREAD_COND_INITIALIZER 0

#define pthread_mutex_init(m, a) ((void)(m), 0)
#define pthread_mutex_destroy(m) ((void)(m), 0)
#define pthread_mutex_lock(m) ((void)(m), raat_lock())
#define pthread_mutex_unlock(m) ((void)(m), raat_unlock())
#define pthread_cond_signal(c) ((void)(c), 0)
#define pthread_cond_wait(c, m) ((void)(c), (void)(m), 0)
/* raat_endpoint_start() is for hosts with threads; Loom calls raat_endpoint_init(). */
#define pthread_create(t, a, f, arg) ((void)(t), (void)(f), (void)(arg), EAGAIN)
#define pthread_join(t, r) ((void)(t), 0)

#endif
