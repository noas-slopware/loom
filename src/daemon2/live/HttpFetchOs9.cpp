// httpFetchAsync() on Mac OS 9: Open Transport and TlsClient on the one loop there is. No thread, so no httpFetch().
#include "HttpFetch2.h"

#include "Http1.h"
#include "base/Log.h"
#include "base/Loop.h"
#include "base/Socket.h"
#include "base/os9/Tls.h"

#include <map>
#include <memory>

namespace loom::daemon2::net {

namespace {

class Fetch;
std::map<Fetch *, std::unique_ptr<Fetch>> &fetches()
{
    base::Loop::instance();   // outlives them
    static std::map<Fetch *, std::unique_ptr<Fetch>> all;
    return all;
}

class Fetch {
public:
    Fetch(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done)
        : m_loop(loop), m_request(std::move(request)), m_done(std::move(done)), m_socket(loop), m_answer(m_request.method), m_quiet(loop)
    {
    }
    void start()
    {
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
            const auto mine = std::move(fetches().at(this));
            fetches().erase(this);
            m_socket.abort();
            m_done(std::move(r));
        }, m_life.guard());
    }

    base::Loop &m_loop;
    HttpRequest m_request;
    std::function<void(std::optional<HttpResponse>)> m_done;
    base::TcpClient m_socket;
    std::unique_ptr<base::TlsClient> m_tls;
    ResponseReader m_answer;
    base::Timer m_quiet;
    bool m_open = false, m_over = false;
    base::Lifetime m_life;
};

} // namespace

void httpFetchAsync(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done)
{
    auto fetch = std::make_unique<Fetch>(loop, std::move(request), std::move(done));
    Fetch *f = fetch.get();
    fetches()[f] = std::move(fetch);
    f->start();
}

} // namespace loom::daemon2::net
