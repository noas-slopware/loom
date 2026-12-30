#ifndef RAAT_OS9_IFADDRS_H
#define RAAT_OS9_IFADDRS_H
#include "netinet/in.h"
struct ifaddrs {
	struct ifaddrs *ifa_next;
	char *ifa_name;
	unsigned ifa_flags;
	struct sockaddr *ifa_addr, *ifa_broadaddr;
};
#ifdef __cplusplus
extern "C" {
#endif
int getifaddrs(struct ifaddrs **list);
void freeifaddrs(struct ifaddrs *list);
#ifdef __cplusplus
}
#endif
#endif
