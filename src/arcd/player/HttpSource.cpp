#include "HttpSource.h"

#include "base/Log.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace arc::player {

using namespace loom::base;

namespace {

// Attempts without a single new byte before the stream counts as failed: 0+1+2+3+4+5 s, enough for a switch from Wi-Fi to
// mobile data and the session's own reconnect.
int maxRetries()
{
    static const int n = [] {
        const char *e = std::getenv("ARC_STREAM_RETRIES");   // tests
        return e && *e ? std::atoi(e) : 6;
    }();
    return n;
}

// A starved reader waits this long on a silent connection. A network that went away without a word never ends its
// connections, and the Core answers a segment only once it is encoded.
std::chrono::seconds silenceLimit()
{
    static const std::chrono::seconds s = [] {
        const char *e = std::getenv("ARC_STREAM_SILENCE");   // tests
        return std::chrono::seconds(e && *e ? std::atoi(e) : 20);
    }();
    return s;
}

} // namespace

std::shared_ptr<HttpSource> HttpSource::open(http::Request request, Loop &loop, UrlProvider urls, size_t bufferBytes)
{
    std::shared_ptr<HttpSource> s(new HttpSource(std::move(request), loop, std::move(urls), bufferBytes));
    if (s->m_req.url.starts_with("file://")) {
        // A downloaded track (docs/arc-protocol.md 16.6): read straight from the file.
        s->m_fd = ::open(s->m_req.url.substr(7).c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st {};
        if (s->m_fd < 0 || ::fstat(s->m_fd, &st) < 0) {
            s->m_failed = true;
            s->m_error = std::string("cannot open the downloaded file: ") + std::strerror(errno);
        } else {
            s->m_size = st.st_size;
        }
        s->m_headers = true;
        return s;
    }
    std::weak_ptr<HttpSource> w = s;
    loop.post([w] {
        if (auto self = w.lock())
            self->startAt(0);
    });
    return s;
}

HttpSource::HttpSource(http::Request request, Loop &loop, UrlProvider urls, size_t bufferBytes)
    : m_req(std::move(request)), m_urls(std::move(urls)), m_loop(loop), m_cap(bufferBytes)
{
    m_req.timeoutMs = 0;   // streams last as long as they last
}

HttpSource::~HttpSource()
{
    if (m_fd >= 0)
        ::close(m_fd);
    const uint64_t t = m_transfer;
    if (t)
        m_loop.post([t] { http::Client::instance().cancel(t); });
}

void HttpSource::cancel()
{
    {
        std::lock_guard lock(m_mu);
        m_cancelled = true;
        m_cv.notify_all();
    }
    std::weak_ptr<HttpSource> w = weak_from_this();
    m_loop.post([w] {
        if (auto self = w.lock()) {
            if (self->m_transfer)
                http::Client::instance().cancel(self->m_transfer);
            self->m_transfer = 0;
        }
    });
}

void HttpSource::startAt(int64_t offset)
{
    if (m_transfer)
        http::Client::instance().cancel(m_transfer);
    m_transfer = 0;
    uint64_t attempt;
    {
        std::lock_guard lock(m_mu);
        if (m_cancelled)
            return;
        attempt = ++m_attempt;
        m_buf.clear();
        m_bufStart = offset;
        m_eof = false;
        m_failed = false;
        m_headers = false;
        m_paused = false;
        m_broken = false;
        m_restarting = false;
        m_retries = 0;
        m_skip = 0;
    }
    begin(offset, attempt);
}

void HttpSource::restart()
{
    if (m_transfer)
        http::Client::instance().cancel(m_transfer);
    m_transfer = 0;
    int64_t offset;
    uint64_t attempt;
    {
        std::lock_guard lock(m_mu);
        if (m_cancelled || m_eof)
            return;
        attempt = ++m_attempt;
        offset = m_bufStart + int64_t(m_buf.size());
        m_paused = false;
        m_broken = false;
        m_restarting = false;
        m_skip = 0;
        if (m_size >= 0 && offset >= m_size) {   // everything had arrived
            m_eof = true;
            m_cv.notify_all();
            return;
        }
    }
    begin(offset, attempt);
}

void HttpSource::begin(int64_t offset, uint64_t attempt)
{
    if (!m_urls)
        return request(m_req.url, offset, attempt);
    std::weak_ptr<HttpSource> w = weak_from_this();
    m_urls(std::exchange(m_refused, {}), [w, offset, attempt](const std::string &url) {
        auto self = w.lock();
        if (!self)
            return;
        {
            std::lock_guard lock(self->m_mu);
            if (attempt != self->m_attempt || self->m_cancelled)
                return;
            if (url.empty()) {
                self->m_refused = self->m_url;   // still the one to replace
                return self->attemptFailed("no new stream URL", 0);
            }
        }
        self->m_url = url;
        self->request(url, offset, attempt);
    });
}

void HttpSource::attemptFailed(const std::string &error, long status)
{
    // Refused again under a new URL: the server means it.
    const bool final = status >= 400 && status < 500 && status == m_errorStatus && m_retries > 0;
    m_error = error;
    m_errorStatus = status;
    if (!m_urls || final || m_retries >= maxRetries()) {
        m_failed = true;
        m_cv.notify_all();
        return;
    }
    if (m_buf.size() >= m_cap / 2 && m_pos >= m_bufStart) {
        m_broken = true;
        return;
    }
    logDebug("arcd: stream: {}, asking again ({})", error, m_retries + 1);
    restartIn(1000 * m_retries++);
}

void HttpSource::restartIn(int ms)
{
    if (m_restarting)
        return;
    m_restarting = true;
    std::weak_ptr<HttpSource> w = weak_from_this();
    m_loop.post([w, ms, attempt = m_attempt, &loop = m_loop] {
        Timer::singleShot(ms, [w, attempt] {
            auto self = w.lock();
            if (!self)
                return;
            {
                std::lock_guard lock(self->m_mu);
                if (attempt != self->m_attempt)
                    return;   // a seek started over meanwhile
            }
            self->restart();
        }, {}, loop);
    });
}

void HttpSource::request(const std::string &url, int64_t offset, uint64_t attempt)
{
    http::Request r = m_req;
    r.url = url;
    r.headers.emplace_back("Range", "bytes=" + std::to_string(offset) + "-");
    std::weak_ptr<HttpSource> w = weak_from_this();
    http::StreamHandlers h;
    h.onHeaders = [w, attempt, offset](const http::Response &head) {
        auto self = w.lock();
        if (!self)
            return false;
        std::lock_guard lock(self->m_mu);
        if (attempt != self->m_attempt)
            return false;
        if (head.status != 200 && head.status != 206) {
            self->m_refused = self->m_url;
            self->attemptFailed("HTTP " + std::to_string(head.status), head.status);
            return false;
        }
        self->m_ctype = head.header("content-type");
        const std::string cr = head.header("content-range");
        if (head.status == 206 && !cr.empty()) {
            const size_t slash = cr.find('/');
            if (slash != std::string::npos && cr.substr(slash + 1) != "*")
                self->m_size = std::stoll(cr.substr(slash + 1));
        } else if (head.status == 200) {
            const std::string cl = head.header("content-length");
            if (!cl.empty())
                self->m_size = std::stoll(cl);
            self->m_skip = offset;   // the server ignored Range: drop up to the offset
        }
        self->m_headers = true;
        self->m_cv.notify_all();
        return true;
    };
    h.onData = [w, attempt](std::string_view chunk) {
        auto self = w.lock();
        if (!self)
            return http::DataResult::Stop;
        std::lock_guard lock(self->m_mu);
        if (attempt != self->m_attempt || self->m_cancelled)
            return http::DataResult::Stop;
        if (self->m_skip > 0) {
            const size_t drop = std::min<size_t>(size_t(self->m_skip), chunk.size());
            chunk.remove_prefix(drop);
            self->m_skip -= int64_t(drop);
            if (chunk.empty())
                return http::DataResult::Continue;
        }
        if (self->m_buf.size() >= self->m_cap) {
            self->m_paused = true;
            return http::DataResult::Pause;
        }
        self->m_buf.append(chunk);
        self->m_retries = 0;
        self->m_error.clear();
        self->m_errorStatus = 0;
        self->m_cv.notify_all();
        return http::DataResult::Continue;
    };
    h.onDone = [w, attempt](http::Response &resp) {
        auto self = w.lock();
        if (!self)
            return;
        std::lock_guard lock(self->m_mu);
        if (attempt != self->m_attempt)
            return;
        self->m_transfer = 0;
        if (!resp.error.empty() && !resp.stoppedByCaller) {
            self->m_refused = self->m_url;
            self->attemptFailed(resp.error, 0);
        } else if (!resp.stoppedByCaller) {
            self->m_eof = true;
            if (self->m_size < 0)
                self->m_size = self->m_bufStart + int64_t(self->m_buf.size());
        }
        self->m_cv.notify_all();
    };
    m_transfer = http::Client::instance().stream(r, h);
}

long HttpSource::read(uint8_t *dst, size_t n)
{
    if (m_req.url.starts_with("file://")) {
        if (m_fd < 0 || m_cancelled)
            return -1;
        const ssize_t r = ::pread(m_fd, dst, n, m_pos);
        if (r < 0)
            return -1;
        m_pos += r;
        return long(r);
    }
    std::unique_lock lock(m_mu);
    for (;;) {
        if (m_cancelled)
            return -1;
        const int64_t have = m_bufStart + int64_t(m_buf.size()) - m_pos;
        if (m_pos >= m_bufStart && have > 0) {
            const size_t k = std::min<size_t>(n, size_t(have));
            std::memcpy(dst, m_buf.data() + (m_pos - m_bufStart), k);
            m_pos += int64_t(k);
            // Drop what was read (keep 64 KiB behind for short backward seeks).
            const int64_t keep = 64 * 1024;
            if (m_pos - m_bufStart > 2 * keep) {
                const size_t drop = size_t(m_pos - m_bufStart - keep);
                m_buf.erase(0, drop);
                m_bufStart += int64_t(drop);
            }
            if (m_broken && m_buf.size() < m_cap / 2) {
                m_broken = false;
                restartIn(0);
            } else if (m_paused && m_buf.size() < m_cap / 2) {
                m_paused = false;
                std::weak_ptr<HttpSource> w = weak_from_this();
                m_loop.post([w] {
                    if (auto self = w.lock())
                        http::Client::instance().resume(self->m_transfer);
                });
            }
            return long(k);
        }
        if (m_failed)
            return -1;
        if (m_eof)
            return 0;
        const uint64_t attempt = m_attempt;
        if (m_cv.wait_for(lock, silenceLimit()) == std::cv_status::timeout && m_urls && attempt == m_attempt && !m_restarting
            && !m_cancelled && !m_failed && !m_eof && m_pos >= m_bufStart + int64_t(m_buf.size()))
            attemptFailed("the connection went silent", 0);
    }
}

bool HttpSource::seek(int64_t offset)
{
    if (m_req.url.starts_with("file://")) {
        if (m_fd < 0 || offset < 0 || offset > m_size)
            return false;
        m_pos = offset;
        return true;
    }
    std::unique_lock lock(m_mu);
    if (m_cancelled || offset < 0)
        return false;
    if (m_size >= 0 && offset > m_size)
        return false;
    // Inside what is buffered, or a little ahead of it on a live transfer: just move.
    const int64_t end = m_bufStart + int64_t(m_buf.size());
    if (offset >= m_bufStart && (offset <= end || (!m_eof && !m_failed && offset <= end + 256 * 1024 && offset >= m_pos))) {
        m_pos = offset;
        return true;
    }
    if (offset == m_size && m_size >= 0) {
        m_pos = offset;
        m_buf.clear();
        m_bufStart = offset;
        m_eof = true;
        return true;
    }
    m_pos = offset;
    m_buf.clear();
    m_bufStart = offset;
    m_eof = false;
    m_failed = false;
    ++m_attempt;   // ignore the old transfer's callbacks from now on
    std::weak_ptr<HttpSource> w = weak_from_this();
    lock.unlock();
    m_loop.post([w, offset] {
        if (auto self = w.lock())
            self->startAt(offset);
    });
    return true;
}

int64_t HttpSource::size()
{
    std::unique_lock lock(m_mu);
    m_cv.wait(lock, [&] { return m_headers || m_failed || m_cancelled || m_eof; });
    return m_size;
}

bool HttpSource::complete()
{
    std::lock_guard lock(m_mu);
    return m_eof || (m_fd >= 0 && m_pos >= m_size);
}

std::string HttpSource::error()
{
    std::lock_guard lock(m_mu);
    return m_cancelled ? std::string("cancelled") : m_error;
}

long HttpSource::errorStatus()
{
    std::lock_guard lock(m_mu);
    return m_errorStatus;
}

std::string HttpSource::contentType()
{
    std::lock_guard lock(m_mu);
    return m_ctype;
}

} // namespace arc::player
