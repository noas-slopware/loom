// SoundOutput on Mac OS 9: a channel of the Sound Manager that is fed a few short buffers ahead.
#include "Soundtrack2.h"

#include <Carbon.h>

#include <algorithm>
#include <array>
#include <atomic>

namespace loom::daemon2 {

using loom::base::Loop;

namespace {
constexpr int kRingSeconds = 4, kBuffers = 5, kBufferMs = 150;   // 0.75 s ahead: other programs may keep the Mac for a while
constexpr int kFadeInMs = 3000, kFadeOutMs = 1000, kGainMs = 50;

class SoundManagerOutput final : public SoundOutput {
public:
    SoundManagerOutput(int rate, int channels, int readFrames, Loop &main)
        : m_rate(rate), m_channels(channels), m_readFrames(readFrames), m_perBuffer(rate * kBufferMs / 1000), m_ring(size_t(rate) * kRingSeconds * size_t(channels)), m_feed(main)
    {
        for (auto &b : m_buffers)
            b.resize(size_t(m_perBuffer * channels));
        m_feed.setInterval(kBufferMs / 2);
        m_feed.setCallback([this] { feed(); });
    }

    ~SoundManagerOutput() override
    {
        if (m_channel)
            SndDisposeChannel(m_channel, true);
    }

    bool open() { return SndNewChannel(&m_channel, sampledSynth, m_channels == 1 ? initMono : initStereo, upp()) == noErr; }

    void write(const std::vector<float> &s) override
    {
        size_t at = size_t(m_in * m_channels) % m_ring.size();
        for (const float f : s) {
            m_ring[at] = SInt16(std::clamp(f, -1.0f, 1.0f) * 32767.0f);
            if (++at == m_ring.size())
                at = 0;
        }
        m_in += int64_t(s.size()) / m_channels;
    }

    int64_t room() const override { return int64_t(m_ring.size()) / m_channels - (m_in - m_out); }
    int64_t played() const override { return m_out; }
    void setGain(double g) override { m_gain = float(g); }

    void play() override
    {
        m_up = true;
        m_feed.start();   // the first buffers go out from the loop, when their caller is done
    }
    void pause() override { m_up = false; }   // feed() fades out and stops

private:
    static SndCallBackUPP upp()
    {
        static const SndCallBackUPP u = NewSndCallBackUPP(finished);
        return u;
    }
    // At interrupt time: counts, nothing else.
    static pascal void finished(SndChannelPtr, SndCommand *c) { reinterpret_cast<std::atomic<uint32_t> *>(c->param2)->fetch_add(1, std::memory_order_relaxed); }

    void feed()
    {
        while (m_sent - m_done.load(std::memory_order_relaxed) < kBuffers) {
            if (!m_up && m_level <= 0) {   // faded out: nothing runs until it plays again
                m_feed.stop();
                return;
            }
            const int64_t taken = std::min<int64_t>(m_in - m_out, m_perBuffer);
            if (!taken)
                break;
            const size_t n = m_sent % kBuffers;
            mix(m_buffers[n].data(), int(taken));
            ExtSoundHeader &h = m_headers[n];
            h = {};
            h.samplePtr = reinterpret_cast<Ptr>(m_buffers[n].data());
            h.numChannels = UInt32(m_channels);
            h.sampleRate = UnsignedFixed(UInt32(m_rate) << 16);
            h.encode = extSH;
            h.baseFrequency = kMiddleC;
            h.numFrames = UInt32(taken);
            h.sampleSize = 16;
            SndCommand play{bufferCmd, 0, reinterpret_cast<long>(&h)}, told{callBackCmd, 0, reinterpret_cast<long>(&m_done)};
            if (SndDoCommand(m_channel, &play, true) != noErr)
                break;
            if (SndDoCommand(m_channel, &told, true) != noErr) {   // it would never be known to be over
                m_feed.stop();
                if (onLost)
                    onLost();
                return;
            }
            ++m_sent;
        }
        if (room() >= m_readFrames && onRoom)
            onRoom();
    }

    void mix(SInt16 *to, int frames)
    {
        const float step = m_up ? 1000.0f / float(kFadeInMs) / float(m_rate) : -1000.0f / float(kFadeOutMs) / float(m_rate);
        const float glide = 1000.0f / float(kGainMs) / float(m_rate);
        if (m_gainNow < 0)
            m_gainNow = m_gain;
        size_t at = size_t(m_out * m_channels) % m_ring.size();
        for (int i = 0; i < frames; ++i) {
            m_level = std::clamp(m_level + step, 0.0f, 1.0f);
            m_gainNow = m_gain > m_gainNow ? std::min(m_gain, m_gainNow + glide) : std::max(m_gain, m_gainNow - glide);
            const float by = m_level * m_gainNow;
            for (int c = 0; c < m_channels; ++c)
                *to++ = SInt16(float(m_ring[at + size_t(c)]) * by);
            at += size_t(m_channels);
            if (at == m_ring.size())
                at = 0;
        }
        m_out += frames;
    }

    const int m_rate, m_channels, m_readFrames, m_perBuffer;
    std::vector<SInt16> m_ring;
    int64_t m_in = 0, m_out = 0;   // frames ever written and handed on
    std::array<std::vector<SInt16>, kBuffers> m_buffers;
    std::array<ExtSoundHeader, kBuffers> m_headers{};
    uint32_t m_sent = 0;                // buffers
    std::atomic<uint32_t> m_done{0};
    SndChannelPtr m_channel = nullptr;
    float m_gain = 0, m_level = 0, m_gainNow = -1;
    bool m_up = false;
    base::Timer m_feed;   // only while there is something to play
};

} // namespace

std::unique_ptr<SoundOutput> SoundOutput::open(int rate, int channels, int readFrames, Loop &loop)
{
    auto out = std::make_unique<SoundManagerOutput>(rate, channels, readFrames, loop);
    if (!out->open())
        return nullptr;
    return out;
}

} // namespace loom::daemon2
