#include "Decoder.h"

#include "AppleAlac.h"

#include "base/Log.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
}

namespace arc::player {

using namespace loom::base;

namespace {

struct IoCtx {
    HttpSource *src;
    const Decoder *dec;
    std::function<bool()> cancelled;
    uint8_t head[72] {};   // the file's first bytes
    size_t headSize = 0;
};

// Bytes per channel a DSF file really has: FFmpeg plays its last blocks whole, and what fills them up (zeros, which in DSD
// is full scale) would be a click. -1: another kind of file.
int64_t dsfBytes(const IoCtx &io)
{
    if (io.headSize < sizeof io.head || std::memcmp(io.head, "DSD ", 4) != 0 || std::memcmp(io.head + 28, "fmt ", 4) != 0)
        return -1;
    uint64_t samples = 0;
    for (int i = 7; i >= 0; --i)
        samples = samples << 8 | io.head[64 + i];
    return int64_t(samples / 8);
}

int ioRead(void *opaque, uint8_t *buf, int size)
{
    auto *io = static_cast<IoCtx *>(opaque);
    const int64_t at = io->headSize < sizeof io->head ? io->src->position() : -1;
    const long n = io->src->read(buf, size_t(size));
    if (n > 0 && at == int64_t(io->headSize)) {
        const size_t take = std::min(size_t(n), sizeof io->head - io->headSize);
        std::memcpy(io->head + io->headSize, buf, take);
        io->headSize += take;
    }
    if (n == 0)
        return AVERROR_EOF;
    if (n < 0)
        return AVERROR(EIO);
    return int(n);
}

int64_t ioSeek(void *opaque, int64_t offset, int whence)
{
    auto *io = static_cast<IoCtx *>(opaque);
    if (whence & AVSEEK_SIZE)
        return io->src->size();
    whence &= ~AVSEEK_FORCE;
    int64_t target = offset;
    if (whence == SEEK_CUR)
        target = io->src->position() + offset;
    else if (whence == SEEK_END) {
        const int64_t s = io->src->size();
        if (s < 0)
            return -1;
        target = s + offset;
    }
    return io->src->seek(target) ? target : -1;
}

int ioInterrupt(void *opaque)
{
    auto *io = static_cast<IoCtx *>(opaque);
    return io->cancelled() ? 1 : 0;
}

// Interleaved float32 from any FFmpeg sample format.
bool toFloat(const AVFrame *f, int channels, std::vector<float> &out, size_t skipFrames, size_t takeFrames)
{
    const auto fmt = AVSampleFormat(f->format);
    const bool planar = av_sample_fmt_is_planar(fmt);
    out.resize(takeFrames * size_t(channels));
    for (size_t i = 0; i < takeFrames; ++i) {
        const size_t s = i + skipFrames;
        for (int c = 0; c < channels; ++c) {
            const uint8_t *base = planar ? f->extended_data[c] : f->extended_data[0];
            const size_t idx = planar ? s : s * size_t(channels) + size_t(c);
            float v = 0;
            switch (av_get_packed_sample_fmt(fmt)) {
            case AV_SAMPLE_FMT_U8: v = (float(base[idx]) - 128.0f) / 128.0f; break;
            case AV_SAMPLE_FMT_S16: v = float(reinterpret_cast<const int16_t *>(base)[idx]) / 32768.0f; break;
            case AV_SAMPLE_FMT_S32: v = float(double(reinterpret_cast<const int32_t *>(base)[idx]) / 2147483648.0); break;
            case AV_SAMPLE_FMT_S64: v = float(double(reinterpret_cast<const int64_t *>(base)[idx]) / 9223372036854775808.0); break;
            case AV_SAMPLE_FMT_FLT: v = reinterpret_cast<const float *>(base)[idx]; break;
            case AV_SAMPLE_FMT_DBL: v = float(reinterpret_cast<const double *>(base)[idx]); break;
            default: return false;
            }
            out[i * size_t(channels) + size_t(c)] = v;
        }
    }
    return true;
}

// FFmpeg's integer sample formats: the frame's own integers, left-aligned in 32 bits. False for the others.
bool toInt(const AVFrame *f, int channels, std::vector<int32_t> &out, size_t skipFrames, size_t takeFrames)
{
    const auto fmt = AVSampleFormat(f->format);
    const bool planar = av_sample_fmt_is_planar(fmt);
    out.resize(takeFrames * size_t(channels));
    for (size_t i = 0; i < takeFrames; ++i) {
        const size_t s = i + skipFrames;
        for (int c = 0; c < channels; ++c) {
            const uint8_t *base = planar ? f->extended_data[c] : f->extended_data[0];
            const size_t idx = planar ? s : s * size_t(channels) + size_t(c);
            uint32_t v = 0;
            switch (av_get_packed_sample_fmt(fmt)) {
            case AV_SAMPLE_FMT_U8: v = uint32_t(base[idx] ^ 0x80) << 24; break;
            case AV_SAMPLE_FMT_S16: v = uint32_t(uint16_t(reinterpret_cast<const int16_t *>(base)[idx])) << 16; break;
            case AV_SAMPLE_FMT_S32: v = uint32_t(reinterpret_cast<const int32_t *>(base)[idx]); break;
            default: return false;
            }
            out[i * size_t(channels) + size_t(c)] = int32_t(v);
        }
    }
    return true;
}

// Samples (48 kHz) in one Opus packet, from its TOC (RFC 6716 3.1).
int opusPacketSamples(const std::string &p)
{
    if (p.empty())
        return 0;
    const unsigned toc = static_cast<unsigned char>(p[0]);
    const unsigned cfg = toc >> 3;
    int fs;
    if (cfg < 12)
        fs = (int[]) {480, 960, 1920, 2880}[cfg & 3];
    else if (cfg < 16)
        fs = (cfg & 1) ? 960 : 480;
    else
        fs = (int[]) {120, 240, 480, 960}[cfg & 3];
    const unsigned c = toc & 3;
    int n = 1;
    if (c == 1 || c == 2)
        n = 2;
    else if (c == 3)
        n = p.size() > 1 ? (static_cast<unsigned char>(p[1]) & 0x3f) : 0;
    return fs * n;
}

struct OggPage {
    uint8_t flags = 0;
    int64_t granule = -1;
    std::vector<std::string> packets;   // packets that end on this page
};

// Ogg pages from a blocking source; packets spanning pages are joined.
class OggReader {
public:
    explicit OggReader(HttpSource &src) : m_src(src) {}
    // false at the end (or on error: check failed()).
    bool next(OggPage &page)
    {
        uint8_t h[27];
        const int r = readFully(h, 27);
        if (r == 0)
            return false;
        if (r < 0 || std::memcmp(h, "OggS", 4) != 0) {
            m_failed = true;
            return false;
        }
        page = {};
        page.flags = h[5];
        int64_t g;
        std::memcpy(&g, h + 6, 8);
        page.granule = g;
        const int nseg = h[26];
        uint8_t lace[255];
        if (readFully(lace, nseg) != 1)
            return fail();
        size_t body = 0;
        for (int i = 0; i < nseg; ++i)
            body += lace[i];
        std::string data(body, '\0');
        if (body && readFully(reinterpret_cast<uint8_t *>(data.data()), body) != 1)
            return fail();
        if (!(page.flags & 1))
            m_partial.clear();   // not a continuation: drop a dangling partial packet
        size_t off = 0;
        for (int i = 0; i < nseg; ++i) {
            m_partial.append(data, off, lace[i]);
            off += lace[i];
            if (lace[i] < 255) {
                page.packets.push_back(std::move(m_partial));
                m_partial.clear();
            }
        }
        return true;
    }
    bool failed() const { return m_failed; }

private:
    bool fail()
    {
        m_failed = true;
        return false;
    }
    // 1 = all read, 0 = clean end before anything, -1 = error/short.
    int readFully(uint8_t *dst, size_t n)
    {
        size_t got = 0;
        while (got < n) {
            const long r = m_src.read(dst + got, n - got);
            if (r < 0)
                return -1;
            if (r == 0)
                return got == 0 ? 0 : -1;
            got += size_t(r);
        }
        return 1;
    }
    HttpSource &m_src;
    std::string m_partial;
    bool m_failed = false;
};

} // namespace

Decoder::Decoder(AudioQueue &queue, Loop &mainLoop) : m_queue(queue), m_main(mainLoop)
{
    m_thread = std::thread([this] { run(); });
}

Decoder::~Decoder()
{
    {
        std::lock_guard lock(m_mu);
        m_quit = true;
        m_jobs.clear();
        for (auto &w : m_sources)
            if (auto s = w.lock())
                s->cancel();
    }
    m_queue.flush();
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void Decoder::post(std::function<void()> fn) { m_main.post(std::move(fn)); }

void Decoder::enqueue(TrackJob job)
{
    std::lock_guard lock(m_mu);
    job.generation = m_queue.generation();
    m_jobs.push_back(std::move(job));
    m_cv.notify_all();
}

void Decoder::reset()
{
    std::lock_guard lock(m_mu);
    m_jobs.clear();
    m_queue.flush();
    for (auto &w : m_sources)
        if (auto s = w.lock())
            s->cancel();
    m_sources.clear();
    m_cv.notify_all();
}

bool Decoder::dropQueued(uint64_t serial)
{
    std::lock_guard lock(m_mu);
    const auto before = m_jobs.size();
    std::erase_if(m_jobs, [serial](const TrackJob &j) { return j.serial == serial; });
    return m_jobs.size() != before;
}

bool Decoder::idle()
{
    std::lock_guard lock(m_mu);
    return !m_busy && m_jobs.empty();
}

bool Decoder::cancelled(const TrackJob &job) const { return m_quit || m_queue.generation() != job.generation; }

std::shared_ptr<HttpSource> Decoder::openSource(const TrackJob &job, size_t i)
{
    http::Request r = job.request;
    if (job.hls)
        r.url = job.playlist.segments[i].uri;
    HttpSource::UrlProvider urls;
    if (job.lease)
        urls = [lease = job.lease, i](const std::string &refused, std::function<void(const std::string &)> done) {
            lease->url(i, refused, std::move(done));
        };
    auto s = HttpSource::open(r, m_main, std::move(urls));
    std::lock_guard lock(m_mu);
    std::erase_if(m_sources, [](const std::weak_ptr<HttpSource> &w) { return w.expired(); });
    m_sources.push_back(s);
    return s;
}

void Decoder::failed(const TrackJob &job, const std::string &fallback)
{
    if (cancelled(job))
        return;
    // A stream that arrived but doesn't decode, or that the server doesn't have, never plays.
    const long st = m_streamStatus;
    const bool unplayable = m_streamError.empty() || st == 404 || st == 410 || st == 415;
    post([this, s = job.serial, unplayable, err = m_streamError.empty() ? fallback : m_streamError] {
        if (onError)
            onError(s, err, unplayable);
    });
}

void Decoder::run()
{
    for (;;) {
        TrackJob job;
        {
            std::unique_lock lock(m_mu);
            m_busy = false;
            m_cv.wait(lock, [&] { return m_quit || !m_jobs.empty(); });
            if (m_quit)
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
            m_busy = true;
        }
        if (job.generation != m_queue.generation())
            continue;
        if (job.endOfStream) {
            pushMarker(job, m_lastFormat, true);
            continue;
        }
        decode(job);
    }
}

bool Decoder::pushPcm(const TrackJob &job, const PcmFormat &fmt, Samples &&samples, double pos, bool *first)
{
    std::vector<float> &data = samples.f;
    if (data.empty() && samples.i.empty())
        return true;
    PcmFormat outFmt = fmt;
    if (m_chainSerial != job.serial || m_chainGen != job.generation) {
        // A new track (or a seek): ARC's planner builds the pipeline per track.
        m_chainSerial = job.serial;
        m_chainGen = job.generation;
        m_chain = fmt.sample == Sample::Int ? nullptr : DspChain::create(job.dsp, fmt, m_codec, m_bits);
        Json info = {{"dsp", m_chain ? m_chain->stages() : Json::array()}, {"dspOut", nullptr}};
        if (m_chain)
            info["dspOut"] = {{"rate", m_chain->outFormat().rate}, {"channels", m_chain->outFormat().channels}};
        post([this, s = job.serial, info] {
            if (onInfo)
                onInfo(s, info);
        });
    }
    if (m_chain) {
        std::vector<float> out;
        m_chain->process(data, out);
        data.swap(out);
        outFmt = m_chain->outFormat();
        if (data.empty())
            return true;   // the resampler is still filling
    }
    if (job.gain != 1.0f)
        for (auto &v : data)
            v *= job.gain;
    Block b;
    b.serial = job.serial;
    b.format = outFmt;
    b.pos = pos;
    b.data = std::move(data);
    b.ints = std::move(samples.i);
    b.trackStart = *first;
    *first = false;
    m_lastFormat = outFmt;
    m_lastEnd = pos + double(b.frames()) / outFmt.rate;
    return m_queue.push(std::move(b), job.generation);
}

void Decoder::endTrack(const TrackJob &job, const PcmFormat &fmt)
{
    PcmFormat outFmt = fmt;
    if (m_chain && m_chainSerial == job.serial && m_chainGen == job.generation) {
        outFmt = m_chain->outFormat();
        std::vector<float> tail;
        m_chain->drain(tail);
        if (!tail.empty()) {
            Block b;
            b.serial = job.serial;
            b.format = outFmt;
            b.pos = m_lastEnd;
            b.data = std::move(tail);
            m_queue.push(std::move(b), job.generation);
        }
    }
    pushMarker(job, outFmt, true);
}

void Decoder::pushMarker(const TrackJob &job, const PcmFormat &fmt, bool end)
{
    Block b;
    b.serial = job.serial;
    b.format = fmt;
    b.trackEnd = !job.endOfStream && end;
    b.streamEnd = job.endOfStream;
    m_queue.push(std::move(b), job.generation);
}

bool Decoder::decode(const TrackJob &job)
{
    bool ok = false;
    double decoded = 0;
    m_streamError.clear();
    m_streamStatus = 0;
    if (job.live) {
        ok = decodeFfmpeg(job, nullptr, 0, 0, true, true, &decoded);
        if (!ok) {
            // Always the network's fault: the station may be back when play is pressed again.
            m_streamError = decoded > 0 ? "the station stopped sending" : "the station doesn't answer";
            failed(job, m_streamError);
        }
        return ok;
    }
    if (!job.hls) {
        auto src = openSource(job);
        ok = decodeFfmpeg(job, src, job.start, 0, true, true, &decoded);
        if (!ok) {
            m_streamError = src->error();
            m_streamStatus = src->errorStatus();
            failed(job, "decode failed");
        }
        return ok;
    }
    const auto &segs = job.playlist.segments;
    if (segs.empty()) {
        failed(job, "empty playlist");
        return false;
    }
    if (job.start == 0)
        post([this, s = job.serial, d = job.playlist.totalDuration(), f = job.playlist.mediaFormat] {
            if (onInfo)
                onInfo(s, Json {{"duration", d}, {"hls", true}, {"mediaFormat", f}, {"rate", f.find("opus") != std::string::npos ? 48000 : 0}});
        });
    const size_t first = job.playlist.segmentAt(job.start);
    const bool opus = job.playlist.mediaFormat.find("opus") != std::string::npos || segs[0].uri.ends_with(".opus");
    if (opus) {
        ok = decodeOggOpus(job, first);
    } else {
        bool isFirst = true;
        std::shared_ptr<HttpSource> cur = openSource(job, first), next;
        double pos = segs[first].start;
        ok = true;
        for (size_t i = first; i < segs.size() && ok; ++i) {
            next = i + 1 < segs.size() ? openSource(job, i + 1) : nullptr;
            const double skip = i == first ? job.start - segs[i].start : 0;
            double got = 0;
            ok = decodeFfmpeg(job, cur, std::max(0.0, skip), pos, isFirst, i + 1 == segs.size(), &got);
            isFirst = false;
            pos += got + (i == first ? std::max(0.0, skip) : 0);
            if (!ok) {
                m_streamError = cur->error();
                m_streamStatus = cur->errorStatus();
            }
            cur = next;
        }
    }
    if (!ok)
        failed(job, "HLS decode failed");
    return ok;
}

bool Decoder::decodeFfmpeg(const TrackJob &job, const std::shared_ptr<HttpSource> &src, double skipSeconds, double posBase,
                           bool first, bool markEnd, double *decodedSeconds)
{
    IoCtx io {src.get(), this, [this, &job] { return cancelled(job); }};
    constexpr int kBuf = 64 * 1024;
    AVIOContext *avio = nullptr;
    AVFormatContext *fmt = avformat_alloc_context();
    AVDictionary *options = nullptr;
    if (job.live) {
        // The address is the station's, from the Core: the network only, never a file. A dropped connection is made again.
        for (const auto &[k, v] : std::initializer_list<std::pair<const char *, const char *>> {
                 {"protocol_whitelist", "http,https,tls,tcp,hls,crypto"}, {"reconnect", "1"}, {"reconnect_streamed", "1"}, {"reconnect_at_eof", "1"},
                 {"reconnect_on_network_error", "1"}, {"reconnect_delay_max", "8"}, {"rw_timeout", "15000000"}})
            av_dict_set(&options, k, v, 0);
    } else {
        avio = avio_alloc_context(static_cast<uint8_t *>(av_malloc(kBuf)), kBuf, 0, &io, ioRead, nullptr, ioSeek);
        fmt->pb = avio;
        fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    }
    fmt->interrupt_callback = {ioInterrupt, &io};
    AVCodecContext *cc = nullptr;
    std::unique_ptr<AppleAlac> alac;   // ALAC: Apple's decoder instead of FFmpeg's (docs/arc-protocol.md 15)
    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    bool ok = false;
    bool isFirst = first;
    PcmFormat pf;
    int si = -1;
    int64_t posFrames = -1;
    int64_t skipUntil = 0;   // frame index in the track to start keeping
    auto cleanup = [&] {
        av_frame_free(&frame);
        av_packet_free(&pkt);
        avcodec_free_context(&cc);
        avformat_close_input(&fmt);   // frees fmt (custom pb is ours)
        if (avio) {
            av_freep(&avio->buffer);
            avio_context_free(&avio);
        }
    };
    do {
        const int opened = avformat_open_input(&fmt, job.live ? job.request.url.c_str() : "", nullptr, &options);
        av_dict_free(&options);
        if (opened < 0)
            break;
        if (avformat_find_stream_info(fmt, nullptr) < 0)
            break;
        const AVCodec *codec = nullptr;
        si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (si < 0 || !codec)
            break;
        AVStream *st = fmt->streams[si];
        int bits = 0;
        if (st->codecpar->codec_id == AV_CODEC_ID_ALAC) {
            alac = std::make_unique<AppleAlac>();
            if (!alac->init(st->codecpar->extradata, size_t(std::max(0, st->codecpar->extradata_size)))) {
                logWarning("arcd: ALAC: {}", alac->error());
                break;
            }
            pf = {alac->sampleRate(), alac->channels()};
            bits = alac->bitDepth();
        } else {
            cc = avcodec_alloc_context3(codec);
            avcodec_parameters_to_context(cc, st->codecpar);
            cc->pkt_timebase = st->time_base;
            if (avcodec_open2(cc, codec, nullptr) < 0)
                break;
            pf = {cc->sample_rate, cc->ch_layout.nb_channels};
            bits = cc->bits_per_raw_sample;
        }
        if (!pf.valid())
            break;
        // DSD over PCM: its bytes, two of each channel to a frame.
        const AVCodecID id = st->codecpar->codec_id;
        const bool lsbFirst = id == AV_CODEC_ID_DSD_LSBF || id == AV_CODEC_ID_DSD_LSBF_PLANAR;
        const bool dsdPlanar = id == AV_CODEC_ID_DSD_LSBF_PLANAR || id == AV_CODEC_ID_DSD_MSBF_PLANAR;
        const bool dsd = lsbFirst || dsdPlanar || id == AV_CODEC_ID_DSD_MSBF;
        const int dopRate = st->codecpar->sample_rate / 2;
        const bool dop = job.dop && !job.dsp.active && job.gain == 1.0f && dsd && !job.live && pf.channels <= 2
                         && (job.dsp.rates.empty() || std::find(job.dsp.rates.begin(), job.dsp.rates.end(), dopRate) != job.dsp.rates.end())
                         && (job.dsdRate == 0 || dopRate * 16 <= job.dsdRate);
        if (dop) {
            pf.rate = dopRate;
            pf.sample = Sample::Int;
            pf.bits = 24;
            pf.dop = true;
            bits = 1;
        }
        const int64_t dsf = dsd ? dsfBytes(io) : -1;
        const int64_t endFrames = dsf < 0 ? INT64_MAX : dop ? dsf / 2 : dsf;   // FFmpeg makes one PCM sample of a byte
        const AVSampleFormat sf = cc ? av_get_packed_sample_fmt(cc->sample_fmt) : AV_SAMPLE_FMT_S32;
        const bool taken = (job.dsp.rates.empty() || std::find(job.dsp.rates.begin(), job.dsp.rates.end(), pf.rate) != job.dsp.rates.end())
                           && (job.dsp.maxChannels <= 0 || pf.channels <= std::max(2, job.dsp.maxChannels));
        if (!dop && job.integer && !job.dsp.active && taken && job.gain == 1.0f
            && ((cc && sf == AV_SAMPLE_FMT_U8) || sf == AV_SAMPLE_FMT_S16 || sf == AV_SAMPLE_FMT_S32)) {
            pf.sample = Sample::Int;
            pf.bits = bits > 0 ? bits : 8 * av_get_bytes_per_sample(sf);
        }
        const double tb = av_q2d(st->time_base);
        const int64_t st0 = st->start_time == AV_NOPTS_VALUE ? 0 : st->start_time;
        if (first) {
            double dur = 0;
            if (job.live)
                ;   // it has none
            else if (st->duration != AV_NOPTS_VALUE)
                dur = double(st->duration) * tb;
            else if (fmt->duration != AV_NOPTS_VALUE)
                dur = double(fmt->duration) / AV_TIME_BASE;
            m_codec = codec->name;
            m_bits = bits;
            Json info = {{"duration", dur}, {"rate", pf.rate}, {"channels", pf.channels}, {"codec", codec->name},
                         {"container", fmt->iformat ? fmt->iformat->name : ""}, {"hls", false}};
            if (bits > 0)
                info["bits"] = bits;
            info["dop"] = dop;
            post([this, s = job.serial, info] {
                if (onInfo)
                    onInfo(s, info);
            });
        }
        skipUntil = int64_t(std::llround(skipSeconds * pf.rate));
        if (skipSeconds > 0 && posBase == 0) {   // direct file: seek in the container, then trim
            const int64_t ts = st0 + int64_t(skipSeconds / tb);
            if (avformat_seek_file(fmt, si, INT64_MIN, ts, ts, 0) >= 0 && cc)
                avcodec_flush_buffers(cc);   // (ALAC packets stand alone: nothing to flush)
        }
        // Keeps [from, from + count) of `n` decoded frames that start at `ts` (stream time base), like the frame path.
        auto emit = [&](int64_t ts, int64_t n, const std::function<bool(int64_t from, int64_t count, Samples &out)> &get) {
            if (posFrames < 0) {
                posFrames = ts == AV_NOPTS_VALUE || posBase > 0 || job.live ? 0 : std::llround(double(ts - st0) * tb * pf.rate);
                if (posFrames < 0)
                    posFrames = 0;
            }
            const int64_t from = std::clamp<int64_t>(skipUntil - posFrames, 0, n);
            const int64_t count = std::min(n, endFrames - posFrames) - from;
            if (count > 0) {
                Samples data;
                if (!get(from, count, data))
                    return false;
                const double pos = posBase + double(posFrames + from) / pf.rate;
                if (!pushPcm(job, pf, std::move(data), pos, &isFirst))
                    return false;
            }
            posFrames += n;
            return true;
        };
        if (dop) {
            bool fail = false;
            while (!fail && !cancelled(job)) {
                const int r = av_read_frame(fmt, pkt);
                if (r == AVERROR_EOF) {
                    ok = true;
                    break;
                }
                if (r < 0) {
                    fail = true;
                    break;
                }
                if (pkt->stream_index == si) {
                    const int64_t each = pkt->size / pf.channels;   // bytes per channel
                    fail = !emit(pkt->pts, each / 2, [&](int64_t from, int64_t count, Samples &out) {
                        out.i.resize(size_t(count * pf.channels));
                        for (int64_t i = 0; i < count; ++i)
                            for (int c = 0; c < pf.channels; ++c) {
                                uint32_t v = 0;
                                for (int64_t b = 2 * (from + i); b < 2 * (from + i) + 2; ++b) {
                                    uint8_t x = pkt->data[dsdPlanar ? c * each + b : b * pf.channels + c];
                                    if (lsbFirst) {   // DoP wants the earliest bit on top
                                        x = uint8_t((x & 0xf0) >> 4 | (x & 0x0f) << 4);
                                        x = uint8_t((x & 0xcc) >> 2 | (x & 0x33) << 2);
                                        x = uint8_t((x & 0xaa) >> 1 | (x & 0x55) << 1);
                                    }
                                    v = v << 8 | x;
                                }
                                out.i[size_t(i * pf.channels + c)] = int32_t(v << 8);
                            }
                        return true;
                    });
                }
                av_packet_unref(pkt);
            }
            if (fail || cancelled(job))
                ok = false;
            break;
        }
        if (alac) {
            // The demuxer's packets straight to Apple's decoder. What FFmpeg's decode layer would do with them is
            // done here too: packets flagged discard give nothing, and skip-samples side data (edit lists) trims.
            bool fail = false;
            while (!fail && !cancelled(job)) {
                const int r = av_read_frame(fmt, pkt);
                if (r == AVERROR_EOF) {
                    ok = true;
                    break;
                }
                if (r < 0) {
                    fail = true;
                    break;
                }
                if (pkt->stream_index == si && !(pkt->flags & AV_PKT_FLAG_DISCARD)) {
                    if (!alac->decode(pkt->data, size_t(pkt->size))) {
                        if (!cancelled(job))
                            logWarning("arcd: an ALAC packet did not decode");
                    } else {
                        int64_t skipStart = 0, skipEnd = 0;
                        size_t sdSize = 0;
                        if (const uint8_t *sd = av_packet_get_side_data(pkt, AV_PKT_DATA_SKIP_SAMPLES, &sdSize); sd && sdSize >= 8) {
                            skipStart = int64_t(sd[0] | sd[1] << 8 | sd[2] << 16 | uint32_t(sd[3]) << 24);
                            skipEnd = int64_t(sd[4] | sd[5] << 8 | sd[6] << 16 | uint32_t(sd[7]) << 24);
                        }
                        const int64_t total = alac->frames();
                        skipStart = std::min(skipStart, total);
                        skipEnd = std::min(skipEnd, total - skipStart);
                        const int64_t n = total - skipStart - skipEnd;
                        int64_t ts = pkt->pts != AV_NOPTS_VALUE ? pkt->pts : pkt->dts;
                        if (ts != AV_NOPTS_VALUE && skipStart > 0)
                            ts += av_rescale_q(skipStart, AVRational {1, pf.rate}, st->time_base);
                        if (n > 0 && !emit(ts, n, [&](int64_t from, int64_t count, Samples &out) {
                                if (pf.sample == Sample::Int)
                                    alac->toInt(uint32_t(skipStart + from), uint32_t(count), out.i);
                                else
                                    alac->toFloat(uint32_t(skipStart + from), uint32_t(count), out.f);
                                return true;
                            }))
                            fail = true;
                    }
                }
                av_packet_unref(pkt);
            }
            if (fail || cancelled(job))
                ok = false;
            break;
        }
        bool fail = false, eof = false;
        std::string title;
        while (!fail && !cancelled(job)) {
            // What a station says it plays (ICY "StreamTitle", or the ID3 title of an HLS one).
            if (job.live && ((fmt->event_flags & AVFMT_EVENT_FLAG_METADATA_UPDATED) || (st->event_flags & AVSTREAM_EVENT_FLAG_METADATA_UPDATED))) {
                fmt->event_flags &= ~AVFMT_EVENT_FLAG_METADATA_UPDATED;
                st->event_flags &= ~AVSTREAM_EVENT_FLAG_METADATA_UPDATED;
                const AVDictionaryEntry *t = av_dict_get(fmt->metadata, "StreamTitle", nullptr, 0);
                if (!t)
                    t = av_dict_get(st->metadata, "title", nullptr, 0);
                if (t && title != t->value) {
                    title = t->value;
                    post([this, s = job.serial, title] {
                        if (onInfo)
                            onInfo(s, Json {{"liveTitle", title}});
                    });
                }
            }
            if (!eof) {
                const int r = av_read_frame(fmt, pkt);
                if (r == AVERROR_EOF && !job.live) {   // a station has no end: gone is an error
                    eof = true;
                    avcodec_send_packet(cc, nullptr);
                } else if (r < 0) {
                    fail = true;
                    break;
                } else {
                    if (pkt->stream_index == si && avcodec_send_packet(cc, pkt) < 0 && !cancelled(job))
                        logWarning("arcd: a packet did not decode");
                    av_packet_unref(pkt);
                }
            }
            for (;;) {
                const int r = avcodec_receive_frame(cc, frame);
                if (r == AVERROR(EAGAIN))
                    break;
                if (r == AVERROR_EOF) {
                    ok = true;
                    break;
                }
                if (r < 0) {
                    fail = true;
                    break;
                }
                if (!emit(frame->best_effort_timestamp, frame->nb_samples, [&](int64_t from, int64_t count, Samples &out) {
                        return pf.sample == Sample::Int ? toInt(frame, pf.channels, out.i, size_t(from), size_t(count))
                                                        : toFloat(frame, pf.channels, out.f, size_t(from), size_t(count));
                    })) {
                    fail = true;
                    break;
                }
                av_frame_unref(frame);
            }
            if (ok)
                break;
        }
        if (cancelled(job))
            ok = false;
    } while (false);
    if (decodedSeconds && pf.valid() && posFrames >= 0)
        *decodedSeconds = double(std::max<int64_t>(0, posFrames - skipUntil)) / pf.rate;
    if (ok && markEnd)
        endTrack(job, pf);
    av_dict_free(&options);
    cleanup();
    return ok;
}

bool Decoder::decodeOggOpus(const TrackJob &job, size_t firstSegment)
{
    m_codec = "opus";
    m_bits = 0;
    const auto &segs = job.playlist.segments;
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_OPUS);
    if (!codec)
        return false;
    AVCodecContext *cc = nullptr;
    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    PcmFormat pf;
    int preskip = 0;
    bool isFirst = true;
    bool ok = true;
    int64_t g = 0;          // granule position of the next decoded sample
    int64_t zeroG = 0;      // granule at track time 0
    int64_t keepFrom = 0;   // first granule to output
    int64_t prevLast = -1;  // last page granule of the previous segment
    bool haveZero = false;

    auto openDecoder = [&](const std::string &head) {
        avcodec_free_context(&cc);
        cc = avcodec_alloc_context3(codec);
        const int channels = head.size() > 9 ? static_cast<unsigned char>(head[9]) : 2;
        preskip = head.size() > 11 ? static_cast<unsigned char>(head[10]) | (static_cast<unsigned char>(head[11]) << 8) : 0;
        cc->extradata = static_cast<uint8_t *>(av_mallocz(head.size() + AV_INPUT_BUFFER_PADDING_SIZE));
        std::memcpy(cc->extradata, head.data(), head.size());
        cc->extradata_size = int(head.size());
        cc->sample_rate = 48000;
        av_channel_layout_default(&cc->ch_layout, channels);
        cc->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;   // trimming is ours, from the granules
        cc->pkt_timebase = {1, 48000};
        if (avcodec_open2(cc, codec, nullptr) < 0)
            return false;
        pf = {48000, channels};
        return true;
    };

    std::shared_ptr<HttpSource> cur = openSource(job, firstSegment), next;
    for (size_t i = firstSegment; i < segs.size() && ok && !cancelled(job); ++i) {
        next = i + 1 < segs.size() ? openSource(job, i + 1) : nullptr;
        OggReader reader(*cur);
        OggPage page;
        std::string head;
        bool firstAudio = true;
        while (ok && reader.next(page)) {
            if (cancelled(job)) {
                ok = false;
                break;
            }
            std::vector<std::string> audio;
            for (auto &p : page.packets) {
                if (p.starts_with("OpusHead"))
                    head = p;
                else if (!p.starts_with("OpusTags"))
                    audio.push_back(std::move(p));
            }
            if (audio.empty())
                continue;
            if (firstAudio) {
                firstAudio = false;
                int64_t samples = 0;
                for (const auto &p : audio)
                    samples += opusPacketSamples(p);
                const int64_t pageBase = page.granule >= 0 ? page.granule - samples : g;
                const bool continuous = cc && prevLast >= 0 && page.granule > prevLast;
                if (!continuous) {
                    // First segment played, or a segment that starts a stream of its own.
                    if (head.empty() || !openDecoder(head)) {
                        ok = false;
                        break;
                    }
                    const int64_t played = haveZero ? g - zeroG : 0;   // track time so far, in samples
                    g = pageBase;
                    if (!haveZero) {
                        zeroG = pageBase + preskip - (i == 0 ? 0 : std::llround(segs[i].start * 48000));
                        keepFrom = zeroG + std::max<int64_t>(0, std::llround(job.start * 48000));
                        haveZero = true;
                    } else {
                        zeroG = pageBase + preskip - played;
                        keepFrom = pageBase + preskip;
                    }
                }
            }
            // Decode this page's packets, then trim the end on the stream's final page.
            std::vector<float> out;
            const int64_t pageStartG = g;
            for (const auto &p : audio) {
                av_new_packet(pkt, int(p.size()));
                std::memcpy(pkt->data, p.data(), p.size());
                if (avcodec_send_packet(cc, pkt) < 0) {
                    av_packet_unref(pkt);
                    continue;
                }
                av_packet_unref(pkt);
                while (avcodec_receive_frame(cc, frame) == 0) {
                    std::vector<float> data;
                    if (toFloat(frame, pf.channels, data, 0, size_t(frame->nb_samples)))
                        out.insert(out.end(), data.begin(), data.end());
                    av_frame_unref(frame);
                }
            }
            const int64_t n = int64_t(out.size()) / pf.channels;
            int64_t endG = g + n;
            // End trim: a page whose granule falls short of what its packets decoded ends its stream
            // (the last page of each standalone segment, or of the whole track).
            if (page.granule >= 0 && page.granule < endG)
                endG = std::max(g, page.granule);
            const int64_t from = std::clamp<int64_t>(keepFrom - g, 0, n);
            const int64_t to = std::clamp<int64_t>(endG - g, 0, n);
            if (to > from) {
                Samples keep {{out.begin() + from * pf.channels, out.begin() + to * pf.channels}, {}};
                const double pos = double(g + from - zeroG) / 48000.0;
                if (!pushPcm(job, pf, std::move(keep), pos, &isFirst)) {
                    ok = false;
                    break;
                }
            }
            g = pageStartG + n;
            if (page.granule >= 0)
                prevLast = page.granule;
        }
        if (reader.failed() || (!cur->complete() && !cancelled(job)))
            ok = false;
        if (!ok) {
            m_streamError = cur->error();
            m_streamStatus = cur->errorStatus();
        }
        cur = next;
    }
    if (cancelled(job))
        ok = false;
    if (ok)
        endTrack(job, pf);
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&cc);
    return ok;
}

} // namespace arc::player
