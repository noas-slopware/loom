#include "../JobSocket.h"

#include "../Loop.h"
#include "../Socket.h"
#include "Job.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace loom::base {

namespace {
constexpr int kQuietMs = 120000;
constexpr size_t kEnough = 128 * 1024;   // received and not asked for yet: the other side waits
constexpr size_t kPart = 32 * 1024;      // of what is sent
}

struct JobSocket::State {
    TcpClient tcp;
    os9::JobGate gate;
    Timer quiet;
    Bytes in;
    size_t pos = 0;
    bool up = false, ended = false, broken = false;

    State()
    {
        quiet.setSingleShot(true);
        quiet.setCallback([this] { end(true); });
        tcp.setNoDelay(true);
        tcp.onConnected = [this] { up = true; gate.open(); };
        tcp.onWritten = [this] { gate.open(); };
        tcp.onData = [this](const Bytes &d) {
            in += d;
            if (in.size() - pos >= kEnough)
                tcp.setReading(false);
            gate.open();
        };
        tcp.onError = [this](const std::string &e) { end(e != "The remote host closed the connection"); };
        tcp.onDisconnected = [this] { end(false); };
    }
    void end(bool badly)
    {
        broken |= badly;
        ended = true;
        gate.open();
    }
    template <typename F>
    bool waitFor(F ready)
    {
        quiet.start(kQuietMs);
        while (!ready() && !ended && gate.wait()) { }
        quiet.stop();
        return ready();
    }
};

JobSocket::JobSocket() : m(std::make_unique<State>()) {}
JobSocket::~JobSocket() = default;

bool JobSocket::connect(const std::string &host, const std::string &port)
{
    m->tcp.connectToHost(host, uint16_t(std::atoi(port.c_str())));
    return m->waitFor([this] { return m->up; });
}

bool JobSocket::send(std::string_view data)
{
    while (!data.empty()) {
        if (m->ended || !m->tcp.write(data.substr(0, kPart)))
            return false;
        data.remove_prefix(std::min(data.size(), kPart));
        if (!m->waitFor([this] { return m->tcp.isConnected() && m->tcp.bytesToWrite() == 0; }))
            return false;
    }
    return true;
}

void JobSocket::finishSending() { m->tcp.finishWriting(); }

long JobSocket::receive(char *to, size_t max)
{
    State &s = *m;
    if (!s.waitFor([&s] { return s.pos < s.in.size(); }))
        return s.ended && !s.broken ? 0 : -1;
    const size_t n = std::min(max, s.in.size() - s.pos);
    std::memcpy(to, s.in.data() + s.pos, n);
    s.pos += n;
    if (s.pos == s.in.size()) {
        s.in.clear();
        s.pos = 0;
        s.tcp.setReading(true);
    }
    return long(n);
}

} // namespace loom::base
