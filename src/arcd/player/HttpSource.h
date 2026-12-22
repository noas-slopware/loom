// A media URL (or a file:// path: a downloaded track) read by the decoder thread with blocking read/seek, while the transfer itself runs
// on the main loop's curl multi. Range requests (bytes=<offset>-) start and restart the transfer;
// a full buffer pauses curl (CURL_WRITEFUNC_PAUSE) until the reader catches up.
//
// With a UrlProvider (StreamLease) a request that fails, breaks off or goes silent is made again from the byte it had
// reached, under a new URL. A connection that ends while the buffer is still well filled (a long pause) is only replaced
// once the reader needs more.
#pragma once

#include "arc/Http.h"
#include "base/Loop.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

namespace arc::player {

class HttpSource : public std::enable_shared_from_this<HttpSource> {
public:
    // On the loop: the URL for a request made now; `refused` is the one that just failed, or "". Answers "" for none.
    using UrlProvider = std::function<void(const std::string &refused, std::function<void(const std::string &)> done)>;

    // Create on any thread; the transfer starts on `loop`. Without `urls` the request's own URL is used, once.
    static std::shared_ptr<HttpSource> open(http::Request request, loom::base::Loop &loop, UrlProvider urls = {},
                                            size_t bufferBytes = 4 << 20);
    ~HttpSource();

    // Decoder thread. read: bytes copied, 0 at the end, -1 on error or cancel.
    long read(uint8_t *dst, size_t n);
    // Absolute seek; false on error.
    bool seek(int64_t offset);
    int64_t position() const { return m_pos; }
    // Total size; -1 while unknown (waits for the response headers first).
    int64_t size();
    // Every byte arrived (the transfer is complete).
    bool complete();
    std::string error();
    // The HTTP status the last attempt failed with; 0 when it was the connection.
    long errorStatus();
    std::string contentType();

    // Any thread: stop now; blocked readers return -1.
    void cancel();

private:
    HttpSource(http::Request request, loom::base::Loop &loop, UrlProvider urls, size_t bufferBytes);
    // Loop thread.
    void startAt(int64_t offset);
    void restart();                                   // go on from the last byte that arrived
    void begin(int64_t offset, uint64_t attempt);     // ask for the URL, then request
    void request(const std::string &url, int64_t offset, uint64_t attempt);
    void attemptFailed(const std::string &error, long status);   // m_mu held
    void restartIn(int ms);                           // m_mu held; any thread

    http::Request m_req;
    UrlProvider m_urls;
    std::string m_url, m_refused;   // loop thread
    loom::base::Loop &m_loop;
    size_t m_cap;

    std::mutex m_mu;
    std::condition_variable m_cv;
    std::string m_buf;          // bytes from m_bufStart on
    int64_t m_bufStart = 0;     // file offset of m_buf[0]
    int64_t m_pos = 0;          // reader position (decoder thread)
    int64_t m_size = -1;
    bool m_headers = false;
    bool m_eof = false;
    bool m_failed = false;
    bool m_cancelled = false;
    bool m_paused = false;
    bool m_broken = false;      // the connection ended with plenty buffered: restart when the reader needs more
    bool m_restarting = false;
    int m_retries = 0;          // failed attempts since the last byte
    long m_errorStatus = 0;
    int64_t m_skip = 0;         // bytes to drop (a server that ignored Range)
    std::atomic<uint64_t> m_transfer {0};   // written on the loop thread
    uint64_t m_attempt = 0;
    std::string m_error, m_ctype;
    int m_fd = -1;   // file:// sources
};

} // namespace arc::player
