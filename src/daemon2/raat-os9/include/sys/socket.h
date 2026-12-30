/* The BSD socket calls that raat-endpoint makes, over Open Transport (Net.cpp): IPv4, never blocking. */
#ifndef RAAT_OS9_SOCKET_H
#define RAAT_OS9_SOCKET_H

#include "../raat_os9.h"
#include <stdint.h>

typedef uint32_t socklen_t;
typedef uint16_t sa_family_t;
struct sockaddr {
	sa_family_t sa_family;
	char sa_data[14];
};

enum { AF_INET = 2, AF_NETLINK = 16 };
enum { SOCK_STREAM = 1, SOCK_DGRAM = 2, SOCK_RAW = 3, SOCK_NONBLOCK = 0x800, SOCK_CLOEXEC = 0x80000 };
enum { SOL_SOCKET = 0xffff, SO_REUSEADDR = 4, SO_BROADCAST = 0x20, SO_RCVBUF = 0x1002 };
enum { MSG_NOSIGNAL = 0 };

#ifdef __cplusplus
extern "C" {
#endif
int raat_socket(int domain, int type, int protocol);
int raat_bind(int fd, const struct sockaddr *a, socklen_t n);
int raat_listen(int fd, int backlog);
int raat_accept4(int fd, struct sockaddr *a, socklen_t *n, int flags);
int raat_getsockname(int fd, struct sockaddr *a, socklen_t *n);
int raat_getpeername(int fd, struct sockaddr *a, socklen_t *n);
int raat_setsockopt(int fd, int level, int name, const void *v, socklen_t n);
int raat_getsockopt(int fd, int level, int name, void *v, socklen_t *n);
ssize_t raat_recvfrom(int fd, void *buf, size_t n, int flags, struct sockaddr *a, socklen_t *an);
ssize_t raat_sendto(int fd, const void *buf, size_t n, int flags, const struct sockaddr *a, socklen_t an);
#ifdef __cplusplus
}
#endif

#ifndef __cplusplus /* the C++ files have a std::bind */
#define socket(d, t, p) raat_socket(d, t, p)
#define bind(f, a, n) raat_bind(f, a, n)
#define listen(f, b) raat_listen(f, b)
#define accept4(f, a, n, g) raat_accept4(f, a, n, g)
#define getsockname(f, a, n) raat_getsockname(f, a, n)
#define getpeername(f, a, n) raat_getpeername(f, a, n)
#define setsockopt(f, l, o, v, n) raat_setsockopt(f, l, o, v, n)
#define getsockopt(f, l, o, v, n) raat_getsockopt(f, l, o, v, n)
#define recvfrom(f, b, n, g, a, an) raat_recvfrom(f, b, n, g, a, an)
#define sendto(f, b, n, g, a, an) raat_sendto(f, b, n, g, a, an)
#define recv(f, b, n, g) raat_recvfrom(f, b, n, g, NULL, NULL)
#define send(f, b, n, g) raat_sendto(f, b, n, g, NULL, 0)
#endif

#endif
