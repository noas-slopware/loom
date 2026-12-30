#ifndef RAAT_OS9_INET_H
#define RAAT_OS9_INET_H
#include "../netinet/in.h"
#ifdef __cplusplus
extern "C" {
#endif
int inet_pton(int af, const char *text, void *addr);
const char *inet_ntop(int af, const void *addr, char *text, socklen_t n);
#ifdef __cplusplus
}
#endif
#endif
