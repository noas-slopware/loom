// Roon cloud calls an ARC client needs (docs/arc-protocol.md 2, 9, 10): SSO token exchange,
// account login, the arcv2 grant, Core discovery, Core keypairs and playback URIs.
// All /2/arc/* calls are ROONv1-signed with servicesEntitlement as the session token; arcv2 is
// signed with an empty token.
#pragma once

#include "Config.h"
#include "Http.h"
#include "Store.h"

#include "base/Json.h"

#include <functional>
#include <memory>
#include <string>

namespace arc {

using loom::base::Json;
class AppConstants;

struct CoreKeypair {
    std::string keypairId, coreId;
    loom::base::Bytes transmitPk, receivePk, receiveSk;
    int64_t validTo = 0;   // unix seconds (receiveKey.validTo)
    bool valid() const { return !keypairId.empty() && transmitPk.size() == 32 && receivePk.size() == 32 && receiveSk.size() == 32; }
    Json toJson() const;
    static CoreKeypair fromJson(const Json &j);
};

// Parse "2026-12-11T10:31:47.000Z" (and variants with offsets) to unix seconds; 0 when unparseable.
int64_t parseIsoTime(const std::string &s);
std::string isoNow();   // UTC, microseconds, 'Z'
std::string isoTime(double unixSeconds);

class Cloud {
public:
    using Done = std::function<void(bool ok, const Json &resultOrError)>;

    Cloud(const Config &config, Store &store);
    // Where the app constants come from: unidentified APK candidates are settled by use in grant().
    void setAppConstants(AppConstants *a) { m_apk = a; }

    // https://go.roonlabs.com/...?id=<sso>&challenge=<c>; stores the verifier.
    std::string beginLogin();
    // roonarc://login?code=... -> api/token -> accounts/3/login -> arcv2 grant.
    void finishLogin(const std::string &callbackUrl, Done done);
    // New grant keypair + arcv2 (uses the stored account token).
    void grant(Done done);
    bool grantNeedsRenewal(int64_t marginSeconds = 600) const;
    // When the grant should be renewed (unix seconds), 0 = unknown.
    int64_t grantRenewAt() const;

    void discover(Done done);
    void keypair(const std::string &coreId, std::function<void(bool ok, const CoreKeypair &kp, const std::string &error)> done);
    // {status, playbackUris[]}
    void playbackUri(const std::string &coreId, const std::string &trackId, const std::string &quality, Done done);

    // POST /2/arc/sync (docs/arc-protocol.md 19.6): plain JSON, ROONv1-signed with servicesEntitlement.
    void arcSync(const Json &body, Done done);

    void logout();
    bool loggedIn() const;

    // The TLS mode for a non-Core URL (cloud, CDN): public CA, or the test pin.
    void applyCloudTls(http::Request &r) const;

private:
    void signedRequest(const std::string &method, const std::string &url, const std::string &body,
                       const std::string &ctype, const std::string &token, std::function<void(http::Response &)> done);
    void signedRequestWith(const std::string &keyId, const loom::base::Bytes &signKey, const std::string &method,
                           const std::string &url, const std::string &body, const std::string &ctype,
                           const std::string &token, std::function<void(http::Response &)> done);
    struct Resolve;
    void grantByUse(std::shared_ptr<Resolve> r);
    void tryPair(std::shared_ptr<Resolve> r, size_t i);
    void finishGrant(http::Response &resp, const loom::base::Bytes &grantPk, const loom::base::Bytes &grantSk, Done done);
    // Run fn with a fresh grant (renews first when due).
    void withGrant(std::function<void(bool ok, const std::string &error)> fn);

    const Config &m_config;
    Store &m_store;
    AppConstants *m_apk = nullptr;
    bool m_granting = false;
    std::vector<std::function<void(bool, const std::string &)>> m_grantWaiters;
};

} // namespace arc
