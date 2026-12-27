// httpFetchAsync() on Mac OS 9: Open Transport and TlsClient on the one loop there is. httpFetch() is for jobs.
#include "HttpFetch2.h"

#include "Http1.h"
#include "base/Log.h"
#include "base/Loop.h"
#include "base/Socket.h"
#include "base/os9/Job.h"
#include "base/os9/Tls.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace loom::daemon2::net {

namespace {

// So many at once, and the rest in the order they came: a TLS connection takes up to 58 KB of the 512 KB there is for TLS,
// and with too many none of them gets through.
constexpr size_t kAtOnce = 6;

class Fetch;
std::vector<std::unique_ptr<Fetch>> &fetches()   // the first kAtOnce are under way
{
    base::Loop::instance();   // outlives them
    static std::vector<std::unique_ptr<Fetch>> all;
    return all;
}
void finished(Fetch *f, std::optional<HttpResponse> r);

class Fetch {
public:
    Fetch(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done)
        : m_loop(loop), m_request(std::move(request)), m_done(std::move(done)), m_socket(loop), m_answer(m_request.method), m_quiet(loop)
    {
    }
    void start()
    {
        if (std::exchange(m_started, true))
            return;
        const auto url = parseUrl(m_request.url);
        if (!url)
            return end("not a web address");
        m_quiet.setSingleShot(true);
        m_quiet.setCallback([this] { end("no answer"); });
        m_quiet.start(m_request.timeoutMs);
        const std::string text = requestText(m_request.method, *url, m_request.headers, m_request.body);
        if (url->tls) {
            m_tls = std::make_unique<base::TlsClient>(url->host);
            m_tls->onSend = [this](std::string_view d) { m_socket.write(d); };
            m_tls->onData = [this](std::string_view d) { add(d); };
            m_tls->onEnd = [this](const std::string &error) { end(error); };
            m_tls->write(text);
        }
        m_socket.onConnected = [this, text] {
            m_open = true;
            if (m_tls)
                m_tls->start();
            else
                m_socket.write(text);
        };
        m_socket.onData = [this](const base::Bytes &d) {
            m_quiet.start(m_request.timeoutMs);
            if (m_tls)
                m_tls->received(d);
            else
                add(d);
        };
        m_socket.onDisconnected = [this] { closed(); };
        m_socket.onError = [this](const std::string &error) { m_open ? closed() : end(error); };
        m_socket.connectToHost(url->host, uint16_t(std::atoi(url->port.c_str())), m_request.timeoutMs);
    }
    std::function<void(std::optional<HttpResponse>)> takeDone() { return std::move(m_done); }

private:
    void closed() { m_tls ? m_tls->peerClosed() : end({}); }
    void add(std::string_view d)
    {
        if (!m_over && m_answer.add(d))
            end({});
    }
    // Everything here is called from inside of the socket or the TLS client: they go when that is over.
    void end(const std::string &error)
    {
        if (std::exchange(m_over, true))
            return;
        m_quiet.stop();
        if (!error.empty())
            base::logWarning("{}: {}", m_request.url.substr(0, m_request.url.find('?')), error);
        m_loop.invokeLater([this, r = error.empty() ? m_answer.take() : std::nullopt]() mutable {
            finished(this, std::move(r));
        }, m_life.guard());
    }

    base::Loop &m_loop;
    HttpRequest m_request;
    std::function<void(std::optional<HttpResponse>)> m_done;
    base::TcpClient m_socket;
    std::unique_ptr<base::TlsClient> m_tls;
    ResponseReader m_answer;
    base::Timer m_quiet;
    bool m_started = false, m_open = false, m_over = false;
    base::Lifetime m_life;
};

void startFirst()
{
    auto &all = fetches();
    for (size_t i = 0; i < std::min(all.size(), kAtOnce); ++i)
        all[i]->start();   // whatever comes of it comes later
}

void finished(Fetch *f, std::optional<HttpResponse> r)
{
    auto &all = fetches();
    const auto it = std::ranges::find(all, f, &std::unique_ptr<Fetch>::get);
    const auto done = f->takeDone();
    all.erase(it);
    startFirst();
    done(std::move(r));
}

} // namespace

void httpFetchAsync(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done)
{
    fetches().push_back(std::make_unique<Fetch>(loop, std::move(request), std::move(done)));
    startFirst();
}

std::optional<HttpResponse> httpFetch(const std::string &method, const std::string &url,
                                      const std::vector<std::pair<std::string, std::string>> &headers, const std::string &body, int timeoutMs)
{
    struct Answer {
        std::optional<HttpResponse> response;
        base::os9::JobGate here;
    };
    const auto answer = std::make_shared<Answer>();   // the fetch may outlive a job that gives up
    httpFetchAsync(base::Loop::instance(), {.method = method, .url = url, .headers = headers, .body = body, .timeoutMs = timeoutMs},
                   [answer](std::optional<HttpResponse> r) {
                       answer->response = std::move(r);
                       answer->here.open();
                   });
    answer->here.wait();
    return std::move(answer->response);
}

} // namespace loom::daemon2::net
