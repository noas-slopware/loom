#include "muse.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "soxr.h"

namespace muse {

namespace {
constexpr double kPi = 3.14159265358979323846;

Biquad norm(double b0, double b1, double b2, double a0, double a1, double a2) { return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0}; }

// Butterworth of order n (1..6): second-order sections, plus a first-order one when n is odd.
std::vector<Biquad> butterworth(bool high, double f, double fs, int n) {
    std::vector<Biquad> out;
    const double w0 = 2 * kPi * f / fs, cw = std::cos(w0), sw = std::sin(w0);
    for (int k = 1; k <= n / 2; ++k) {
        const double theta = n % 2 ? kPi * k / n : kPi * (2 * k - 1) / (2.0 * n);
        const double q = 1.0 / (2.0 * std::cos(theta));
        const double alpha = sw / (2 * q);
        if (high) out.push_back(norm((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + alpha, -2 * cw, 1 - alpha));
        else out.push_back(norm((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha));
    }
    if (n % 2) {
        const double K = std::tan(kPi * f / fs);
        if (high) out.push_back({1 / (1 + K), -1 / (1 + K), 0, (K - 1) / (1 + K), 0});
        else out.push_back({K / (1 + K), K / (1 + K), 0, (K - 1) / (1 + K), 0});
    }
    return out;
}

bool sameFamily(int a, int b) { return (a % 11025 == 0) == (b % 11025 == 0); }

inline uint32_t xorshift(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
}  // namespace

std::vector<Biquad> designBand(const Band& b, double fs) {
    if (!b.enabled) return {};
    double f = std::trunc(b.frequency);   // the settings carry an int frequency (fcvtzs, 19.3.3)
    f = std::clamp(f, 1.0, fs * 0.49);
    const double q = std::max(0.01, b.q);
    const double A = std::pow(10.0, b.gainDb / 40.0), w0 = 2 * kPi * f / fs, cw = std::cos(w0), sw = std::sin(w0);
    const double alpha = sw / (2 * q), sA = std::sqrt(A);
    switch (b.type) {
    case PEAK_DIP: return {norm(1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A)};
    case LOW_SHELF:
        return {norm(A * ((A + 1) - (A - 1) * cw + 2 * sA * alpha), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - 2 * sA * alpha),
                     (A + 1) + (A - 1) * cw + 2 * sA * alpha, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - 2 * sA * alpha)};
    case HIGH_SHELF:
        return {norm(A * ((A + 1) + (A - 1) * cw + 2 * sA * alpha), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - 2 * sA * alpha),
                     (A + 1) - (A - 1) * cw + 2 * sA * alpha, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - 2 * sA * alpha)};
    case BAND_PASS: return {norm(alpha, 0, -alpha, 1 + alpha, -2 * cw, 1 - alpha)};
    case BAND_STOP: return {norm(1, -2 * cw, 1, 1 + alpha, -2 * cw, 1 - alpha)};
    case LOW_PASS:
    case HIGH_PASS: {
        const int order = std::clamp(int(std::lround(b.slope / 6.0)), 1, 6);
        return butterworth(b.type == HIGH_PASS, f, fs, order);
    }
    }
    return {};
}

double responseDb(const std::vector<Biquad>& s, double f, double fs) {
    const double w = 2 * kPi * f / fs;
    double mag = 1;
    for (auto& c : s) {
        // |B(e^jw)| / |A(e^jw)|
        const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
        const double br = c.b0 + c.b1 * c1 + c.b2 * c2, bi = -(c.b1 * s1 + c.b2 * s2);
        const double ar = 1 + c.a1 * c1 + c.a2 * c2, ai = -(c.a1 * s1 + c.a2 * s2);
        mag *= std::sqrt((br * br + bi * bi) / (ar * ar + ai * ai));
    }
    return 20 * std::log10(mag);
}

int pickRate(int src, const std::vector<int>& in, int mode, int fixedRate) {
    std::vector<int> rates(in);
    std::sort(rates.begin(), rates.end());
    rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
    if (rates.empty()) return src;
    auto has = [&](int r) { return std::binary_search(rates.begin(), rates.end(), r); };
    auto compat = [&]() {
        if (has(src)) return src;
        // Never lower than needed: the lowest rate above in the same family, else the lowest above in any;
        // only when nothing is above, the highest of the family, else the highest.
        std::vector<int> fam;
        for (int r : rates) if (sameFamily(r, src)) fam.push_back(r);
        for (int r : fam) if (r >= src) return r;
        for (int r : rates) if (r >= src) return r;
        return fam.empty() ? rates.back() : fam.back();
    };
    switch (mode) {
    case 1: return rates.back();
    case 2: {
        int best = 0;
        for (int r : rates)
            if (r >= src && r % src == 0 && ((r / src) & (r / src - 1)) == 0) best = r;
        return best ? best : compat();
    }
    case 3: return has(fixedRate) ? fixedRate : compat();
    default: return compat();
    }
}

// ---- crossfeed (libbs2b 3.1.0 init/cross_feed) ----

void Crossfeed::init(double fs, double fcut, double feedDb) {
    const double GB_lo = feedDb * -5.0 / 6.0 - 3.0;
    const double GB_hi = feedDb / 6.0 - 3.0;
    const double G_lo = std::pow(10.0, GB_lo / 20.0);
    const double G_hi = 1.0 - std::pow(10.0, GB_hi / 20.0);
    const double Fc_hi = fcut * std::pow(2.0, (GB_lo - 20.0 * std::log10(G_hi)) / 12.0);
    double x = std::exp(-2.0 * kPi * fcut / fs);
    b1lo = x; a0lo = G_lo * (1.0 - x);
    x = std::exp(-2.0 * kPi * Fc_hi / fs);
    b1hi = x; a0hi = 1.0 - G_hi * (1.0 - x); a1hi = -x;
    gain = 1.0 / (1.0 - G_hi + G_lo);
    clear();
}

void Crossfeed::clear() { lo[0] = lo[1] = hi[0] = hi[1] = prev[0] = prev[1] = 0; }

void Crossfeed::process(double* s, size_t frames) {
    for (size_t i = 0; i < frames; i++, s += 2) {
        const double l = s[0], r = s[1];
        lo[0] = a0lo * l + b1lo * lo[0];
        lo[1] = a0lo * r + b1lo * lo[1];
        hi[0] = a0hi * l + a1hi * prev[0] + b1hi * hi[0];
        hi[1] = a0hi * r + a1hi * prev[1] + b1hi * hi[1];
        prev[0] = l; prev[1] = r;
        s[0] = (hi[0] + lo[1]) * gain;
        s[1] = (hi[1] + lo[0]) * gain;
    }
}

// ---- DSD to PCM ----

bool DsdToPcm::init(int dsdRate, int channels, int pcmRate, double cutoffHz) {
    if (dsdRate <= 0 || channels <= 0 || pcmRate <= 0) return false;
    ch_ = channels;
    // A whole number of bytes per output sample: 2 for DSD64 at 176.4 kHz, 4 for DSD128, ...
    decimBytes_ = std::max(1, dsdRate / pcmRate / 8);
    pcmRate_ = dsdRate / (8 * decimBytes_);
    const double mult = std::max(1.0, double(dsdRate) / 2822400.0);
    tapsBytes_ = int(128 * mult);
    const int n = tapsBytes_ * 8;
    double fc = cutoffHz > 0 ? cutoffHz : 0.40 * pcmRate_;
    fc = std::min(fc, 0.45 * pcmRate_);   // the decimation needs its anti-alias filter in any case
    const double w = fc / dsdRate;        // cycles per one-bit sample
    std::vector<double> h(static_cast<size_t>(n));
    double sum = 0;
    for (int i = 0; i < n; i++) {
        const double t = i - (n - 1) / 2.0;
        const double sinc = t == 0 ? 2 * w : std::sin(2 * kPi * w * t) / (kPi * t);
        const double x = 2 * kPi * i / (n - 1);   // 4-term Blackman-Harris
        const double win = 0.35875 - 0.48829 * std::cos(x) + 0.14128 * std::cos(2 * x) - 0.01168 * std::cos(3 * x);
        h[size_t(i)] = sinc * win;
        sum += h[size_t(i)];
    }
    for (auto& v : h) v /= sum;   // DC gain 1: a stream of all ones is +1.0
    lut_.assign(size_t(tapsBytes_) * 256, 0);
    for (int k = 0; k < tapsBytes_; k++)
        for (int b = 0; b < 256; b++) {
            double s = 0;
            for (int j = 0; j < 8; j++) s += h[size_t(8 * k + j)] * (((b >> (7 - j)) & 1) ? 1.0 : -1.0);
            lut_[size_t(k) * 256 + size_t(b)] = s;
        }
    hist_.assign(size_t(ch_), std::vector<uint8_t>(size_t(tapsBytes_), 0x69));
    pos_.assign(size_t(ch_), 0);
    phase_.assign(size_t(ch_), 0);
    return true;
}

void DsdToPcm::clear() {
    for (auto& h : hist_) std::fill(h.begin(), h.end(), uint8_t(0x69));   // DSD silence
    std::fill(pos_.begin(), pos_.end(), size_t(0));
    std::fill(phase_.begin(), phase_.end(), 0);
}

size_t DsdToPcm::process(const uint8_t* in, size_t bytes, std::vector<double>& out) {
    const size_t frames = bytes / size_t(ch_);
    size_t made = 0;
    for (size_t f = 0; f < frames; f++) {
        bool emitFrame = false;
        for (int c = 0; c < ch_; c++) {
            auto& h = hist_[size_t(c)];
            size_t& p = pos_[size_t(c)];
            h[p] = in[f * size_t(ch_) + size_t(c)];
            p = (p + 1) % size_t(tapsBytes_);
            if (++phase_[size_t(c)] == decimBytes_) { phase_[size_t(c)] = 0; emitFrame = true; }
        }
        if (!emitFrame) continue;
        for (int c = 0; c < ch_; c++) {
            const auto& h = hist_[size_t(c)];
            const size_t p = pos_[size_t(c)];   // the oldest byte
            double s = 0;
            const double* l = lut_.data();
            for (int k = 0; k < tapsBytes_; k++, l += 256) s += l[h[(p + size_t(k)) % size_t(tapsBytes_)]];
            out.push_back(s);
        }
        made++;
    }
    return made;
}

// ---- the chain ----

std::unique_ptr<Chain> Chain::create(const Params& p, std::string& err) {
    std::unique_ptr<Chain> c(new Chain());
    c->p_ = p;
    if (p.inChannels < 1 || p.inRate <= 0) { err = "bad input format"; return nullptr; }
    c->pcmRate_ = p.inRate;
    if (p.inFmt == FMT_DSD) {
        c->dsd_ = std::make_unique<DsdToPcm>();
        if (!c->dsd_->init(p.inRate, p.inChannels, p.dsdPcmRate, p.dsdCutoffHz)) { err = "bad DSD format"; return nullptr; }
        c->pcmRate_ = c->dsd_->pcmRate();
        c->dsdGain_ = std::pow(10.0, p.dsdGainDb / 20.0);
    }
    c->work_ = p.mono ? 1 : std::min(p.inChannels, 2);
    c->outRate_ = p.outRate > 0 ? p.outRate : c->pcmRate_;
    if (c->outRate_ != c->pcmRate_) {
        unsigned long recipe = p.srcSmooth ? SOXR_HQ : SOXR_VHQ;
        recipe |= p.srcLinearPhase ? SOXR_LINEAR_PHASE : SOXR_MINIMUM_PHASE;
        soxr_io_spec_t io = soxr_io_spec(SOXR_FLOAT64_I, SOXR_FLOAT64_I);
        soxr_quality_spec_t q = soxr_quality_spec(recipe, 0);
        soxr_error_t e = nullptr;
        c->soxr_ = soxr_create(double(c->pcmRate_), double(c->outRate_), unsigned(c->work_), &e, &io, &q, nullptr);
        if (e || !c->soxr_) { err = std::string("soxr: ") + (e ? e : "create failed"); return nullptr; }
    }
    c->gain_ = std::pow(10.0, p.gainDb / 20.0);
    if (p.crossfeed && c->work_ == 2) c->cf_.init(c->outRate_, std::clamp(p.cfFreq, 300.0, 2000.0), std::clamp(p.cfFeedDb, 1.0, 15.0));
    auto sections = [&](const std::vector<Band>& bands, std::vector<Section>& dst) {
        for (auto& b : bands) for (auto& co : designBand(b, c->outRate_)) { Section s; s.c = co; dst.push_back(s); }
    };
    if (p.peq) { sections(p.peqBands, c->peq_); c->peqGain_ = std::pow(10.0, p.peqGainDb / 20.0); }
    if (p.hpeq) { sections(p.hpeqBands, c->hpeq_); c->hpeqGain_ = std::pow(10.0, p.hpeqGainDb / 20.0); }
    if (p.balance) {   // attenuation only (19.3.6)
        c->balL_ = std::pow(10.0, std::min(0.0, p.balLDb) / 20.0);
        c->balR_ = std::pow(10.0, std::min(0.0, p.balRDb) / 20.0);
    }
    if (p.outFmt != FMT_F32) {
        const int container = fmtBytes(p.outFmt) * 8;
        if (c->p_.outBits <= 0 || c->p_.outBits > container) c->p_.outBits = container;
    }
    return c;
}

Chain::~Chain() { if (soxr_) soxr_delete(static_cast<soxr_t>(soxr_)); }

size_t Chain::maxOutFrames(size_t inFrames) const {
    double pcm = p_.inFmt == FMT_DSD ? double(inFrames) * pcmRate_ * 8.0 / p_.inRate + 1 : double(inFrames);
    return size_t(std::ceil(pcm * double(outRate_) / double(pcmRate_))) + 4096;
}

void Chain::reset() {
    if (soxr_) soxr_clear(static_cast<soxr_t>(soxr_));
    if (dsd_) dsd_->clear();
    cf_.clear();
    for (auto* v : {&peq_, &hpeq_})
        for (auto& s : *v) { s.z1[0] = s.z1[1] = s.z2[0] = s.z2[1] = 0; }
}

void Chain::toDouble(const uint8_t* in, size_t frames) {
    const size_t n = frames * size_t(p_.inChannels);
    a_.resize(n);
    switch (p_.inFmt) {
    case FMT_S16: for (size_t i = 0; i < n; i++) { int16_t v; std::memcpy(&v, in + 2 * i, 2); a_[i] = v / 32768.0; } break;
    case FMT_S24:
        for (size_t i = 0; i < n; i++) {
            const uint8_t* b = in + 3 * i;
            int32_t v = int32_t(uint32_t(b[0]) << 8 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 24) >> 8;
            a_[i] = v / 8388608.0;
        }
        break;
    case FMT_S32: for (size_t i = 0; i < n; i++) { int32_t v; std::memcpy(&v, in + 4 * i, 4); a_[i] = v / 2147483648.0; } break;
    default: for (size_t i = 0; i < n; i++) { float v; std::memcpy(&v, in + 4 * i, 4); a_[i] = v; } break;
    }
}

size_t Chain::process(const uint8_t* in, size_t inFrames, std::vector<uint8_t>& out) {
    size_t frames;
    int ich = p_.inChannels;
    if (dsd_) {
        a_.clear();
        frames = dsd_->process(in, inFrames * size_t(ich), a_);
        if (dsdGain_ != 1) for (auto& v : a_) v *= dsdGain_;
    } else {
        toDouble(in, inFrames);
        frames = inFrames;
    }
    // Channels: down to stereo (centre and the rest folded in at -3 dB, [impl]), then mono (the mean, 19.3.6).
    std::vector<double>* buf = &a_;
    if (ich != work_) {
        b_.resize(frames * size_t(work_));
        const double k = 0.7071067811865476;
        for (size_t i = 0; i < frames; i++) {
            const double* f = a_.data() + i * size_t(ich);
            double l = f[0], r = ich > 1 ? f[1] : f[0];
            if (ich > 2) {
                l += k * f[2]; r += k * f[2];
                for (int c = 4; c < ich; ++c) (c % 2 == 0 ? l : r) += k * f[c];
            }
            if (work_ == 1) b_[i] = ich == 1 ? f[0] : (l + r) / 2.0;
            else { b_[2 * i] = l; b_[2 * i + 1] = r; }
        }
        buf = &b_;
    }
    if (soxr_) {
        if (frames == 0) return 0;
        auto* s = static_cast<soxr_t>(soxr_);
        const size_t cap = size_t(std::ceil(double(frames) * outRate_ / pcmRate_)) + 1024;
        c_.resize(cap * size_t(work_));
        size_t idone = 0, odone = 0, total = 0, consumed = 0;
        while (consumed < frames) {
            soxr_process(s, buf->data() + consumed * size_t(work_), frames - consumed, &idone, c_.data() + total * size_t(work_), cap - total, &odone);
            consumed += idone; total += odone;
            if (idone == 0 && odone == 0) break;
            if (total + 64 > cap) c_.resize((total + 4096) * size_t(work_));
        }
        c_.resize(total * size_t(work_));
        return runPcm(c_, total, out);
    }
    return runPcm(*buf, frames, out);
}

size_t Chain::drain(std::vector<uint8_t>& out) {
    if (!soxr_) return 0;
    auto* s = static_cast<soxr_t>(soxr_);
    c_.clear();
    size_t total = 0;
    for (;;) {
        c_.resize((total + 4096) * size_t(work_));
        size_t odone = 0;
        soxr_process(s, nullptr, 0, nullptr, c_.data() + total * size_t(work_), 4096, &odone);
        if (odone == 0) break;
        total += odone;
    }
    c_.resize(total * size_t(work_));
    size_t n = runPcm(c_, total, out);
    soxr_clear(s);   // ready for the next stream
    return n;
}

size_t Chain::runPcm(std::vector<double>& buf, size_t frames, std::vector<uint8_t>& out) {
    const int ch = work_;
    double* d = buf.data();
    const size_t n = frames * size_t(ch);
    if (gain_ != 1) for (size_t i = 0; i < n; i++) d[i] *= gain_;
    if (p_.crossfeed && ch == 2) cf_.process(d, frames);
    auto runSections = [&](std::vector<Section>& secs, double g) {
        for (auto& s : secs) {
            const Biquad c = s.c;
            for (int k = 0; k < ch; ++k) {
                double z1 = s.z1[k], z2 = s.z2[k];
                double* p = d + k;
                for (size_t i = 0; i < frames; ++i, p += ch) {
                    const double x = *p, y = c.b0 * x + z1;
                    z1 = c.b1 * x - c.a1 * y + z2;
                    z2 = c.b2 * x - c.a2 * y;
                    *p = y;
                }
                s.z1[k] = z1; s.z2[k] = z2;
            }
        }
        if (g != 1) for (size_t i = 0; i < n; i++) d[i] *= g;
    };
    if (p_.peq) runSections(peq_, peqGain_);
    if (p_.hpeq) runSections(hpeq_, hpeqGain_);
    if (p_.balance && ch == 2)
        for (size_t i = 0; i < frames; i++) { d[2 * i] *= balL_; d[2 * i + 1] *= balR_; }
    emit(d, frames, out);
    return frames;
}

void Chain::emit(const double* d, size_t frames, std::vector<uint8_t>& out) {
    const int och = p_.outChannels, ch = work_;
    const size_t start = out.size();
    out.resize(start + frames * size_t(outFrameBytes()));
    uint8_t* o = out.data() + start;
    const bool isFloat = p_.outFmt == FMT_F32;
    const int bits = p_.outBits, bytes = isFloat ? 4 : fmtBytes(p_.outFmt);
    const double scale = isFloat ? 1.0 : double(int64_t(1) << (bits - 1));
    const int shift = isFloat ? 0 : bytes * 8 - bits;
    for (size_t i = 0; i < frames; i++) {
        for (int c = 0; c < och; c++) {
            const double x = d[i * size_t(ch) + size_t(ch == 1 ? 0 : std::min(c, ch - 1))];
            if (isFloat) {
                if (x > 1.0 || x < -1.0) clipped_++;
                const float f = float(x);
                std::memcpy(o, &f, 4);
                o += 4;
                continue;
            }
            // TPDF dither of +-1 LSB at the output depth (19.3.10, "roon_dsp_truncate_dither"; type [inf]).
            const double u1 = xorshift(rng_) * (1.0 / 4294967296.0), u2 = xorshift(rng_) * (1.0 / 4294967296.0);
            double v = std::nearbyint(x * scale + (u1 - u2));
            if (v > scale - 1) { v = scale - 1; clipped_++; }
            if (v < -scale) { v = -scale; clipped_++; }
            const uint32_t w = uint32_t(int32_t(v)) << shift;
            for (int b = 0; b < bytes; b++) *o++ = uint8_t(w >> (8 * b));
        }
    }
}

}  // namespace muse
