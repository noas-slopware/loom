// HTTP for the whole daemon: one libcurl multi handle driven from sd-event (fd watches plus one
// timer, nothing polls). Three shapes: unary requests (whole body), streams (chunks as they
// arrive, the caller may stop early, e.g. at a multipart closing boundary), and pausable streams
// for media (backpressure through CURL_WRITEFUNC_PAUSE).
//
// TLS: Public = normal CA and hostname checks. Pin = no chain/hostname/expiry checks; the leaf
// certificate's SHA-256 over DER must equal the pin (docs/arc-protocol.md section 4).
//
// Every call here is on the loop thread. Callbacks never run inside the caller's stack: send()
// and stream() return first.
#pragma once

#include "base/Bytes.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace arc::http {

using loom::base::Bytes;

enum class Tls { Public, Pin };

struct Request {
    std::string method = "GET";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    Tls tls = Tls::Public;
    Bytes pin;                    // 32-byte SHA-256 of the leaf DER, for Tls::Pin
    int connectTimeoutMs = 10000;
    int timeoutMs = 30000;        // whole transfer; 0 = none (media streams)
    bool forbidReuse = false;     // close the connection afterwards (multipart pages)
    bool acceptGzip = false;      // send Accept-Encoding: gzip and decode
    bool followRedirects = false;
};

struct Response {
    long status = 0;
    std::map<std::string, std::string> headers;   // lower-case names, last value wins
    Bytes body;
    std::string error;            // transport error; empty when an HTTP status arrived
    bool stoppedByCaller = false; // a stream handler asked to stop
    bool ok() const { return error.empty() && status >= 200 && status < 300; }
    std::string header(const std::string &lowerName) const
    {
        auto it = headers.find(lowerName);
        return it == headers.end() ? std::string() : it->second;
    }
};

enum class DataResult { Continue, Pause, Stop };

struct StreamHandlers {
    // Once, when the final response headers are in. false stops the transfer.
    std::function<bool(const Response &head)> onHeaders;
    // Each body chunk. Pause: the chunk is not consumed; it comes again after resume().
    std::function<DataResult(std::string_view chunk)> onData;
    // Always last (unless cancelled). Response.body stays empty for streams.
    std::function<void(Response &)> onDone;
};

class Client {
public:
    static Client &instance();
    ~Client();
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;

    uint64_t send(Request req, std::function<void(Response &)> done);
    uint64_t stream(Request req, StreamHandlers handlers);
    // No callbacks after this.
    void cancel(uint64_t id);
    void resume(uint64_t id);
    bool isActive(uint64_t id) const;

    // Refuse every connection to a non-loopback address (tests).
    void setLoopbackOnly(bool on) { m_loopbackOnly = on; }
    bool loopbackOnly() const { return m_loopbackOnly; }
    int activeCount() const { return int(m_transfers.size()); }

private:
    Client();
    struct Transfer;
    uint64_t start(Request req, StreamHandlers handlers, bool collect);
    void addNow(Transfer *t);
    void action(int fd, int flags);
    void checkDone();
    void finish(Transfer *t, int curlCode);
    void runDeferred();

    static int socketCb(void *easy, int s, int what, void *userp, void *socketp);
    static int timerCb(void *multi, long timeoutMs, void *userp);
    static size_t writeCb(char *ptr, size_t size, size_t n, void *userp);
    static size_t headerCb(char *ptr, size_t size, size_t n, void *userp);
    static int openSocketCb(void *clientp, int purpose, void *address);
    static int sslCtxCb(void *curl, void *sslctx, void *userp);

    void *m_multi = nullptr;
    std::map<uint64_t, std::unique_ptr<Transfer>> m_transfers;
    std::map<int, std::unique_ptr<loom::base::IoWatch>> m_watches;
    loom::base::Timer m_timer;
    uint64_t m_nextId = 0;
    int m_depth = 0;   // inside curl (socket_action); API calls get deferred
    std::vector<std::function<void()>> m_deferred;
    bool m_loopbackOnly = false;
    loom::base::Lifetime m_life;
};

// "https://[[::1]]:5" -> "https://[::1]:5" (discover may double the brackets); bare IPv6 hosts get brackets.
std::string normalizeEndpoint(std::string url);
// "/path?query" part of a URL.
std::string pathAndQuery(const std::string &url);
std::string urlEncode(std::string_view s);

} // namespace arc::http
