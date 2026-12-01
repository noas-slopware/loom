// Roon's internet discovery (ServiceManager.dll ServiceInternetDiscoveryClient / Query, Roon.ServiceProxy.DiscoveryService
// Proxy), the part of "Find Roon OS" (ST-81, RootBase.method_scan_for_roonboxes) and of the Roon Bridge list (ST-203 /
// ST-204, RoonBridgeDiscovery.Refresh) that finds devices the LAN's SOOD broadcast doesn't reach:
//  - POST https://discovery.roonlabs.net/1/query with {"domains":["addr:__ADDR__"],"serviceIds":[...]} (BaseProxy.PostJSON;
//    the service puts the caller's public address in for __ADDR__). The client sends it unsigned: its BaseProxy keeps
//    the NullAuthProvider (only the Core's State sets an account-bound AuthProvider; Roon Bridge's RAATServerApp
//    registers through the same proxy with none), so no Roon account is involved.
//  - The answer: {devices: [{deviceId, expiration, domains, properties, services: [{serviceId, localEndpoints,
//    publicEndpoints, properties}]}]}.
//  - Each query object throttles itself to one request per 30 s (Throttle, Bits roon.app.internet_discovery_query_
//    throttle_seconds default 30); a successful answer is cached (SooloosRegistry "inetqr_<sha1 of the sorted service
//    ids | sorted domains>") and the cache answers when a request fails.
// The base URL can be pointed elsewhere as Roon's -discoveryservice=<url> does (used as given, no "/1" added):
// LOOM_DISCOVERY_URL (the tests point it at the fake Core; nothing else sets it).
#pragma once

#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::daemon2::discovery {

struct Service {
    std::string serviceId;
    std::vector<std::string> localEndpoints, publicEndpoints;
    loom::base::Json properties = loom::base::Json::object();
};

struct Device {
    std::string deviceId;
    std::vector<std::string> domains;
    loom::base::Json properties = loom::base::Json::object();
    std::vector<Service> services;
};

// "https://discovery.roonlabs.net/1/query", or LOOM_DISCOVERY_URL + "/query".
std::string queryUrl();
// QueryRequest.ToJson().ToOneLine()
std::string queryBody(const std::vector<std::string> &serviceIds, const std::vector<std::string> &domains);
// QueryResponse.FromJson; nullopt when it isn't one.
std::optional<std::vector<Device>> parseResponse(const std::string &json);
// ServiceInternetDiscoveryQuery.CacheId
std::string cacheId(const std::vector<std::string> &serviceIds, const std::vector<std::string> &domains);
// new Uri(endpoint).Host / .Port ("http://192.168.1.20:9100/" -> host, port; the scheme's default port when none).
bool endpointHostPort(const std::string &endpoint, std::string &host, int &port);
bool isIpv4(const std::string &host);

// One ServiceInternetDiscoveryQuery: query() asks (throttled), every device of an answer comes out of deviceFound on the
// loop. `settingsFile` keeps the cache. Destroying it drops answers still on their way (Dispose).
class Query {
public:
    Query(std::vector<std::string> serviceIds, std::vector<std::string> domains, std::string settingsFile,
          loom::base::Loop &loop = loom::base::Loop::instance());
    ~Query();
    Query(const Query &) = delete;
    Query &operator=(const Query &) = delete;

    void query();
    loom::base::Signal<const Device &> deviceFound;

private:
    void send();
    void finish(const std::vector<Device> &devices);

    std::vector<std::string> m_serviceIds, m_domains;
    std::string m_settingsFile;
    loom::base::Loop &m_loop;
    loom::base::Timer m_throttle;
    int64_t m_lastMs = -1;
    std::shared_ptr<char> m_alive = std::make_shared<char>(0);
};

} // namespace loom::daemon2::discovery
