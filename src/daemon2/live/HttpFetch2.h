// A small blocking HTTP/1.1 client for loomd's worker threads: the export's cover download (any Image URL the Core gives,
// broker or web) and Roon's internet discovery query (https://discovery.roonlabs.net/1/query). http:// and https://
// (OpenSSL, the system's CA store, the host name checked); one request per connection; chunked bodies decoded.
// Never call it on the loop thread.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace loom::daemon2::net {

struct HttpResponse {
    int status = 0;
    std::map<std::string, std::string> headers;   // names lower-cased
    std::string body;
};

// nullopt when the URL is not http(s), the host doesn't resolve, the connection or TLS handshake fails, or nothing comes
// back within timeoutMs.
std::optional<HttpResponse> httpFetch(const std::string &method, const std::string &url,
                                      const std::vector<std::pair<std::string, std::string>> &headers = {},
                                      const std::string &body = {}, int timeoutMs = 60000);

} // namespace loom::daemon2::net
