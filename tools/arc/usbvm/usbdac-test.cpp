// Host (Linux x86_64) driver for the USB DAC VM test: the same usbdac sources the app uses
// (android/app/src/main/cpp/usbdac + the vendored libusb), run against the emulated UAC gadget.
//
//   usbdac-test play --dev /dev/bus/usb/BBB/DDD [--volume L] [--unplug-at SEC --udc FILE]
//                    --track RATE:BYTES:KIND:SEED:SECONDS [--track ...]
//   usbdac-test check --cap FILE --slot N --track ... (the same track list)
//   usbdac-test info --dev ...
//   usbdac-test record --pcm hw:CARD=UAC2Gadget,DEV=0 --slot N --rate R --cap FILE [--ready FIFO]
//                    the DAC side: the gadget's ALSA capture into FILE until SIGINT (README "Capture")
//
// KIND: int (integer PCM of BYTES per sample), float24 / float16 (float samples standing for 24/16-bit
// integers, as Android's FLAC decoder makes them), dop / dcs (DSD bytes; RATE is the DoP PCM rate).
// Every sample comes from a xorshift PRNG so all bits, LSBs included, are exercised.
// Converted kinds (MUSE in front of the DAC, docs/arc-usb.md "Formats the DAC can't take"): sine (integer PCM of
// BYTES, a SEED Hz tone left and 1.5 x SEED right at -6 dBFS) and dsd (RATE is the one-bit rate, the same tones
// at 25 % modulation, made by a 2nd-order sigma-delta modulator). They go through libarcmuse exactly as the app
// plans it (rate by muse::pickRate over the DAC's playable rates, depth = the DAC's deepest, TPDF dither, DSD to
// PCM); check measures rate, length, frequency and level, since resampled samples can't be compared bit for bit.
//
// Guest only: refuses to run unless the kernel command line carries usbvm.test=1 (tools/usbvm/run-vm.py).
#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <functional>
#include <poll.h>
#include <signal.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "muse.h"
#include "usbdac.h"

using namespace usbdac;

namespace {

struct Track {
    uint32_t rate = 0;
    int bytes = 2;
    std::string kind = "int";
    uint32_t seed = 1;
    double seconds = 1;
    Mode mode() const { return kind == "dop" ? MODE_DOP : kind == "dcs" ? MODE_DCS : MODE_PCM; }
    bool converted() const { return kind == "sine" || kind == "dsd"; }
    bool isDsd() const { return kind == "dsd"; }
    bool isFloat() const { return kind.rfind("float", 0) == 0; }
    int floatBits() const { return kind == "float16" ? 16 : 24; }
    int64_t frames() const { return isDsd() ? int64_t(std::llround(seconds * rate / 8)) : int64_t(std::llround(seconds * rate)); }
    int srcFrameBytes() const { return isDsd() ? 2 : mode() != MODE_PCM ? 4 : (isFloat() ? 8 : 2 * bytes); }
};

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
};

// Source bytes of a track (what the sink would hand to the driver).
std::vector<uint8_t> source(const Track& t) {
    if (t.kind == "sine") {
        int64_t n = t.frames();
        std::vector<uint8_t> v(size_t(n) * t.srcFrameBytes());
        uint8_t* p = v.data();
        const double scale = double(int64_t(1) << (t.bytes * 8 - 1)) - 1;
        for (int64_t i = 0; i < n; i++)
            for (int c = 0; c < 2; c++) {
                double f = t.seed * (c ? 1.5 : 1.0);
                int64_t x = std::llround(0.5 * std::sin(2 * M_PI * f * double(i) / t.rate) * scale);
                for (int b = 0; b < t.bytes; b++) *p++ = uint8_t(uint64_t(x) >> (8 * b));
            }
        return v;
    }
    if (t.kind == "dsd") {
        // 2nd-order sigma-delta, bits MSB first, channels interleaved byte by byte.
        int64_t bytes = t.frames();
        std::vector<uint8_t> v(size_t(bytes) * 2, 0);
        for (int c = 0; c < 2; c++) {
            double i1 = 0, i2 = 0, y = 1, f = t.seed * (c ? 1.5 : 1.0);
            // The tone from a rotating phasor (a sin() per one-bit sample would take long enough to delay the test).
            const double w = 2 * M_PI * f / t.rate, cw = std::cos(w), sw = std::sin(w);
            double re = 1, im = 0;
            for (int64_t k = 0; k < bytes * 8; k++) {
                double x = 0.25 * im;
                double nre = re * cw - im * sw; im = re * sw + im * cw; re = nre;
                if ((k & 0xffff) == 0) { double m = std::sqrt(re * re + im * im); re /= m; im /= m; }
                i1 += x - y; i2 += i1 - y; y = i2 >= 0 ? 1 : -1;
                if (y > 0) v[size_t(k / 8) * 2 + size_t(c)] |= uint8_t(0x80 >> (k % 8));
            }
        }
        return v;
    }
    Rng r(t.seed);
    int64_t n = t.frames();
    std::vector<uint8_t> v(size_t(n) * t.srcFrameBytes());
    uint8_t* p = v.data();
    for (int64_t i = 0; i < n * 2; i++) {
        if (t.mode() != MODE_PCM) { uint32_t x = r.next(); *p++ = uint8_t(x); *p++ = uint8_t(x >> 8); continue; }
        if (t.isFloat()) {
            int bits = t.floatBits();
            int32_t x = int32_t(r.next()) >> (32 - bits);
            // Android's FLAC decoder: float_from_i32(x << (32 - bits)), i.e. x / 2^(bits-1).
            float f = float(double(x) / double(1u << (bits - 1)));
            std::memcpy(p, &f, 4); p += 4;
            continue;
        }
        uint32_t x = r.next();
        for (int b = 0; b < t.bytes; b++) *p++ = uint8_t(x >> (8 * b));
    }
    // Never start a track with an all-zero frame: the checker finds tracks by their first non-zero frame.
    if (t.mode() == MODE_PCM && !t.isFloat()) v[size_t(t.bytes) - 1] |= 0x40;
    return v;
}

// What the DAC must receive for a track: the wire image at [slot] bytes per sample.
std::vector<uint8_t> expected(const Track& t, int slot) {
    std::vector<uint8_t> src = source(t);
    PackFormat f;
    f.channels = 2; f.srcBytes = t.isFloat() ? 4 : t.bytes; f.srcFloat = t.isFloat(); f.srcBits = t.isFloat() ? t.floatBits() : t.bytes * 8;
    f.slot = slot; f.mode = t.mode();
    int64_t n = t.frames();
    std::vector<uint8_t> out(size_t(n) * f.dstFrameBytes());
    bool marker = true;
    packFrames(f, src.data(), out.data(), int(n), marker);
    return out;
}

Track parseTrack(const std::string& s) {
    Track t;
    char kind[16] = {0};
    double sec = 1;
    unsigned rate = 0, seed = 1;
    int bytes = 2;
    if (std::sscanf(s.c_str(), "%u:%d:%15[^:]:%u:%lf", &rate, &bytes, kind, &seed, &sec) != 5) {
        std::fprintf(stderr, "bad --track %s (RATE:BYTES:KIND:SEED:SECONDS)\n", s.c_str());
        std::exit(2);
    }
    t.rate = rate; t.bytes = bytes; t.kind = kind; t.seed = seed; t.seconds = sec;
    return t;
}

// What the app's planner decides for a stream the DAC gets (MusePlanner): rate among the playable rates of the
// stereo PCM alts, integer depth = the DAC's deepest, chain only when something has to change.
struct Conv { bool chain = false; int outRate = 0; int outBits = 0; int outFmt = 0; int slotBytes = 2; };
Conv planFor(const Track& t, const std::vector<int>& rates, int maxBits) {
    Conv c;
    int srcBits = t.isDsd() ? 1 : t.bytes * 8;
    int pcmRate = t.isDsd() ? t.rate / (8 * std::max(1, int(t.rate) / 176400 / 8)) : int(t.rate);
    c.outRate = muse::pickRate(pcmRate, rates, 0, 0);
    c.chain = t.isDsd() || c.outRate != pcmRate || srcBits > maxBits;
    c.outBits = maxBits <= 16 ? 16 : maxBits <= 24 ? 24 : maxBits;
    c.outFmt = c.outBits == 16 ? muse::FMT_S16 : c.outBits == 24 ? muse::FMT_S24 : muse::FMT_S32;
    c.slotBytes = c.outBits / 8;
    if (!c.chain) { c.outBits = srcBits; c.slotBytes = t.bytes; }
    return c;
}

std::vector<int> parseRates(const std::string& s) {
    std::vector<int> v;
    size_t i = 0;
    while (i < s.size()) { size_t j = s.find_first_of("+,", i); if (j == std::string::npos) j = s.size(); v.push_back(std::atoi(s.substr(i, j - i).c_str())); i = j + 1; }
    return v;
}

bool inGuest() {
    std::ifstream f("/proc/cmdline");
    std::string c((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return c.find("usbvm.test=1") != std::string::npos;
}

int cmdInfo(const std::string& dev) {
    int fd = ::open(dev.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) { std::perror(dev.c_str()); return 1; }
    std::string err;
    auto d = UsbDac::open(fd, err);
    if (!d) { std::fprintf(stderr, "open: %s\n", err.c_str()); return 1; }
    std::printf("%s\n", d->infoJson().c_str());
    d.reset();
    ::close(fd);
    return 0;
}

int cmdPlay(const std::string& dev, const std::vector<Track>& tracks, double volume, double unplugAt, const std::string& udc,
            const std::string& onStart, double pauseAt, double flushAt, bool realtime) {
    int fd = ::open(dev.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) { std::perror(dev.c_str()); return 1; }
    std::string err;
    auto d = UsbDac::open(fd, err);
    if (!d) { std::fprintf(stderr, "open: %s\n", err.c_str()); return 1; }
    std::printf("INFO %s\n", d->infoJson().c_str());
    int lostCalls = 0;
    d->setLostCallback([&] { lostCalls++; });
    if (volume >= 0) {
        bool ok = d->setVolumeLevel(float(volume));
        int16_t raw = 0;
        d->getVolumeRaw(raw);
        std::printf("VOLUME set %.3f ok=%d raw=%d (%.2f dB) range %d..%d res %d\n", volume, ok, raw, raw / 256.0,
                    d->volMin(), d->volMax(), d->volRes());
    }
    // The DAC's playable stereo PCM rates and deepest depth (what the app's DacInfo shows).
    std::vector<int> dacRates;
    int dacBits = 0;
    for (auto& a : d->function().alts) {
        if (!a.isPcm() || a.channels != 2) continue;
        for (uint32_t r : d->playableRates(a)) dacRates.push_back(int(r));
        dacBits = std::max(dacBits, int(a.bits));
    }
    std::sort(dacRates.begin(), dacRates.end());
    dacRates.erase(std::unique(dacRates.begin(), dacRates.end()), dacRates.end());
    std::printf("PLAYABLE rates");
    for (int r : dacRates) std::printf(" %d", r);
    std::printf(" bits %d\n", dacBits);
    // Every track's source up front, before the first configure: what a sink has decoded by then.
    std::vector<std::vector<uint8_t>> sources;
    for (const Track& t : tracks) sources.push_back(source(t));
    auto t0 = std::chrono::steady_clock::now();
    double audioSecs = 0;
    bool unplugged = false, started = false, paused = false, flushed = false;
    int rc = 0;
    Track cur;
    int64_t curRate = 0;
    int curFrameBytes = 0;
    int64_t base = 0;   // frames played before the current configuration
    for (size_t i = 0; i < tracks.size() && !d->lost(); i++) {
        const Track& t = tracks[i];
        bool same = i > 0 && t.rate == cur.rate && t.bytes == cur.bytes && t.kind == cur.kind && !t.converted();
        std::unique_ptr<muse::Chain> chain;
        Conv conv;
        if (t.converted()) {
            conv = planFor(t, dacRates, dacBits);
            if (conv.chain) {
                muse::Params p;
                p.inRate = int(t.rate); p.inChannels = 2; p.inFmt = t.isDsd() ? muse::FMT_DSD : muse::fmtFromBytes(t.bytes);
                p.outRate = conv.outRate; p.outFmt = conv.outFmt; p.outBits = conv.outBits;
                std::string e;
                chain = muse::Chain::create(p, e);
                if (!chain) { std::printf("MUSE refused: %s\n", e.c_str()); rc = 1; break; }
                // The DSD decimator's own rate may already be the target.
                std::printf("CONVERT track %zu: %u Hz %s %d bit -> %d Hz %d bit (TPDF dither)\n", i + 1, t.rate, t.kind.c_str(),
                            t.isDsd() ? 1 : t.bytes * 8, chain->outRate(), conv.outBits);
            }
        }
        if (!same) {
            if (i > 0) {   // format change: let everything play out, then reconfigure
                std::printf("DRAIN from %.2fs\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
                d->endOfStream();
                if (!d->waitPlayed(d->written(), 10000)) { std::printf("DRAIN failed (lost=%d)\n", d->lost()); break; }
                Stats s = d->stats();
                std::printf("SEGMENT frames=%lld packets=%lld xruns=%lld starved=%lld isoerr=%lld fb=%u/%u shift=%d updates=%lld\n",
                            (long long)d->played(), (long long)s.packets, (long long)s.xrunPackets, (long long)s.starved,
                            (long long)s.isoErrors, s.fbValue, s.nominal, s.fbShift, (long long)s.fbUpdates);
                base += d->played();
                audioSecs += double(d->played()) / d->rate();
                d->clearEndOfStream();
            }
            std::string e = chain ? d->configure(uint32_t(chain->outRate()), 2, conv.slotBytes, false, 0, MODE_PCM)
                                  : d->configure(t.rate, 2, t.isFloat() ? 4 : (t.mode() != MODE_PCM ? 2 : t.bytes), t.isFloat(), t.isFloat() ? t.floatBits() : 0, t.mode());
            if (!e.empty()) { std::printf("CONFIGURE failed: %s\n", e.c_str()); rc = 1; break; }
            const AltSetting* a = d->alt();
            std::printf("CONFIGURED %u Hz kind=%s alt=%u bits=%u slot=%u at %.2fs\n", t.rate, t.kind.c_str(), a->alt, a->bits, a->subslot,
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            d->play();
        }
        if (i == 0) {
            // 300 ms of silence first: arecord may still be starting on the gadget side, and the checker
            // skips leading silence, so a late capture start can never eat real samples.
            const int64_t lr = chain ? chain->outRate() : int64_t(t.rate);
            std::vector<uint8_t> lead(size_t(lr * 3 / 10) * size_t(chain ? chain->outFrameBytes() : t.srcFrameBytes()), t.mode() != MODE_PCM ? 0x69 : 0);
            size_t off = 0;
            while (off < lead.size() && !d->lost()) {
                int n = d->write(lead.data() + off, int(lead.size() - off));
                off += size_t(n);
                if (n == 0 && !d->waitSpace(int(lr / 100), 5000)) break;
            }
        }
        std::vector<uint8_t> src = std::move(sources[i]);
        const int64_t wireRate = chain ? chain->outRate() : int64_t(t.rate);
        const int frameBytesNow = chain ? chain->outFrameBytes() : t.srcFrameBytes();
        if (chain) {
            // The sink's job, as the app does it: the stream through MUSE 10 ms at a time while the DAC plays, then the
            // chain's tail; 200 ms of silence follow so the checker can measure each converted track's length.
            const size_t fb = size_t(chain->inFrameBytes()), step = fb * size_t(std::max<int64_t>(1, int64_t(t.isDsd() ? t.rate / 800 : t.rate / 100)));
            std::vector<uint8_t> pend;
            size_t inOff = 0, pOff = 0;
            bool drained = false;
            while (!d->lost()) {
                if (pOff == pend.size()) {
                    pend.clear(); pOff = 0;
                    if (inOff < src.size()) { size_t n = std::min(step, src.size() - inOff); chain->process(src.data() + inOff, n / fb, pend); inOff += n; }
                    else if (!drained) { chain->drain(pend); pend.resize(pend.size() + size_t(chain->outRate() / 5) * size_t(chain->outFrameBytes()), 0); drained = true; }
                    else break;
                    continue;
                }
                int n = d->write(pend.data() + pOff, int(pend.size() - pOff));
                pOff += size_t(n);
                if (n == 0 && !d->waitSpace(int(wireRate / 100), 5000)) break;
            }
            src.clear();
        }
        size_t off = 0;
        int chunk = int(wireRate / 100) * frameBytesNow;   // 10 ms writes, like a sink
        while (off < src.size() && !d->lost()) {
            int n = d->write(src.data() + off, int(std::min<size_t>(size_t(chunk), src.size() - off)));
            off += size_t(n);
            if (!started && d->played() > 0) {
                // The stream is on the bus: run the scenario's hook (e.g. move the gadget's feedback pitch,
                // which u_audio resets to nominal whenever streaming starts).
                started = true;
                if (!onStart.empty()) std::printf("ON-START %s -> %d\n", onStart.c_str(), std::system(onStart.c_str()));
            }
            if (unplugAt > 0 && !unplugged && double(base + d->played()) >= unplugAt * wireRate) {
                std::printf("UNPLUG at %lld frames\n", (long long)(base + d->played()));
                std::fflush(stdout);
                std::ofstream(udc) << "\n";
                unplugged = true;
            }
            if (pauseAt > 0 && !paused && double(base + d->played()) >= pauseAt * wireRate) {
                // Pause: the packets in flight finish, what is queued stays; resume must continue sample-exact.
                paused = true;
                d->pause();
                std::printf("PAUSE at %lld frames, %lld queued\n", (long long)(base + d->played()), (long long)d->queued());
                std::this_thread::sleep_for(std::chrono::milliseconds(500));   // the user's pause
                d->play();
            }
            if (flushAt > 0 && !flushed && i == 0 && double(base + d->played()) >= flushAt * wireRate) {
                // Seek: drop everything queued and in flight, go on with the next track from its start.
                flushed = true;
                std::printf("FLUSH at %lld frames\n", (long long)(base + d->played()));
                base += d->played();
                d->flush();
                break;
            }
            if (n == 0 && !d->waitSpace(int(wireRate / 100), 5000)) break;
        }
        cur = t;
        curRate = wireRate; curFrameBytes = frameBytesNow;
    }
    if (!d->lost() && rc == 0) {
        // 200 ms of silence after the last track: arecord only hands over whole periods, so the end of
        // the real data must not be the end of the stream.
        std::vector<uint8_t> tail(size_t(curRate / 5) * size_t(curFrameBytes), cur.mode() != MODE_PCM ? 0x69 : 0);
        size_t off = 0;
        while (off < tail.size() && !d->lost()) {
            int n = d->write(tail.data() + off, int(tail.size() - off));
            off += size_t(n);
            if (n == 0 && !d->waitSpace(int(curRate / 100), 5000)) break;
        }
        d->endOfStream();
        d->waitPlayed(d->written(), 20000);
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (d->rate()) audioSecs += double(d->played()) / d->rate();
    // Real time: the bus must carry audio as fast as it plays (packet scheduling per bInterval, 5b).
    std::printf("REALTIME audio=%.2fs wall=%.2fs ratio=%.3f\n", audioSecs, secs, audioSecs > 0 ? secs / audioSecs : 0.0);
    if (realtime && !d->lost() && (secs > audioSecs * 1.15 + 1.5 || secs < audioSecs * 0.85)) { std::printf("REALTIME FAIL\n"); rc = 1; }
    Stats s = d->stats();
    double perPacket = s.packets ? double(s.framesWire) / double(s.packets) : 0;
    std::printf("RESULT lost=%d lostCallbacks=%d played=%lld written=%lld packets=%lld framesPerPacket=%.5f "
                "xruns=%lld starved=%lld isoerr=%lld fb=%u nominal=%u fbRatio=%.6f shift=%d fbUpdates=%lld wall=%.2fs\n",
                d->lost(), lostCalls, (long long)(base + d->played()), (long long)(base + d->written()), (long long)s.packets,
                perPacket, (long long)s.xrunPackets, (long long)s.starved, (long long)s.isoErrors, s.fbValue, s.nominal,
                s.nominal ? double(s.fbValue) / s.nominal : 0, s.fbShift, (long long)s.fbUpdates, secs);
    if (s.inexact) std::printf("INEXACT %lld float samples were not exact integers\n", (long long)s.inexact);
    std::fflush(stdout);
    bool wasLost = d->lost();
    // An async DAC with a feedback endpoint must have steered the packet sizes.
    const AltSetting* a = d->alt();
    if (rc == 0 && !wasLost && a && a->sync == SYNC_ASYNC && a->fbEp && s.fbUpdates == 0) {
        std::printf("FEEDBACK never received on endpoint 0x%02x\n", a->fbEp);
        rc = 1;
    }
    d.reset();   // must return even after an unplug: every transfer reaped, event thread joined
    ::close(fd);
    std::printf("CLOSED cleanly\n");
    if (unplugAt > 0) return (wasLost && lostCalls == 1) ? 0 : 1;
    return rc;
}

// Finds every track's wire image in the capture, in order. Same format: the next track must follow
// with no gap (gapless). After a format change, leading silence is skipped.
// A converted track: find it (first sample above -40 dBFS after the previous one), then its length, both tones' frequency
// (zero crossings over the middle 80 %) and level (RMS against -6 dBFS for a sine, -6 dBFS for DSD at +6 dB gain).
bool checkTone(const std::vector<uint8_t>& c, size_t& pos, int slot, const Track& t, int rate) {
    const size_t fb = size_t(slot) * 2;
    const size_t frames = c.size() / fb;
    auto sample = [&](size_t f, int ch) {
        int64_t v = 0;
        const uint8_t* p = &c[f * fb + size_t(ch) * slot];
        for (int b = 0; b < slot; b++) v |= int64_t(p[b]) << (8 * b);
        int bits = slot * 8;
        if (v & (int64_t(1) << (bits - 1))) v -= int64_t(1) << bits;
        return double(v) / double(int64_t(1) << (bits - 1));
    };
    size_t f0 = pos / fb;
    while (f0 < frames && std::fabs(sample(f0, 0)) < 0.01 && std::fabs(sample(f0, 1)) < 0.01) f0++;
    size_t f1 = f0;
    size_t quiet = 0;
    // the tone ends where both channels stay below -40 dBFS for 10 ms
    for (size_t f = f0; f < frames; f++) {
        if (std::fabs(sample(f, 0)) < 0.01 && std::fabs(sample(f, 1)) < 0.01) { if (++quiet > size_t(rate / 100)) break; }
        else { quiet = 0; f1 = f; }
    }
    const double len = double(f1 - f0 + 1) / rate;
    bool ok = f0 < frames && std::fabs(len - t.seconds) < t.seconds * 0.01 + 0.01;
    std::printf("TONE %u Hz %s -> captured at %d Hz: %.4f s from frame %zu (want %.3f s)%s\n", t.rate, t.kind.c_str(), rate, len, f0, t.seconds, ok ? "" : " -> LENGTH WRONG");
    const size_t a = f0 + (f1 - f0) / 10, b = f1 - (f1 - f0) / 10;
    for (int ch = 0; ch < 2 && b > a; ch++) {
        double want = t.seed * (ch ? 1.5 : 1.0);
        int crossings = 0; double rms = 0; size_t first = 0, last = 0;
        for (size_t f = a; f < b; f++) {
            double x = sample(f, ch), y = sample(f + 1, ch);
            rms += x * x;
            if (x < 0 && y >= 0) { if (!crossings) first = f; last = f; crossings++; }
        }
        double freq = crossings > 1 ? double(crossings - 1) * rate / double(last - first) : 0;
        double db = 10 * std::log10(rms / double(b - a));
        double wantDb = 20 * std::log10(0.5 / std::sqrt(2.0));
        bool fok = std::fabs(freq - want) < want * 0.002, lok = std::fabs(db - wantDb) < (t.isDsd() ? 0.5 : 0.1);
        std::printf("  ch%d: %.2f Hz (want %.1f) %.2f dBFS (want %.2f)%s\n", ch, freq, want, db, wantDb, fok && lok ? " -> OK" : " -> WRONG");
        ok = ok && fok && lok;
    }
    pos = (f1 + 1) * fb;
    return ok;
}

int cmdCheck(const std::string& cap, int slot, const std::vector<Track>& tracks, bool prefix, int cut, const std::vector<int>& dacRates, int dacBits) {
    std::ifstream f(cap, std::ios::binary);
    std::vector<uint8_t> c((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const size_t fb = size_t(slot) * 2;
    std::printf("CHECK capture %zu bytes = %zu frames of %d-byte slots\n", c.size(), c.size() / fb, slot);
    size_t pos = 0;
    int fails = 0;
    for (size_t i = 0; i < tracks.size(); i++) {
        const Track& t = tracks[i];
        if (t.converted()) {
            Conv cv = planFor(t, dacRates, dacBits);
            int rate = cv.outRate;
            if (!checkTone(c, pos, slot, t, rate)) fails++;
            continue;
        }
        std::vector<uint8_t> e = expected(t, slot);
        bool gapless = i > 0 && t.rate == tracks[i - 1].rate && t.bytes == tracks[i - 1].bytes && t.kind == tracks[i - 1].kind;
        if (!gapless) {
            // Skip silence: zero frames, or DoP/dCS idle frames (payload 0x69 0x69).
            while (pos + fb <= c.size()) {
                bool zero = true, idle = true;
                for (size_t b = 0; b < fb; b++) zero &= c[pos + b] == 0;
                if (t.mode() != MODE_PCM)
                    for (int ch = 0; ch < 2; ch++) {
                        const uint8_t* w = &c[pos + size_t(ch) * slot + size_t(slot - 3)];
                        idle &= w[0] == 0x69 && w[1] == 0x69;
                    }
                else idle = false;
                if (!zero && !idle) break;
                pos += fb;
            }
        }
        size_t have = c.size() >= pos ? c.size() - pos : 0;
        size_t n = std::min(have, e.size());
        size_t bad = n;
        for (size_t b = 0; b < n; b++) if (c[pos + b] != e[b]) { bad = b; break; }
        // prefix: the capture may end early (unplug test); what is there must still be exact.
        // cut: this track was flushed part way (seek): an exact start, then the next track.
        bool isCut = int(i) + 1 == cut;
        if (isCut && bad < n) { n = bad / fb * fb; bad = n; }
        bool ok = (n == e.size() || prefix || isCut) && bad == n && n > 0;
        if (isCut) std::printf("  cut by the flush after %zu frames\n", n / fb);
        std::printf("TRACK %zu %u Hz %s/%d: at frame %zu, %zu of %zu frames bit-identical%s%s\n", i + 1, t.rate, t.kind.c_str(), t.bytes,
                    pos / fb, (bad == n ? n : bad) / fb, e.size() / fb, ok ? " -> EXACT" : " -> MISMATCH", gapless ? " (gapless join)" : "");
        if (!ok) {
            fails++;
            if (bad < n) {
                std::printf("  first difference at byte %zu: got %02x want %02x\n", bad, c[pos + bad], e[bad]);
                std::printf("  got :"); for (size_t b = 0; b < 12 && pos + b < c.size(); b++) std::printf(" %02x", c[pos + b]);
                std::printf("\n  want:"); for (size_t b = 0; b < 12 && b < e.size(); b++) std::printf(" %02x", e[b]);
                std::printf("\n");
                for (size_t k = pos; k + fb <= c.size() && k < pos + 8192 * fb; k += fb)
                    if (std::memcmp(&c[k], e.data(), fb) == 0) { std::printf("  first expected frame found at capture frame %zu\n", k / fb); break; }
            }
        }
        if (t.mode() != MODE_PCM && ok) {
            // DoP/dCS framing: marker byte of every word (left channel and right equal per frame).
            size_t wrong = 0;
            for (size_t k = 0; k < e.size() / fb; k++) {
                uint8_t want = t.mode() == MODE_DCS ? 0xAA : (k % 2 == 0 ? 0x05 : 0xFA);
                for (int ch = 0; ch < 2; ch++) wrong += c[pos + k * fb + size_t(ch) * slot + size_t(slot - 1)] != want;
            }
            std::printf("  %s markers: %zu wrong of %zu words\n", t.mode() == MODE_DCS ? "dCS" : "DoP", wrong, e.size() / fb * 2);
            fails += wrong != 0;
        }
        pos += isCut ? n : e.size();
        if (prefix && n < e.size()) break;
    }
    std::printf("CHECK %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}


// The DAC side of the rig: what reaches the gadget's ALSA capture, saved byte for byte. A gadget's capture only moves
// while the host streams (u_audio advances its pointer per OUT packet), so a stalled stream is normal here: before the
// host starts, between formats, after an unplug. ALSA's blocking read calls a stall longer than 1.1 x the buffer "DMA
// or IRQ trouble" and fails with EIO (pcm_lib.c wait_for_avail; u_audio's 64 KiB buffer makes that 125 ms at 96 kHz
// 24-bit), which is what made arecord lose whole captures. This reader never blocks in read(): it sleeps in poll()
// without a timeout on the PCM and a signalfd, reads what is there, and stops on SIGINT/SIGTERM after taking the rest.
int cmdRecord(const std::string& pcm, int slot, unsigned rate, const std::string& out, const std::string& ready) {
    // The scenario waits on [ready] (a fifo): it hears "recording" or why not, never nothing.
    std::ofstream readyOut;
    if (!ready.empty()) readyOut.open(ready);
    auto tell = [&](const std::string& m) { if (readyOut.is_open()) { readyOut << m << "\n"; readyOut.close(); } };
    struct Told { std::function<void(const std::string&)> f; ~Told() { f("failed"); } } told{tell};
    sigset_t mask;
    sigemptyset(&mask); sigaddset(&mask, SIGINT); sigaddset(&mask, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &mask, nullptr);
    int sfd = signalfd(-1, &mask, SFD_CLOEXEC);
    snd_pcm_t* h = nullptr;
    int e = snd_pcm_open(&h, pcm.c_str(), SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
    if (e < 0) { std::fprintf(stderr, "record: open %s: %s\n", pcm.c_str(), snd_strerror(e)); return 1; }
    snd_pcm_format_t fmt = slot == 2 ? SND_PCM_FORMAT_S16_LE : slot == 3 ? SND_PCM_FORMAT_S24_3LE : SND_PCM_FORMAT_S32_LE;
    snd_pcm_hw_params_t* hw;
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_hw_params_any(h, hw);
    snd_pcm_uframes_t buffer = 0;
    if ((e = snd_pcm_hw_params_set_access(h, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 || (e = snd_pcm_hw_params_set_format(h, hw, fmt)) < 0 ||
        (e = snd_pcm_hw_params_set_channels(h, hw, 2)) < 0 || (e = snd_pcm_hw_params_set_rate_near(h, hw, &rate, nullptr)) < 0 ||
        (e = snd_pcm_hw_params_set_buffer_size_last(h, hw, &buffer)) < 0 || (e = snd_pcm_hw_params(h, hw)) < 0) {
        std::fprintf(stderr, "record: hw params (%d Hz, %d-byte slots): %s\n", rate, slot, snd_strerror(e));
        return 1;
    }
    snd_pcm_uframes_t period = 0;
    snd_pcm_hw_params_get_period_size(hw, &period, nullptr);
    FILE* f = std::fopen(out.c_str(), "wb");
    if (!f) { std::perror(out.c_str()); return 1; }
    snd_pcm_prepare(h);
    if ((e = snd_pcm_start(h)) < 0) { std::fprintf(stderr, "record: start: %s\n", snd_strerror(e)); return 1; }
    // The ALSA rate is the gadget's current one (u_audio offers only that until the host picks another); the bytes are
    // what counts, whatever rate the host then streams at.
    std::fprintf(stderr, "record: %s %u Hz %d-byte slots, buffer %lu frames, period %lu\n", pcm.c_str(), rate, slot, buffer, period);
    tell("recording");   // the scenario starts the host side only now
    const size_t fb = size_t(slot) * 2;
    std::vector<uint8_t> buf(size_t(buffer) * fb);
    int npfd = snd_pcm_poll_descriptors_count(h);
    std::vector<pollfd> pfd(size_t(npfd) + 1);
    snd_pcm_poll_descriptors(h, pfd.data(), unsigned(npfd));
    pfd[size_t(npfd)] = {sfd, POLLIN, 0};
    long long frames = 0, overruns = 0;
    bool stop = false;
    auto drain = [&]() -> bool {   // reads everything available; false on a fatal error
        for (;;) {
            snd_pcm_sframes_t n = snd_pcm_readi(h, buf.data(), buffer);
            if (n == -EAGAIN) return true;
            if (n == -EPIPE) { overruns++; std::fprintf(stderr, "record: overrun after %lld frames\n", frames); snd_pcm_prepare(h); snd_pcm_start(h); continue; }
            if (n < 0) { std::fprintf(stderr, "record: read: %s\n", snd_strerror(int(n))); return false; }
            if (n == 0) return true;
            std::fwrite(buf.data(), fb, size_t(n), f);
            frames += n;
        }
    };
    int rc = 0;
    while (!stop) {
        if (poll(pfd.data(), pfd.size(), -1) < 0) { if (errno == EINTR) continue; std::perror("record: poll"); rc = 1; break; }
        if (pfd[size_t(npfd)].revents & POLLIN) stop = true;
        unsigned short rev = 0;
        snd_pcm_poll_descriptors_revents(h, pfd.data(), unsigned(npfd), &rev);
        if (rev & POLLERR) {
            snd_pcm_state_t st = snd_pcm_state(h);
            if (st == SND_PCM_STATE_XRUN) { overruns++; std::fprintf(stderr, "record: overrun after %lld frames\n", frames); snd_pcm_prepare(h); snd_pcm_start(h); continue; }
            if (st == SND_PCM_STATE_DISCONNECTED) { std::fprintf(stderr, "record: device gone\n"); break; }
        }
        if (((rev & POLLIN) || stop) && !drain()) { rc = 1; break; }
    }
    std::fclose(f);
    snd_pcm_close(h);
    std::fprintf(stderr, "record: %lld frames, %lld overruns\n", frames, overruns);
    return rc != 0 || overruns != 0 ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (!inGuest()) { std::fprintf(stderr, "usbdac-test: not in the usbvm guest (usbvm.test=1 missing), refusing\n"); return 2; }
    if (argc < 2) return 2;
    std::string cmd = argv[1], dev, cap, udc, onStart, pcm, ready;
    unsigned rate = 0;
    std::vector<Track> tracks;
    double volume = -1, unplugAt = 0;
    int slot = 2;
    bool prefix = false;
    double pauseAt = 0, flushAt = 0;
    int cut = 0;
    bool realtime = false;
    std::vector<int> dacRates;
    int dacBits = 0;
    for (int i = 2; i < argc; i++) {
        std::string a = argv[i];
        auto val = [&]() -> std::string { if (i + 1 >= argc) std::exit(2); return argv[++i]; };
        if (a == "--dev") dev = val();
        else if (a == "--track") tracks.push_back(parseTrack(val()));
        else if (a == "--cap") cap = val();
        else if (a == "--slot") slot = std::atoi(val().c_str());
        else if (a == "--volume") volume = std::atof(val().c_str());
        else if (a == "--unplug-at") unplugAt = std::atof(val().c_str());
        else if (a == "--udc") udc = val();
        else if (a == "--prefix") prefix = true;
        else if (a == "--on-start") onStart = val();
        else if (a == "--pause-at") pauseAt = std::atof(val().c_str());
        else if (a == "--flush-at") flushAt = std::atof(val().c_str());
        else if (a == "--cut") cut = std::atoi(val().c_str());
        else if (a == "--realtime") realtime = true;
        else if (a == "--dac-rates") dacRates = parseRates(val());
        else if (a == "--dac-bits") dacBits = std::atoi(val().c_str());
        else if (a == "--pcm") pcm = val();
        else if (a == "--rate") rate = unsigned(std::atoi(val().c_str()));
        else if (a == "--ready") ready = val();
        else { std::fprintf(stderr, "unknown %s\n", a.c_str()); return 2; }
    }
    if (cmd == "info") return cmdInfo(dev);
    if (cmd == "play") return cmdPlay(dev, tracks, volume, unplugAt, udc, onStart, pauseAt, flushAt, realtime);
    if (cmd == "record") return cmdRecord(pcm, slot, rate, cap, ready);
    if (cmd == "check") return cmdCheck(cap, slot, tracks, prefix, cut, dacRates, dacBits);
    return 2;
}
