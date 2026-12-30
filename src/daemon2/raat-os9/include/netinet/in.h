#ifndef RAAT_OS9_IN_H
#define RAAT_OS9_IN_H

#include "../sys/socket.h"

typedef uint32_t in_addr_t;
struct in_addr {
	in_addr_t s_addr;
};
struct sockaddr_in {
	sa_family_t sin_family;
	uint16_t sin_port;
	struct in_addr sin_addr;
	char sin_zero[8];
};
struct ip_mreq {
	struct in_addr imr_multiaddr, imr_interface;
};

/* A PowerPC has the network's byte order. */
#undef htons
#undef ntohs
#undef htonl
#undef ntohl
#define htons(x) ((uint16_t)(x))
#define ntohs(x) ((uint16_t)(x))
#define htonl(x) ((uint32_t)(x))
#define ntohl(x) ((uint32_t)(x))

#define INADDR_ANY 0u
#define INET_ADDRSTRLEN 16
#define IPPROTO_IP 0
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#ifndef __cplusplus /* Open Transport's own names and numbers */
#define IP_MULTICAST_IF 0x1010
#define IP_MULTICAST_TTL 0x1011
#define IP_MULTICAST_LOOP 0x1012
#define IP_ADD_MEMBERSHIP 0x1013
#define IP_DROP_MEMBERSHIP 0x1014
#endif

#endif
