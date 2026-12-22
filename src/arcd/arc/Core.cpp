#include <cctype>
#include "Core.h"

#include "Crypto.h"

#include "base/Log.h"

#include <memory>

namespace arc {

using namespace loom::base;

bool safeRouteId(const std::string &id)
{
    if (id.empty() || id.size() > 200 || id.find("..") != std::string::npos)
        return false;
    for (unsigned char c : id)
        if (!std::isalnum(c) && c != ':' && c != '-' && c != '_' && c != '.' && c != '=' && c != '+')
            return false;
    return true;
}

CoreConnection::CoreConnection(const Config &config) : m_config(config) {}

void CoreConnection::setCore(const std::string &coreId, std::vector<std::string> endpoints)
{
    if (coreId != m_coreId)
        m_endpoint.clear();
    m_coreId = coreId;
    m_endpoints.clear();
    for (auto &e : endpoints) {
        std::string n = http::normalizeEndpoint(e);
        if (!n.empty() && std::find(m_endpoints.begin(), m_endpoints.end(), n) == m_endpoints.end())
            m_endpoints.push_back(n);
    }
}

bool CoreConnection::isCoreUrl(const std::string &url) const
{
    for (const auto &e : m_endpoints)
        if (url.starts_with(e + "/"))
            return true;
    return !m_endpoint.empty() && url.starts_with(m_endpoint + "/");
}

http::Request CoreConnection::coreRequest(const std::string &url) const
{
    http::Request r;
    r.url = url;
    r.tls = http::Tls::Pin;
    r.pin = m_config.corePin;
    return r;
}

void CoreConnection::cancelRace()
{
    for (auto id : m_raceIds)
        http::Client::instance().cancel(id);
    m_raceIds.clear();
}

void CoreConnection::race(std::function<void(bool, const std::string &, const std::string &)> done)
{
    cancelRace();
    if (m_endpoints.empty() || !m_kp.valid())
        return done(false, {}, m_endpoints.empty() ? "no endpoints" : "no keypair");
    struct RaceState {
        size_t pending = 0;
        bool decided = false;
        bool keypairRejected = false;
        std::string lastError;
    };
    auto st = std::make_shared<RaceState>();
    st->pending = m_endpoints.size();
    const std::string body = crypto::seal(dumpJson(Json {{"coreId", m_coreId}}), m_kp.transmitPk);
    // Try the last winner first among equals: all run in parallel anyway.
    for (const auto &ep : m_endpoints) {
        http::Request r = coreRequest(ep + "/hello");
        r.method = "POST";
        r.body = body;
        r.headers = {{"Content-Type", "application/json"}, {"X-RoonMobile-Keypair-Id", m_kp.keypairId}};
        r.connectTimeoutMs = 5000;
        r.timeoutMs = 8000;
        const uint64_t id = http::Client::instance().send(r, [this, st, ep, done](http::Response &resp) {
            if (st->decided)
                return;
            --st->pending;
            if (resp.status == 200 && !resp.header("x-roonmobile-keypair-id").empty()) {
                st->decided = true;
                // The others lose: stop them (this one is already finished).
                auto ids = std::move(m_raceIds);
                m_raceIds.clear();
                for (auto other : ids)
                    http::Client::instance().cancel(other);
                m_endpoint = ep;
                logInfo("arcd: Core reachable at {}", ep);
                return done(true, ep, {});
            }
            if (resp.status == 500)
                st->keypairRejected = true;
            st->lastError = ep + ": " + (resp.error.empty() ? "HTTP " + std::to_string(resp.status) : resp.error);
            if (st->pending == 0) {
                st->decided = true;
                m_raceIds.clear();
                done(false, {}, st->keypairRejected ? "keypair" : st->lastError);
            }
        });
        m_raceIds.push_back(id);
    }
}

std::optional<Json> CoreConnection::openReply(const http::Response &r, std::string *error) const
{
    if (r.body.empty())
        return Json();
    const std::string kpid = r.header("x-roonmobile-keypair-id");
    if (kpid.empty()) {
        bool ok = false;
        Json j = parseJson(r.body, &ok);
        if (ok)
            return j;
        *error = "unsealed non-JSON reply";
        return std::nullopt;
    }
    if (kpid != m_kp.keypairId) {
        *error = "reply sealed for an unknown keypair " + kpid;
        return std::nullopt;
    }
    auto opened = crypto::sealOpen(r.body, m_kp.receivePk, m_kp.receiveSk);
    if (!opened) {
        *error = "reply did not open";
        return std::nullopt;
    }
    bool ok = false;
    Json j = parseJson(*opened, &ok);
    if (!ok) {
        *error = "opened reply is not JSON";
        return std::nullopt;
    }
    return j;
}

uint64_t CoreConnection::call(const std::string &route, const Json &body, std::function<void(CoreReply &)> done, int timeoutMs)
{
    const bool refused = route.starts_with("/coreupdate");   // never: it starts a Core update
    if (refused || m_endpoint.empty() || !m_kp.valid()) {
        Loop::instance().invokeLater([done, refused] {
            CoreReply r;
            r.error = refused ? "refused" : "not connected";
            done(r);
        });
        return 0;
    }
    http::Request r = coreRequest(m_endpoint + route);
    r.headers = {{"X-RoonMobile-Keypair-Id", m_kp.keypairId}};
    r.acceptGzip = true;
    r.timeoutMs = timeoutMs;
    if (!body.is_null()) {
        r.method = "POST";
        r.body = crypto::seal(dumpJson(body), m_kp.transmitPk);
        r.headers.emplace_back("Content-Type", "application/json");
    }
    return http::Client::instance().send(r, [this, done](http::Response &resp) {
        CoreReply out;
        out.status = resp.status;
        if (!resp.error.empty()) {
            out.error = resp.error;
            return done(out);
        }
        if (resp.status < 200 || resp.status >= 300) {
            out.text = resp.body.substr(0, 300);
            return done(out);
        }
        std::string err;
        auto j = openReply(resp, &err);
        if (j)
            out.value = std::move(*j);
        else if (resp.header("content-type").starts_with("text/plain"))
            out.text = resp.body;   // unsealed: a share link
        else
            out.error = err;
        done(out);
    });
}

uint64_t CoreConnection::page(const std::string &route, const Json &body, PageHandlers h)
{
    if (m_endpoint.empty() || !m_kp.valid()) {
        Loop::instance().invokeLater([h] {
            if (h.onDone)
                h.onDone(false, "not connected", 0);
        });
        return 0;
    }
    http::Request r = coreRequest(m_endpoint + route);
    r.method = "POST";
    r.headers = {{"X-RoonMobile-Keypair-Id", m_kp.keypairId}, {"Content-Type", "application/json"}};
    r.body = crypto::seal(dumpJson(body), m_kp.transmitPk);
    r.forbidReuse = true;
    r.timeoutMs = 120000;
    struct PageState {
        std::unique_ptr<MultipartParser> parser;
        bool finished = false;
        std::string error;
    };
    auto st = std::make_shared<PageState>();
    const CoreKeypair kp = m_kp;
    http::StreamHandlers sh;
    sh.onHeaders = [st, kp, h](const http::Response &head) {
        if (head.status != 200) {
            st->error = "HTTP " + std::to_string(head.status);
            return true;   // let the (short) error body arrive, then report
        }
        const std::string b = MultipartParser::boundaryFrom(head.header("content-type"));
        if (b.empty()) {
            st->error = "not a multipart reply";
            return false;
        }
        st->parser = std::make_unique<MultipartParser>(b);
        st->parser->onPart = [st, kp, h](MultipartPart &p) {
            PageFragment f;
            f.type = p.header("x-roonlabs-fragment-type");
            f.id = p.header("x-roonlabs-fragment-id");
            if (p.header("content-type").starts_with("application/json") && !p.body.empty()) {
                const std::string ppk = p.header("x-roonmobile-keypair-id");
                if (!ppk.empty() && ppk != kp.keypairId) {
                    logWarning("arcd: page part sealed for unknown keypair {}", ppk);
                    return;
                }
                auto opened = crypto::sealOpen(p.body, kp.receivePk, kp.receiveSk);
                if (!opened) {
                    logWarning("arcd: page part {} did not open", f.type);
                    return;
                }
                std::optional<Bytes> plain = opened;
                if (p.header("content-encoding") == "gzip" || (opened->size() > 2 && (*opened)[0] == '\x1f' && (*opened)[1] == '\x8b'))
                    plain = crypto::gunzip(*opened);
                if (!plain) {
                    logWarning("arcd: page part {} did not gunzip", f.type);
                    return;
                }
                bool ok = false;
                f.value = parseJson(*plain, &ok);
                if (!ok) {
                    logWarning("arcd: page part {} is not JSON", f.type);
                    return;
                }
            }
            if (h.onFragment)
                h.onFragment(f);
        };
        return true;
    };
    sh.onData = [st](std::string_view chunk) {
        if (!st->parser)
            return http::DataResult::Continue;
        if (!st->parser->feed(chunk)) {
            st->error = "multipart framing error";
            return http::DataResult::Stop;
        }
        return st->parser->done() ? http::DataResult::Stop : http::DataResult::Continue;
    };
    sh.onDone = [st, h](http::Response &resp) {
        if (!h.onDone)
            return;
        if (st->parser && st->parser->done())
            return h.onDone(true, {}, resp.status ? resp.status : 200);
        std::string err = st->error;
        if (err.empty())
            err = resp.error.empty() ? "page ended before its closing boundary" : resp.error;
        h.onDone(false, err, resp.status);
    };
    return http::Client::instance().stream(r, sh);
}

// ARC's ImageHelpers.populateImageSpec: `__ROON_IMAGE_SIZE_ASPECT__` takes `<a>by<b>_<n>[w|h|sq]` (a bare `300sq` is a
// 404 there), `__ROON_IMAGE_SIZE__` takes the bare pixel count (`300`; `300sq` is a 500 on a cover that is not square,
// SV01's on a real Core). `scale` may be given in either form ("300sq", "1by1_300sq", "4by3_1080w"); each token gets its own.
std::string fillImageTokens(std::string url, const std::string &scale)
{
    if (scale.empty())
        return url;
    const bool hasAspect = scale.find("by") != std::string::npos;
    std::string px;
    for (size_t i = hasAspect ? scale.find('_') + 1 : 0; i < scale.size() && std::isdigit(static_cast<unsigned char>(scale[i])); ++i)
        px += scale[i];
    const std::string aspect = hasAspect ? scale : px.empty() ? scale : "1by1_" + px + "sq";
    for (const auto &[tok, val] : {std::pair<std::string, std::string>{"__ROON_IMAGE_SIZE_ASPECT__", aspect},
                                   {"__ROON_IMAGE_SIZE__", px.empty() ? scale : px}})
        for (size_t p; (p = url.find(tok)) != std::string::npos;)
            url.replace(p, tok.size(), val);
    return url;
}

std::string CoreConnection::expandApiUri(const std::string &uri, const std::string &scale) const
{
    if (!uri.starts_with("api:") || m_endpoint.empty())
        return uri;
    return fillImageTokens(m_endpoint + "/" + uri.substr(4), scale);
}

void CoreConnection::expandAll(Json &j) const
{
    if (j.is_string()) {
        const auto &s = j.get_ref<const std::string &>();
        if (s.starts_with("api:"))
            j = expandApiUri(s);
    } else if (j.is_object() || j.is_array()) {
        for (auto &v : j)
            expandAll(v);
    }
}

} // namespace arc
