// ALSA directly: the cards' playback devices as they come and go, a card's own volume control, and the output that has
// a device to itself and gives it the source's samples unchanged.
#pragma once

#include "Reservation.h"
#include "Sink.h"

#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

typedef struct _snd_pcm snd_pcm_t;
typedef struct _snd_mixer snd_mixer_t;
typedef struct _snd_mixer_elem snd_mixer_elem_t;

namespace arc::player {

struct AlsaDevice {
    std::string pcm;    // "hw:CARD=<card id>,DEV=<n>": the card's id, which stays; its number doesn't
    std::string name;
    std::string icon;
    bool operator==(const AlsaDevice &) const = default;
};

// The sound cards' playback devices. $ARC_ALSA_DEVICES ("<pcm>[@<number to reserve>]=<name>;...") replaces them (tests).
class AlsaCards {
public:
    // `changed` runs on the main loop after a device appeared in /dev/snd or left it.
    explicit AlsaCards(std::function<void()> changed);
    ~AlsaCards();
    std::vector<AlsaDevice> list() const;

private:
    void watch();
    int m_inotify = -1;
    loom::base::Timer m_settle;   // a card brings several nodes, and their permissions after them
    std::unique_ptr<loom::base::IoWatch> m_watch;
};

// The hardware volume of a card, on the main loop. None: valid() is false.
class AlsaMixer {
public:
    AlsaMixer(const std::string &pcm, std::function<void()> changed);
    ~AlsaMixer();
    bool valid() const { return m_elem; }
    double percent() const;
    bool muted() const;
    // direction: which way to round when the control's steps are coarser than the slider's (a step must move it).
    void set(double percent, bool muted, int direction = 0);

    // A dB range as a slider's 0 to 1, the way alsamixer shows it: loudness, not steps. Hundredths of a dB.
    static double sliderOf(long db, long min, long max);
    static long dbOf(double slider, long min, long max);

private:
    void changedEvent();
    snd_mixer_t *m_mixer = nullptr;
    snd_mixer_elem_t *m_elem = nullptr;
    bool m_switch = false, m_db = false;
    double m_before = 100;   // no mute switch: what the volume was
    long m_min = 0, m_max = 0;
    std::function<void()> m_changed;
    std::vector<std::unique_ptr<loom::base::IoWatch>> m_watches;
};

// How a block's samples become the device's.
enum class AlsaFormat : uint8_t { S16, S24in3, S24in4, S32 };
int alsaBytes(AlsaFormat f);
int alsaBits(AlsaFormat f);
// The device formats to try for a source, best first: the narrowest that holds every bit, then the widest that doesn't.
std::vector<AlsaFormat> alsaFormatsFor(const PcmFormat &source);
// Which source channel each of the device's plays, -1 for silence. `positions`: the device's own (SND_CHMAP_*), if it says.
std::vector<int> alsaChannels(int source, int device, const std::vector<unsigned> &positions);

class AlsaConverter {
public:
    // `frames` of `source` in `src` to `channels` of `f` in `dst`. Integers are only shifted; what is narrower than its
    // source (or was float, for 16 bits) gets TPDF dither. `channels`: alsaChannels().
    void run(const void *src, size_t frames, const PcmFormat &source, AlsaFormat f, const std::vector<int> &channels, uint8_t *dst);

private:
    std::minstd_rand m_random {1};
    bool m_marker = false;   // DoP: which of the two markers comes next, across tracks
};

class AlsaSink : public Sink {
public:
    AlsaSink(AudioQueue &queue, loom::base::Loop &main);
    ~AlsaSink() override;
    void start() override;
    void setPaused(bool paused) override;
    void flush() override;
    void stop() override;
    void setTarget(const OutputTarget &target) override;
    std::string name() const override { return "alsa"; }

private:
    // The thread's.
    void run();
    bool open(const PcmFormat &fmt);
    void close();
    enum class Filled { Ok, Failed, Ended, NewFormat };
    // Writes what fits. Failed: the device did, and it has been reported.
    Filled fill(PcmFormat *next);
    bool play();       // fill() and what follows from it
    void hold();       // pause: silent at once, what the device had not played yet is kept
    bool drain();      // plays the rest; false when it was flushed meanwhile
    bool recover(int error);
    void lost(const std::string &why, bool gone);
    void stopRunning();
    void wake();
    void post(std::function<void()> fn);

    AudioQueue &m_queue;
    loom::base::Loop &m_main;
    loom::base::Lifetime m_life;
    int m_wake = -1;
    std::mutex m_mu;   // the wishes below
    OutputTarget m_target;
    bool m_running = false, m_paused = false, m_quit = false, m_moved = false;

    // The device and what is on its way to it. flush() is the only other thread in here; it never waits for an open or a
    // drain, which run without the lock.
    std::mutex m_io;
    snd_pcm_t *m_pcm = nullptr;
    bool m_draining = false;
    unsigned m_flushes = 0;
    Reservation m_reservation;
    PcmFormat m_source;
    AlsaFormat m_format = AlsaFormat::S16;
    int m_channels = 0;
    std::vector<int> m_map;
    unsigned long m_bufferFrames = 0, m_periodFrames = 0;
    std::vector<uint8_t> m_recent;   // the last buffer's worth of device frames, for hold()
    std::vector<uint8_t> m_pending;  // to be written before anything new
    std::vector<uint8_t> m_words, m_out;
    AlsaConverter m_converter;
    bool m_held = false, m_starved = false;
    std::thread m_thread;
};

} // namespace arc::player
