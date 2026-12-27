// SoundOutput on PipeWire.
#include "Soundtrack2.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

#include <algorithm>
#include <atomic>

namespace loom::daemon2 {

using loom::base::Loop;

namespace {
constexpr int kRingSeconds = 4;
constexpr int kFadeInMs = 3000, kFadeOutMs = 1000, kGainMs = 50;

class PipeWireOutput final : public SoundOutput {
public:
    PipeWireOutput(int rate, int channels, int readFrames, Loop &main)
        : m_rate(rate), m_channels(channels), m_readFrames(readFrames), m_main(main), m_ring(size_t(rate) * kRingSeconds * size_t(channels))
    {
    }

    bool open()
    {
        static const bool inited = [] {
            pw_init(nullptr, nullptr);
            return true;
        }();
        (void)inited;
        m_loop = pw_thread_loop_new("loomd-music", nullptr);
        if (!m_loop || pw_thread_loop_start(m_loop) < 0)
            return false;
        static const pw_stream_events events = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.process = [](void *d) { static_cast<PipeWireOutput *>(d)->process(); };
            e.state_changed = [](void *d, pw_stream_state old, pw_stream_state now, const char *) {
                if (now == PW_STREAM_STATE_ERROR || (now == PW_STREAM_STATE_UNCONNECTED && old != PW_STREAM_STATE_UNCONNECTED))
                    static_cast<PipeWireOutput *>(d)->lost();
            };
            return e;
        }();
        pw_thread_loop_lock(m_loop);
        pw_properties *props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Playback", PW_KEY_MEDIA_ROLE, "Music",
                                                 PW_KEY_APP_NAME, "Loom", PW_KEY_APP_ICON_NAME, "codes.noa.Loom", PW_KEY_NODE_NAME, "loom-year-on-record",
                                                 PW_KEY_NODE_DESCRIPTION, "Loom", PW_KEY_MEDIA_NAME, "Year On Record", nullptr);
        m_stream = pw_stream_new_simple(pw_thread_loop_get_loop(m_loop), "loom-year-on-record", props, &events, this);
        int rc = -1;
        if (m_stream) {
            uint8_t pod[1024];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(pod, sizeof pod);
            spa_audio_info_raw info{};
            info.format = SPA_AUDIO_FORMAT_F32;
            info.rate = uint32_t(m_rate);
            info.channels = uint32_t(m_channels);
            info.position[0] = m_channels == 1 ? SPA_AUDIO_CHANNEL_MONO : SPA_AUDIO_CHANNEL_FL;
            info.position[1] = SPA_AUDIO_CHANNEL_FR;
            const spa_pod *params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &info)};
            rc = pw_stream_connect(m_stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                                   pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_INACTIVE), params, 1);
        }
        pw_thread_loop_unlock(m_loop);
        return rc >= 0;
    }

    ~PipeWireOutput() override
    {
        m_life.reset();
        if (!m_loop)
            return;
        pw_thread_loop_lock(m_loop);
        m_lost = true;   // ending it here is no loss
        if (m_stream)
            pw_stream_destroy(m_stream);
        pw_thread_loop_unlock(m_loop);
        pw_thread_loop_stop(m_loop);
        pw_thread_loop_destroy(m_loop);
    }

    void write(const std::vector<float> &s) override
    {
        const size_t size = m_ring.size();
        const size_t at = size_t(m_in.load(std::memory_order_relaxed)) * size_t(m_channels) % size;
        const size_t first = std::min(s.size(), size - at);
        std::copy_n(s.begin(), first, m_ring.begin() + long(at));
        std::copy(s.begin() + long(first), s.end(), m_ring.begin());
        m_in.fetch_add(int64_t(s.size() / size_t(m_channels)), std::memory_order_release);
    }

    int64_t room() const override
    {
        m_roomTold.store(false);   // before the counters: a frame taken from here on is told again
        return int64_t(m_ring.size()) / m_channels - (m_in.load() - m_out.load());
    }
    int64_t played() const override { return m_out.load(); }
    void setGain(double g) override { m_gain.store(float(g)); }

    void play() override
    {
        pw_thread_loop_lock(m_loop);
        m_up = true;
        pw_stream_set_active(m_stream, true);
        pw_thread_loop_unlock(m_loop);
    }

    void pause() override
    {
        pw_thread_loop_lock(m_loop);
        m_up = false;
        if (m_level <= 0)
            pw_stream_set_active(m_stream, false);
        pw_thread_loop_unlock(m_loop);
    }

private:
    void process()   // the stream's thread, with its loop locked
    {
        pw_buffer *b = pw_stream_dequeue_buffer(m_stream);
        if (!b)
            return;
        spa_data &d = b->buffer->datas[0];
        auto *dst = static_cast<float *>(d.data);
        const uint32_t stride = uint32_t(sizeof(float)) * uint32_t(m_channels);
        uint32_t frames = dst ? d.maxsize / stride : 0;
        if (b->requested && b->requested < frames)
            frames = uint32_t(b->requested);
        const int64_t out = m_out.load(std::memory_order_relaxed);
        const int64_t have = m_in.load(std::memory_order_acquire) - out;
        const float up = 1000.0f / float(kFadeInMs) / float(m_rate), down = 1000.0f / float(kFadeOutMs) / float(m_rate);
        const float glide = 1000.0f / float(kGainMs) / float(m_rate);
        const float gain = m_gain.load();
        if (m_gainNow < 0)
            m_gainNow = gain;
        int64_t taken = 0;
        for (uint32_t i = 0; i < frames; ++i) {
            const bool sounding = taken < have && (m_up || m_level > 0);
            if (sounding) {   // the fade waits for the first frames, and stands still when they run out
                m_level = std::clamp(m_level + (m_up ? up : -down), 0.0f, 1.0f);
                m_gainNow = gain > m_gainNow ? std::min(gain, m_gainNow + glide) : std::max(gain, m_gainNow - glide);
            }
            for (int c = 0; c < m_channels; ++c)
                dst[i * uint32_t(m_channels) + uint32_t(c)] =
                    sounding ? m_ring[size_t((out + taken) * m_channels + c) % m_ring.size()] * m_level * m_gainNow : 0.0f;
            taken += sounding;
        }
        d.chunk->offset = 0;
        d.chunk->stride = int32_t(stride);
        d.chunk->size = frames * stride;
        pw_stream_queue_buffer(m_stream, b);
        m_out.store(out + taken, std::memory_order_release);
        if (!m_up && (m_level <= 0 || taken == 0))
            pw_stream_set_active(m_stream, false);   // faded out: nothing runs until it plays again
        if (room0() >= m_readFrames && !m_roomTold.exchange(true))
            m_main.post([this, g = m_life.guard()] {
                if (g && onRoom)
                    onRoom();
            });
    }

    int64_t room0() const { return int64_t(m_ring.size()) / m_channels - (m_in.load() - m_out.load()); }

    void lost()
    {
        if (std::exchange(m_lost, true))
            return;
        m_main.post([this, g = m_life.guard()] {
            if (g && onLost)
                onLost();
        });
    }

    const int m_rate, m_channels, m_readFrames;
    Loop &m_main;
    pw_thread_loop *m_loop = nullptr;
    pw_stream *m_stream = nullptr;
    std::vector<float> m_ring;
    std::atomic<int64_t> m_in{0}, m_out{0};   // frames ever written and played
    std::atomic<float> m_gain{0};
    mutable std::atomic<bool> m_roomTold{false};
    // With the stream's loop locked:
    bool m_up = false, m_lost = false;
    float m_level = 0, m_gainNow = -1;
    base::Lifetime m_life;
};

} // namespace

std::unique_ptr<SoundOutput> SoundOutput::open(int rate, int channels, int readFrames, Loop &loop)
{
    auto out = std::make_unique<PipeWireOutput>(rate, channels, readFrames, loop);
    if (!out->open())
        return nullptr;
    return out;
}

} // namespace loom::daemon2
