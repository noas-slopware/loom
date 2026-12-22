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
#include "StreamLease.h"

#include "arc/Hls.h"
#include "arc/Http.h"
#include "base/Json.h"
#include "base/Loop.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace arc::player {

struct TrackJob {
    uint64_t serial = 0;
    bool endOfStream = false;   // no track: tell the sink nothing follows
    http::Request request;      // the direct URL, or the template (TLS) for HLS segments
    bool hls = false;
    bool live = false;          // a radio station's own stream (request.url): FFmpeg fetches it, no seeking
    HlsPlaylist playlist;
    double start = 0;           // seconds into the track
    float gain = 1.0f;          // linear, 1 = off
    DspPlan dsp;                // MUSE (inactive = bit-perfect)
    bool integer = false;       // the output takes integers: hand over the source's own when nothing changes them
    bool dop = false;           // DSD goes out as it is: 16 of its bits to a frame
    int dsdRate = 0;            // with `dop`: the highest DSD rate the output takes; 0: only its PCM rates count
    std::shared_ptr<StreamLease> lease;   // where the URLs come from (none: a downloaded file)
    uint64_t generation = 0;    // set by enqueue()
};

// One of the two, as the format says.
struct Samples {
    std::vector<float> f;
    std::vector<int32_t> i;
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
    // `unplayable`: this track can't play at all; otherwise the network or a server failed and it may play later.
    std::function<void(uint64_t serial, const std::string &error, bool unplayable)> onError;

private:
    void run();
    bool decode(const TrackJob &job);
    bool decodeFfmpeg(const TrackJob &job, const std::shared_ptr<HttpSource> &src, double skipSeconds, double posBase,
                      bool first, bool markEnd, double *decodedSeconds);
    bool decodeOggOpus(const TrackJob &job, size_t firstSegment);
    bool pushPcm(const TrackJob &job, const PcmFormat &fmt, Samples &&data, double pos, bool *first);
    void pushMarker(const TrackJob &job, const PcmFormat &fmt, bool end);
    // The end of a track: the DSP chain's tail, then the end marker.
    void endTrack(const TrackJob &job, const PcmFormat &fmt);
    bool cancelled(const TrackJob &job) const;
    // The file, or segment `i` of an HLS job.
    std::shared_ptr<HttpSource> openSource(const TrackJob &job, size_t i = 0);
    void failed(const TrackJob &job, const std::string &fallback);
    void post(std::function<void()> fn);

    AudioQueue &m_queue;
    loom::base::Loop &m_main;
    std::mutex m_mu;
    std::condition_variable m_cv;
    std::deque<TrackJob> m_jobs;
    std::vector<std::weak_ptr<HttpSource>> m_sources;   // to cancel on reset
    std::string m_streamError;    // of the source that ended the job (decoder thread)
    long m_streamStatus = 0;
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
