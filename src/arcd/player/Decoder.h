// The decoder thread: turns queued track jobs into PCM blocks in the AudioQueue, one job after the
// other with nothing in between (gapless). Direct files go through FFmpeg with a custom AVIO
// reading HttpSource (Range); HLS plays its segments in order. Ogg Opus segments are standalone
// streams (granules restart in each, as the real Core sends them): each is decoded with its own
// pre-skip and end trim, then concatenated. A segment whose granules continue the previous one
// goes to the same decoder instead. Other formats (Ogg FLAC) go through FFmpeg one at a time. ALAC is demuxed by
// FFmpeg and decoded by Apple's reference decoder (AppleAlac).
#pragma once

#include "AudioQueue.h"
#include "Dsp.h"
#include "HttpSource.h"

#include "arc/Hls.h"
#include "arc/Http.h"
#include "base/Json.h"
#include "base/Loop.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace arc::player {

// One HLS item's transcode on the Core. The Core drops it 30 minutes after the /playback/info call that made or last
// renewed it, and segment GETs don't extend it (TranscodeManager: only GetOrCreateTranscode calls UpdateExpiration; a
// later segment GET is a 404, "transcode not found. Maybe it expired"). A long pause, a long track or a track resolved
// early reach their segments late, so a segment opened a while after the last renewal asks the Core again first: the
// same transcode if it is still there (its expiry moves on), otherwise a new one under new URIs.
struct HlsLease {
    std::string trackId, quality, media;   // what /playback/info is asked, and the URI __PLAYBACK_URI__ stands for
    std::chrono::steady_clock::time_point renewedAt;
    std::vector<std::string> uris;          // the segments' current URIs (under the decoder's mutex)
};

struct TrackJob {
    uint64_t serial = 0;
    bool endOfStream = false;   // no track: tell the sink nothing follows
    http::Request request;      // the direct URL, or the template (TLS) for HLS segments
    bool hls = false;
    HlsPlaylist playlist;
    double start = 0;           // seconds into the track
    float gain = 1.0f;          // linear, 1 = off
    DspPlan dsp;                // MUSE (inactive = bit-perfect)
    std::shared_ptr<HlsLease> lease;   // HLS from the Core
    uint64_t generation = 0;    // set by enqueue()
};

class Decoder {
public:
    Decoder(AudioQueue &queue, loom::base::Loop &mainLoop);
    ~Decoder();

    void enqueue(TrackJob job);
    // Abort the current job, drop queued ones and the queued PCM.
    void reset();
    // Drop a job that has not started yet; false when it is running or done already.
    bool dropQueued(uint64_t serial);
    bool idle();

    // On the main loop.
    std::function<void(uint64_t serial, const loom::base::Json &info)> onInfo;   // format, duration, codec
    std::function<void(uint64_t serial, const std::string &error)> onError;
    // Renew a lease: ask the Core for the playlist again and call `done` with its segment URIs (none on failure).
    std::function<void(const std::shared_ptr<HlsLease> &, std::function<void(std::vector<std::string>)> done)> onRenew;
    // How long after the last renewal a segment open renews first (the Core keeps a transcode 30 min).
    std::chrono::steady_clock::duration renewAfter = std::chrono::minutes(20);

private:
    void run();
    bool decode(const TrackJob &job);
    bool decodeFfmpeg(const TrackJob &job, const std::shared_ptr<HttpSource> &src, double skipSeconds, double posBase,
                      bool first, bool markEnd, double *decodedSeconds);
    bool decodeOggOpus(const TrackJob &job, size_t firstSegment);
    bool pushPcm(const TrackJob &job, const PcmFormat &fmt, std::vector<float> &&data, double pos, bool *first);
    void pushMarker(const TrackJob &job, const PcmFormat &fmt, bool end);
    // The end of a track: the DSP chain's tail, then the end marker.
    void endTrack(const TrackJob &job, const PcmFormat &fmt);
    bool cancelled(const TrackJob &job) const;
    std::shared_ptr<HttpSource> openSource(const http::Request &tmpl, const std::string &url);
    // Segment `i`'s URI now, renewing the job's lease first when it is old (blocks the decoder thread meanwhile).
    std::string segmentUri(const TrackJob &job, size_t i);
    void post(std::function<void()> fn);

    AudioQueue &m_queue;
    loom::base::Loop &m_main;
    std::mutex m_mu;
    std::condition_variable m_cv;
    std::deque<TrackJob> m_jobs;
    std::vector<std::weak_ptr<HttpSource>> m_sources;   // to cancel on reset
    bool m_busy = false;
    bool m_quit = false;
    PcmFormat m_lastFormat;
    // MUSE: the chain of the job being decoded (decoder thread only).
    std::unique_ptr<DspChain> m_chain;
    uint64_t m_chainSerial = 0;
    uint64_t m_chainGen = 0;
    std::string m_codec;
    int m_bits = 0;
    double m_lastEnd = 0;   // track position after the last pushed block
    std::thread m_thread;
};

} // namespace arc::player
