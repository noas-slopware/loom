// A small HTTP/1.1 client: the export's cover download (any Image URL the Core gives,
// broker or web) and Roon's internet discovery query (https://discovery.roonlabs.net/1/query). http:// and https://
// (OpenSSL, the system's CA store, the host name checked); one request per connection; chunked bodies decoded.
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace loom::base {
class Loop;
}

namespace loom::daemon2::net {

struct HttpResponse {
    int status = 0;
    std::map<std::string, std::string> headers;   // names lower-cased
    std::string body;
};

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers = {};
    std::string body = {};
    int timeoutMs = 60000;
};

// `done` gets the answer on the loop, never before this returns. Whoever asks and may be gone by then checks that itself.
void httpFetchAsync(base::Loop &loop, HttpRequest request, std::function<void(std::optional<HttpResponse>)> done);

// The same, blocking, for a worker thread; never on the loop thread. nullopt when the URL is not http(s), the host doesn't resolve, the connection or TLS handshake fails, or nothing comes
// back within timeoutMs.
std::optional<HttpResponse> httpFetch(const std::string &method, const std::string &url,
                                      const std::vector<std::pair<std::string, std::string>> &headers = {},
                                      const std::string &body = {}, int timeoutMs = 60000);

} // namespace loom::daemon2::net
