// HTTP/1.1 without a connection: what goes out and what comes back, as text. HttpFetch2 puts it on a socket or on TLS.
#pragma once

#include "HttpFetch2.h"

#include <string_view>

namespace loom::daemon2::net {

struct Url {
    bool tls = false;
    std::string host, port, target, hostHeader;
};

std::optional<Url> parseUrl(const std::string &url);   // http:// and https:// only

// One request on a connection of its own.
std::string requestText(const std::string &method, const Url &url, const std::vector<std::pair<std::string, std::string>> &headers,
                        const std::string &body);

// The answer, fed as it comes in, in pieces of any size.
class ResponseReader {
public:
    explicit ResponseReader(const std::string &method) : m_head(method == "HEAD") {}
    // True when nothing more is needed: the answer is whole, or it can't become one. A server that keeps the connection open
    // despite "Connection: close" doesn't cost the timeout.
    bool add(std::string_view data);
    // nullopt when it isn't an HTTP answer or was cut short. Call once, when add() was true or the peer closed.
    std::optional<HttpResponse> take();

private:
    enum class At { Head, Length, UntilClose, ChunkSize, ChunkData, Done, Bad };
    void step();
    void headDone(size_t end);

    bool m_head;
    At m_at = At::Head;
    std::string m_in;       // not used up yet (head and chunks)
    size_t m_missing = 0;   // of the body or the chunk
    HttpResponse m_response;
};

} // namespace loom::daemon2::net
