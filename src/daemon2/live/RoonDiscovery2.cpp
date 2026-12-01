#include "RoonDiscovery2.h"
#include "HttpFetch2.h"

#include "base/Bytes.h"
#include "base/IniSettings.h"
#include "base/Log.h"
#include "base/WebSocket.h"   // sha1

#include <algorithm>
#include <arpa/inet.h>
#include <cstdlib>
#include <thread>

namespace loom::daemon2::discovery {

using loom::base::Json;

namespace {

constexpr int kThrottleMs = 30000;        // roon.app.internet_discovery_query_throttle_seconds: 30
constexpr int kRequestTimeoutMs = 60000;  // BaseProxy.RequestTimeout

std::vector<std::string> strings(const Json &v)
{
    std::vector<std::string> out;
    if (v.is_array())
        for (const Json &x : v)
            if (x.is_string())
                out.push_back(x.get<std::string>());
    return out;
}

} // namespace

std::string queryUrl()
{
    // BaseProxy.baseUrl(): the command line's URL as given, else the default + protocol version 1.
    if (const char *o = std::getenv("LOOM_DISCOVERY_URL"); o && *o) {
        std::string base = o;
        while (base.ends_with('/'))
            base.pop_back();
        return base + "/query";
    }
    return "https://discovery.roonlabs.net/1/query";
}

std::string queryBody(const std::vector<std::string> &serviceIds, const std::vector<std::string> &domains)
{
    // JDictionary {domains, serviceIds}, one line.
    Json j = Json::object();
    j["domains"] = domains;
    j["serviceIds"] = serviceIds;
    return loom::base::dumpJson(j);
}

std::optional<std::vector<Device>> parseResponse(const std::string &text)
{
    bool ok = false;
    const Json j = loom::base::parseJson(text, &ok);
    if (!ok || !j.is_object() || !loom::base::jget(j, "devices").is_array())
        return std::nullopt;
    std::vector<Device> out;
    for (const Json &d : loom::base::jget(j, "devices")) {
        if (!d.is_object())
            continue;
        Device dev;
        dev.deviceId = loom::base::jstr(d, "deviceId");
        dev.domains = strings(loom::base::jget(d, "domains"));
        if (loom::base::jget(d, "properties").is_object())
            dev.properties = loom::base::jget(d, "properties");
        for (const Json &s : loom::base::jget(d, "services")) {
            if (!s.is_object())
                continue;
            Service svc;
            svc.serviceId = loom::base::jstr(s, "serviceId");
            svc.localEndpoints = strings(loom::base::jget(s, "localEndpoints"));
            svc.publicEndpoints = strings(loom::base::jget(s, "publicEndpoints"));
            if (loom::base::jget(s, "properties").is_object())
                svc.properties = loom::base::jget(s, "properties");
            dev.services.push_back(std::move(svc));
        }
        out.push_back(std::move(dev));
    }
    return out;
}

std::string cacheId(const std::vector<std::string> &serviceIds, const std::vector<std::string> &domains)
{
    auto joined = [](std::vector<std::string> v) {
        std::sort(v.begin(), v.end());
        std::string s;
        for (size_t i = 0; i < v.size(); ++i)
            s += (i ? "," : "") + v[i];
        return s;
    };
    const auto h = loom::base::sha1(joined(serviceIds) + "|" + joined(domains));
    return loom::base::toHex(std::string_view(reinterpret_cast<const char *>(h.data()), h.size()));
}

bool endpointHostPort(const std::string &endpoint, std::string &host, int &port)
{
    const size_t scheme = endpoint.find("://");
    if (scheme == std::string::npos)
        return false;
    const std::string s = endpoint.substr(0, scheme);
    size_t at = scheme + 3;
    const size_t end = endpoint.find_first_of("/?#", at);
    std::string hp = endpoint.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (const size_t user = hp.rfind('@'); user != std::string::npos)
        hp = hp.substr(user + 1);
    std::string p;
    if (hp.starts_with('[')) {
        const size_t close = hp.find(']');
        if (close == std::string::npos)
            return false;
        host = hp.substr(1, close - 1);
        if (close + 1 < hp.size() && hp[close + 1] == ':')
            p = hp.substr(close + 2);
    } else {
        const size_t colon = hp.rfind(':');
        host = colon == std::string::npos ? hp : hp.substr(0, colon);
        if (colon != std::string::npos)
            p = hp.substr(colon + 1);
    }
    if (host.empty())
        return false;
    if (p.empty()) {
        port = s == "https" ? 443 : s == "http" ? 80 : -1;   // Uri.Port: the scheme's default, -1 for an unknown scheme
        return true;
    }
    char *e = nullptr;
    const long v = std::strtol(p.c_str(), &e, 10);
    if (!e || *e || v < 0 || v > 65535)
        return false;
    port = int(v);
    return true;
}

bool isIpv4(const std::string &host)
{
    in_addr a{};
    return ::inet_pton(AF_INET, host.c_str(), &a) == 1;
}

Query::Query(std::vector<std::string> serviceIds, std::vector<std::string> domains, std::string settingsFile, loom::base::Loop &loop)
    : m_serviceIds(std::move(serviceIds)), m_domains(std::move(domains)), m_settingsFile(std::move(settingsFile)), m_loop(loop), m_throttle(loop)
{
    m_throttle.setSingleShot(true);
    m_throttle.setCallback([this] {
        m_lastMs = loom::base::Loop::nowMs();
        send();
    });
}

Query::~Query() = default;

void Query::query()
{
    // Throttle.Do: now when the last one is over 30 s ago, else once when it will be (a pending one is enough).
    const int64_t now = loom::base::Loop::nowMs();
    if (m_lastMs < 0 || now > m_lastMs + kThrottleMs) {
        m_lastMs = now;
        send();
        return;
    }
    if (!m_throttle.isActive())
        m_throttle.start(int(m_lastMs + kThrottleMs - now));
}

void Query::send()
{
    const std::string url = queryUrl(), body = queryBody(m_serviceIds, m_domains);
    std::weak_ptr<char> alive = m_alive;
    loom::base::Loop *loop = &m_loop;
    std::thread([this, alive, loop, url, body] {
        const auto r = net::httpFetch("POST", url, {{"Content-Type", "application/json"}}, body, kRequestTimeoutMs);
        std::optional<std::vector<Device>> devices;
        std::string text;
        if (r && r->status >= 200 && r->status < 300) {
            devices = parseResponse(r->body);
            text = r->body;
        }
        loop->post([this, alive, devices, text, status = r ? r->status : 0] {
            if (alive.expired())
                return;
            loom::base::IniSettings settings(m_settingsFile);
            const std::string key = "internetDiscovery/inetqr_" + cacheId(m_serviceIds, m_domains);
            if (devices) {
                settings.setValue(key, text);   // CacheResult
                finish(*devices);
                return;
            }
            loom::base::logWarning("internet discovery: query failed ({})", status);
            // TryLoadCacheResult
            if (const std::string cached = settings.stringValue(key); !cached.empty())
                if (const auto c = parseResponse(cached))
                    finish(*c);
        });
    }).detach();
}

void Query::finish(const std::vector<Device> &devices)
{
    std::weak_ptr<char> alive = m_alive;
    for (const Device &d : devices) {
        if (alive.expired())
            return;
        deviceFound.emit(d);
    }
}

} // namespace loom::daemon2::discovery
