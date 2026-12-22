// The Core's HTTPS API (docs/arc-protocol.md 3-5): sealed JSON calls, streamed multipart pages,
// the endpoint race. TLS to the Core is pinned to the leaf certificate's SHA-256.
#pragma once

#include "Cloud.h"
#include "Http.h"
#include "Multipart.h"

#include "base/Json.h"
#include "base/Signal.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arc {

// An object id that may go into a route ("47:9:903422", "5:2:<base64>", a GUID).
bool safeRouteId(const std::string &id);

struct CoreReply {
    long status = 0;
    Json value;           // opened JSON (null when there was no body)
    std::string error;    // transport or protocol error; empty on HTTP replies
    std::string text;     // unsealed text body (errors, share links)
    bool ok() const { return error.empty() && status >= 200 && status < 300; }
};

struct PageFragment {
    std::string type, id;
    Json value;   // null for empty parts
};

// Fills an image URL's size tokens from one scale ("300sq", "1by1_300sq", "4by3_1080w") as ARC does: the aspect
// token in the `<a>by<b>_<n>[w|h|sq]` form, the plain token with the bare pixel count.
std::string fillImageTokens(std::string url, const std::string &scale);

class CoreConnection {
public:
    explicit CoreConnection(const Config &config);

    void setCore(const std::string &coreId, std::vector<std::string> endpoints);
    void setKeypair(const CoreKeypair &kp) { m_kp = kp; }
    const CoreKeypair &keypair() const { return m_kp; }
    const std::string &coreId() const { return m_coreId; }
    const std::string &endpoint() const { return m_endpoint; }
    void setEndpoint(const std::string &ep) { m_endpoint = ep; }
    const std::vector<std::string> &endpoints() const { return m_endpoints; }
    bool isCoreUrl(const std::string &url) const;

    // POST /hello to every endpoint at once; the first sealed 200 wins.
    void race(std::function<void(bool ok, const std::string &endpoint, const std::string &error)> done);
    void cancelRace();
    bool racing() const { return !m_raceIds.empty(); }

    // Sealed call: body null = GET with the keypair header, else POST of sealed JSON.
    uint64_t call(const std::string &route, const Json &body, std::function<void(CoreReply &)> done, int timeoutMs = 20000);

    struct PageHandlers {
        std::function<void(PageFragment &)> onFragment;
        std::function<void(bool ok, const std::string &error, long status)> onDone;
    };
    // Multipart page; stops reading at the closing boundary and drops that connection.
    uint64_t page(const std::string &route, const Json &body, PageHandlers h);
    void cancel(uint64_t id) { http::Client::instance().cancel(id); }

    // api:image/x.__ROON_IMAGE_SIZE__.jpg -> <endpoint>/image/x.300.jpg (fillImageTokens; "" scale keeps the token).
    std::string expandApiUri(const std::string &uri, const std::string &scale = {}) const;
    // Every "api:..." string inside j, expanded (scale token kept).
    void expandAll(Json &j) const;

    http::Request coreRequest(const std::string &url) const;   // pinned TLS

private:
    std::optional<Json> openReply(const http::Response &r, std::string *error) const;

    const Config &m_config;
    std::string m_coreId;
    std::vector<std::string> m_endpoints;
    std::string m_endpoint;
    CoreKeypair m_kp;
    std::vector<uint64_t> m_raceIds;
};

} // namespace arc
