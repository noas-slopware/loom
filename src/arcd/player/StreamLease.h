// The URLs of one stream, and how to get new ones.
//
// A media URL doesn't last. A Core's file or segment URL is sealed to a playback keypair the cloud gives out for about two
// hours (afterwards the Core answers 500), a TIDAL URL is signed for a while (403), and the Core drops a transcode 30
// minutes after the /playback/info that made or last renewed it, however often its segments are read (404). ARC never
// reuses an answer older than 30 seconds. So nothing here keeps a URL: every request asks the lease, which gets new URLs
// when the last ones are old, or when a server refused the one it gave.
#pragma once

#include "base/Loop.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace arc::player {

// Main loop only.
class StreamLease : public std::enable_shared_from_this<StreamLease> {
public:
    // New URLs in the same order, or none on failure.
    using Renewed = std::function<void(std::vector<std::string>)>;
    using Renew = std::function<void(Renewed)>;

    // `uris`: the file, or every segment of the playlist.
    StreamLease(std::vector<std::string> uris, Renew renew, uint64_t renewAfterMs = 20 * 60 * 1000);

    // The URL of part `i` for a request made now. `refused`: the URL a server just turned down, or "". `done` gets "" when
    // that one can't be replaced.
    void url(size_t i, const std::string &refused, std::function<void(const std::string &)> done);

private:
    // Counts suspended time too: the servers' clocks don't stop when this machine sleeps.
    static uint64_t nowMs() { return loom::base::Loop::nowUsec(CLOCK_BOOTTIME) / 1000; }

    std::vector<std::string> m_uris;
    Renew m_renew;
    uint64_t m_renewAfterMs;
    uint64_t m_renewedAt;
    std::vector<std::function<void(bool)>> m_waiting;   // one renewal at a time serves everyone who asked
};

} // namespace arc::player
