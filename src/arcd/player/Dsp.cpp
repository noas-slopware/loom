#include "Dsp.h"

#include <bs2b/bs2b.h>
#include <soxr.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>

namespace arc::player {

using namespace loom::base;

namespace {

constexpr double kPi = 3.14159265358979323846;
const int kRates[] = {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000};

double num(const Json &obj, const char *key, double def)
{
    const Json &v = jget(obj, key);
    return v.is_number() ? v.get<double>() : def;
}

std::string fmtRate(int hz)
{
    if (hz % 1000 == 0)
        return std::to_string(hz / 1000) + "kHz";
    std::string s = std::format("{:.1f}", hz / 1000.0);
    return s + "kHz";
}

std::string fmtDb(double db)
{
    if (std::fabs(db) < 0.05)
        db = 0;
    return std::format("{}{:.1f}dB", db > 0 ? "+" : "", db);
}

BiquadCoef norm(double b0, double b1, double b2, double a0, double a1, double a2)
{
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

// Butterworth of order n (1..6) as second-order sections plus a first-order one when n is odd.
std::vector<BiquadCoef> butterworth(bool high, double f, double fs, int n)
{
    std::vector<BiquadCoef> out;
    const double w0 = 2 * kPi * f / fs, cw = std::cos(w0), sw = std::sin(w0);
    for (int k = 1; k <= n / 2; ++k) {
        // pole angles: (2k-1)pi/2n for an even order, k*pi/n for an odd one (its real pole is the first-order section)
        const double theta = n % 2 ? kPi * k / n : kPi * (2 * k - 1) / (2.0 * n);
        const double q = 1.0 / (2.0 * std::cos(theta));
        const double alpha = sw / (2 * q);
        if (high)
            out.push_back(norm((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + alpha, -2 * cw, 1 - alpha));
        else
            out.push_back(norm((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha));
    }
    if (n % 2) {
        const double K = std::tan(kPi * f / fs);
        if (high)
            out.push_back({1 / (1 + K), -1 / (1 + K), 0, (K - 1) / (1 + K), 0});
        else
            out.push_back({K / (1 + K), K / (1 + K), 0, (K - 1) / (1 + K), 0});
    }
    return out;
}

bool sameFamily(int a, int b) { return (a % 44100 == 0) == (b % 44100 == 0); }

// The output rate for a source rate (19.3.7), within the rates the output takes (up to maxRate).
int targetRate(const Json &src, int rate, int maxRate, const std::vector<int> &takes)
{
    std::vector<int> ok;
    for (int r : kRates)
        if (r <= maxRate && (takes.empty() || std::find(takes.begin(), takes.end(), r) != takes.end()))
            ok.push_back(r);
    if (ok.empty()) {   // none of MUSE's: whatever the device has
        ok = takes;
        std::sort(ok.begin(), ok.end());
    }
    if (ok.empty())
        return rate;
    auto supported = [&](int r) { return std::find(ok.begin(), ok.end(), r) != ok.end(); };
    auto compat = [&]() {
        if (supported(rate))
            return rate;
        std::vector<int> fam;
        for (int r : ok)
            if (sameFamily(r, rate))
                fam.push_back(r);
        const auto &c = fam.empty() ? ok : fam;
        for (int r : c)
            if (r >= rate)
                return r;
        return c.back();
    };
    const std::string mode = jstrOr(src, "mode", "for_compatibility_only");
    if (mode == "max_pcm_rate")
        return ok.back();
    if (mode == "max_pcm_rate_power_of_2") {
        int best = 0;
        for (int r : ok)
            if (r >= rate && r % rate == 0 && ((r / rate) & (r / rate - 1)) == 0)
                best = r;
        return best ? best : compat();
    }
    if (mode == "fixed_rate") {
        const int r = int(num(src, "sample_rate", 44100));
        return supported(r) ? r : compat();
    }
    return compat();
}

std::string bandsKind(const Json &peq)
{
    int n = 0;
    for (const auto &b : jget(peq, "bands"))
        if (jboolOr(b, "is_enabled", true))
            ++n;
    return std::to_string(n) + (n == 1 ? " band" : " bands");
}

const Json &hpParams(const Json &hp)
{
    const Json &eq = jget(hp, "equalizer");
    if (jget(jget(eq, "data"), "parameters").is_object())
        return jget(jget(eq, "data"), "parameters");
    return jget(eq, "parameters");
}

bool hpOn(const Json &s)
{
    const Json &hp = jget(s, "headphone_eq");
    return jbool(hp, "is_enabled") && hpParams(hp).is_object();
}

double maxBandGain(const Json &bands)
{
    double m = 0;
    for (const auto &b : bands)
        if (jboolOr(b, "is_enabled", true))
            m = std::max(m, num(b, "gain_db", 0));
    return m;
}

Json stage(const std::string &type, const std::string &title, const std::string &detail, const std::string &quality)
{
    return {{"type", type}, {"title", title}, {"detail", detail}, {"quality", quality}};
}

} // namespace

Json dspDefaults()
{
    auto band = [](const char *t, int f) {
        return Json {{"type", t}, {"is_enabled", true}, {"frequency", f}, {"gain_db", 0.0}, {"q", 1.0}, {"slope", 6}};
    };
    return {
        {"dsd", {{"dsd_to_pcm_filter", "lowpass_30KHz"}, {"dsd_to_pcm_gain_db", 6.0}, {"modulator", "5th_order_clans"}}},
        {"sample_rate_conversion", {{"mode", "for_compatibility_only"}, {"sample_rate", 44100}, {"filter", "minimum_phase_precise"}}},
        {"balance", {{"is_enabled", false}, {"channel_gain_db", {0.0, 0.0}}, {"mono_mode", false}}},
        {"headroom_management", {{"mode", "auto"}, {"manual_gain_db", -3.0}}},
        {"volume_leveling", {{"is_enabled", false}, {"mode", "auto"}, {"default_gain_db", -5.0}, {"target_level_db", -14.0}}},
        {"crossfeed", {{"is_enabled", false}, {"feed_level_db", 6.0}, {"frequency", 700.0}}},
        {"parametric_eq", {{"is_enabled", false}, {"gain_db", 0.0},
                           {"bands", {band("low_shelf", 100), band("peak_dip", 200), band("peak_dip", 1000), band("peak_dip", 2000),
                                      band("high_shelf", 6000)}}}},
        {"headphone_eq", {{"is_enabled", false}, {"repositoryUrl", "https://opra.roonlabs.net/"}, {"vendor", nullptr},
                          {"product", nullptr}, {"equalizer", nullptr}}},
    };
}

Json dspWithDefaults(const Json &settings)
{
    Json out = dspDefaults();
    if (!settings.is_object())
        return out;
    for (auto blk = out.begin(); blk != out.end(); ++blk) {
        const Json &in = jget(settings, blk.key());
        if (!in.is_object())
            continue;
        for (auto it = in.begin(); it != in.end(); ++it) {
            if (it.value().is_null() && blk.key() != "headphone_eq")
                continue;   // null = the block's default (live checks)
            if (it.key() == "bands") {
                if (!it.value().is_array())
                    continue;
                Json bands = Json::array();
                for (const auto &b : it.value()) {
                    Json nb = {{"type", "peak_dip"}, {"is_enabled", true}, {"frequency", 1000}, {"gain_db", 0.0}, {"q", 1.0}, {"slope", 6}};
                    if (b.is_object())
                        for (auto f = b.begin(); f != b.end(); ++f)
                            if (!f.value().is_null())
                                nb[f.key()] = f.value();
                    bands.push_back(nb);
                }
                blk.value()["bands"] = bands;
                continue;
            }
            blk.value()[it.key()] = it.value();
        }
    }
    return out;
}

bool dspAnyEnabled(const Json &s)
{
    const Json &bal = jget(s, "balance");
    const Json &g = jget(bal, "channel_gain_db");
    const bool balanceOn = jbool(bal, "is_enabled") && (jbool(bal, "mono_mode") || jdouble(jat(g, 0)) != 0 || jdouble(jat(g, 1)) != 0);
    return jbool(jget(s, "parametric_eq"), "is_enabled") || hpOn(s) || jbool(jget(s, "crossfeed"), "is_enabled")
        || jbool(jget(s, "volume_leveling"), "is_enabled") || balanceOn
        || jstrOr(jget(s, "sample_rate_conversion"), "mode", "for_compatibility_only") != "for_compatibility_only";
}

double headroomFor(const Json &s)
{
    const Json &h = jget(s, "headroom_management");
    const std::string mode = jstrOr(h, "mode", "auto");
    if (mode == "off")
        return 0;
    if (mode == "manual")
        return std::max(0.0, -num(h, "manual_gain_db", -3.0));
    const Json &peq = jget(s, "parametric_eq");
    const bool peqOn = jbool(peq, "is_enabled");
    const bool hp = hpOn(s);
    if (peqOn || hp) {
        double m = 0;
        if (peqOn)
            m = std::max(0.0, maxBandGain(jget(peq, "bands"))) + num(peq, "gain_db", 0);
        if (hp) {
            const Json &p = hpParams(jget(s, "headphone_eq"));
            m = std::max(m, maxBandGain(jget(p, "bands"))) + num(p, "gain_db", 0);
        }
        return std::max(3.0, std::max(0.0, m));
    }
    if (jbool(jget(s, "crossfeed"), "is_enabled"))
        return 0.5;
    return 0;
}

double levelingGain(const Json &s, const Json &info, bool album, bool *unknown)
{
    const Json &vl = jget(s, "volume_leveling");
    const double target = num(vl, "target_level_db", -14.0);
    const Json *gain = &jget(info, "trackGainDb"), *peak = &jget(info, "trackPeakDb");
    if (album && jget(info, "albumGainDb").is_number()) {
        gain = &jget(info, "albumGainDb");
        peak = &jget(info, "albumPeakDb");
    }
    if (!gain->is_number()) {
        if (unknown)
            *unknown = true;
        return num(vl, "default_gain_db", -5.0);
    }
    if (unknown)
        *unknown = false;
    double g = gain->get<double>() + target + 23.0;
    const double pk = peak->is_number() ? peak->get<double>() : 0.0;
    if (g > 0 && g > -pk)
        g = -pk;   // a boost never lifts the peak above 0 dBFS
    return g;
}

std::vector<BiquadCoef> designBand(const Json &band, double fs)
{
    if (!jboolOr(band, "is_enabled", true))
        return {};
    const std::string type = jstrOr(band, "type", "peak_dip");
    double f = std::trunc(num(band, "frequency", 1000));
    f = std::clamp(f, 1.0, fs * 0.49);
    const double gain = num(band, "gain_db", 0), q = std::max(0.01, num(band, "q", 1.0));
    const double A = std::pow(10.0, gain / 40.0), w0 = 2 * kPi * f / fs, cw = std::cos(w0), sw = std::sin(w0);
    const double alpha = sw / (2 * q), sA = std::sqrt(A);
    if (type == "peak_dip")
        return {norm(1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A)};
    if (type == "low_shelf")
        return {norm(A * ((A + 1) - (A - 1) * cw + 2 * sA * alpha), 2 * A * ((A - 1) - (A + 1) * cw),
                     A * ((A + 1) - (A - 1) * cw - 2 * sA * alpha), (A + 1) + (A - 1) * cw + 2 * sA * alpha,
                     -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - 2 * sA * alpha)};
    if (type == "high_shelf")
        return {norm(A * ((A + 1) + (A - 1) * cw + 2 * sA * alpha), -2 * A * ((A - 1) + (A + 1) * cw),
                     A * ((A + 1) + (A - 1) * cw - 2 * sA * alpha), (A + 1) - (A - 1) * cw + 2 * sA * alpha,
                     2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - 2 * sA * alpha)};
    if (type == "band_pass")
        return {norm(alpha, 0, -alpha, 1 + alpha, -2 * cw, 1 - alpha)};
    if (type == "band_stop")
        return {norm(1, -2 * cw, 1, 1 + alpha, -2 * cw, 1 - alpha)};
    if (type == "low_pass" || type == "high_pass") {
        const int order = std::clamp(int(std::lround(num(band, "slope", 6) / 6.0)), 1, 6);
        return butterworth(type == "high_pass", f, fs, order);
    }
    return {};
}

DspChain::~DspChain()
{
    if (m_soxr)
        soxr_delete(static_cast<soxr_t>(m_soxr));
    if (m_bs2b)
        bs2b_close(static_cast<t_bs2bdp>(m_bs2b));
}

std::unique_ptr<DspChain> DspChain::create(const DspPlan &plan, PcmFormat in, const std::string &codec, int bits)
{
    if (!in.valid())
        return nullptr;
    const Json &s = plan.settings;
    const bool dsd = codec.starts_with("dsd_");
    const bool taken = plan.rates.empty() || std::find(plan.rates.begin(), plan.rates.end(), in.rate) != plan.rates.end();
    const bool fits = plan.maxChannels <= 0 || in.channels <= std::max(2, plan.maxChannels);
    const int outRate = plan.bitPerfect && !dsd ? (taken ? in.rate : targetRate({}, in.rate, 768000, plan.rates))
                                                : targetRate(jget(s, "sample_rate_conversion"), in.rate, plan.maxRate, plan.rates);
    if (!plan.active && !dsd && fits && outRate == in.rate)
        return nullptr;   // bit-perfect

    std::unique_ptr<DspChain> c(new DspChain());
    c->m_in = in;
    const double fs0 = in.rate;
    // 1. to 64-bit float
    const std::string srcDepth = bits > 0 ? std::to_string(bits) + "bit" : dsd ? "1bit" : "32bit Float";
    c->m_stages.push_back(stage("upgrade_bit_depth", "Bit depth conversion", srcDepth + " to 64bit Float", "lossless"));
    // 2. DSD to PCM: FFmpeg decimated it already; Roon's filter choice and gain on top [impl].
    if (dsd) {
        const Json &d = jget(s, "dsd");
        c->m_dsdGain = std::pow(10.0, num(d, "dsd_to_pcm_gain_db", 6.0) / 20.0);
        const std::string filt = jstrOr(d, "dsd_to_pcm_filter", "lowpass_30KHz");
        const double fc = filt == "lowpass_24KHz" ? 24000 : filt == "lowpass_30KHz" ? 30000 : filt == "lowpass_50KHz" ? 50000 : 0;
        if (fc > 0 && fc < fs0 * 0.45)
            for (const auto &co : butterworth(false, fc, fs0, 4))
                c->m_dsdLpf.push_back({co, std::vector<double>(size_t(in.channels)), std::vector<double>(size_t(in.channels))});
        c->m_stages.push_back(stage("dsd_to_pcm", "DSD to PCM conversion",
                                    std::string(fc > 0 ? std::format("{}kHz Low Pass Filter", int(fc / 1000)) : "Unfiltered") + ", "
                                        + fmtDb(num(d, "dsd_to_pcm_gain_db", 6.0)),
                                    "high"));
    }
    // 4. channels
    const Json &bal = jget(s, "balance");
    c->m_mono = jbool(bal, "is_enabled") && jbool(bal, "mono_mode");
    c->m_work = c->m_mono ? 1 : std::min(in.channels, 2);
    if (in.channels > 2) {
        c->m_mixdown = true;
        c->m_stages.push_back(stage("channel_mixing", "Channel mixing", std::format("{}ch to 2ch", in.channels), "high"));
    }
    if (c->m_mono)
        c->m_stages.push_back(stage("channel_mixing", "Mono", std::format("{}ch to mono", in.channels), "high"));
    // 5. sample rate conversion
    if (outRate != in.rate) {
        const std::string f = jstrOr(jget(s, "sample_rate_conversion"), "filter", "minimum_phase_precise");
        unsigned long recipe = f.ends_with("_smooth") ? SOXR_HQ : SOXR_VHQ;
        recipe |= f.starts_with("linear_phase") ? SOXR_LINEAR_PHASE : SOXR_MINIMUM_PHASE;
        soxr_io_spec_t io = soxr_io_spec(SOXR_FLOAT64_I, SOXR_FLOAT64_I);
        soxr_quality_spec_t q = soxr_quality_spec(recipe, 0);
        soxr_error_t err = nullptr;
        c->m_soxr = soxr_create(double(in.rate), double(outRate), unsigned(c->m_work), &err, &io, &q, nullptr);
        if (err || !c->m_soxr)
            return nullptr;
        c->m_stages.push_back(stage("pcm_sample_rate_conversion", "Sample rate conversion",
                                    fmtRate(in.rate) + " to " + fmtRate(outRate), "high"));
    }
    c->m_out = {outRate, c->m_mono ? 2 : c->m_work};
    const double fs = outRate;
    // 6, 7. headroom and leveling
    double gainDb = 0;
    if (plan.headroomDb > 0) {
        gainDb -= plan.headroomDb;
        c->m_stages.push_back(stage("headroom_management", "Headroom adjustment", fmtDb(-plan.headroomDb), "high"));
    }
    if (plan.leveling) {
        gainDb += plan.levelingDb;
        c->m_stages.push_back(stage("volume_leveling", "Volume leveling", fmtDb(plan.levelingDb), "high"));
    }
    c->m_gain = std::pow(10.0, gainDb / 20.0);
    // 8. crossfeed (not on a mono pipeline)
    const Json &xf = jget(s, "crossfeed");
    if (jbool(xf, "is_enabled") && c->m_work == 2 && !c->m_mono) {
        t_bs2bdp b = bs2b_open();
        if (b) {
            bs2b_set_srate(b, uint32_t(std::clamp(outRate, BS2B_MINSRATE, BS2B_MAXSRATE)));
            bs2b_set_level_fcut(b, std::clamp(int(std::lround(num(xf, "frequency", 700))), BS2B_MINFCUT, BS2B_MAXFCUT));
            bs2b_set_level_feed(b, std::clamp(int(std::lround(num(xf, "feed_level_db", 6.0) * 10)), BS2B_MINFEED, BS2B_MAXFEED));
            c->m_bs2b = b;
            c->m_stages.push_back(stage("crossfeed", "Crossfeed",
                                        std::format("{} Hz, {:.1f} dB", int(std::lround(num(xf, "frequency", 700))), num(xf, "feed_level_db", 6.0)),
                                        "enhanced"));
        }
    }
    auto sections = [&](const Json &bands, std::vector<Section> &dst) {
        for (const auto &b : bands)
            for (const auto &co : designBand(b, fs))
                dst.push_back({co, std::vector<double>(2), std::vector<double>(2)});
    };
    // 9. parametric EQ
    const Json &peq = jget(s, "parametric_eq");
    if (jbool(peq, "is_enabled")) {
        sections(jget(peq, "bands"), c->m_peq);
        c->m_peqGain = std::pow(10.0, num(peq, "gain_db", 0) / 20.0);
        c->m_stages.push_back(stage("parametric_eq", "Equalizer", bandsKind(peq), "enhanced"));
    }
    // 10. headphone EQ
    if (hpOn(s)) {
        const Json &p = hpParams(jget(s, "headphone_eq"));
        sections(jget(p, "bands"), c->m_hpeq);
        c->m_hpeqGain = std::pow(10.0, num(p, "gain_db", 0) / 20.0);
        const Json &prod = jget(jget(s, "headphone_eq"), "product");
        std::string name = jstr(jget(prod, "data"), "name");
        if (name.empty())
            name = jstr(prod, "name");
        c->m_stages.push_back(stage("headphone_eq", "Headphone EQ", name, "enhanced"));
    }
    // 11. balance (attenuation only)
    if (jbool(bal, "is_enabled")) {
        const Json &g = jget(bal, "channel_gain_db");
        const double l = std::min(0.0, jdouble(jat(g, 0))), r = std::min(0.0, jdouble(jat(g, 1)));
        if (l != 0 || r != 0) {
            c->m_balance = true;
            c->m_balL = std::pow(10.0, l / 20.0);
            c->m_balR = std::pow(10.0, r / 20.0);
            c->m_stages.push_back(stage("balance", "Balance", std::format("L: {}  R: {}", fmtDb(l), fmtDb(r)), "high"));
        }
    }
    // 13. the output takes 32-bit float: no dither needed below 24-bit resolution.
    c->m_stages.push_back(stage("truncate", "Bit depth conversion", "64bit Float to 32bit Float", "lossless"));
    return c;   // a mono mix plays on both outputs (m_out has 2 channels)
}

namespace {
inline void runSections(std::vector<double> &buf, size_t frames, int ch, std::vector<DspSection> &secs)
{
    for (auto &s : secs) {
        if (s.z1.size() < size_t(ch)) {
            s.z1.assign(size_t(ch), 0);
            s.z2.assign(size_t(ch), 0);
        }
        const BiquadCoef c = s.c;
        for (int k = 0; k < ch; ++k) {
            double z1 = s.z1[size_t(k)], z2 = s.z2[size_t(k)];
            double *p = buf.data() + k;
            for (size_t i = 0; i < frames; ++i, p += ch) {
                const double x = *p;
                const double y = c.b0 * x + z1;
                z1 = c.b1 * x - c.a1 * y + z2;
                z2 = c.b2 * x - c.a2 * y;
                *p = y;
            }
            s.z1[size_t(k)] = z1;
            s.z2[size_t(k)] = z2;
        }
    }
}
} // namespace

void DspChain::resample(const std::vector<double> &in, size_t frames, std::vector<double> &out, size_t *outFrames, bool last)
{
    auto *s = static_cast<soxr_t>(m_soxr);
    const double ratio = double(m_out.rate) / double(m_in.rate);
    const size_t cap = size_t(double(frames) * ratio) + 4096;
    out.resize(cap * size_t(m_work));
    size_t idone = 0, odone = 0, total = 0;
    if (!last) {
        soxr_process(s, in.data(), frames, &idone, out.data(), cap, &odone);
        total = odone;
    } else {
        for (;;) {
            if (total + 1024 > cap)
                out.resize((total + 4096) * size_t(m_work));
            odone = 0;
            soxr_process(s, nullptr, 0, nullptr, out.data() + total * size_t(m_work), out.size() / size_t(m_work) - total, &odone);
            if (odone == 0)
                break;
            total += odone;
        }
    }
    *outFrames = total;
}

void DspChain::runDouble(std::vector<double> &buf, size_t frames)
{
    const int ch = m_work;
    if (m_gain != 1.0)
        for (size_t i = 0; i < frames * size_t(ch); ++i)
            buf[i] *= m_gain;
    if (m_bs2b && ch == 2)
        bs2b_cross_feed_d(static_cast<t_bs2bdp>(m_bs2b), buf.data(), int(frames));
    if (!m_peq.empty() || m_peqGain != 1.0) {
        runSections(buf, frames, ch, m_peq);
        if (m_peqGain != 1.0)
            for (size_t i = 0; i < frames * size_t(ch); ++i)
                buf[i] *= m_peqGain;
    }
    if (!m_hpeq.empty() || m_hpeqGain != 1.0) {
        runSections(buf, frames, ch, m_hpeq);
        if (m_hpeqGain != 1.0)
            for (size_t i = 0; i < frames * size_t(ch); ++i)
                buf[i] *= m_hpeqGain;
    }
    if (m_balance && ch == 2 && !m_mono)
        for (size_t i = 0; i < frames; ++i) {
            buf[2 * i] *= m_balL;
            buf[2 * i + 1] *= m_balR;
        }
}

void DspChain::toFloat(const std::vector<double> &buf, size_t frames, std::vector<float> &out)
{
    if (m_mono) {
        out.resize(frames * 2);
        for (size_t i = 0; i < frames; ++i)
            out[2 * i] = out[2 * i + 1] = float(buf[i]);
        return;
    }
    out.resize(frames * size_t(m_work));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = float(buf[i]);
}

void DspChain::process(const std::vector<float> &in, std::vector<float> &out)
{
    const int ich = m_in.channels;
    const size_t frames = in.size() / size_t(ich);
    std::vector<double> &buf = m_tmp;
    buf.resize(frames * size_t(ich));
    for (size_t i = 0; i < buf.size(); ++i)
        buf[i] = double(in[i]) * m_dsdGain;
    if (!m_dsdLpf.empty())
        runSections(buf, frames, ich, m_dsdLpf);
    // Channels: down to stereo (FFmpeg's default layout order FL FR FC LFE BL BR SL SR [impl]), then mono.
    const int work = m_work;
    if (m_mixdown || m_mono) {
        std::vector<double> &w = m_tmp2;
        w.resize(frames * size_t(work));
        const double k = 0.7071067811865476;
        for (size_t i = 0; i < frames; ++i) {
            const double *f = buf.data() + i * size_t(ich);
            double l = f[0], r = ich > 1 ? f[1] : f[0];
            if (ich > 2) {
                l += k * f[2];
                r += k * f[2];
                for (int c = 4; c < ich; ++c)
                    (c % 2 == 0 ? l : r) += k * f[c];
            }
            if (work == 1)
                w[i] = ich == 1 ? f[0] : (l + r) / 2.0;
            else {
                w[2 * i] = l;
                w[2 * i + 1] = r;
            }
        }
        buf.swap(w);
    }
    size_t n = frames;
    if (m_soxr) {
        std::vector<double> rs;
        resample(buf, frames, rs, &n, false);
        buf.swap(rs);
    }
    runDouble(buf, n);
    if (m_mono) {
        // The mono mix on both outputs, each with its balance gain.
        const double l = m_balance ? m_balL : 1.0, r = m_balance ? m_balR : 1.0;
        out.resize(n * 2);
        for (size_t i = 0; i < n; ++i) {
            out[2 * i] = float(buf[i] * l);
            out[2 * i + 1] = float(buf[i] * r);
        }
    } else {
        toFloat(buf, n, out);
    }
}

void DspChain::drain(std::vector<float> &out)
{
    out.clear();
    if (!m_soxr)
        return;
    std::vector<double> rs;
    size_t n = 0;
    resample({}, 0, rs, &n, true);
    if (n) {
        runDouble(rs, n);
        if (m_mono) {
            const double l = m_balance ? m_balL : 1.0, r = m_balance ? m_balR : 1.0;
            out.resize(n * 2);
            for (size_t i = 0; i < n; ++i) {
                out[2 * i] = float(rs[i] * l);
                out[2 * i + 1] = float(rs[i] * r);
            }
        } else {
            out.resize(n * size_t(m_work));
            for (size_t i = 0; i < out.size(); ++i)
                out[i] = float(rs[i]);
        }
    }
}

} // namespace arc::player
