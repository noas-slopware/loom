// The sockets that raat-endpoint uses, and its watches on them, over Open Transport.
//
// The library expects what epoll does: as long as there is something to take, its callback comes again. Open Transport says
// so once, so a socket counts as readable (writable) from a notifier's call until a read (write) finds nothing to do.
#include "Net.h"
#include "arpa/inet.h"
#include "ifaddrs.h"
#include "net/if.h"
#include "sys/random.h"

#include "base/Loop.h"
#include "base/Socket.h"
#include "base/System.h"

#define OTCARBONAPPLICATION 1
#include <Carbon.h>
#include <OpenTransport.h>
#include <OpenTransportProviders.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <utility>

using loom::base::Loop;
using loom::base::Timer;

namespace {

constexpr int kFirstSocket = 0x10000;   // files have smaller numbers (base/os9/Syscalls.cpp)
constexpr int kLingerMs = 2000;

enum class Kind { Stream, Listener, Datagram };

struct Socket {
    explicit Socket(int number, bool stream) : fd(number), kind(stream ? Kind::Stream : Kind::Datagram) {}
    ~Socket()
    {
        if (ep) {
            OTRemoveNotifier(ep);
            OTCloseProvider(ep);   // no notifier call after this, so the source may go
        }
    }
    int fd;
    Kind kind;
    EndpointRef ep = nullptr;
    std::unique_ptr<Loop::Source> source;
    volatile unsigned char news = 0;   // set by the notifier
    bool readable = false, writable = false, connected = false, ended = false;
    InetAddress local{}, peer{};
    io_watch_t *watch = nullptr;
};

std::map<int, std::unique_ptr<Socket>> g_sockets;
int g_next = kFirstSocket;

// A stream that was closed with something still on its way. Open Transport would throw that away with the endpoint.
struct Lingering {
    std::unique_ptr<Socket> socket;
    Timer limit;
};
std::map<int, std::unique_ptr<Lingering>> &lingering()
{
    static auto *all = new std::map<int, std::unique_ptr<Lingering>>;   // at exit Open Transport itself closes what is left
    return *all;
}

Socket *find(int fd)
{
    const auto it = g_sockets.find(fd);
    if (it != g_sockets.end())
        return it->second.get();
    errno = EBADF;
    return nullptr;
}

int fail(int error)
{
    errno = error;
    return -1;
}

int errnoOf(OTResult e)
{
    switch (e) {
    case kOTAddressBusyErr:
    case kOTNoAddressErr: return EADDRINUSE;
    case kOTAccessErr: return EACCES;
    case kOTBadAddressErr: return EADDRNOTAVAIL;
    case kOTOutOfMemoryErr: return ENOMEM;
    case kOTNotSupportedErr: return EOPNOTSUPP;
    default: return EIO;
    }
}

pascal void socketNews(void *context, OTEventCode, OTResult, void *)
{
    auto *s = static_cast<Socket *>(context);
    s->news = 1;
    s->source->signal();
}

uint32_t pending(const Socket &s)
{
    if (!s.watch)
        return 0;
    return (s.readable ? s.watch->events & EPOLLIN : 0) | (s.writable ? s.watch->events & EPOLLOUT : 0);
}

void ready(int fd)
{
    Socket *s = find(fd);
    if (!s)
        return;
    if (s->news) {
        s->news = 0;
        s->readable = s->writable = true;
    }
    if (const uint32_t events = pending(*s))
        s->watch->cb(s->watch, events);
    if ((s = find(fd)) && pending(*s))
        s->source->signal();   // the windows get their turn in between
}

OTResult option(EndpointRef ep, OTXTILevel level, OTXTIName name, const void *value, size_t bytes)
{
    UInt32 buf[8] = {};
    auto *o = reinterpret_cast<TOption *>(buf);
    o->len = kOTOptionHeaderSize + bytes;
    o->level = level;
    o->name = name;
    std::memcpy(o->value, value, bytes);
    TOptMgmt m{};
    m.opt.buf = reinterpret_cast<UInt8 *>(buf);
    m.opt.len = o->len;
    m.opt.maxlen = sizeof buf;
    m.flags = T_NEGOTIATE;
    const OTResult e = OTOptionManagement(ep, &m, &m);
    return e != noErr ? e : o->status == T_SUCCESS || o->status == T_PARTSUCCESS ? OTResult(noErr) : OTResult(kOTBadOptionErr);
}

EndpointRef open(const char *config)
{
    OSStatus e = loom::base::startOpenTransport();
    EndpointRef ep = e == noErr ? OTOpenEndpointInContext(OTCreateConfiguration(config), 0, nullptr, &e, nullptr) : nullptr;
    if (e != noErr || !ep) {
        errno = errnoOf(e);
        return nullptr;
    }
    OTSetSynchronous(ep);
    OTSetBlocking(ep);   // until listen(): what is called before only touches this Mac
    return ep;
}

void follow(Socket &s)
{
    s.source = std::make_unique<Loop::Source>([fd = s.fd] { ready(fd); });
    static const OTNotifyUPP upp = NewOTNotifyUPP(socketNews);
    OTInstallNotifier(s.ep, upp, &s);
    OTSetNonBlocking(s.ep);
    s.news = 1;   // whatever came before there was a notifier
    s.source->signal();
}

Socket &add(bool stream)
{
    const int fd = g_next++;
    return *(g_sockets[fd] = std::make_unique<Socket>(fd, stream));
}

void putAddress(const InetAddress &from, sockaddr *a, socklen_t *n)
{
    if (!a || !n)
        return;
    sockaddr_in in{};
    in.sin_family = AF_INET;
    in.sin_port = from.fPort;
    in.sin_addr.s_addr = from.fHost;
    std::memcpy(a, &in, std::min<size_t>(*n, sizeof in));
    *n = sizeof in;
}

// What Open Transport wants taken before it goes on. 0: go on; otherwise the errno, or -1 for the end of the stream.
int look(Socket &s)
{
    switch (OTLook(s.ep)) {
    case T_ORDREL:
        OTRcvOrderlyDisconnect(s.ep);
        s.ended = true;
        return -1;
    case T_DISCONNECT:
        OTRcvDisconnect(s.ep, nullptr);
        s.connected = false;
        return ECONNRESET;
    case T_UDERR:
        OTRcvUDErr(s.ep, nullptr);
        return 0;
    case T_GODATA:
        s.writable = true;
        return 0;
    default:
        return EAGAIN;
    }
}

void lingerStep(int fd)
{
    const auto it = lingering().find(fd);
    if (it == lingering().end())
        return;
    Socket &s = *it->second->socket;
    static char waste[4096];
    for (;;) {
        OTFlags flags = 0;
        const OTResult n = OTRcv(s.ep, waste, sizeof waste, &flags);
        if (n > 0)
            continue;
        if (n == kOTNoDataErr)
            return;
        if (n != kOTLookErr || look(s) != 0)
            break;
    }
    lingering().erase(it);
}

} // namespace

// ---- sockets -------------------------------------------------------------------------------------

int raat_socket(int domain, int type, int)
{
    if (domain != AF_INET)
        return fail(EAFNOSUPPORT);
    const bool stream = (type & 0xff) == SOCK_STREAM;
    EndpointRef ep = open(stream ? "tilisten,tcp" : kUDPName);   // every stream here listens; tilisten takes callers one by one
    if (!ep)
        return -1;
    Socket &s = add(stream);
    s.ep = ep;
    const UInt32 on = T_YES;
    option(ep, INET_IP, IP_REUSEADDR, &on, sizeof on);
    return s.fd;
}

int raat_bind(int fd, const sockaddr *a, socklen_t)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    const auto *in = reinterpret_cast<const sockaddr_in *>(a);
    InetAddress want;
    OTInitInetAddress(&want, in->sin_port, in->sin_addr.s_addr);
    TBind req{}, ret{};
    req.addr.buf = reinterpret_cast<UInt8 *>(&want);
    req.addr.len = sizeof want;
    req.qlen = s->kind == Kind::Stream ? 8 : 0;
    ret.addr.buf = reinterpret_cast<UInt8 *>(&s->local);
    ret.addr.maxlen = sizeof s->local;
    if (const OSStatus e = OTBind(s->ep, &req, &ret); e != noErr)
        return fail(errnoOf(e));
    if (in->sin_port && s->local.fPort != in->sin_port) {   // Open Transport may give another one instead
        OTUnbind(s->ep);
        return fail(EADDRINUSE);
    }
    if (s->kind == Kind::Datagram)
        follow(*s);
    return 0;
}

int raat_listen(int fd, int)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    s->kind = Kind::Listener;
    follow(*s);
    return 0;
}

int raat_accept4(int fd, sockaddr *a, socklen_t *n, int)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    for (;;) {
        InetAddress from{};
        TCall call{};
        call.addr.buf = reinterpret_cast<UInt8 *>(&from);
        call.addr.maxlen = sizeof from;
        OSStatus e = OTListen(s->ep, &call);
        if (e == kOTLookErr && look(*s) == ECONNRESET)
            continue;   // a caller that has gone again
        if (e != noErr) {
            s->readable = false;
            return fail(e == kOTNoDataErr || e == kOTLookErr ? EAGAIN : errnoOf(e));
        }
        EndpointRef ep = open(kTCPName);
        if (!ep) {
            OTSndDisconnect(s->ep, &call);
            return -1;
        }
        OTSetBlocking(s->ep);   // handing the call over is between the two endpoints
        e = OTAccept(s->ep, ep, &call);
        OTSetNonBlocking(s->ep);
        if (e != noErr) {
            if (e != kOTLookErr || look(*s) != ECONNRESET)
                OTSndDisconnect(s->ep, &call);
            OTCloseProvider(ep);
            continue;
        }
        Socket &c = add(true);
        c.ep = ep;
        c.peer = from;
        c.local = s->local;
        c.connected = true;
        const UInt32 on = T_YES;
        option(ep, INET_TCP, TCP_NODELAY, &on, sizeof on);   // answers to the Core's clock questions
        follow(c);
        putAddress(from, a, n);
        return c.fd;
    }
}

int raat_getsockname(int fd, sockaddr *a, socklen_t *n)
{
    const Socket *s = find(fd);
    if (!s)
        return -1;
    putAddress(s->local, a, n);
    return 0;
}

int raat_getpeername(int fd, sockaddr *a, socklen_t *n)
{
    const Socket *s = find(fd);
    if (!s)
        return -1;
    if (!s->connected)
        return fail(ENOTCONN);
    putAddress(s->peer, a, n);
    return 0;
}

int raat_setsockopt(int fd, int level, int name, const void *v, socklen_t n)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    if (level == SOL_SOCKET) {
        if (name != SO_BROADCAST)
            return 0;   // an address is always reusable (raat_socket), and the buffers are Open Transport's business
        const UInt32 on = T_YES;
        const OTResult e = option(s->ep, INET_IP, IP_BROADCAST, &on, sizeof on);
        return e == noErr ? 0 : fail(errnoOf(e));
    }
    if (level != IPPROTO_IP)
        return fail(ENOPROTOOPT);
    UInt32 value[2] = {};
    size_t bytes = std::min<size_t>(n, sizeof value);
    std::memcpy(value, v, bytes);
    if (name == IP_MULTICAST_TTL || name == IP_MULTICAST_LOOP) {   // a single byte, and Linux takes an int as well
        const UInt8 one = n == 1 ? *static_cast<const UInt8 *>(v) : UInt8(value[0]);
        std::memcpy(value, &one, bytes = 1);
    }
    const OTResult e = option(s->ep, INET_IP, OTXTIName(name), value, bytes);
    return e == noErr ? 0 : fail(errnoOf(e));
}

int raat_getsockopt(int, int, int, void *, socklen_t *) { return fail(ENOPROTOOPT); }   // Open Transport doesn't tell its buffers' sizes

ssize_t raat_recvfrom(int fd, void *buf, size_t n, int, sockaddr *a, socklen_t *an)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    if (s->ended)
        return 0;
    for (;;) {
        OTFlags flags = 0;
        OTResult r;
        InetAddress from{};
        if (s->kind == Kind::Datagram) {
            TUnitData u{};
            u.addr.buf = reinterpret_cast<UInt8 *>(&from);
            u.addr.maxlen = sizeof from;
            u.udata.buf = static_cast<UInt8 *>(buf);
            u.udata.maxlen = n;
            r = OTRcvUData(s->ep, &u, &flags);
            if (r == noErr) {
                putAddress(from, a, an);
                return ssize_t(u.udata.len);
            }
        } else {
            r = OTRcv(s->ep, buf, n, &flags);
            if (r > 0)
                return r;
        }
        if (r == kOTLookErr) {
            const int what = look(*s);
            if (what == 0)
                continue;
            if (what < 0)
                return 0;
            s->readable = what != EAGAIN;
            return fail(what);
        }
        if (r != kOTNoDataErr)
            return fail(s->connected || s->kind == Kind::Datagram ? errnoOf(r) : ENOTCONN);
        s->readable = false;
        return fail(EAGAIN);
    }
}

ssize_t raat_sendto(int fd, const void *buf, size_t n, int, const sockaddr *a, socklen_t)
{
    Socket *s = find(fd);
    if (!s)
        return -1;
    for (;;) {
        OTResult r;
        if (s->kind == Kind::Datagram) {
            const auto *in = reinterpret_cast<const sockaddr_in *>(a);
            InetAddress to;
            OTInitInetAddress(&to, in->sin_port, in->sin_addr.s_addr);
            TUnitData u{};
            u.addr.buf = reinterpret_cast<UInt8 *>(&to);
            u.addr.len = sizeof to;
            u.udata.buf = static_cast<UInt8 *>(const_cast<void *>(buf));
            u.udata.len = n;
            r = OTSndUData(s->ep, &u);
            if (r == noErr)
                return ssize_t(n);
        } else {
            r = OTSnd(s->ep, const_cast<void *>(buf), n, 0);
            if (r >= 0)
                return r;
        }
        if (r == kOTLookErr) {
            const int what = look(*s);
            if (what <= 0)
                continue;   // the other side sends no more; it still listens
            if (what == EAGAIN)   // data to read first
                s->readable = true;
            return fail(what);
        }
        if (r != kOTFlowErr)
            return fail(s->connected || s->kind == Kind::Datagram ? errnoOf(r) : EPIPE);
        s->writable = false;
        return fail(EAGAIN);
    }
}

int raat_close(int fd)
{
    if (fd < kFirstSocket)
        return ::close(fd);
    const auto it = g_sockets.find(fd);
    if (it == g_sockets.end())
        return fail(EBADF);
    std::unique_ptr<Socket> s = std::move(it->second);
    g_sockets.erase(it);
    if (!s->connected || OTSndOrderlyDisconnect(s->ep) != noErr)
        return 0;
    auto l = std::make_unique<Lingering>();
    l->limit.setSingleShot(true);
    l->limit.setCallback([fd] { lingering().erase(fd); });
    l->limit.start(kLingerMs);
    // The notifier keeps its pointer to the source, so the source stays and gets another thing to do.
    if (!s->ended) {
        OTRemoveNotifier(s->ep);
        s->source = std::make_unique<Loop::Source>([fd] { lingerStep(fd); });
        static const OTNotifyUPP upp = NewOTNotifyUPP(socketNews);
        OTInstallNotifier(s->ep, upp, s.get());
        s->source->signal();
    }
    l->socket = std::move(s);
    lingering()[fd] = std::move(l);
    return 0;
}

// ---- watches -------------------------------------------------------------------------------------

int loop_io_add(io_watch_t *w, int fd, uint32_t events, io_cb cb, void *ud)
{
    *w = {-1, events, cb, ud};
    Socket *s = find(fd);
    if (!s)
        return -1;
    w->fd = fd;
    s->watch = w;
    if (s->source && pending(*s))
        s->source->signal();
    return 0;
}

int loop_io_mod(io_watch_t *w, uint32_t events)
{
    Socket *s = w->fd < 0 ? nullptr : find(w->fd);
    if (!s || w->events == events)
        return 0;
    w->events = events;
    if (s->source && pending(*s))
        s->source->signal();
    return 0;
}

void loop_io_del(io_watch_t *w)
{
    if (w->fd < 0)
        return;
    if (Socket *s = find(w->fd); s && s->watch == w)
        s->watch = nullptr;
    w->fd = -1;
}

// ---- addresses, chance ---------------------------------------------------------------------------

int inet_pton(int af, const char *text, void *addr)
{
    unsigned a, b, c, d;
    char rest;
    if (af != AF_INET)
        return fail(EAFNOSUPPORT);
    if (std::sscanf(text, "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &rest) != 4 || (a | b | c | d) > 255)
        return 0;
    const in_addr_t v = a << 24 | b << 16 | c << 8 | d;
    std::memcpy(addr, &v, sizeof v);
    return 1;
}

const char *inet_ntop(int, const void *addr, char *text, socklen_t n)
{
    in_addr_t v;
    std::memcpy(&v, addr, sizeof v);
    std::snprintf(text, n, "%u.%u.%u.%u", unsigned(v >> 24), unsigned(v >> 16 & 255), unsigned(v >> 8 & 255), unsigned(v & 255));
    return text;
}

int getifaddrs(ifaddrs **list)
{
    struct Entry {
        ifaddrs i;
        sockaddr_in address, broadcast;
        char name[32];
    };
    *list = nullptr;
    if (loom::base::startOpenTransport() != noErr)
        return fail(ENETDOWN);
    InetInterfaceInfo info;
    for (SInt32 k = 0; OTInetGetInterfaceInfo(&info, k) == noErr; ++k) {
        if (!info.fAddress)
            continue;
        auto *e = new Entry{};
        e->address.sin_family = e->broadcast.sin_family = AF_INET;
        e->address.sin_addr.s_addr = info.fAddress;
        // Computed: the field for it is 0 on some set-ups.
        e->broadcast.sin_addr.s_addr = info.fBroadcastAddr ? info.fBroadcastAddr : info.fAddress | ~info.fNetmask;
        std::snprintf(e->name, sizeof e->name, "interface %ld", long(k));
        e->i = {*list, e->name, IFF_UP | IFF_MULTICAST | (info.fNetmask ? IFF_BROADCAST : 0u), reinterpret_cast<sockaddr *>(&e->address),
                reinterpret_cast<sockaddr *>(&e->broadcast)};
        *list = &e->i;
    }
    return 0;
}

void freeifaddrs(ifaddrs *list)
{
    while (list) {
        ifaddrs *next = list->ifa_next;
        ::operator delete(list);   // the first member of its Entry
        list = next;
    }
}

ssize_t getrandom(void *buf, size_t n, unsigned)
{
    std::memcpy(buf, loom::base::randomBytes(n).data(), n);
    return ssize_t(n);
}
