#include "Sink.h"

#include "Alsa.h"

#include "base/Log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <pipewire/pipewire.h>

#include <spa/param/audio/format-utils.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>

namespace arc::player {

using namespace loom::base;

std::unique_ptr<Sink> Sink::create(const std::string &spec, AudioQueue &queue, Loop &main)
{
    if (spec == "null")
        return std::make_unique<FileSink>(queue, std::string(), 0);
    if (spec.starts_with("file:")) {
        std::string path = spec.substr(5);
        double speed = 0;
        if (const size_t c = path.find(",speed="); c != std::string::npos) {
            speed = std::strtod(path.c_str() + c + 7, nullptr);
            path.resize(c);
        }
        return std::make_unique<FileSink>(queue, path, speed);
    }
    if (spec != "pipewire" && !spec.empty()) {
        logWarning("arcd: unknown audio sink \"{}\", discarding audio", spec);
        return std::make_unique<FileSink>(queue, std::string(), 0);
    }
    return std::make_unique<SystemSink>(queue, main);
}

// ---- SystemSink ----------------------------------------------------------------------------------

SystemSink::SystemSink(AudioQueue &queue, Loop &main)
    : m_pipewire(std::make_unique<PipeWireSink>(queue, main)), m_alsa(std::make_unique<AlsaSink>(queue, main))
{
    for (Sink *s : {m_pipewire.get(), m_alsa.get()}) {
        s->onOpen = [this](bool open) {
            if (onOpen)
                onOpen(open);
        };
        s->onLost = [this](const std::string &why, bool gone) {
            if (onLost)
                onLost(why, gone);
        };
        s->onDevice = [this](const DeviceState &d) {
            if (onDevice)
                onDevice(d);
        };
        s->onCapabilities = [this](const std::string &id, const std::vector<int> &rates, int channels, bool refused) {
            if (onCapabilities)
                onCapabilities(id, rates, channels, refused);
        };
        s->onVolume = [this](double linear, bool muted) {
            if (onVolume)
                onVolume(linear, muted);
        };
    }
}

void SystemSink::setPaused(bool paused)
{
    m_pipewire->setPaused(paused);
    m_alsa->setPaused(paused);
}

void SystemSink::setTarget(const OutputTarget &target)
{
    if (target.kind != m_kind) {
        sink().stop();
        m_kind = target.kind;
    }
    sink().setTarget(target);
}

// ---- FileSink ------------------------------------------------------------------------------------

FileSink::FileSink(AudioQueue &queue, std::string path, double speed)
    : m_queue(queue), m_path(std::move(path)), m_speed(speed)
{
    if (!m_path.empty())
        if (FILE *f = std::fopen(m_path.c_str(), "wb"))
            std::fclose(f);
    m_thread = std::thread([this] { run(); });
}

FileSink::~FileSink()
{
    {
        std::lock_guard lock(m_mu);
        m_quit = true;
        m_cv.notify_all();
    }
    m_queue.stop();
    m_thread.join();
}

void FileSink::start()
{
    std::lock_guard lock(m_mu);
    m_queue.restart();
    m_running = true;
    ++m_epoch;
    m_cv.notify_all();
}

void FileSink::setPaused(bool paused)
{
    {
        std::lock_guard lock(m_mu);
        m_paused = paused;
        ++m_epoch;
        m_cv.notify_all();
    }
    if (paused)
        m_queue.stop();   // wake a reader blocked on an empty queue
    else
        m_queue.restart();
}

void FileSink::stop()
{
    {
        std::lock_guard lock(m_mu);
        m_running = false;
        ++m_epoch;
        m_cv.notify_all();
    }
    m_queue.stop();
}

void FileSink::run()
{
    std::vector<float> buf;
    FILE *out = nullptr;
    FILE *formats = nullptr;
    PcmFormat written;
    uint64_t framesWritten = 0;
    for (;;) {
        uint64_t epoch;
        {
            std::unique_lock lock(m_mu);
            m_cv.wait(lock, [&] { return m_quit || (m_running && !m_paused); });
            if (m_quit)
                break;
            epoch = m_epoch;
        }
        auto t0 = std::chrono::steady_clock::now();
        double paced = 0;   // seconds written since t0
        while (true) {
            if (!m_queue.waitForData())
                break;   // stopped or paused: back to the outer wait
            {
                std::lock_guard lock(m_mu);
                if (m_quit || !m_running || m_paused || m_epoch != epoch)
                    break;
            }
            const PcmFormat fmt = m_queue.headFormat();
            if (!fmt.valid()) {
                m_queue.read(nullptr, 0, fmt);   // zero-frame markers only: consume them
                continue;
            }
            buf.resize(4096 * size_t(fmt.channels));
            const size_t n = m_queue.read(buf.data(), 4096, fmt);
            if (n == 0)
                continue;
            if (!m_path.empty()) {
                if (!out) {
                    out = std::fopen(m_path.c_str(), "ab");
                    formats = std::fopen((m_path + ".formats").c_str(), "a");
                }
                if (fmt != written && formats) {
                    std::fprintf(formats, fmt.sample == Sample::Int ? "%llu %d %d s32 %d\n" : "%llu %d %d\n",
                                 static_cast<unsigned long long>(framesWritten), fmt.rate, fmt.channels, fmt.bits);
                    std::fflush(formats);
                    written = fmt;
                }
                if (out) {
                    std::fwrite(buf.data(), sizeof(float), n * size_t(fmt.channels), out);
                    std::fflush(out);
                }
                framesWritten += n;
            }
            if (m_speed > 0) {
                paced += double(n) / fmt.rate / m_speed;
                const auto due = t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                          std::chrono::duration<double>(paced));
                std::unique_lock lock(m_mu);
                m_cv.wait_until(lock, due, [&] { return m_quit || m_epoch != epoch; });
            }
        }
    }
    if (out)
        std::fclose(out);
    if (formats)
        std::fclose(formats);
}

// ---- PipeWireSink --------------------------------------------------------------------------------

struct PipeWireSink::Impl {
    PipeWireSink *owner = nullptr;
    pw_thread_loop *loop = nullptr;
    pw_stream *stream = nullptr;
    spa_hook listener {};
    PcmFormat format;
    bool formatChangePosted = false;
    PcmFormat next;
    bool ended = false, draining = false;   // nothing follows: finished once it is heard
    double volume = 1.0;    // as the stream reports them (its thread)
    bool muted = false;
    bool volumeSettled = false;   // it has reported what was set last: from then on a change is someone else's
    double volumeSet = 1.0;
    bool mutedSet = false;
    bool lostPosted = false;
    Lifetime life;
};

AudioQueue *pipeWireQueue(PipeWireSink::Impl *impl);
void pipeWireFormatChange(PipeWireSink::Impl *impl, PcmFormat f);
void pipeWireLost(PipeWireSink::Impl *impl, const std::string &error);
void pipeWireVolume(PipeWireSink::Impl *impl);

namespace {

void onProcess(void *data)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    pw_buffer *b = pw_stream_dequeue_buffer(impl->stream);
    if (!b)
        return;
    spa_buffer *buf = b->buffer;
    auto *dst = static_cast<float *>(buf->datas[0].data);
    if (!dst)
        return;
    const uint32_t stride = sizeof(float) * uint32_t(impl->format.channels);
    uint32_t frames = buf->datas[0].maxsize / stride;
    if (b->requested && b->requested < frames)
        frames = uint32_t(b->requested);
    PcmFormat next;
    const size_t n = pipeWireQueue(impl)->read(dst, frames, impl->format, &next, &impl->ended);
    if (n < frames)
        std::memset(dst + n * size_t(impl->format.channels), 0, (frames - n) * stride);   // underrun: silence
    buf->datas[0].chunk->offset = 0;
    buf->datas[0].chunk->stride = int32_t(stride);
    buf->datas[0].chunk->size = frames * stride;
    pw_stream_queue_buffer(impl->stream, b);
    if (impl->ended && !impl->draining) {
        impl->draining = true;
        pw_stream_flush(impl->stream, true);
    } else if (next.valid() && next != impl->format && !impl->formatChangePosted) {
        impl->formatChangePosted = true;
        impl->next = next;
        pw_stream_flush(impl->stream, true);   // the end of this format is heard before the stream is replaced
    }
}

void onDrained(void *data)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    if (impl->formatChangePosted)
        pipeWireFormatChange(impl, impl->next);
    else if (impl->ended && impl->draining)
        pipeWireQueue(impl)->finished();
    impl->ended = impl->draining = false;
}

// The stream ended by itself: its output is gone, or the session manager found none for it.
void onState(void *data, pw_stream_state old, pw_stream_state state, const char *error)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    if (impl->lostPosted || (state != PW_STREAM_STATE_ERROR && !(state == PW_STREAM_STATE_UNCONNECTED && old != PW_STREAM_STATE_UNCONNECTED)))
        return;
    impl->lostPosted = true;
    pipeWireLost(impl, error ? error : "");
}

void onControl(void *data, uint32_t id, const pw_stream_control *control)
{
    auto *impl = static_cast<PipeWireSink::Impl *>(data);
    if (control->n_values == 0 || (id != SPA_PROP_channelVolumes && id != SPA_PROP_mute))
        return;
    if (id == SPA_PROP_mute)
        impl->muted = control->values[0] > 0.5f;
    else
        impl->volume = *std::max_element(control->values, control->values + control->n_values);
    if (!impl->volumeSettled) {   // a new stream first says 100 %
        impl->volumeSettled = std::abs(impl->volume - impl->volumeSet) < 1e-4 && impl->muted == impl->mutedSet;
        return;
    }
    pipeWireVolume(impl);
}

const pw_stream_events kEvents = [] {
    pw_stream_events e {};
    e.version = PW_VERSION_STREAM_EVENTS;
    e.process = onProcess;
    e.state_changed = onState;
    e.control_info = onControl;
    e.drained = onDrained;
    return e;
}();

} // namespace

// Small bridges so the C callback can reach the private parts without friend gymnastics.
struct PipeWireBridge {
    static AudioQueue *queue(PipeWireSink *s);
    static Loop *main(PipeWireSink *s);
    static void reopen(PipeWireSink *s, PcmFormat f);
    static void lost(PipeWireSink *s, const std::string &error);
    static void volume(PipeWireSink *s, double linear, bool muted);
};

PipeWireSink::PipeWireSink(AudioQueue &queue, Loop &main) : m_queue(queue), m_main(main), m_release([this] {
    logInfo("arcd: paused, the output is free for others");
    close();
}, main)
{
    m_release.setSingleShot(true);
    static bool inited = [] {
        pw_init(nullptr, nullptr);
        return true;
    }();
    (void)inited;
}

PipeWireSink::~PipeWireSink()
{
    m_queue.setOnNonEmpty(nullptr);
    onOpen = nullptr;
    close();
}

void PipeWireSink::start()
{
    if (m_impl)
        return;
    const PcmFormat f = m_queue.headFormat();
    if (f.valid()) {
        open(f);
        return;
    }
    // Nothing decoded yet: open when the first block arrives (no polling).
    m_queue.setOnNonEmpty([this, &main = m_main] {
        main.post([this] {
            if (m_impl)
                return;
            const PcmFormat f2 = m_queue.headFormat();
            if (f2.valid())
                open(f2);
        });
    });
}

void PipeWireSink::open(const PcmFormat &fmt)
{
    m_queue.setOnNonEmpty(nullptr);
    m_impl = std::make_unique<Impl>();
    m_impl->owner = this;
    m_impl->format = fmt;
    m_impl->loop = pw_thread_loop_new("arcd-audio", nullptr);
    pw_thread_loop_lock(m_impl->loop);
    pw_thread_loop_start(m_impl->loop);
    pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback",
                                             PW_KEY_MEDIA_ROLE, "Music", PW_KEY_APP_NAME, "Loom ARC",
                                             PW_KEY_NODE_NAME, "arcd", PW_KEY_NODE_DESCRIPTION, "Loom ARC",
                                             "state.restore-props", "false", nullptr);   // the volume is kept here, per output
    pw_properties_setf(props, PW_KEY_NODE_RATE, "1/%d", fmt.rate);   // ask the graph for the source rate
    if (!m_target.node.empty()) {
        // The picked output or none: no other one when it is missing or goes away, and nobody moves the stream.
        pw_properties_set(props, PW_KEY_TARGET_OBJECT, m_target.node.c_str());
        for (const char *k : {PW_KEY_NODE_DONT_RECONNECT, "node.dont-fallback", "node.dont-move"})
            pw_properties_set(props, k, "true");
    }
    if (m_target.exclusive) {
        // Requests of this stream alone: they end with it.
        pw_properties_set(props, PW_KEY_NODE_EXCLUSIVE, "true");
        pw_properties_setf(props, PW_KEY_NODE_FORCE_RATE, "%d", fmt.rate);
    }
    m_impl->stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_impl->loop), "arcd", props, &kEvents, m_impl.get());
    uint8_t podBuf[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(podBuf, sizeof podBuf);
    spa_audio_info_raw info {};
    info.format = SPA_AUDIO_FORMAT_F32;
    info.rate = uint32_t(fmt.rate);
    info.channels = uint32_t(fmt.channels);
    static const uint32_t positions[] = {SPA_AUDIO_CHANNEL_FL, SPA_AUDIO_CHANNEL_FR, SPA_AUDIO_CHANNEL_FC, SPA_AUDIO_CHANNEL_LFE,
                                         SPA_AUDIO_CHANNEL_RL, SPA_AUDIO_CHANNEL_RR, SPA_AUDIO_CHANNEL_SL, SPA_AUDIO_CHANNEL_SR};
    if (fmt.channels == 1)
        info.position[0] = SPA_AUDIO_CHANNEL_MONO;
    else
        for (int i = 0; i < fmt.channels && i < 8; ++i)
            info.position[i] = positions[i];
    const spa_pod *params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
    pw_stream_connect(m_impl->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                      pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), params, 1);
    if (m_paused)
        pw_stream_set_active(m_impl->stream, false);
    applyVolume();
    pw_thread_loop_unlock(m_impl->loop);
    logInfo("arcd: PipeWire stream open, {} Hz, {} ch, {}{}", fmt.rate, fmt.channels, m_target.node.empty() ? "default output" : m_target.node,
            m_target.exclusive ? ", exclusive" : "");
    if (onOpen)
        onOpen(true);
}

void PipeWireSink::close()
{
    if (!m_impl)
        return;
    m_impl->life.reset();
    pw_thread_loop_lock(m_impl->loop);
    m_impl->lostPosted = true;   // ending it here is no loss
    if (m_impl->stream) {
        pw_stream_disconnect(m_impl->stream);
        pw_stream_destroy(m_impl->stream);
        m_impl->stream = nullptr;
    }
    pw_thread_loop_unlock(m_impl->loop);
    pw_thread_loop_stop(m_impl->loop);
    pw_thread_loop_destroy(m_impl->loop);
    m_impl.reset();
    m_release.stop();
    if (onOpen)
        onOpen(false);
}

void PipeWireSink::setPaused(bool paused)
{
    m_paused = paused;
    if (!m_impl)
        return;
    pw_thread_loop_lock(m_impl->loop);
    pw_stream_set_active(m_impl->stream, !paused);
    pw_thread_loop_unlock(m_impl->loop);
    if (paused && m_target.exclusive)
        m_release.start(5000);
    else
        m_release.stop();
}

void PipeWireSink::flush()
{
    if (!m_impl)
        return;
    pw_thread_loop_lock(m_impl->loop);
    m_impl->ended = m_impl->draining = false;
    pw_stream_flush(m_impl->stream, false);
    pw_thread_loop_unlock(m_impl->loop);
}

void PipeWireSink::stop()
{
    m_queue.setOnNonEmpty(nullptr);
    close();
}

AudioQueue *pipeWireQueue(PipeWireSink::Impl *impl) { return PipeWireBridge::queue(impl->owner); }

void pipeWireFormatChange(PipeWireSink::Impl *impl, PcmFormat f)
{
    PipeWireSink *owner = impl->owner;
    Guard g = impl->life.guard();
    PipeWireBridge::main(owner)->post([owner, g, f] {
        if (g)
            PipeWireBridge::reopen(owner, f);
    });
}

void PipeWireSink::setTarget(const OutputTarget &target)
{
    const bool same = target.sameRoute(m_target);
    m_target = target;
    if (same)
        setVolume(target.volume, target.muted);
    else
        close();
}

void PipeWireSink::setVolume(double linear, bool muted)
{
    m_target.volume = linear;
    m_target.muted = muted;
    if (!m_impl)
        return;
    pw_thread_loop_lock(m_impl->loop);
    applyVolume();
    pw_thread_loop_unlock(m_impl->loop);
}

void PipeWireSink::applyVolume()
{
    m_impl->volumeSet = m_target.volume;
    m_impl->mutedSet = m_target.muted;
    m_impl->volumeSettled = std::abs(m_impl->volume - m_impl->volumeSet) < 1e-4 && m_impl->muted == m_impl->mutedSet;
    std::vector<float> each(size_t(m_impl->format.channels), float(m_target.volume));
    float mute = m_target.muted ? 1.0f : 0.0f;
    pw_stream_set_control(m_impl->stream, SPA_PROP_channelVolumes, uint32_t(each.size()), each.data(), SPA_PROP_mute, 1, &mute, 0);
}

void pipeWireLost(PipeWireSink::Impl *impl, const std::string &error)
{
    PipeWireSink *owner = impl->owner;
    PipeWireBridge::main(owner)->post([owner, g = impl->life.guard(), error] {
        if (g)
            PipeWireBridge::lost(owner, error);
    });
}

void pipeWireVolume(PipeWireSink::Impl *impl)
{
    PipeWireSink *owner = impl->owner;
    PipeWireBridge::main(owner)->post([owner, g = impl->life.guard(), v = impl->volume, m = impl->muted] {
        if (g)
            PipeWireBridge::volume(owner, v, m);
    });
}

void PipeWireBridge::lost(PipeWireSink *s, const std::string &error)
{
    logWarning("arcd: the PipeWire stream ended: {}", error.empty() ? "its output is gone" : error);
    s->close();
    if (s->onLost)
        s->onLost(error, false);
}

void PipeWireBridge::volume(PipeWireSink *s, double linear, bool muted)
{
    if (s->onVolume)
        s->onVolume(linear, muted);
}

AudioQueue *PipeWireBridge::queue(PipeWireSink *s) { return &s->m_queue; }
Loop *PipeWireBridge::main(PipeWireSink *s) { return &s->m_main; }
void PipeWireBridge::reopen(PipeWireSink *s, PcmFormat f)
{
    s->close();
    s->open(f);
}

} // namespace arc::player
