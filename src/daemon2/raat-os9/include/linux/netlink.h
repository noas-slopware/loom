/* News about addresses. socket() refuses this family here, and the library goes on without. */
#ifndef RAAT_OS9_NETLINK_H
#define RAAT_OS9_NETLINK_H
#include "../sys/socket.h"
struct sockaddr_nl {
	sa_family_t nl_family;
	uint32_t nl_groups;
};
enum { NETLINK_ROUTE = 0 };
#endif
