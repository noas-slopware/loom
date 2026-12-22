// A media URL (or a file:// path: a downloaded track) read by the decoder thread with blocking read/seek, while the transfer itself runs
// on the main loop's curl multi. Range requests (bytes=<offset>-) start and restart the transfer;
// a full buffer pauses curl (CURL_WRITEFUNC_PAUSE) until the reader catches up.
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
    // Create on any thread; the transfer starts on `loop`.
    static std::shared_ptr<HttpSource> open(http::Request request, loom::base::Loop &loop, size_t bufferBytes = 4 << 20);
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
    std::string contentType();

    // Any thread: stop now; blocked readers return -1.
    void cancel();

private:
    HttpSource(http::Request request, loom::base::Loop &loop, size_t bufferBytes);
    void startAt(int64_t offset);   // loop thread

    http::Request m_req;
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
    int64_t m_skip = 0;         // bytes to drop (a server that ignored Range)
    std::atomic<uint64_t> m_transfer {0};   // written on the loop thread
    uint64_t m_attempt = 0;
    std::string m_error, m_ctype;
    int m_fd = -1;   // file:// sources
};

} // namespace arc::player
