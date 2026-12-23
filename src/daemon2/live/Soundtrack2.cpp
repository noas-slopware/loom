#include "Soundtrack2.h"

#include "base/IniSettings.h"
#include "base/Log.h"

#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <numbers>

namespace loom::daemon2 {

using loom::base::Bytes;
using loom::base::Loop;

namespace {
constexpr int kRingSeconds = 4;
constexpr int kMaxReadFrames = 48000;
constexpr int kFadeInMs = 3000, kFadeOutMs = 1000, kGainMs = 50;

float fadeIn(int64_t i, int n) { return float(std::sin(std::numbers::pi / 2 * (double(i) + 0.5) / n)); }
float fadeOut(int64_t i, int n) { return float(std::cos(std::numbers::pi / 2 * (double(i) + 0.5) / n)); }

std::vector<float> fromS16(const Bytes &b, int channels)
{
    std::vector<float> out(b.size() / 2 / size_t(channels) * size_t(channels));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = float(int16_t(uint16_t(uint8_t(b[2 * i])) | uint16_t(uint16_t(uint8_t(b[2 * i + 1])) << 8))) / 32768.0f;
    return out;
}
} // namespace

// ---- SoundLoop ----------------------------------------------------------------------------------------------------------

std::optional<SoundLoop> SoundLoop::of(const SoundClip &c)
{
    if (c.channels < 1 || c.channels > 2 || c.rate <= 0)
        return std::nullopt;
    const int64_t start = c.noiseStartMs ? std::max<int64_t>(0, int64_t(*c.noiseStartMs) * c.rate / 1000) : 0;
    int64_t end = c.noiseEndMs ? int64_t(*c.noiseEndMs) * c.rate / 1000 : c.frames;
    if (c.frames >= 0)
        end = std::min(end, c.frames);
    if (end - start < 2 * int64_t(c.rate))
        return std::nullopt;
    SoundLoop l;
    l.m_channels = c.channels;
    l.m_start = l.m_before = start;
    l.m_length = end - start;
    l.m_fade = int(std::min<int64_t>(c.rate / 20, l.m_length / 3));
    l.m_head.resize(size_t(l.m_fade) * size_t(c.channels));
    return l;
}

std::vector<float> SoundLoop::take(const std::vector<float> &input)
{
    const size_t ch = size_t(m_channels);
    const int64_t have = int64_t(input.size() / ch);
    const int64_t skip = std::min(m_before, have);
    m_before -= skip;
    const int64_t n = std::min(have - skip, m_length - m_frame);
    const int64_t tail = m_length - m_fade;
    std::vector<float> out(size_t(n) * ch);
    for (int64_t i = 0; i < n; ++i, ++m_frame)
        for (size_t c = 0; c < ch; ++c) {
            const float x = input[size_t(skip + i) * ch + c];
            float &y = out[size_t(i) * ch + c];
            if (m_frame < m_fade) {   // the first pass only: later ones start behind the head, which the seam has played
                m_head[size_t(m_frame) * ch + c] = x;
                y = x * fadeIn(m_frame, m_fade);
            } else if (m_frame >= tail) {
                const int64_t k = m_frame - tail;
                y = x * fadeOut(k, m_fade) + m_head[size_t(k) * ch + c] * fadeIn(k, m_fade);
            } else {
                y = x;
            }
        }
    if (m_frame == m_length)
        m_frame = m_fade;
    return out;
}

// ---- Soundtrack ---------------------------------------------------------------------------------------------------------

Soundtrack::Soundtrack(Source source, MakeOutput output, double volume)
    : m_source(std::move(source)), m_makeOutput(std::move(output)), m_volume(volume)
{
}

Soundtrack::~Soundtrack()
{
    m_life.reset();
    for (const Handle &h : m_handles)
        m_source.close(h.id, heard(h));
}

void Soundtrack::changed()
{
    if (onChanged)
        onChanged();
}

int64_t Soundtrack::heard(const Handle &h) const
{
    const int64_t end = h.to < 0 ? m_written : h.to;
    return m_output ? std::clamp<int64_t>(m_output->played() - h.from, 0, end - h.from) : 0;
}

void Soundtrack::start()
{
    if (m_started)
        return;
    m_started = m_playing = true;
    open();
}

void Soundtrack::open()
{
    m_busy = true;
    const int64_t from = m_loop ? m_loop->nextFrame() : 0;
    m_source.open(from, [this, alive = m_life.guard(), close = m_source.close](const std::string &status, const SoundClip &c) {
        if (!alive) {
            if (status.empty())
                close(c.handle, 0);   // the recap closed meanwhile
            return;
        }
        if (!status.empty()) {
            if (m_loop && m_retries < 2 && status == "ServiceUnavailable") {
                ++m_retries;
                base::Timer::singleShot(1000, [this] { open(); }, m_life.guard());
                return;
            }
            fail("the Core did not open the track: " + status);
            return;
        }
        m_busy = false;
        m_retries = 0;
        m_ended = false;
        if (!m_loop) {
            m_loop = SoundLoop::of(c);
            if (!m_loop) {
                m_source.close(c.handle, 0);
                fail("the track is too short to loop, or not stereo");
                return;
            }
            m_rate = c.rate;
            m_channels = c.channels;
            m_readFrames = std::min(c.rate, kMaxReadFrames);
            m_output = m_makeOutput(c.rate, c.channels, m_readFrames);
            if (!m_output) {
                m_source.close(c.handle, 0);
                fail("no sound output");
                return;
            }
            m_output->onRoom = [this, g = m_life.guard()] {
                if (g)
                    pump();
            };
            m_output->onLost = [this, g = m_life.guard()] {
                if (g)
                    fail("the sound output went away");
            };
            m_output->setGain(m_volume * m_volume * m_volume);
            if (m_playing) {
                if (onTakesOutput)
                    onTakesOutput();
                m_output->play();
            }
            m_handles.push_back({c.handle, m_written});
            changed();
        } else if (c.rate != m_rate || c.channels != m_channels) {
            m_source.close(c.handle, 0);
            fail("the track came back in another format");
            return;
        } else {
            m_handles.push_back({c.handle, m_written});
        }
        pump();
    });
}

void Soundtrack::pump()
{
    if (!m_output || m_busy)
        return;
    closeHeard();
    while (!m_busy && m_output->room() >= m_readFrames) {
        const int want = int(std::min<int64_t>(m_readFrames, m_loop->passFramesLeft()));
        if (m_ended) {   // the track ended before its length said: silence up to the seam
            feed(std::vector<float>(size_t(want) * size_t(m_channels)));
            continue;
        }
        m_busy = true;
        const Handle &h = m_handles.back();
        m_source.read(h.id, want, heard(h), [this, alive = m_life.guard()](const std::string &status, const Bytes &pcm) {
            if (!alive || !m_output)
                return;
            m_busy = false;
            if (status == "NotFound" && !m_reopened) {   // the Core let go of it: once more from here
                m_reopened = true;
                m_handles.pop_back();
                open();
                return;
            }
            if (!status.empty()) {
                fail("the Core stopped reading the track: " + status);
                return;
            }
            const std::vector<float> samples = fromS16(pcm, m_channels);
            if (samples.empty()) {
                m_ended = true;
            } else {
                m_reopened = false;
                feed(samples);
            }
            pump();
        });
    }
}

void Soundtrack::feed(const std::vector<float> &samples)
{
    const bool last = int64_t(samples.size() / size_t(m_channels)) >= m_loop->passFramesLeft();
    const std::vector<float> out = m_loop->take(samples);
    m_written += int64_t(out.size() / size_t(m_channels));
    m_output->write(out);
    if (last) {
        m_handles.back().to = m_written;
        open();
    }
}

void Soundtrack::closeHeard()
{
    std::erase_if(m_handles, [this](const Handle &h) {
        if (h.to < 0 || m_output->played() < h.to)
            return false;
        m_source.close(h.id, h.to - h.from);
        return true;
    });
}

void Soundtrack::fail(const std::string &why)
{
    base::logInfo("loom: the Year On Record music ends: {}", why);
    m_life.reset();
    for (const Handle &h : m_handles)
        m_source.close(h.id, heard(h));
    m_handles.clear();
    m_playing = m_shareHeld = false;
    m_busy = true;   // nothing more is read
    Loop::instance().deleteLater(std::move(m_output));   // this may be its own callback
    changed();
}

void Soundtrack::pause()
{
    m_shareHeld = false;
    if (!std::exchange(m_playing, false))
        return;
    if (m_output) {
        m_output->pause();
        changed();
    }
}

void Soundtrack::resume()
{
    m_shareHeld = false;
    if (!m_output || std::exchange(m_playing, true))
        return;
    if (onTakesOutput)
        onTakesOutput();
    m_output->play();
    changed();
}

void Soundtrack::setSharing(bool on)
{
    if (on && m_playing) {
        pause();
        m_shareHeld = true;
    } else if (!on && m_shareHeld) {
        m_shareHeld = false;
        m_playing = false;
        if (m_output)
            resume();
        else
            m_playing = m_started;   // still loading
    }
}

void Soundtrack::roonStartedHere() { pause(); }

void Soundtrack::setVolume(double slider)
{
    m_volume = slider;
    if (m_output)
        m_output->setGain(slider * slider * slider);
}

// ---- SoundtrackVolume ---------------------------------------------------------------------------------------------------

void SoundtrackVolume::load(const std::string &settingsFile)
{
    const base::IniSettings s(settingsFile);
    auto level = [&s](const char *key, double def) {
        const std::string v = s.stringValue(key);
        char *end = nullptr;
        const double x = std::strtod(v.c_str(), &end);
        return v.empty() || *end || !(x >= 0 && x <= 1) ? def : x;
    };
    remembered = level("soundtrack/volumeRemembered", 0.5);
    if (remembered <= 0)
        remembered = 0.5;
    slider = level("soundtrack/volume", 0.5);
    if (slider <= 0)   // muted last time: this time it is heard again
        slider = remembered;
}

void SoundtrackVolume::save(const std::string &settingsFile) const
{
    base::IniSettings s(settingsFile);
    s.setValue("soundtrack/volume", slider);
    s.setValue("soundtrack/volumeRemembered", remembered);
}

void SoundtrackVolume::set(double level)
{
    slider = std::clamp(level, 0.0, 1.0);
    if (slider > 0)
        remembered = slider;
}

void SoundtrackVolume::setMuted(bool muted)
{
    if (muted == (slider <= 0))
        return;
    if (muted)
        remembered = slider;
    slider = muted ? 0 : remembered;
}

// ---- PipeWire -----------------------------------------------------------------------------------------------------------

namespace {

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

std::unique_ptr<SoundOutput> SoundOutput::pipeWire(int rate, int channels, int readFrames, Loop &loop)
{
    auto out = std::make_unique<PipeWireOutput>(rate, channels, readFrames, loop);
    if (!out->open())
        return nullptr;
    return out;
}

} // namespace loom::daemon2
