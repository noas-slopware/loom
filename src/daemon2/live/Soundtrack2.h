// The music behind Year On Record: the Core hands out one of the year's most played tracks as 16-bit PCM, piece by piece, and it
// plays quietly on this device, looped with a crossfade, until the recap closes. Three parts, so the rules can be tested without a
// Core or a sound device: SoundLoop (the seam), SoundOutput (where it plays), Soundtrack (reading, pausing, volume).
#pragma once

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::daemon2 {

struct SoundClip {
    std::string handle;
    int rate = 0, channels = 0;
    int64_t frames = -1;   // the whole track, -1 = unknown
    std::optional<int> noiseStartMs, noiseEndMs;   // where the track is not silent
};

// The part of the track that sounds, endless: its end fades into its beginning with equal power.
class SoundLoop {
public:
    static std::optional<SoundLoop> of(const SoundClip &c);   // nothing for more than two channels or under two seconds

    int64_t nextFrame() const { return m_start - m_before + m_frame; }   // where in the track the next input starts
    int64_t passFramesLeft() const { return m_before + m_length - m_frame; }   // input frames until the track has to be opened again
    int fadeFrames() const { return m_fade; }
    std::vector<float> take(const std::vector<float> &input);   // interleaved in and out

private:
    int m_channels = 0, m_fade = 0;
    int64_t m_start = 0, m_length = 0, m_before = 0, m_frame = 0;
    std::vector<float> m_head;
};

class SoundOutput {
public:
    virtual ~SoundOutput() = default;
    virtual void write(const std::vector<float> &samples) = 0;
    virtual int64_t room() const = 0;      // frames
    virtual int64_t played() const = 0;    // frames
    virtual void setGain(double linear) = 0;
    virtual void play() = 0;    // fades in, from wherever a fade-out has got to
    virtual void pause() = 0;   // fades out, then stops taking frames
    std::function<void()> onRoom;   // a read fits again; both on the main loop
    std::function<void()> onLost;   // no output, or it went away

    // The system's: SoundPipeWire2.cpp. Null when there is none.
    static std::unique_ptr<SoundOutput> open(int rate, int channels, int readFrames, base::Loop &loop = base::Loop::instance());
};

class Soundtrack {
public:
    struct Source {
        // status is "" on success, else the Core's ("NotFound", "ServiceUnavailable", ...).
        std::function<void(int64_t fromFrame, std::function<void(const std::string &status, const SoundClip &)>)> open;
        std::function<void(const std::string &handle, int maxFrames, int64_t heard, std::function<void(const std::string &status, const base::Bytes &)>)> read;
        std::function<void(const std::string &handle, int64_t heard)> close;
    };
    using MakeOutput = std::function<std::unique_ptr<SoundOutput>(int rate, int channels, int readFrames)>;

    Soundtrack(Source source, MakeOutput output, double volume);
    ~Soundtrack();

    std::function<void()> onChanged;       // state()
    std::function<void()> onTakesOutput;   // it is about to sound: a zone playing on this device should pause

    void start();
    void pause();
    void resume();
    void setSharing(bool on);   // silent on the page that shares, back afterwards unless paused by hand
    void roonStartedHere();     // a zone began to play on this device: the zone wins
    void setVolume(double slider);
    std::string state() const { return !m_output ? "" : m_playing ? "playing" : "paused"; }

private:
    struct Handle {
        std::string id;
        int64_t from = 0, to = -1;   // in frames written to the output; to = -1 while it is being read
    };
    void open();
    void pump();
    void feed(const std::vector<float> &samples);
    void closeHeard();
    int64_t heard(const Handle &h) const;
    void fail(const std::string &why);
    void changed();

    Source m_source;
    MakeOutput m_makeOutput;
    double m_volume = 0.5;
    bool m_started = false, m_playing = false, m_shareHeld = false;
    bool m_busy = false, m_ended = false, m_reopened = false;
    int m_retries = 0, m_rate = 0, m_channels = 0, m_readFrames = 0;
    int64_t m_written = 0;
    std::optional<SoundLoop> m_loop;
    std::unique_ptr<SoundOutput> m_output;
    std::vector<Handle> m_handles;   // the last one is being read
    base::Lifetime m_life;
};

// The level is one slider, 0 to 1. Muting is the slider at 0; the level before it is remembered.
struct SoundtrackVolume {
    double slider = 0.5, remembered = 0.5;

    void load(const std::string &settingsFile);
    void save(const std::string &settingsFile) const;
    void set(double level);
    void setMuted(bool muted);
};

} // namespace loom::daemon2
