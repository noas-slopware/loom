// A small asynchronous HTTP/1.1 GET client on loom_base's TcpClient, for cover art. Plain http only
// (the Core's image server); one request per connection ("Connection: close"), never pipelined: the
// Core's image server returns wrong bodies under pipelining. A queue keeps at most `maxParallel`
// connections open.
#pragma once

#include "base/Bytes.h"
#include "base/Loop.h"
#include "base/Signal.h"
#include "base/Socket.h"

#include <deque>
#include <functional>
#include <memory>
#include <string>

namespace loom::client2 {

struct HttpResponse {
    int status = 0;           // 0 = transport error
    std::string error;
    std::string contentType;
    base::Bytes body;
};

struct ParsedUrl {
    std::string host;
    uint16_t port = 80;
    std::string target;   // path + query
};
// http://host[:port]/path only. False for anything else (https included).
bool parseHttpUrl(const std::string &url, ParsedUrl &out);

class HttpClient {
public:
    using Done = std::function<void(const HttpResponse &)>;
    explicit HttpClient(base::Loop &loop = base::Loop::instance(), int maxParallel = 4, int timeoutMs = 15000);
    ~HttpClient();

    // Returns a request id (0 when the URL isn't plain http: done is not called then).
    uint64_t get(const std::string &url, Done done);
    void cancel(uint64_t id);
    void cancelAll();
    size_t active() const { return m_active.size(); }
    size_t queued() const { return m_queue.size(); }

private:
    struct Request;
    void pump();
    void finish(Request *r, HttpResponse resp);
    static bool parseResponse(const std::string &raw, bool complete, HttpResponse &out);

    base::Loop &m_loop;
    int m_maxParallel;
    int m_timeoutMs;
    uint64_t m_nextId = 1;
    std::deque<std::unique_ptr<Request>> m_queue;
    std::vector<std::unique_ptr<Request>> m_active;
    base::Lifetime m_life;
};

} // namespace loom::client2
