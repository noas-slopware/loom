// MUSE, ARC's on-device DSP (docs/arc-protocol.md section 19), as Loom ARC runs it in front of both outputs
// (Android's AudioTrack and the USB DAC driver). Pure C++ with libsoxr; the same sources build for Android
// (libarcmuse.so), for the JVM tests (host build) and into the USB VM test tool (tools/usbvm).
//
// The chain, in the planner's order (19.2): decode -> 64-bit float -> DSD to PCM -> channel mixdown / mono
// -> sample rate conversion -> headroom -> volume leveling -> crossfeed -> parametric EQ -> headphone EQ
// -> balance -> output (float32, or integer with TPDF dither). The app plans which steps run (Kotlin,
// MusePlanner); with nothing to do it never creates a chain, so the stream stays bit-perfect.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace muse {

// Sample formats in and out. DSD: bytes of 8 one-bit samples, oldest bit first (MSB), channels interleaved
// byte by byte ([L0 R0 L1 R1]); the rate is the one-bit rate (2822400 for DSD64).
enum Fmt : int { FMT_S16 = 0, FMT_S24 = 1, FMT_S32 = 2, FMT_F32 = 3, FMT_DSD = 4 };

inline int fmtBytes(int f) { return f == FMT_S16 ? 2 : f == FMT_S24 ? 3 : 4; }
inline int fmtFromBytes(int b) { return b == 2 ? FMT_S16 : b == 3 ? FMT_S24 : FMT_S32; }

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // divided by a0
};

// One EQ band as the settings carry it (19.1, 19.3.2).
enum BandType : int { PEAK_DIP = 0, LOW_SHELF = 1, HIGH_SHELF = 2, LOW_PASS = 3, HIGH_PASS = 4, BAND_PASS = 5, BAND_STOP = 6 };
struct Band {
    int type = PEAK_DIP;
    bool enabled = true;
    double frequency = 1000, gainDb = 0, q = 1, slope = 6;
};

// The sections one band becomes at sample rate fs: one RBJ biquad, or a Butterworth cascade for low/high pass.
std::vector<Biquad> designBand(const Band& b, double fs);
// Magnitude in dB of a section cascade at frequency f (for tests and checks).
double responseDb(const std::vector<Biquad>& s, double f, double fs);

// The output rate for a source rate (19.3.7) among the rates the output takes. mode: 0 for_compatibility_only,
// 1 max_pcm_rate, 2 max_pcm_rate_power_of_2, 3 fixed_rate. Compatibility: the source rate if listed, else the
// lowest listed rate above it in the same family (44.1k or 48k), else the lowest above it in the other family,
// else the highest of the same family, else the highest listed [impl].
int pickRate(int srcRate, const std::vector<int>& rates, int mode, int fixedRate);

struct Params {
    int inRate = 44100, inChannels = 2, inFmt = FMT_F32;
    // DSD to PCM (19.3.8): cutoff 0 = unfiltered (only the decimator's own anti-alias filter); gain in dB.
    double dsdCutoffHz = 30000, dsdGainDb = 6.0;
    int dsdPcmRate = 176400;
    bool mono = false;                      // mix to one channel, played on both outputs (balance mono mode)
    int outRate = 0;                        // 0 = no sample rate conversion
    bool srcLinearPhase = false, srcSmooth = false;   // filter: linear/minimum phase, smooth (HQ) / precise (VHQ)
    double gainDb = 0;                      // headroom + volume leveling
    bool crossfeed = false;
    double cfFreq = 700, cfFeedDb = 6.0;
    bool peq = false;
    std::vector<Band> peqBands;
    double peqGainDb = 0;
    bool hpeq = false;
    std::vector<Band> hpeqBands;
    double hpeqGainDb = 0;
    bool balance = false;
    double balLDb = 0, balRDb = 0;
    int outFmt = FMT_F32;                   // FMT_F32 or an integer format
    int outBits = 0;                        // integer output: valid bits (<= container), TPDF dither to them
    int outChannels = 2;
};

// Bauer stereo-to-binaural crossfeed, libbs2b 3.1.0's algorithm (19.3.4), in double.
class Crossfeed {
public:
    void init(double fs, double fcut, double feedDb);
    void process(double* lr, size_t frames);
    void clear();
private:
    double a0lo = 0, b1lo = 0, a0hi = 0, a1hi = 0, b1hi = 0, gain = 1;
    double lo[2] = {0, 0}, hi[2] = {0, 0}, prev[2] = {0, 0};
};

// DSD to PCM: a windowed-sinc low-pass FIR evaluated 8 bits at a time through byte tables, decimating the
// one-bit stream to [pcmRate]. Roon's own filter tables are not known (19.8); this is [impl].
class DsdToPcm {
public:
    bool init(int dsdRate, int channels, int pcmRate, double cutoffHz);
    // [bytes] of interleaved DSD in; appends PCM frames (double, interleaved) to out. Returns frames appended.
    size_t process(const uint8_t* in, size_t bytes, std::vector<double>& out);
    void clear();
    int pcmRate() const { return pcmRate_; }
private:
    int ch_ = 2, pcmRate_ = 176400, decimBytes_ = 2, tapsBytes_ = 0;
    std::vector<double> lut_;                 // tapsBytes_ * 256
    std::vector<std::vector<uint8_t>> hist_;  // per channel ring of the last tapsBytes_ bytes
    std::vector<size_t> pos_;
    std::vector<int> phase_;
};

class Chain {
public:
    static std::unique_ptr<Chain> create(const Params& p, std::string& err);
    ~Chain();
    const Params& params() const { return p_; }
    int outRate() const { return outRate_; }
    int outFrameBytes() const { return p_.outChannels * (p_.outFmt == FMT_F32 ? 4 : fmtBytes(p_.outFmt)); }
    int inFrameBytes() const { return p_.inFmt == FMT_DSD ? p_.inChannels : p_.inChannels * fmtBytes(p_.inFmt); }
    // Most output frames [inFrames] input frames can give (for buffer sizing).
    size_t maxOutFrames(size_t inFrames) const;
    // Converts whole input frames; output appended to out (output format bytes). Returns output frames.
    size_t process(const uint8_t* in, size_t inFrames, std::vector<uint8_t>& out);
    // End of stream: the resampler's tail. Returns output frames.
    size_t drain(std::vector<uint8_t>& out);
    // Seek / flush: every filter state and the resampler back to silence.
    void reset();
    // Float samples clipped at the output (> 0 dBFS after DSP).
    int64_t clipped() const { return clipped_; }

private:
    Chain() = default;
    void toDouble(const uint8_t* in, size_t frames);
    size_t runPcm(std::vector<double>& buf, size_t frames, std::vector<uint8_t>& out);
    void emit(const double* buf, size_t frames, std::vector<uint8_t>& out);

    Params p_;
    int work_ = 2;          // channels the float steps run on (1 in mono mode)
    int pcmRate_ = 0;       // after DSD to PCM
    int outRate_ = 0;
    void* soxr_ = nullptr;
    std::unique_ptr<DsdToPcm> dsd_;
    Crossfeed cf_;
    struct Section { Biquad c; double z1[2] = {0, 0}, z2[2] = {0, 0}; };
    std::vector<Section> peq_, hpeq_;
    double gain_ = 1, peqGain_ = 1, hpeqGain_ = 1, dsdGain_ = 1, balL_ = 1, balR_ = 1;
    std::vector<double> a_, b_, c_;
    uint32_t rng_ = 0x9e3779b9u;
    int64_t clipped_ = 0;
};

}  // namespace muse
