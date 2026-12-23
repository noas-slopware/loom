#include "Ipc.h"

#include "base/Paths.h"
#include "base/PeerExe.h"
#include "base/System.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <sys/wait.h>
#include <unistd.h>

namespace loom::client2 {

std::string socketPath(const std::string &name)
{
    return !name.empty() && name.front() == '/' ? name : "/tmp/" + name;
}

std::string findDaemonBinary(backend::Kind kind)
{
    const std::string name = backend::daemonName(kind);
    if (const char *env = std::getenv(kind == backend::Kind::Arcd ? "ARC_DAEMON_BINARY" : "LOOM_DAEMON_BINARY"); env && *env)
        return env;
    std::vector<std::string> candidates;
    const std::string home = base::paths::home();
    if (!home.empty())
        candidates.push_back(home + "/.local/bin/" + name);
    candidates.push_back("/usr/local/bin/" + name);
    candidates.push_back("/usr/bin/" + name);
    for (const auto &c : candidates)
        if (access(c.c_str(), X_OK) == 0)
            return c;
    const std::string onPath = base::findExecutable(name);
    return onPath.empty() ? name : onPath;
}

bool spawnDaemon(const std::string &binary, const std::string &socketName, bool passSocket, bool replace)
{
    std::vector<std::string> args{binary};
    if (passSocket) {
        args.push_back("--socket");
        args.push_back(socketName);
    }
    if (replace)
        args.push_back("--replace");
    std::vector<char *> argv;
    for (auto &a : args)
        argv.push_back(a.data());
    argv.push_back(nullptr);

    // Exec errors come back through a CLOEXEC pipe: nothing read = exec worked.
    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) < 0)
        return false;
    const pid_t child = fork();
    if (child < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return false;
    }
    if (child == 0) {
        // First child: new session, fork the daemon, exit so the daemon is re-parented and never
        // becomes our zombie.
        close(pfd[0]);
        setsid();
        const pid_t grand = fork();
        if (grand != 0)
            _exit(grand < 0 ? 127 : 0);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        for (int s = 1; s < NSIG; ++s)
            if (s != SIGKILL && s != SIGSTOP)
                signal(s, SIG_DFL);
        const int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, 0);
            dup2(devnull, 1);
            dup2(devnull, 2);
            if (devnull > 2)
                close(devnull);
        }
        if (chdir("/") < 0) {
        }
        execvp(argv[0], argv.data());
        const int err = errno;
        if (write(pfd[1], &err, sizeof err) < 0) {
        }
        _exit(127);
    }
    close(pfd[1]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    int err = 0;
    ssize_t n;
    while ((n = read(pfd[0], &err, sizeof err)) < 0 && errno == EINTR) {
    }
    close(pfd[0]);
    if (n == ssize_t(sizeof err))
        return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

IpcClient::IpcClient(base::Loop &loop)
    : m_loop(loop)
    , m_retry(loop)
    , m_deadline(loop)
{
    m_retry.setSingleShot(true);
    m_retry.setCallback([this] { tryConnect(); });
    m_deadline.setSingleShot(true);
    m_deadline.setCallback([this] {
        if (connected())
            return;
        if (m_opts.reconnect) {
            // Keep waiting, without retrying on a timer: the socket appearing (inotify) wakes us.
            m_retry.stop();
            if (m_inotify < 0)
                m_retry.start(5000);   // no inotify: a slow retry is all there is
            if (onFailure)
                onFailure(std::string(daemon()) + " is not answering on " + m_path + " (waiting for it)");
            return;
        }
        fail(m_spawned ? std::string("started ") + daemon() + ", but it did not open " + m_path + " in time"
                       : std::string("cannot connect to ") + daemon() + " at " + m_path);
    });
}

IpcClient::~IpcClient()
{
    m_life.reset();
    stop();
}

void IpcClient::start(ConnectOptions opts)
{
    m_opts = std::move(opts);
    m_path = m_opts.socketName.empty() ? backend::defaultSocket(m_opts.kind) : socketPath(m_opts.socketName);
    m_features = backend::expectedFeatures(m_opts.kind);
    m_wrongDaemon = false;
    m_started = true;
    m_spawned = false;
    m_finishing = false;
    m_deadline.start(m_opts.connectTimeoutMs);
    tryConnect();
}

void IpcClient::stop()
{
    m_started = false;
    disarmWait();
    m_retry.stop();
    m_deadline.stop();
    if (m_conn) {
        m_conn->onData = nullptr;
        m_conn->onError = nullptr;
        m_conn->onDisconnected = nullptr;
        m_conn->abort();
        m_loop.deleteLater(std::move(m_conn));
    }
    m_ready = false;
    failRequests();
}

bool IpcClient::feature(const std::string &name) const
{
    for (const auto &[f, there] : m_features)
        if (f == name)
            return there;
    return false;
}

void IpcClient::armWait()
{
    if (m_inotify >= 0)
        return;
    m_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_inotify < 0)
        return;
    const std::string dir = base::dirName(m_path);
    if (inotify_add_watch(m_inotify, dir.c_str(), IN_CREATE | IN_MOVED_TO | IN_ATTRIB) < 0) {
        close(m_inotify);
        m_inotify = -1;
        return;
    }
    const std::string want = m_path.substr(m_path.rfind('/') + 1);
    m_inotifyWatch = std::make_unique<base::IoWatch>(m_inotify, EPOLLIN, [this, want](uint32_t) {
        alignas(inotify_event) char buf[4096];
        bool hit = false;
        for (;;) {
            const ssize_t n = read(m_inotify, buf, sizeof buf);
            if (n <= 0)
                break;
            for (ssize_t off = 0; off < n;) {
                const auto *ev = reinterpret_cast<const inotify_event *>(buf + off);
                if (ev->len && want == ev->name)
                    hit = true;
                off += ssize_t(sizeof(inotify_event) + ev->len);
            }
        }
        if (hit)
            m_loop.invokeLater([this] {
                // A fresh window of retries: the socket may be bound a moment before listen().
                if (!m_deadline.isActive())
                    m_deadline.start(m_opts.connectTimeoutMs);
                tryConnect();
            }, m_life.guard());
    }, m_loop);
}

void IpcClient::disarmWait()
{
    m_inotifyWatch.reset();
    if (m_inotify >= 0)
        close(m_inotify);
    m_inotify = -1;
}

void IpcClient::tryConnect()
{
    if (!m_started || connected())
        return;
    auto conn = std::make_unique<base::UnixConnection>(m_loop);
    if (!conn->connectToPath(m_path)) {
        if (m_opts.spawn && !m_spawned) {
            m_spawned = true;
            const std::string bin = m_opts.daemonBinary.empty() ? findDaemonBinary(m_opts.kind) : m_opts.daemonBinary;
            if (!spawnDaemon(bin, m_path, !isDefaultSocket() || !m_opts.socketName.empty())) {
                fail(std::string(daemon()) + " is not running and " + bin + " could not be started");
                return;
            }
        }
        if (!m_opts.spawn && !m_opts.reconnect) {
            fail(std::string(daemon()) + " is not running (no socket at " + m_path + ")");
            return;
        }
        armWait();
        // The socket file can exist a moment before loomd listens: retry on a timer, but only
        // within the connect window. After it, only the socket appearing (inotify) tries again.
        if (m_deadline.isActive())
            m_retry.start(m_spawned ? 250 : 1000);
        else if (m_inotify < 0)
            m_retry.start(5000);
        return;
    }
    m_conn = std::move(conn);
    onConnected();
}

void IpcClient::onConnected()
{
    disarmWait();
    m_retry.stop();
    m_buf.clear();
    m_ready = false;
    m_conn->onData = [this](const base::Bytes &b) { onData(b); };
    m_conn->onError = [](const std::string &) {};
    m_conn->onDisconnected = [this] { onDropped(std::string(daemon()) + " closed the connection"); };
    send(Json{{"v", 1}, {"cmd", "hello"}, {"client", m_opts.clientName}, {"role", m_opts.role}, {"subscribe", m_opts.subscribe}});
}

void IpcClient::onData(const std::string &chunk)
{
    const base::Guard g = m_life.guard();
    m_buf.append(chunk);
    size_t start = 0;
    for (;;) {
        const size_t nl = m_buf.find('\n', start);
        if (nl == std::string::npos)
            break;
        std::string_view line(m_buf.data() + start, nl - start);
        start = nl + 1;
        if (line.empty())
            continue;
        bool ok = false;
        Json msg = base::parseJson(line, &ok);
        if (!ok || !msg.is_object())
            continue;
        const std::string ev = base::jstr(msg, "event");
        if (ev == "hello") {
            // Before anything else: the other mode's daemon is left alone, never replaced or stopped (docs/arc-ipc.md).
            if (!backend::matches(m_opts.kind, base::jstr(msg, "backend"))) {
                m_wrongDaemon = true;
                stop();
                fail(backend::wrongDaemonText(m_opts.kind));
                return;
            }
            if (const Json &list = base::jget(msg, "features"); list.is_array()) {
                std::vector<std::string> names;
                for (const Json &f : list)
                    names.push_back(base::jstr(f));
                m_features = backend::features(&names);
            } else {
                m_features = backend::features(nullptr);
            }
            m_ready = true;
            m_deadline.stop();
            m_daemonVersion = base::jstr(msg, "version");
            // A long-lived frontend (it reconnects) that may start loomd replaces one whose program was upgraded on disk
            // (base/PeerExe.h): `loomd --replace` stops it and takes over, and this client reconnects to the new one.
            if (m_opts.reconnect && m_opts.spawn && m_opts.socketName.empty() && m_conn
                && base::peerExecutableReplaced(m_conn->fd())) {
                const std::string bin = m_opts.daemonBinary.empty() ? findDaemonBinary(m_opts.kind) : m_opts.daemonBinary;
                spawnDaemon(bin, m_path, false, true);
            }
            m_daemonApiLevel = msg.contains("apiLevel") ? base::jint(msg.at("apiLevel")) : 1;
            if (onEvent)
                onEvent(ev, msg);
            if (!g)
                return;
            if (onConnection)
                onConnection(true);
        } else if (ev == "result" && m_requests.count(base::jint(msg, "id"))) {
            const auto it = m_requests.find(base::jint(msg, "id"));
            const Request r = std::move(it->second);
            m_requests.erase(it);
            const bool good = base::jbool(msg, "ok");
            const Json &value = base::jget(msg, good ? "result" : "error");
            if (r.done)
                r.done(good, value);
            else if (!good && onRefused)
                onRefused(r.method, value);
        } else if (!ev.empty() && onEvent) {
            onEvent(ev, msg);
        }
        if (!g || !m_conn)
            return;
    }
    m_buf.erase(0, start);
}

void IpcClient::onDropped(const std::string &why)
{
    const bool wasReady = m_ready;
    m_ready = false;
    if (m_conn) {
        m_conn->onData = nullptr;
        m_conn->onDisconnected = nullptr;
        m_loop.deleteLater(std::move(m_conn));
    }
    if (m_finishing)
        return;
    const base::Guard g = m_life.guard();
    failRequests();
    if (!g)
        return;
    if (wasReady && onConnection)
        onConnection(false);
    if (!g)
        return;
    if (m_opts.reconnect && m_started) {
        m_spawned = false;   // a crashed loomd may be started again
        m_deadline.start(m_opts.connectTimeoutMs);
        m_retry.start(500);
        return;
    }
    fail(why);
}

void IpcClient::fail(const std::string &why)
{
    m_started = false;
    disarmWait();
    m_retry.stop();
    m_deadline.stop();
    if (onFailure)
        onFailure(why);
}

bool IpcClient::send(const Json &msg)
{
    if (!connected())
        return false;
    std::string line = base::dumpJson(msg);
    line.push_back('\n');
    return m_conn->write(line);
}

bool IpcClient::call(const std::string &method, const Json &args)
{
    Json msg{{"cmd", "call"}, {"method", method}, {"args", args.is_object() ? args : Json::object()}};
    if (arc() && connected()) {   // with an id arcd says when it refuses
        msg["id"] = ++m_lastRequest;
        m_requests[m_lastRequest] = {method, nullptr};
    }
    return send(msg);
}

void IpcClient::request(const std::string &method, const Json &args, Reply done)
{
    if (!connected()) {
        done(false, std::string(daemon()) + " is not running");
        return;
    }
    const int id = ++m_lastRequest;
    m_requests[id] = {method, std::move(done)};
    send(Json{{"cmd", "call"}, {"id", id}, {"method", method}, {"args", args.is_object() ? args : Json::object()}});
}

// Requests whose answer can't come any more.
void IpcClient::failRequests()
{
    std::map<int, Request> gone;
    gone.swap(m_requests);
    for (const auto &[id, r] : gone)
        if (r.done)
            r.done(false, std::string(daemon()) + " is not running");
}

bool IpcClient::setProp(const std::string &name, const Json &value)
{
    return send(Json{{"cmd", "setProp"}, {"name", name}, {"value", value}});
}

bool IpcClient::fetchRows(const std::string &model, int start, int count)
{
    return send(Json{{"cmd", "fetchRows"}, {"id", model}, {"start", start}, {"count", count}});
}

void IpcClient::finish(std::function<void()> done)
{
    m_finishing = true;
    m_started = false;
    m_retry.stop();
    m_deadline.stop();
    disarmWait();
    if (!m_conn || !m_conn->isConnected()) {
        if (done)
            m_loop.invokeLater(std::move(done));
        return;
    }
    m_conn->onData = nullptr;
    m_conn->onDisconnected = [this, done = std::move(done)] {
        if (done)
            m_loop.invokeLater(done);
    };
    m_conn->close();
}

} // namespace loom::client2
