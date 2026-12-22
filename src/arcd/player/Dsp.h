// MUSE's signal chain on the device (docs/arc-protocol.md 19.2, 19.3): built per track, like ARC's planner, from a
// plan made on the main loop (settings, volume leveling gain, headroom) and the source format the decoder found.
// Runs on the decoder thread, in 64-bit float, in ARC's order: DSD to PCM, channel mixdown / mono, sample rate
// conversion (libsoxr), headroom, volume leveling, crossfeed (libbs2b), parametric EQ, headphone EQ, balance. With
// nothing to do the plan is inactive and the decoder never touches a sample (bit-perfect).
#pragma once

#include "AudioQueue.h"

#include "base/Json.h"

#include <memory>
#include <string>
#include <vector>

namespace arc::player {

using loom::base::Json;

struct DspPlan {
    bool active = false;          // false: bypass (no conversion at all)
    Json settings;                // effective dspSettings (19.1, every block present)
    bool leveling = false;
    double levelingDb = 0;        // the applied g (19.3.5)
    std::string levelingSource;   // "track", "album" or "unknown"
    double headroomDb = 0;        // attenuation (positive dB), 0 = no step
    int maxRate = 192000;         // the output's highest PCM rate (device settings)
    bool bitPerfect = false;      // the source's rate and channels, unless the device can't
    std::vector<int> rates;       // what the device takes; empty: any
    int maxChannels = 0;          // 0: any
};

// One biquad section's coefficients, already divided by a0.
struct BiquadCoef {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

// The sections one EQ band becomes at the sample rate fs (19.3.2): a biquad, or a Butterworth cascade for low/high
// pass. Disabled bands give none. Exposed for the unit test.
std::vector<BiquadCoef> designBand(const Json &band, double fs);
// Headroom attenuation (positive dB) for a settings object (19.3.9).
double headroomFor(const Json &settings);
// The volume leveling gain g in dB (19.3.5) from the playback info; `album` picks the album pair (track pair when
// missing). unknown is set when the info has no loudness.
double levelingGain(const Json &settings, const Json &playbackInfo, bool album, bool *unknown);
// The settings object with every block and value filled from ARC's defaults (null = default, 19.1 / live checks).
Json dspDefaults();
Json dspWithDefaults(const Json &settings);
// Whether any block changes the signal (headroom alone does not count: it is only inserted for other blocks).
bool dspAnyEnabled(const Json &settings);

struct DspSection {
    BiquadCoef c;
    std::vector<double> z1, z2;   // per channel (transposed direct form II)
};

class DspChain {
public:
    ~DspChain();
    // codec: FFmpeg's codec name (DSD is "dsd_*"); bits: the source's bit depth (0 = unknown / float).
    static std::unique_ptr<DspChain> create(const DspPlan &plan, PcmFormat in, const std::string &codec, int bits);

    PcmFormat outFormat() const { return m_out; }
    // Interleaved float32 in (the input format), float32 out (the output format). out may be empty (SRC latency).
    void process(const std::vector<float> &in, std::vector<float> &out);
    // The resampler's tail at the end of the track.
    void drain(std::vector<float> &out);
    // Signal path elements of the steps this chain runs (19.7): [{type, title, detail, quality}].
    const Json &stages() const { return m_stages; }

private:
    DspChain() = default;
    void runDouble(std::vector<double> &buf, size_t frames);
    void toFloat(const std::vector<double> &buf, size_t frames, std::vector<float> &out);
    void resample(const std::vector<double> &in, size_t frames, std::vector<double> &out, size_t *outFrames, bool last);

    using Section = DspSection;
    PcmFormat m_in, m_out;
    int m_work = 2;                  // channels the 64-bit steps run on (1 in mono mode)
    bool m_mono = false;
    bool m_mixdown = false;
    double m_dsdGain = 1.0;
    std::vector<Section> m_dsdLpf;
    void *m_soxr = nullptr;          // soxr_t
    double m_gain = 1.0;             // headroom and leveling together
    void *m_bs2b = nullptr;          // t_bs2bdp
    std::vector<Section> m_peq;
    double m_peqGain = 1.0;
    std::vector<Section> m_hpeq;
    double m_hpeqGain = 1.0;
    bool m_balance = false;
    double m_balL = 1.0, m_balR = 1.0;
    Json m_stages = Json::array();
    std::vector<double> m_tmp, m_tmp2;
};

} // namespace arc::player
