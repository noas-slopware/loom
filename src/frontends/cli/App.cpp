#include "base/ApiLevel.h"
#include "App.h"
#include "Arc.h"

#include "base/Strings.h"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace loom::cli {

App::App(Options opts)
    : o(std::move(opts))
    , loop(base::Loop::instance())
    , ipc(loop)
    , store(ipc)
    , m_timeout(loop)
    , m_msgTimer(loop)
{
    const char *noColor = std::getenv("NO_COLOR");
    const char *term = std::getenv("TERM");
    if (o.color == 1)
        color = true;
    else if (o.color == 0 || (noColor && *noColor) || o.json)
        color = false;
    else
        color = isatty(STDOUT_FILENO) && !(term && std::string(term) == "dumb");
    const std::string ct = base::toLowerAscii(base::envString("COLORTERM"));
    truecolor = ct == "truecolor" || ct == "24bit";
    m_timeout.setSingleShot(true);
    m_msgTimer.setSingleShot(true);
    m_msgTimer.setCallback([this] {
        auto cb = std::exchange(m_msgCb, nullptr);
        if (cb)
            cb({});
    });
    store.event.connect([this](const std::string &ev, const Json &msg) {
        if (ev == "message" && m_msgCb) {
            m_msgTimer.stop();
            auto cb = std::exchange(m_msgCb, nullptr);
            cb(base::jstr(msg, "text"));
        }
    });
}

int App::run(const std::string &subscribe, std::function<void()> ready)
{
    client2::ConnectOptions co;
    co.kind = arcMode() ? backend::Kind::Arcd : backend::Kind::Loomd;
    co.socketName = o.socket;
    co.clientName = "loom-cli";
    co.role = "cli";
    co.subscribe = subscribe;
    co.spawn = !o.noSpawn;
    co.connectTimeoutMs = o.timeoutMs;
    const bool full = subscribe == "full";
    ipc.onEvent = [this, full, ready](const std::string &ev, const Json &msg) {
        if (rawEvent)
            rawEvent(ev, msg);
        // A loomd older than this loom (base/ApiLevel.h): one line on stderr, the command still runs.
        if (ev == "hello" && ipc.daemonApiLevel() < loom::kApiLevel)
            std::fprintf(stderr, "loom: warning: %s (loomd API level %d, this loom needs %d)\n", loom::kOutdatedDaemonText,
                         ipc.daemonApiLevel(), loom::kApiLevel);
        store.handle(ev, msg);
        if (m_started || m_finishing)
            return;
        if ((!full && ev == "hello") || (full && ev == "snapshot")) {
            m_started = true;
            m_timeout.stop();
            ready();
        }
    };
    ipc.onConnection = [this, full](bool up) {
        if (up && full && !m_started)
            armTimeout(o.timeoutMs, "the state snapshot");
    };
    ipc.onFailure = [this](const std::string &why) {
        if (m_finishing)
            return;
        std::fprintf(stderr, "loom: %s\n", why.c_str());
        m_finishing = true;
        loop.quit(Unreachable);
    };
    ipc.onRefused = [this](const std::string &method, const Json &why) {   // arcd only
        const std::string w = base::jstr(why);
        fail(Failed, w == "notInArc" ? "Roon ARC can't do that (" + method + ")." : w.empty() ? "arcd refused " + method + "." : w);
    };
    ipc.start(co);
    return loop.run();
}

void App::done(int code)
{
    if (m_finishing)
        return;
    m_finishing = true;
    m_code = code;
    m_timeout.stop();
    std::fflush(stdout);
    ipc.finish([this, code] { loop.quit(code); });
}

void App::fail(int code, const std::string &message)
{
    if (!message.empty())
        std::fprintf(stderr, "loom: %s\n", message.c_str());
    done(code);
}

void App::armTimeout(int ms, const std::string &what)
{
    m_timeout.setCallback([this, what] { fail(TimedOut, "timed out waiting for " + forMode(what)); });
    m_timeout.start(ms);
}

void App::disarmTimeout()
{
    m_timeout.stop();
}

void App::out(const std::string &line)
{
    std::fwrite(line.data(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void App::printJson(const Json &v)
{
    out(base::dumpJson(v, isatty(STDOUT_FILENO) ? 2 : -1));
}

std::string App::sgr(const char *codes, const std::string &text) const
{
    if (!color || text.empty())
        return text;
    return std::string("\x1b[") + codes + "m" + text + "\x1b[0m";
}

std::string App::rgb(uint32_t hex, const std::string &text) const
{
    if (!color)
        return text;
    const int r = int(hex >> 16 & 0xff), g = int(hex >> 8 & 0xff), b = int(hex & 0xff);
    char buf[48];
    if (truecolor) {
        std::snprintf(buf, sizeof buf, "38;2;%d;%d;%d", r, g, b);
    } else {
        auto q = [](int v) { return v < 48 ? 0 : v < 115 ? 1 : (v - 35) / 40; };
        std::snprintf(buf, sizeof buf, "38;5;%d", 16 + 36 * q(r) + 6 * q(g) + q(b));
    }
    return sgr(buf, text);
}

uint32_t toneColor(const std::string &tone)
{
    if (tone == "purple")
        return 0x9D88EE;
    if (tone == "blue")
        return 0x5D9CE1;
    if (tone == "green")
        return 0x57C6B9;
    if (tone == "yellow")
        return 0xE6BB72;
    if (tone == "red")
        return 0xE02954;
    return 0x8E8E93;
}

std::string App::toneDot(const std::string &tone) const
{
    return rgb(toneColor(tone), "●");
}

const Json &App::targetZone(std::string *error)
{
    static const Json none;
    if (!o.zone.empty())
        return store.findZone(o.zone, error);
    const Json &z = store.currentZone();
    if (z.is_null() && error)
        *error = base::jget(store.props(), "zones").empty() ? forMode("no zones (is loomd connected to a Roon Core?)") : forMode("no zone selected (loom zone use NAME)");
    return z.is_null() ? none : z;
}

bool App::targetsCurrentZone(const Json &zone) const
{
    return base::jstr(zone, "id") == store.propStr("currentZoneId");
}

void App::awaitMessage(int ms, std::function<void(const std::string &)> cb)
{
    m_msgCb = std::move(cb);
    m_msgTimer.start(ms);
}

std::string playMode(const Options &o)
{
    for (const char *m : {"now", "next", "queue", "shuffle", "radio"})
        if (o.flag(m))
            return m;
    return o.value("mode", "now");
}

} // namespace loom::cli
