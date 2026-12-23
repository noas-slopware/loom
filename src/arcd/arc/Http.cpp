#include "Http.h"

#include "base/Log.h"
#include "base/Strings.h"

#include <curl/curl.h>
#include <netinet/in.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <sys/epoll.h>
#include <sys/socket.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <set>

namespace arc::http {

using namespace loom::base;

struct Client::Transfer {
    uint64_t id = 0;
    CURL *easy = nullptr;
    curl_slist *headers = nullptr;
    Request req;
    StreamHandlers h;
    bool collect = false;
    Response resp;
    bool headersDone = false;
    bool stop = false;
    bool added = false;
    std::string pinStorage;
    char errbuf[CURL_ERROR_SIZE] = {0};
};

namespace {

// Pins live for the process (a handful of distinct values); OpenSSL holds plain pointers to them.
const std::string *internPin(const std::string &pin)
{
    static std::mutex mu;
    static std::set<std::string> pins;
    std::lock_guard lock(mu);
    return &*pins.insert(pin).first;
}

int pinIndex()
{
    static int idx = SSL_CTX_get_ex_new_index(0, nullptr, nullptr, nullptr, nullptr);
    return idx;
}

int verifyPinned(int preverify, X509_STORE_CTX *store)
{
    (void)preverify;
    if (X509_STORE_CTX_get_error_depth(store) > 0)
        return 1;   // the chain does not matter, only the leaf
    SSL *ssl = static_cast<SSL *>(X509_STORE_CTX_get_ex_data(store, SSL_get_ex_data_X509_STORE_CTX_idx()));
    if (!ssl)
        return 0;
    auto *pin = static_cast<const std::string *>(SSL_CTX_get_ex_data(SSL_get_SSL_CTX(ssl), pinIndex()));
    X509 *cert = X509_STORE_CTX_get_current_cert(store);
    if (!pin || !cert)
        return 0;
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int n = 0;
    if (!X509_digest(cert, EVP_sha256(), md, &n) || n != pin->size() || std::memcmp(md, pin->data(), n) != 0) {
        X509_STORE_CTX_set_error(store, X509_V_ERR_CERT_REJECTED);
        return 0;
    }
    X509_STORE_CTX_set_error(store, X509_V_OK);
    return 1;
}

std::string lower(std::string s)
{
    for (auto &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

Client &Client::instance()
{
    static Client c;
    return c;
}

Client::Client()
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    m_multi = curl_multi_init();
    curl_multi_setopt(m_multi, CURLMOPT_SOCKETFUNCTION, &Client::socketCb);
    curl_multi_setopt(m_multi, CURLMOPT_SOCKETDATA, this);
    curl_multi_setopt(m_multi, CURLMOPT_TIMERFUNCTION, &Client::timerCb);
    curl_multi_setopt(m_multi, CURLMOPT_TIMERDATA, this);
    m_timer.setSingleShot(true);
    m_timer.setCallback([this] { action(CURL_SOCKET_TIMEOUT, 0); });
    if (const char *e = getenv("ARC_LOOPBACK_ONLY"); e && *e && std::string(e) != "0")
        m_loopbackOnly = true;
}

Client::~Client()
{
    m_life.reset();
    for (auto &[id, t] : m_transfers) {
        if (t->added)
            curl_multi_remove_handle(m_multi, t->easy);
        curl_easy_cleanup(t->easy);
        curl_slist_free_all(t->headers);
    }
    m_transfers.clear();
    m_watches.clear();
    curl_multi_cleanup(m_multi);
}

uint64_t Client::send(Request req, std::function<void(Response &)> done)
{
    StreamHandlers h;
    h.onDone = std::move(done);
    return start(std::move(req), std::move(h), true);
}

uint64_t Client::stream(Request req, StreamHandlers handlers) { return start(std::move(req), std::move(handlers), false); }

namespace {
// /coreupdate starts a Core update: no request may ever reach it, however the URL is spelled.
bool forbiddenUrl(const std::string &url)
{
    std::string d;
    for (size_t i = 0; i < url.size(); ++i) {
        if (url[i] == '%' && i + 2 < url.size() && std::isxdigit(static_cast<unsigned char>(url[i + 1]))
            && std::isxdigit(static_cast<unsigned char>(url[i + 2]))) {
            d += char(std::stoi(url.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            d += url[i];
        }
    }
    d = lower(d);
    return d.find("coreupdate") != std::string::npos || d.find("/link/resolve") != std::string::npos;
}
} // namespace

uint64_t Client::start(Request req, StreamHandlers handlers, bool collect)
{
    if (forbiddenUrl(req.url)) {
        logError("arcd: refusing a request to a forbidden Core route");
        const uint64_t id = ++m_nextId;
        Loop::instance().invokeLater([h = std::move(handlers)]() mutable {
            Response r;
            r.error = "refused";
            if (h.onDone)
                h.onDone(r);
        }, m_life.guard());
        return id;
    }
    auto t = std::make_unique<Transfer>();
    t->id = ++m_nextId;
    t->req = std::move(req);
    t->h = std::move(handlers);
    t->collect = collect;
    CURL *e = curl_easy_init();
    t->easy = e;
    const Request &r = t->req;
    curl_easy_setopt(e, CURLOPT_URL, r.url.c_str());
    curl_easy_setopt(e, CURLOPT_PRIVATE, t.get());
    curl_easy_setopt(e, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(e, CURLOPT_ERRORBUFFER, t->errbuf);
    curl_easy_setopt(e, CURLOPT_HTTP_VERSION, long(CURL_HTTP_VERSION_1_1));
    curl_easy_setopt(e, CURLOPT_WRITEFUNCTION, &Client::writeCb);
    curl_easy_setopt(e, CURLOPT_WRITEDATA, t.get());
    curl_easy_setopt(e, CURLOPT_HEADERFUNCTION, &Client::headerCb);
    curl_easy_setopt(e, CURLOPT_HEADERDATA, t.get());
    curl_easy_setopt(e, CURLOPT_OPENSOCKETFUNCTION, &Client::openSocketCb);
    curl_easy_setopt(e, CURLOPT_OPENSOCKETDATA, this);
    curl_easy_setopt(e, CURLOPT_CONNECTTIMEOUT_MS, long(r.connectTimeoutMs));
    curl_easy_setopt(e, CURLOPT_TIMEOUT_MS, long(r.timeoutMs));
    curl_easy_setopt(e, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(e, CURLOPT_PROTOCOLS_STR, "https,http");
    if (r.followRedirects) {
        curl_easy_setopt(e, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(e, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(e, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    }
    if (r.forbidReuse)
        curl_easy_setopt(e, CURLOPT_FORBID_REUSE, 1L);
    if (r.acceptGzip)
        curl_easy_setopt(e, CURLOPT_ACCEPT_ENCODING, "gzip");
    // libcurl itself doesn't read this one (the curl program does): the AppImage's libcurl has Debian's path built in.
    static const char *caFile = std::getenv("SSL_CERT_FILE");
    if (caFile && *caFile)
        curl_easy_setopt(e, CURLOPT_CAINFO, caFile);
    if (r.tls == Tls::Pin) {
        t->pinStorage = r.pin;
        curl_easy_setopt(e, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(e, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(e, CURLOPT_SSL_SESSIONID_CACHE, 0L);
        curl_easy_setopt(e, CURLOPT_SSL_CTX_FUNCTION, &Client::sslCtxCb);
        curl_easy_setopt(e, CURLOPT_SSL_CTX_DATA, const_cast<std::string *>(internPin(t->pinStorage)));
    }
    if (r.method == "GET") {
        curl_easy_setopt(e, CURLOPT_HTTPGET, 1L);
    } else if (r.method == "HEAD") {
        curl_easy_setopt(e, CURLOPT_NOBODY, 1L);
    } else {
        curl_easy_setopt(e, CURLOPT_POST, 1L);
        curl_easy_setopt(e, CURLOPT_POSTFIELDSIZE_LARGE, curl_off_t(r.body.size()));
        curl_easy_setopt(e, CURLOPT_POSTFIELDS, t->req.body.data());
        if (r.method != "POST")
            curl_easy_setopt(e, CURLOPT_CUSTOMREQUEST, r.method.c_str());
    }
    bool haveCtype = false;
    for (const auto &[k, v] : r.headers) {
        if (lower(k) == "content-type")
            haveCtype = true;
        t->headers = curl_slist_append(t->headers, (k + ": " + v).c_str());
    }
    t->headers = curl_slist_append(t->headers, "Expect:");
    if (!haveCtype && r.method != "GET" && r.method != "HEAD")
        t->headers = curl_slist_append(t->headers, "Content-Type:");   // never curl's form default
    curl_easy_setopt(e, CURLOPT_HTTPHEADER, t->headers);

    const uint64_t id = t->id;
    Transfer *raw = t.get();
    m_transfers.emplace(id, std::move(t));
    // Never inside the caller's stack: add on the next iteration.
    Loop::instance().invokeLater([this, raw, id] {
        if (m_transfers.count(id))
            addNow(raw);
    }, m_life.guard());
    return id;
}

void Client::addNow(Transfer *t)
{
    if (m_depth > 0) {
        m_deferred.push_back([this, id = t->id] {
            auto it = m_transfers.find(id);
            if (it != m_transfers.end())
                addNow(it->second.get());
        });
        return;
    }
    t->added = true;
    curl_multi_add_handle(m_multi, t->easy);
}

void Client::cancel(uint64_t id)
{
    auto it = m_transfers.find(id);
    if (it == m_transfers.end())
        return;
    Transfer *t = it->second.get();
    t->h = {};
    t->stop = true;
    if (m_depth > 0) {
        m_deferred.push_back([this, id] { cancel(id); });
        return;
    }
    if (t->added)
        curl_multi_remove_handle(m_multi, t->easy);
    curl_easy_cleanup(t->easy);
    curl_slist_free_all(t->headers);
    m_transfers.erase(it);
}

void Client::resume(uint64_t id)
{
    if (m_depth > 0) {
        m_deferred.push_back([this, id] { resume(id); });
        return;
    }
    auto it = m_transfers.find(id);
    if (it == m_transfers.end() || !it->second->added)
        return;
    curl_easy_pause(it->second->easy, CURLPAUSE_CONT);
    runDeferred();
    checkDone();
}

bool Client::isActive(uint64_t id) const { return m_transfers.count(id) != 0; }

void Client::action(int fd, int flags)
{
    int running = 0;
    ++m_depth;
    curl_multi_socket_action(m_multi, fd, flags, &running);
    --m_depth;
    runDeferred();
    checkDone();
}

void Client::runDeferred()
{
    while (m_depth == 0 && !m_deferred.empty()) {
        auto d = std::move(m_deferred);
        m_deferred.clear();
        for (auto &fn : d)
            fn();
    }
}

void Client::checkDone()
{
    if (m_depth > 0)
        return;
    int left = 0;
    while (CURLMsg *msg = curl_multi_info_read(m_multi, &left)) {
        if (msg->msg != CURLMSG_DONE)
            continue;
        Transfer *t = nullptr;
        curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, reinterpret_cast<char **>(&t));
        if (t)
            finish(t, msg->data.result);
    }
}

void Client::finish(Transfer *t, int code)
{
    const uint64_t id = t->id;
    curl_multi_remove_handle(m_multi, t->easy);
    t->added = false;
    long status = 0;
    curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
    if (status)
        t->resp.status = status;
    if (t->stop) {
        t->resp.stoppedByCaller = true;
    } else if (code != CURLE_OK) {
        t->resp.error = t->errbuf[0] ? std::string(t->errbuf) : std::string(curl_easy_strerror(CURLcode(code)));
    }
    auto it = m_transfers.find(id);
    std::unique_ptr<Transfer> owned = std::move(it->second);
    m_transfers.erase(it);
    curl_easy_cleanup(owned->easy);
    curl_slist_free_all(owned->headers);
    owned->easy = nullptr;
    if (owned->h.onDone)
        owned->h.onDone(owned->resp);
}

int Client::socketCb(void *, int s, int what, void *userp, void *)
{
    auto *self = static_cast<Client *>(userp);
    if (what == CURL_POLL_REMOVE) {
        self->m_watches.erase(s);
        return 0;
    }
    uint32_t ev = 0;
    if (what & CURL_POLL_IN)
        ev |= EPOLLIN;
    if (what & CURL_POLL_OUT)
        ev |= EPOLLOUT;
    auto it = self->m_watches.find(s);
    if (it != self->m_watches.end()) {
        it->second->setEvents(ev);
    } else {
        self->m_watches.emplace(s, std::make_unique<IoWatch>(s, ev, [self, s](uint32_t revents) {
            int flags = 0;
            if (revents & (EPOLLIN | EPOLLHUP))
                flags |= CURL_CSELECT_IN;
            if (revents & EPOLLOUT)
                flags |= CURL_CSELECT_OUT;
            if (revents & EPOLLERR)
                flags |= CURL_CSELECT_ERR;
            self->action(s, flags);
        }));
    }
    return 0;
}

int Client::timerCb(void *, long timeoutMs, void *userp)
{
    auto *self = static_cast<Client *>(userp);
    if (timeoutMs < 0)
        self->m_timer.stop();
    else
        self->m_timer.start(int(timeoutMs));
    return 0;
}

size_t Client::headerCb(char *ptr, size_t size, size_t n, void *userp)
{
    auto *t = static_cast<Transfer *>(userp);
    std::string_view line(ptr, size * n);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        line.remove_suffix(1);
    if (line.starts_with("HTTP/")) {
        t->resp.headers.clear();
        const auto sp = line.find(' ');
        t->resp.status = sp == std::string_view::npos ? 0 : std::atol(std::string(line.substr(sp + 1, 3)).c_str());
        return size * n;
    }
    if (line.empty()) {
        if (t->resp.status >= 200 && !(t->resp.status >= 300 && t->resp.status < 400 && t->req.followRedirects)) {
            t->headersDone = true;
            if (t->h.onHeaders && !t->h.onHeaders(t->resp)) {
                t->stop = true;
                return 0;
            }
        }
        return size * n;
    }
    const auto colon = line.find(':');
    if (colon != std::string_view::npos) {
        std::string k = lower(std::string(line.substr(0, colon)));
        std::string_view v = line.substr(colon + 1);
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
            v.remove_prefix(1);
        t->resp.headers[k] = std::string(v);
    }
    return size * n;
}

size_t Client::writeCb(char *ptr, size_t size, size_t n, void *userp)
{
    auto *t = static_cast<Transfer *>(userp);
    const size_t len = size * n;
    if (t->stop)
        return 0;
    if (t->collect) {
        t->resp.body.append(ptr, len);
        return len;
    }
    if (!t->h.onData)
        return len;
    switch (t->h.onData(std::string_view(ptr, len))) {
    case DataResult::Continue:
        return len;
    case DataResult::Pause:
        return CURL_WRITEFUNC_PAUSE;
    case DataResult::Stop:
        t->stop = true;
        return 0;
    }
    return len;
}

int Client::openSocketCb(void *clientp, int purpose, void *address)
{
    auto *self = static_cast<Client *>(clientp);
    auto *a = static_cast<curl_sockaddr *>(address);
    if (self->m_loopbackOnly) {
        bool loop = false;
        if (a->family == AF_INET) {
            auto *in = reinterpret_cast<sockaddr_in *>(&a->addr);
            loop = (ntohl(in->sin_addr.s_addr) >> 24) == 127;
        } else if (a->family == AF_INET6) {
            auto *in6 = reinterpret_cast<sockaddr_in6 *>(&a->addr);
            loop = IN6_IS_ADDR_LOOPBACK(&in6->sin6_addr);
        }
        if (!loop) {
            logWarning("arcd: refusing a non-loopback connection (loopback-only mode)");
            return CURL_SOCKET_BAD;
        }
    }
    (void)purpose;
    return socket(a->family, a->socktype | SOCK_CLOEXEC, a->protocol);
}

int Client::sslCtxCb(void *, void *sslctx, void *userp)
{
    auto *ctx = static_cast<SSL_CTX *>(sslctx);
    SSL_CTX_set_ex_data(ctx, pinIndex(), userp);
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, verifyPinned);
    return CURLE_OK;
}

std::string normalizeEndpoint(std::string url)
{
    for (size_t p; (p = url.find("[[")) != std::string::npos;)
        url.replace(p, 2, "[");
    for (size_t p; (p = url.find("]]")) != std::string::npos;)
        url.replace(p, 2, "]");
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos)
        return url;
    const size_t hostStart = scheme + 3;
    size_t hostEnd = url.find('/', hostStart);
    if (hostEnd == std::string::npos)
        hostEnd = url.size();
    std::string hostPort = url.substr(hostStart, hostEnd - hostStart);
    if (hostPort.find('[') == std::string::npos && std::count(hostPort.begin(), hostPort.end(), ':') > 1) {
        const size_t lastColon = hostPort.rfind(':');
        hostPort = "[" + hostPort.substr(0, lastColon) + "]" + hostPort.substr(lastColon);
        url = url.substr(0, hostStart) + hostPort + url.substr(hostEnd);
    }
    while (url.size() > hostStart && url.back() == '/')
        url.pop_back();
    return url;
}

std::string pathAndQuery(const std::string &url)
{
    const size_t scheme = url.find("://");
    const size_t slash = url.find('/', scheme == std::string::npos ? 0 : scheme + 3);
    return slash == std::string::npos ? std::string("/") : url.substr(slash);
}

std::string urlEncode(std::string_view s)
{
    std::string out;
    static const char hex[] = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += char(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

} // namespace arc::http
