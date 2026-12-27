#include "Soundtrack2.h"

#include "base/IniSettings.h"
#include "base/Log.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace loom::daemon2 {

using loom::base::Bytes;
using loom::base::Loop;

namespace {
constexpr int kMaxReadFrames = 48000;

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

} // namespace loom::daemon2
