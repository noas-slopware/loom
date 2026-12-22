#include "Cloud.h"

#include "AppConstants.h"
#include "Crypto.h"

#include "base/Log.h"
#include "base/System.h"

#include <cmath>
#include <ctime>

namespace arc {

using namespace loom::base;

namespace {
constexpr const char *kSsoId = "e666e25b-59b3-49eb-b035-c5fbefa8a882";

std::string queryParam(const std::string &url, const std::string &name)
{
    const size_t q = url.find('?');
    if (q == std::string::npos)
        return {};
    std::string_view rest(url);
    rest.remove_prefix(q + 1);
    while (!rest.empty()) {
        const size_t amp = rest.find('&');
        std::string_view kv = rest.substr(0, amp);
        rest = amp == std::string_view::npos ? std::string_view() : rest.substr(amp + 1);
        const size_t eq = kv.find('=');
        if (kv.substr(0, eq) == name && eq != std::string_view::npos) {
            std::string v;
            for (size_t i = eq + 1; i < kv.size(); ++i) {
                if (kv[i] == '%' && i + 2 < kv.size()) {
                    v += char(std::stoi(std::string(kv.substr(i + 1, 2)), nullptr, 16));
                    i += 2;
                } else {
                    v += kv[i] == '+' ? ' ' : kv[i];
                }
            }
            return v;
        }
    }
    return {};
}

std::string httpError(const http::Response &r)
{
    if (!r.error.empty())
        return r.error;
    std::string body = r.body.substr(0, 200);
    return "HTTP " + std::to_string(r.status) + (body.empty() ? "" : ": " + body);
}

} // namespace

Json CoreKeypair::toJson() const
{
    return {{"keypairId", keypairId}, {"coreId", coreId}, {"transmitPk", toHex(transmitPk)},
            {"receivePk", toHex(receivePk)}, {"receiveSk", toHex(receiveSk)}, {"validTo", validTo}};
}

CoreKeypair CoreKeypair::fromJson(const Json &j)
{
    CoreKeypair k;
    k.keypairId = jstr(j, "keypairId");
    k.coreId = jstr(j, "coreId");
    k.transmitPk = fromHex(jstr(j, "transmitPk"));
    k.receivePk = fromHex(jstr(j, "receivePk"));
    k.receiveSk = fromHex(jstr(j, "receiveSk"));
    k.validTo = jint64(j, "validTo");
    return k;
}

int64_t parseIsoTime(const std::string &s)
{
    std::tm tm {};
    int y, mo, d, h, mi;
    double sec = 0;
    char tz[16] = {0};
    if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%lf%15s", &y, &mo, &d, &h, &mi, &sec, tz) < 6)
        return 0;
    tm.tm_year = y - 1900;
    tm.tm_mon = mo - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_sec = int(sec);
    int64_t t = timegm(&tm);
    std::string z = tz;
    if (!z.empty() && (z[0] == '+' || z[0] == '-')) {
        int oh = 0, om = 0;
        sscanf(z.c_str() + 1, "%d:%d", &oh, &om);
        const int64_t off = (oh * 60 + om) * 60;
        t += z[0] == '+' ? -off : off;
    }
    return t;
}

std::string isoTime(double unixSeconds)
{
    const auto whole = std::time_t(std::floor(unixSeconds));
    const int micros = int((unixSeconds - double(whole)) * 1e6);
    std::tm tm {};
    gmtime_r(&whole, &tm);
    char buf[64];
    snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%06dZ", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
             tm.tm_min, tm.tm_sec, micros);
    return buf;
}

std::string isoNow()
{
    timespec ts {};
    clock_gettime(CLOCK_REALTIME, &ts);
    return isoTime(double(ts.tv_sec) + double(ts.tv_nsec) / 1e9);
}

Cloud::Cloud(const Config &config, Store &store) : m_config(config), m_store(store) {}

void Cloud::applyCloudTls(http::Request &r) const
{
    if (!m_config.cloudPin.empty()) {
        r.tls = http::Tls::Pin;
        r.pin = m_config.cloudPin;
    } else {
        r.tls = http::Tls::Public;
    }
}

bool Cloud::loggedIn() const { return !jstr(m_store.data(), "accountToken").empty(); }

std::string Cloud::beginLogin()
{
    const std::string verifier = uuidV4();
    m_store["verifier"] = verifier;
    m_store.save();
    return m_config.bases.sso + "?id=" + kSsoId + "&challenge=" + crypto::pkceChallenge(verifier);
}

void Cloud::finishLogin(const std::string &callbackUrl, Done done)
{
    const std::string code = queryParam(callbackUrl, "code");
    const std::string verifier = jstr(m_store.data(), "verifier");
    if (code.empty())
        return done(false, "the callback URL has no code");
    if (verifier.empty())
        return done(false, "no login in progress (call login first)");
    http::Request r;
    r.url = m_config.bases.account + "/api/token?code=" + http::urlEncode(code) + "&verifier=" + http::urlEncode(verifier);
    applyCloudTls(r);
    http::Client::instance().send(r, [this, done](http::Response &resp) {
        if (!resp.ok())
            return done(false, "api/token: " + httpError(resp));
        const Json li = parseJsonObject(resp.body);
        const std::string access = jstr(li, "access_token");
        if (access.empty())
            return done(false, "api/token: no access_token");
        http::Request a;
        a.method = "POST";
        a.url = m_config.bases.accounts + "/accounts/3/login";
        a.headers = {{"Content-Type", "application/x-www-form-urlencoded;charset=utf-8"}};
        a.body = "token=" + http::urlEncode(access);
        applyCloudTls(a);
        const std::string userFromToken = jstr(li, "userid");
        http::Client::instance().send(a, [this, done, access, userFromToken](http::Response &resp2) {
            const Json lr = parseJsonObject(resp2.body);
            if (!resp2.ok() || jstr(lr, "status") != "Success" || jstr(lr, "token").empty())
                return done(false, "accounts/3/login: " + (resp2.ok() ? jstr(lr, "status") : httpError(resp2)));
            auto &st = m_store.data();
            st["accessToken"] = access;
            st["accountToken"] = jstr(lr, "token");
            st["userId"] = jstr(lr, "userid").empty() ? userFromToken : jstr(lr, "userid");
            st["email"] = jstr(lr, "email");
            st["accountTokenExpires"] = int64_t(std::time(nullptr)) + jint64(lr, "expiration") * 86400;
            if (jstr(st, "mobileId").empty())
                st["mobileId"] = toHex(randomBytes(8));
            if (jstr(st, "arcZone").empty())
                st["arcZone"] = "arc:" + uuidV4();
            st.erase("verifier");
            m_store.save();
            grant(done);
        });
    });
}

struct Cloud::Resolve {
    Bytes pk, sk;
    std::string body;
    std::vector<std::pair<std::string, std::string>> pairs;   // (keyId, signKey) hex
    Done done;
};

void Cloud::grant(Done done)
{
    auto &st = m_store.data();
    if (jstr(st, "accountToken").empty())
        return done(false, "not logged in");
    const crypto::KeyPair kp = crypto::boxKeypair();
    const Json body = {{"product", "RoonARC"}, {"mobileId", jstr(st, "mobileId")}, {"token", jstr(st, "accountToken")},
                       {"userId", jstr(st, "userId")}, {"publicKey", base64Encode(kp.pk)}};
    auto r = std::make_shared<Resolve>();
    r->pk = kp.pk;
    r->sk = kp.sk;
    r->body = dumpJson(body);
    r->done = std::move(done);
    if (!m_config.constants.valid()) {
        if (m_apk && m_apk->hasCandidates())
            return grantByUse(r);
        return r->done(false, "the app constants are not there yet");
    }
    signedRequest("POST", m_config.bases.auth + "/1/auth/arcv2?format=json", r->body, "application/json", "",
                  [this, r](http::Response &resp) {
        // 403 to constants that worked before: the cloud no longer takes them (docs/arc-protocol.md 14.3).
        if (resp.status == 403 && m_apk && m_apk->source() == "apk") {
            m_apk->rejected();
            if (m_apk->hasCandidates())
                return grantByUse(r);
        }
        finishGrant(resp, r->pk, r->sk, r->done);
    });
}

// docs/arc-protocol.md 14.2: the (keyId, signKey) pair is the one arcv2 does not answer 403; the entitlementKey the
// candidate that opens the entitlement; the last two are the keypair constants. Observed positions are tried first.
void Cloud::grantByUse(std::shared_ptr<Resolve> r)
{
    for (const auto &sign : m_apk->keyCandidates())
        for (const auto &kid : m_apk->keyIdCandidates())
            r->pairs.emplace_back(kid, sign);
    m_apk->setResolving(true);
    tryPair(r, 0);
}

void Cloud::tryPair(std::shared_ptr<Resolve> r, size_t i)
{
    if (i >= r->pairs.size()) {
        m_apk->setResolving(false);
        m_apk->candidatesFailed("the Roon cloud accepts none of the APK's key candidates");
        return r->done(false, "arcv2: the Roon cloud accepts none of the app's keys; Loom ARC is getting them again");
    }
    const auto [kid, sign] = r->pairs[i];
    signedRequestWith(kid, fromHex(sign), "POST", m_config.bases.auth + "/1/auth/arcv2?format=json", r->body,
                      "application/json", "", [this, r, i, kid, sign](http::Response &resp) {
        if (resp.status == 403 || resp.status == 401)
            return tryPair(r, i + 1);   // not this pair
        if (!resp.ok() || resp.body.empty() || resp.body[0] != '{') {
            m_apk->setResolving(false);   // not a key problem: stop
            return r->done(false, "arcv2: " + httpError(resp));
        }
        const Bytes ent = base64Decode(jstr(parseJsonObject(resp.body), "mobileAppEntitlement"));
        std::string entKey;
        std::vector<std::string> rest;
        for (const auto &k : m_apk->keyCandidates()) {
            if (k == sign)
                continue;
            if (entKey.empty() && crypto::boxOpenEasy(ent, fromHex(k), r->sk))
                entKey = k;
            else
                rest.push_back(k);
        }
        if (entKey.empty() || rest.size() != 2) {
            m_apk->setResolving(false);
            return r->done(false, entKey.empty() ? "arcv2: no key candidate opens the entitlement"
                                                 : "arcv2: unexpected key candidates in the app");
        }
        logInfo("arcd: arcv2 accepted key pair {} of {}", i + 1, r->pairs.size());
        m_apk->resolved(kid, sign, entKey, rest[0], rest[1]);
        finishGrant(resp, r->pk, r->sk, r->done);
    });
}

void Cloud::finishGrant(http::Response &resp, const Bytes &grantPk, const Bytes &grantSk, Done done)
{
    if (!resp.ok() || resp.body.empty() || resp.body[0] != '{')
        return done(false, "arcv2: " + httpError(resp));
    const Json g = parseJsonObject(resp.body);
    const Bytes ent = base64Decode(jstr(g, "mobileAppEntitlement"));
    auto opened = crypto::boxOpenEasy(ent, m_config.constants.entitlementKey, grantSk);
    if (!opened)
        return done(false, "arcv2: the entitlement did not open with the entitlement key");
    const Json e = parseJsonObject(*opened);
    auto &st = m_store.data();
    st["grantSk"] = toHex(grantSk);
    st["grantPk"] = toHex(grantPk);
    st["entitlement"] = e;
    st["servicesEntitlement"] = jstr(g, "servicesEntitlement");
    // The real cloud sends an ISO 8601 UTC string ("2026-12-11T12:47:00.5411528Z", about 3 h after the grant).
    const Json &rt = jget(g, "refreshTime");
    st["refreshTime"] = rt.is_string() ? parseIsoTime(rt.get<std::string>()) : jint64(g, "refreshTime");
    m_store.save();
    logInfo("arcd: ARC entitlement granted, valid until {}", isoTime(jdouble(e, "end")));
    done(true, Json::object());
}

int64_t Cloud::grantRenewAt() const
{
    const auto &st = m_store.data();
    int64_t at = jint64(st, "refreshTime");
    const int64_t end = int64_t(jdouble(jget(st, "entitlement"), "end"));
    if (end > 0 && (at == 0 || end < at))
        at = end;
    return at;
}

bool Cloud::grantNeedsRenewal(int64_t margin) const
{
    if (jstr(m_store.data(), "servicesEntitlement").empty())
        return true;
    const int64_t at = grantRenewAt();
    return at > 0 && std::time(nullptr) >= at - margin;
}

void Cloud::withGrant(std::function<void(bool, const std::string &)> fn)
{
    if (!loggedIn())
        return fn(false, "not logged in");
    if (!grantNeedsRenewal())
        return fn(true, {});
    m_grantWaiters.push_back(std::move(fn));
    if (m_granting)
        return;
    m_granting = true;
    grant([this](bool ok, const Json &r) {
        auto retryWithLogin = [this](std::function<void(bool, const std::string &)> finish) {
            // The account token may have expired: get a fresh one from the SSO access token once.
            const std::string access = jstr(m_store.data(), "accessToken");
            if (access.empty())
                return finish(false, "login required");
            http::Request a;
            a.method = "POST";
            a.url = m_config.bases.accounts + "/accounts/3/login";
            a.headers = {{"Content-Type", "application/x-www-form-urlencoded;charset=utf-8"}};
            a.body = "token=" + http::urlEncode(access);
            applyCloudTls(a);
            http::Client::instance().send(a, [this, finish](http::Response &resp) {
                const Json lr = parseJsonObject(resp.body);
                if (!resp.ok() || jstr(lr, "status") != "Success")
                    return finish(false, "login required");
                m_store["accountToken"] = jstr(lr, "token");
                m_store.save();
                grant([finish](bool ok2, const Json &r2) { finish(ok2, ok2 ? std::string() : jstr(r2)); });
            });
        };
        auto finish = [this](bool ok2, const std::string &err) {
            m_granting = false;
            auto waiters = std::move(m_grantWaiters);
            m_grantWaiters.clear();
            for (auto &w : waiters)
                w(ok2, err);
        };
        if (ok)
            return finish(true, {});
        logWarning("arcd: grant renewal failed: {}", jstr(r));
        retryWithLogin(finish);
    });
}

void Cloud::signedRequest(const std::string &method, const std::string &url, const std::string &body,
                          const std::string &ctype, const std::string &token, std::function<void(http::Response &)> done)
{
    signedRequestWith(m_config.constants.keyId, m_config.constants.signKey, method, url, body, ctype, token, std::move(done));
}

void Cloud::signedRequestWith(const std::string &keyId, const Bytes &signKey, const std::string &method,
                              const std::string &url, const std::string &body, const std::string &ctype,
                              const std::string &token, std::function<void(http::Response &)> done)
{
    http::Request r;
    r.method = method;
    r.url = url;
    r.body = body;
    const std::string date = crypto::httpDate(std::time(nullptr));
    const std::string toSign = crypto::signingString(method, body, ctype, date, http::pathAndQuery(url));
    r.headers.emplace_back("Roon-Date", date);
    r.headers.emplace_back("Authorization",
                           crypto::authorization(keyId, token, signKey, toSign));
    if (!ctype.empty())
        r.headers.emplace_back("Content-Type", ctype);
    r.acceptGzip = true;
    applyCloudTls(r);
    http::Client::instance().send(r, std::move(done));
}

void Cloud::discover(Done done)
{
    withGrant([this, done](bool ok, const std::string &err) {
        if (!ok)
            return done(false, err);
        signedRequest("GET", m_config.bases.roonservice + "/2/arc/discover?refresh=true", "", "",
                      jstr(m_store.data(), "servicesEntitlement"), [done](http::Response &resp) {
            if (!resp.ok())
                return done(false, "discover: " + httpError(resp));
            const Json j = parseJsonObject(resp.body);
            done(true, j.contains("cores") && j["cores"].is_array() ? j["cores"] : Json::array());
        });
    });
}

void Cloud::keypair(const std::string &coreId,
                    std::function<void(bool, const CoreKeypair &, const std::string &)> done)
{
    withGrant([this, coreId, done](bool ok, const std::string &err) {
        if (!ok)
            return done(false, {}, err);
        signedRequest("GET", m_config.bases.roonservice + "/2/arc/" + coreId + "/keypair", "", "",
                      jstr(m_store.data(), "servicesEntitlement"), [this, coreId, done](http::Response &resp) {
            if (!resp.ok())
                return done(false, {}, "keypair: " + httpError(resp));
            const Json kp = parseJsonObject(resp.body);
            const Bytes &A = m_config.constants.serverKeypairA, &B = m_config.constants.serverKeypairB;
            auto open = [&](const std::string &hex) -> std::optional<Bytes> {
                const Bytes raw = fromHex(hex);
                if (auto o = crypto::boxOpenEasy(raw, A, B))
                    return o;
                return crypto::boxOpenEasy(raw, B, A);
            };
            const Json &tx = jget(kp, "transmitKey"), &rx = jget(kp, "receiveKey");
            auto t = open(jstr(tx, "publicKey")), rp = open(jstr(rx, "publicKey")), rs = open(jstr(rx, "privateKey"));
            if (!t || !rp || !rs)
                return done(false, {}, "keypair: a key field did not open with either constant order");
            CoreKeypair k;
            k.keypairId = jstr(kp, "keypairId");
            k.coreId = coreId;
            k.transmitPk = *t;
            k.receivePk = *rp;
            k.receiveSk = *rs;
            k.validTo = parseIsoTime(jstr(rx, "validTo"));
            if (k.validTo == 0)
                k.validTo = int64_t(std::time(nullptr)) + 3600;
            // The phone clock may be off; the cloud's Date header gives the real span.
            if (const std::string d = resp.header("date"); !d.empty()) {
                std::tm tm {};
                if (strptime(d.c_str(), "%a, %d %b %Y %H:%M:%S GMT", &tm)) {
                    const int64_t serverNow = timegm(&tm);
                    k.validTo = int64_t(std::time(nullptr)) + (k.validTo - serverNow);
                }
            }
            done(true, k, {});
        });
    });
}

void Cloud::playbackUri(const std::string &coreId, const std::string &trackId, const std::string &quality, Done done)
{
    withGrant([this, coreId, trackId, quality, done](bool ok, const std::string &err) {
        if (!ok)
            return done(false, err);
        const Json body = {{"mobileId", jstr(m_store.data(), "mobileId")}, {"trackId", trackId}, {"quality", quality},
                           {"deviceTakeover", "allow"}};
        signedRequest("POST", m_config.bases.roonservice + "/2/arc/" + coreId + "/playbackuri", dumpJson(body),
                      "application/json", jstr(m_store.data(), "servicesEntitlement"), [done](http::Response &resp) {
            if (!resp.ok())
                return done(false, "playbackuri: " + httpError(resp));
            done(true, parseJsonObject(resp.body));
        });
    });
}

void Cloud::arcSync(const Json &body, Done done)
{
    withGrant([this, body, done](bool ok, const std::string &err) {
        if (!ok)
            return done(false, err);
        signedRequest("POST", m_config.bases.roonservice + "/2/arc/sync", dumpJson(body), "application/json",
                      jstr(m_store.data(), "servicesEntitlement"), [done](http::Response &resp) {
            if (!resp.ok())
                return done(false, "arc/sync: " + httpError(resp));
            bool okj = false;
            Json j = parseJson(std::string_view(resp.body), &okj);
            if (!okj || !j.is_object())
                return done(false, "arc/sync: not JSON");
            done(true, j);
        });
    });
}

void Cloud::logout()
{
    auto &st = m_store.data();
    for (const char *k : {"verifier", "accessToken", "accountToken", "accountTokenExpires", "userId", "email", "grantSk",
                          "grantPk", "entitlement", "servicesEntitlement", "refreshTime", "keypairs", "cores", "coreId",
                          "profileId", "endpoints", "syncTokens"})
        st.erase(k);
    m_store.save();
}

} // namespace arc
