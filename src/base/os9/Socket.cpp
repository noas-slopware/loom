#include "../Socket.h"

#include "../Log.h"

#define OTCARBONAPPLICATION 1
#include <Carbon.h>
#include <OpenTransport.h>
#include <OpenTransportProviders.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <format>
#include <utility>

namespace loom::base {

namespace {

constexpr size_t kReadBlock = 32 * 1024;
// What came is handed over in parts, and after this long the windows get a turn: a part is a few of the Core's objects, and
// a reply can bring thousands.
constexpr size_t kReadPerTurn = 64 * 1024, kPart = 2048;
constexpr uint64_t kTurnUsec = 25000;

// Another address in the TCP/IP control panel: Open Transport takes TCP/IP away, and every endpoint with it, and loads it
// anew a moment later. It says so to its clients, at interrupt level.
volatile unsigned char g_unloaded = 0;
Loop::Source *g_reloaded = nullptr;

pascal void stackNews(void *, OTEventCode code, OTResult, void *)
{
    if (code == kOTStackIsUnloading) {
        g_unloaded = 1;
    } else if (code == kOTStackWasLoaded && g_unloaded) {   // not the first time, when an endpoint of ours loads it
        g_unloaded = 0;
        g_reloaded->signal();
    }
}

OSStatus openTransport()
{
    static const OSStatus status = [] {
        const OSStatus e = InitOpenTransportInContext(kInitOTForApplicationMask, nullptr);
        if (e != noErr)
            return e;
        g_reloaded = new Loop::Source([] { networkReloaded().emit(); });
        static UInt8 name[] = "\pLoom";
        const OSStatus client = OTRegisterAsClientInContext(name, NewOTNotifyUPP(stackNews), nullptr);
        if (client != noErr)
            logWarning("loom: no news about the network: Open Transport error {}", long(client));
        std::atexit([] {
            OTUnregisterAsClientInContext(nullptr);
            CloseOpenTransportInContext(nullptr);
        });
        return e;
    }();
    return status;
}

// Any event, at interrupt level: note it and let the loop ask Open Transport what happened.
pascal void notify(void *context, OTEventCode, OTResult, void *) { static_cast<Loop::Source *>(context)->signal(); }

bool parseIpv4(const std::string &s, InetHost &host)
{
    unsigned a, b, c, d;
    char rest;
    if (std::sscanf(s.c_str(), "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &rest) != 4 || (a | b | c | d) > 255)
        return false;
    host = a << 24 | b << 16 | c << 8 | d;
    return true;
}

std::string reasonString(OTReason r)
{
    // The reason of a disconnect is a BSD errno, positive or as an OT error.
    switch (r < 0 ? OTResult(kEPERMErr) - r + 1 : r) {
    case 54: return "Connection reset by peer";
    case 60: return "Connection timed out";
    case 61: return "Connection refused";
    case 50: case 51: return "Network is unreachable";
    case 64: case 65: return "No route to host";
    default: return std::format("Connection failed ({})", long(r));
    }
}

std::string dotted(InetHost h) { return std::format("{}.{}.{}.{}", h >> 24, h >> 16 & 255, h >> 8 & 255, h & 255); }

// `bytes` is part of the option: the IP multicast ones are a single byte and refuse anything longer.
void setOption(EndpointRef ep, OTXTILevel level, OTXTIName name, const void *value, size_t bytes)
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
    if (const OSStatus e = OTOptionManagement(ep, &m, &m); e != noErr)
        logWarning("loom: network option {}/{}: error {}", long(level), long(name), long(e));
}

} // namespace

// ---- TcpClient -----------------------------------------------------------------------------------

TcpClient::TcpClient(Loop &loop) : m_loop(loop), m_timeout(loop)
{
    m_timeout.setSingleShot(true);
    m_timeout.setCallback([this] {
        if (m_closing)
            finishClose();
        else if (m_state == State::Connecting || m_state == State::HostLookup)
            connectFailed("Network operation timed out");
    });
}

TcpClient::~TcpClient()
{
    m_life.reset();
    drop();
}

// The endpoint first: once it is closed its notifier is never called again, so the source may go.
void TcpClient::drop()
{
    if (m_ep) {
        OTRemoveNotifier(m_ep);
        OTCloseProvider(m_ep);
        m_ep = nullptr;
    }
    m_source.reset();
    m_out.clear();
    m_outPos = 0;
    m_in.clear();
    m_inPos = 0;
    m_ended.clear();
    m_paused = false;
}

void TcpClient::abort()
{
    m_timeout.stop();
    m_closing = false;
    m_candidates.clear();
    drop();
    m_state = State::Closed;
}

void TcpClient::connectToHost(const std::string &host, uint16_t port, int timeoutMs)
{
    abort();
    m_port = port;
    m_error.clear();
    if (timeoutMs > 0)
        m_timeout.start(timeoutMs);
    if (isIpv4Literal(host)) {
        m_candidates.push_back(host);
        m_state = State::Connecting;
        m_loop.invokeLater([this] { tryNext(); }, m_life.guard());
        return;
    }
    m_state = State::HostLookup;
    resolveHost(
        host, true,
        [this](std::vector<std::string> addrs, std::string error) {
            if (m_state != State::HostLookup)
                return;
            if (addrs.empty()) {
                connectFailed(error.empty() ? "Host not found" : error);
                return;
            }
            m_candidates = std::move(addrs);
            m_state = State::Connecting;
            tryNext();
        },
        m_life.guard(), m_loop);
}

void TcpClient::tryNext()
{
    if (m_state != State::Connecting)
        return;
    while (!m_candidates.empty()) {
        const std::string addr = m_candidates.front();
        m_candidates.erase(m_candidates.begin());
        InetHost host;
        if (!parseIpv4(addr, host))
            continue;
        drop();
        OSStatus e = openTransport();
        if (e == noErr)
            m_ep = OTOpenEndpointInContext(OTCreateConfiguration(kTCPName), 0, nullptr, &e, nullptr);
        if (e != noErr || !m_ep) {
            m_ep = nullptr;
            m_error = std::format("Open Transport error {}", long(e));
            continue;
        }
        OTSetSynchronous(m_ep);
        OTSetBlocking(m_ep);   // these two only touch this Mac
        if (m_noDelay) {
            const UInt32 on = T_YES;
            setOption(m_ep, INET_TCP, TCP_NODELAY, &on, sizeof on);
        }
        if (m_keepAlive) {
            const UInt32 v[2] = {T_YES, 120};   // t_kpalive: on, minutes
            setOption(m_ep, INET_TCP, TCP_KEEPALIVE, v, sizeof v);
        }
        e = OTBind(m_ep, nullptr, nullptr);
        if (e != noErr) {
            m_error = std::format("Open Transport error {}", long(e));
            continue;
        }
        m_source = std::make_unique<Loop::Source>([this] { onEvent(); }, m_loop);
        static const OTNotifyUPP upp = NewOTNotifyUPP(notify);
        OTInstallNotifier(m_ep, upp, m_source.get());
        OTSetNonBlocking(m_ep);
        OTSetAsynchronous(m_ep);   // or OTConnect waits for the other side, non-blocking or not
        InetAddress to;
        OTInitInetAddress(&to, m_port, host);
        TCall call{};
        call.addr.buf = reinterpret_cast<UInt8 *>(&to);
        call.addr.len = sizeof to;
        m_peer = addr;
        e = OTConnect(m_ep, &call, nullptr);
        if (e == noErr || e == kOTNoDataErr || e == kOTLookErr) {
            if (e != kOTNoDataErr)
                m_source->signal();
            return;
        }
        m_error = std::format("Open Transport error {}", long(e));
    }
    connectFailed(m_error.empty() ? "Connection refused" : m_error);
}

void TcpClient::connectFailed(const std::string &error)
{
    m_timeout.stop();
    m_candidates.clear();
    drop();
    m_state = State::Closed;
    m_error = error;
    if (onError) {
        const auto cb = onError;
        cb(error);
    }
}

void TcpClient::established()
{
    m_timeout.stop();
    m_state = State::Connected;
    if (onConnected) {
        const auto cb = onConnected;
        cb();
    }
}

void TcpClient::onEvent()
{
    const Guard g = m_life.guard();
    // The rest of the last read first; a disconnect waits in Open Transport until it is asked for.
    if (m_ep && !deliver()) {
        if (g && isConnected())
            flush();
        return;
    }
    // Events are told once, so take them until nothing is left.
    while (g && m_ep) {
        // A connect that OTConnect finished by itself (or that was taken with another call) leaves no event.
        if (m_state == State::Connecting && OTGetEndpointState(m_ep) == T_DATAXFER) {
            established();
            continue;
        }
        switch (const OTResult ev = OTLook(m_ep)) {
        case T_CONNECT: {
            const OSStatus e = OTRcvConnect(m_ep, nullptr);
            if (e == kOTLookErr)
                continue;   // refused meanwhile
            if (e != noErr) {
                connectFailed(std::format("Open Transport error {}", long(e)));
                return;
            }
            established();
            continue;
        }
        case T_DISCONNECT: {
            TDiscon why{};
            OTRcvDisconnect(m_ep, &why);
            const std::string text = reasonString(why.reason);
            if (m_state == State::Connecting) {
                m_error = text;
                tryNext();
            } else if (m_closing) {
                finishClose();
            } else {
                fail(text);
            }
            return;
        }
        case T_ORDREL:
        case T_DATA:
        case T_EXDATA:
            receive();
            if (g && isConnected())
                flush();   // "you may send again" can come with the data and is told only once
            return;
        case T_GODATA:
            break;
        default:
            if (ev < 0 && ev != kOTNoDataErr && ev != kOTStateChangeErr) {
                fail(std::format("Open Transport error {}", long(ev)));
                return;
            }
            break;
        }
        break;
    }
    if (g && isConnected()) {
        flush();
        if (g && isConnected())
            receive();   // OTLook forgets data that was announced while we were busy
    }
}

// Hands over what was read, for one turn at most, and then that nothing more comes. False: some is left (we are called
// again), or the connection is gone.
bool TcpClient::deliver()
{
    const Guard g = m_life.guard();
    const uint64_t until = Loop::nowUsec() + kTurnUsec;
    while (m_inPos < m_in.size() && !m_paused) {
        const Bytes part = m_in.substr(m_inPos, kPart);
        m_inPos += part.size();
        if (m_inPos == m_in.size()) {
            m_in.clear();
            m_inPos = 0;
        }
        if (onData && !m_closing) {
            const auto cb = onData;
            cb(part);
            if (!g || !m_ep)
                return false;
        }
        if (m_inPos < m_in.size() && !m_paused && Loop::nowUsec() >= until) {
            m_source->signal();
            return false;
        }
    }
    if (m_paused)
        return false;
    if (m_ended.empty())
        return true;
    if (m_closing)
        finishClose();
    else
        fail(std::string(m_ended));
    return false;
}

void TcpClient::receive()
{
    Bytes &chunk = m_in;   // empty: deliver() came first
    bool more = false, ended = false;
    std::string error;
    static char block[kReadBlock];
    for (;;) {
        OTFlags flags = 0;
        const OTResult n = OTRcv(m_ep, block, sizeof block, &flags);
        if (n > 0) {
            chunk.append(block, size_t(n));
            if (chunk.size() < kReadPerTurn)
                continue;
            more = true;
        } else if (n == kOTLookErr) {
            const OTResult ev = OTLook(m_ep);
            if (ev == T_ORDREL) {
                OTRcvOrderlyDisconnect(m_ep);
                ended = true;
            } else if (ev == T_DISCONNECT) {
                TDiscon why{};
                OTRcvDisconnect(m_ep, &why);
                error = reasonString(why.reason);
            } else if (ev == T_GODATA) {
                more = true;
            }
        } else if (n < 0 && n != kOTNoDataErr) {
            error = std::format("Open Transport error {}", long(n));
        }
        break;
    }
    m_ended = ended ? "The remote host closed the connection" : error;
    if (deliver() && more)
        m_source->signal();
}

bool TcpClient::write(std::string_view data)
{
    if (!isConnected() || m_closing)
        return false;
    if (data.empty())
        return true;
    if (m_outPos > 0 && m_outPos >= m_out.size() / 2) {
        m_out.erase(0, m_outPos);
        m_outPos = 0;
    }
    m_out.append(data);
    flush();
    return true;
}

void TcpClient::finishWriting()
{
    if (isConnected())
        OTSndOrderlyDisconnect(m_ep);
}

void TcpClient::setReading(bool on)
{
    if (std::exchange(m_paused, !on) && on && m_source)
        m_source->signal();
}

void TcpClient::flush()
{
    const bool had = m_outPos < m_out.size();
    while (m_ep && m_outPos < m_out.size()) {
        const OTResult n = OTSnd(m_ep, m_out.data() + m_outPos, m_out.size() - m_outPos, 0);
        if (n == kOTFlowErr)
            return;   // T_GODATA says when to go on
        if (n == kOTLookErr) {   // something to take first (data, a disconnect): the loop does, then flushes again
            m_source->signal();
            return;
        }
        if (n < 0) {
            const std::string err = std::format("Open Transport error {}", long(n));
            m_loop.invokeLater([this, err] { if (m_ep) fail(err); }, m_life.guard());
            break;
        }
        m_outPos += size_t(n);
    }
    m_out.clear();
    m_outPos = 0;
    if (m_closing && m_ep && !m_timeout.isActive()) {
        OTSndOrderlyDisconnect(m_ep);
        m_timeout.start(2000);   // for the other side to close too; closing the endpoint at once would drop what was sent
    }
    if (had && m_ep && onWritten) {
        const auto cb = onWritten;
        cb();
    }
}

void TcpClient::close()
{
    if (!isConnected() || m_closing)
        return;
    m_closing = true;
    flush();
}

void TcpClient::finishClose()
{
    m_timeout.stop();
    m_closing = false;
    drop();
    m_state = State::Closed;
    if (onDisconnected) {
        const auto cb = onDisconnected;
        cb();
    }
}

void TcpClient::fail(const std::string &error)
{
    const bool wasConnected = isConnected();
    m_timeout.stop();
    m_closing = false;
    m_error = error;
    drop();
    m_state = State::Closed;
    const Guard g = m_life.guard();
    if (onError) {
        const auto cb = onError;
        cb(error);
    }
    if (g && wasConnected && onDisconnected) {
        const auto cb = onDisconnected;
        cb();
    }
}

// ---- UdpSocket -----------------------------------------------------------------------------------

UdpSocket::~UdpSocket()
{
    m_life.reset();
    close();
}

void UdpSocket::close()
{
    if (m_ep) {
        OTRemoveNotifier(m_ep);
        OTCloseProvider(m_ep);
        m_ep = nullptr;
    }
    m_source.reset();
    m_port = 0;
}

bool UdpSocket::bind(uint16_t port)
{
    close();
    OSStatus e = openTransport();
    if (e == noErr)
        m_ep = OTOpenEndpointInContext(OTCreateConfiguration(kUDPName), 0, nullptr, &e, nullptr);
    if (e != noErr || !m_ep) {
        m_ep = nullptr;
        logWarning("loom: UDP: Open Transport error {}", long(e));
        return false;
    }
    OTSetSynchronous(m_ep);
    OTSetBlocking(m_ep);
    const UInt32 on = T_YES;
    setOption(m_ep, INET_IP, IP_REUSEADDR, &on, sizeof on);
    setOption(m_ep, INET_IP, IP_BROADCAST, &on, sizeof on);
    InetAddress want, got{};
    OTInitInetAddress(&want, port, kOTAnyInetAddress);
    TBind req{}, ret{};
    req.addr.buf = reinterpret_cast<UInt8 *>(&want);
    req.addr.len = sizeof want;
    ret.addr.buf = reinterpret_cast<UInt8 *>(&got);
    ret.addr.maxlen = sizeof got;
    e = OTBind(m_ep, &req, &ret);
    if (e != noErr || (port && got.fPort != port)) {
        logWarning("loom: UDP port {}: Open Transport error {}", port, long(e));
        close();
        return false;
    }
    m_port = got.fPort;
    m_source = std::make_unique<Loop::Source>([this] { receive(); }, m_loop);
    static const OTNotifyUPP upp = NewOTNotifyUPP(notify);
    OTInstallNotifier(m_ep, upp, m_source.get());
    OTSetNonBlocking(m_ep);
    return true;
}

void UdpSocket::setMulticastTtl(int ttl)
{
    if (!m_ep)
        return;
    const auto v = UInt8(ttl);
    setOption(m_ep, INET_IP, IP_MULTICAST_TTL, &v, sizeof v);
}

bool UdpSocket::writeDatagram(std::string_view data, const std::string &ipv4, uint16_t port)
{
    InetHost host;
    if (!m_ep || !parseIpv4(ipv4, host))
        return false;
    InetAddress to;
    OTInitInetAddress(&to, port, host);
    TUnitData u{};
    u.addr.buf = reinterpret_cast<UInt8 *>(&to);
    u.addr.len = sizeof to;
    u.udata.buf = reinterpret_cast<UInt8 *>(const_cast<char *>(data.data()));
    u.udata.len = data.size();
    OSStatus e = OTSndUData(m_ep, &u);
    if (e == kOTLookErr) {   // an earlier datagram's error waits to be read
        OTRcvUDErr(m_ep, nullptr);
        e = OTSndUData(m_ep, &u);
    }
    return e == noErr;
}

void UdpSocket::receive()
{
    const Guard g = m_life.guard();
    static UInt8 packet[65536];
    while (g && m_ep) {
        InetAddress from{};
        TUnitData u{};
        u.addr.buf = reinterpret_cast<UInt8 *>(&from);
        u.addr.maxlen = sizeof from;
        u.udata.buf = packet;
        u.udata.maxlen = sizeof packet;
        OTFlags flags = 0;
        const OSStatus e = OTRcvUData(m_ep, &u, &flags);
        if (e == kOTLookErr && OTLook(m_ep) == T_UDERR) {
            OTRcvUDErr(m_ep, nullptr);
            continue;
        }
        if (e != noErr) {
            if (e != kOTNoDataErr && e != kOTLookErr)
                close();   // taken away with TCP/IP; the next question opens another one
            return;
        }
        if (onDatagram) {
            const auto cb = onDatagram;
            cb(Bytes(reinterpret_cast<const char *>(packet), u.udata.len), dotted(from.fHost), from.fPort);
        }
    }
}

// ---- names and interfaces ------------------------------------------------------------------------

long startOpenTransport() { return openTransport(); }

Signal<> &networkReloaded()
{
    static auto *signal = new Signal<>;
    return *signal;
}

bool isIpv4Literal(const std::string &host)
{
    InetHost h;
    return parseIpv4(host, h);
}

std::vector<std::string> ipv4BroadcastAddresses()
{
    std::vector<std::string> out;
    if (openTransport() != noErr)
        return out;
    InetInterfaceInfo info;
    for (SInt32 i = 0; OTInetGetInterfaceInfo(&info, i) == noErr; ++i) {
        // Computed: the field for it is 0 on some set-ups.
        const InetHost b = info.fBroadcastAddr ? info.fBroadcastAddr : info.fAddress | ~info.fNetmask;
        if (info.fAddress && info.fNetmask)
            out.push_back(dotted(b));
    }
    return out;
}

namespace {

// One name lookup: open the resolver, ask, close it. Owns itself until the answer is out.
struct Lookup {
    std::string name;
    std::function<void(std::vector<std::string>, std::string)> cb;
    Guard guard;
    bool guarded = false;
    InetSvcRef svc = nullptr;
    InetHostInfo info{};
    volatile OTEventCode event = 0;
    volatile OTResult result = noErr;
    void *volatile cookie = nullptr;
    std::unique_ptr<Loop::Source> source;

    static pascal void notify(void *context, OTEventCode code, OTResult result, void *cookie)
    {
        auto *l = static_cast<Lookup *>(context);
        if (code != T_OPENCOMPLETE && code != T_DNRSTRINGTOADDRCOMPLETE)
            return;
        l->result = result;
        l->cookie = cookie;
        l->event = code;
        l->source->signal();
    }

    void step()
    {
        if (event == T_OPENCOMPLETE && result == noErr) {
            svc = static_cast<InetSvcRef>(cookie);
            event = 0;
            const OSStatus e = OTInetStringToAddress(svc, name.data(), &info);
            if (e != noErr)
                finish(e);
            return;
        }
        finish(result);
    }

    void finish(OSStatus e)
    {
        std::vector<std::string> addrs;
        for (int i = 0; e == noErr && i < kMaxHostAddrs && info.addrs[i]; ++i)
            addrs.push_back(dotted(info.addrs[i]));
        if (svc)
            OTCloseProvider(svc);
        const auto done = std::move(cb);
        const bool call = !(guarded && !guard);
        const std::string error = addrs.empty() ? "Host not found" : "";
        delete this;   // from its own source's callback: allowed
        if (call)
            done(std::move(addrs), error);
    }
};

} // namespace

void resolveHost(const std::string &host, bool, std::function<void(std::vector<std::string>, std::string)> cb, Guard guard, Loop &loop)
{
    if (isIpv4Literal(host) || openTransport() != noErr) {
        loop.invokeLater([host, cb = std::move(cb)] {
            if (isIpv4Literal(host))
                cb({host}, {});
            else
                cb({}, "Host not found");
        }, std::move(guard));
        return;
    }
    auto *l = new Lookup;
    l->name = host;
    l->cb = std::move(cb);
    l->guarded = guard.isSet();
    l->guard = std::move(guard);
    l->source = std::make_unique<Loop::Source>([l] { l->step(); }, loop);
    static const OTNotifyUPP upp = NewOTNotifyUPP(Lookup::notify);
    const OSStatus e = OTAsyncOpenInternetServicesInContext(kDefaultInternetServicesPath, 0, upp, l, nullptr);
    if (e != noErr) {
        l->result = e;
        l->event = T_OPENCOMPLETE;
        l->source->signal();
    }
}

} // namespace loom::base
