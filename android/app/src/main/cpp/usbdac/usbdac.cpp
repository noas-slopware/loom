#include "usbdac.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/resource.h>
#include <unistd.h>

#include "libusb.h"

#ifdef __ANDROID__
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "usbdac", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "usbdac", __VA_ARGS__)
#else
#define LOGI(...) (std::fprintf(stderr, "[usbdac] " __VA_ARGS__), std::fputc('\n', stderr))
#define LOGW(...) LOGI(__VA_ARGS__)
#endif

namespace usbdac {

namespace {
constexpr int kTransfers = 8;          // data transfers kept on the bus
constexpr int kMsPerTransfer = 4;      // so 32 ms in flight
constexpr int kFbTransfers = 2;
constexpr int kRingMs = 250;
constexpr unsigned kCtlTimeout = 1000;
// Class requests.
constexpr uint8_t RT_IF_OUT = 0x21, RT_IF_IN = 0xa1, RT_EP_OUT = 0x22, RT_EP_IN = 0xa2;
constexpr uint8_t UAC2_CUR = 0x01, UAC2_RANGE = 0x02;
constexpr uint8_t UAC1_SET_CUR = 0x01, UAC1_GET_CUR = 0x81, UAC1_GET_MIN = 0x82, UAC1_GET_MAX = 0x83, UAC1_GET_RES = 0x84;
constexpr uint8_t CS_SAM_FREQ = 0x01, CS_CLOCK_VALID = 0x02, CX_CLOCK_SELECTOR = 0x01;
constexpr uint8_t FU_MUTE = 0x01, FU_VOLUME = 0x02;
constexpr uint8_t EP_SAMPLING_FREQ = 0x01;
}  // namespace

struct UsbDac::Xfer {
    UsbDac* dac = nullptr;
    libusb_transfer* t = nullptr;
    std::vector<uint8_t> buf;
    int real = 0;        // real (non-silence) frames carried
    uint64_t seq = 0;    // submission order
};

std::unique_ptr<UsbDac> UsbDac::open(int fd, std::string& err) {
    std::unique_ptr<UsbDac> d(new UsbDac());
    if (!d->setup(fd, err)) return nullptr;
    return d;
}

bool UsbDac::setup(int fd, std::string& err) {
    // No device discovery: libusb never scans /dev/bus/usb, it only drives the fd it is given (as ARC does).
    libusb_init_option opt[1];
    opt[0].option = LIBUSB_OPTION_NO_DEVICE_DISCOVERY;
    int r = libusb_init_context(&ctx_, opt, 1);
    if (r < 0) { err = std::string("failed to initialize libusb: ") + libusb_error_name(r); return false; }
    r = libusb_wrap_sys_device(ctx_, intptr_t(fd), &h_);
    if (r < 0) { err = std::string("libusb_wrap_sys_device failed: ") + libusb_error_name(r); return false; }
    libusb_device* dev = libusb_get_device(h_);
    libusb_device_descriptor dd{};
    if ((r = libusb_get_device_descriptor(dev, &dd)) < 0) { err = std::string("libusb_get_device_descriptor failed: ") + libusb_error_name(r); return false; }
    vid = dd.idVendor; pid = dd.idProduct;
    int sp = libusb_get_device_speed(dev);
    highSpeed = sp >= LIBUSB_SPEED_HIGH;
    auto str = [&](uint8_t i) -> std::string {
        if (!i) return {};
        unsigned char b[256];
        int n = libusb_get_string_descriptor_ascii(h_, i, b, sizeof b);
        return n > 0 ? std::string(reinterpret_cast<char*>(b), size_t(n)) : std::string();
    };
    manufacturer = str(dd.iManufacturer); product = str(dd.iProduct); serial = str(dd.iSerialNumber);

    // The whole configuration descriptor, class-specific parts included.
    uint8_t head[9];
    r = libusb_get_descriptor(h_, LIBUSB_DT_CONFIG, 0, head, sizeof head);
    if (r < 9) { err = "libusb_get_active_config_descriptor failed: " + std::string(r < 0 ? libusb_error_name(r) : "short"); return false; }
    std::vector<uint8_t> cfg(size_t(head[2] | (head[3] << 8)));
    r = libusb_get_descriptor(h_, LIBUSB_DT_CONFIG, 0, cfg.data(), int(cfg.size()));
    if (r < int(cfg.size())) { err = "short configuration descriptor"; return false; }
    if (!parseConfig(cfg.data(), cfg.size(), fn_, err)) return false;
    LOGI("%04x:%04x %s / %s: USB Audio %d.0, %s speed, %zu playback alt settings", vid, pid, manufacturer.c_str(), product.c_str(),
         fn_.uac, highSpeed ? "high" : "full", fn_.alts.size());

    // Claim the control interface and every streaming interface we may use; the kernel's driver
    // (snd-usb-audio on Android) is detached and given back in the destructor.
    std::vector<uint8_t> ifs{fn_.ctrlIface};
    for (auto& a : fn_.alts) if (std::find(ifs.begin(), ifs.end(), a.iface) == ifs.end()) ifs.push_back(a.iface);
    for (uint8_t i : ifs) {
        if (libusb_kernel_driver_active(h_, i) == 1) {
            r = libusb_detach_kernel_driver(h_, i);
            if (r < 0) { err = std::string(i == fn_.ctrlIface ? "failed to detach kernel driver control interface: " : "failed to detach kernel driver streaming interface: ") + libusb_error_name(r); return false; }
            reattach_.push_back(i);
        }
        r = libusb_claim_interface(h_, i);
        if (r < 0) { err = std::string(i == fn_.ctrlIface ? "failed to claim control interface: " : "failed to claim streaming interface: ") + libusb_error_name(r); return false; }
        claimed_.push_back(i);
    }
    if (fn_.uac == 2) queryClockRates();
    probeVolume();
    events_ = std::thread([this] { eventLoop(); });
    return true;
}

UsbDac::~UsbDac() {
    {
        std::unique_lock<std::mutex> l(m_);
        wantPlay_ = false;
        stopLocked(true);
    }
    freeTransfers();
    if (h_) {
        if (activeIface_ != 0xff && !lost_) libusb_set_interface_alt_setting(h_, activeIface_, 0);
        for (uint8_t i : claimed_) libusb_release_interface(h_, i);
        if (!lost_) for (uint8_t i : reattach_) libusb_attach_kernel_driver(h_, i);
    }
    quit_ = true;
    if (ctx_) libusb_interrupt_event_handler(ctx_);
    if (events_.joinable()) events_.join();
    if (h_) libusb_close(h_);
    if (ctx_) libusb_exit(ctx_);
}

void UsbDac::eventLoop() {
    // Audio priority where the platform allows it (Android: THREAD_PRIORITY_URGENT_AUDIO); best effort.
    setpriority(PRIO_PROCESS, 0, -19);
    while (!quit_) libusb_handle_events(ctx_);
}

int UsbDac::control(uint8_t reqType, uint8_t req, uint16_t value, uint16_t index, uint8_t* data, uint16_t len) {
    return libusb_control_transfer(h_, reqType, req, value, index, data, len, kCtlTimeout);
}

// ---- clocks and rates ----

uint8_t UsbDac::resolveClock(uint8_t id) {
    for (int hop = 0; hop < 8 && id; hop++) {
        const ClockEntity* c = fn_.clock(id);
        if (!c) return 0;
        if (c->kind == CLOCK_SOURCE) return c->id;
        if (c->kind == CLOCK_MULTIPLIER) { id = c->sources.empty() ? 0 : c->sources[0]; continue; }
        uint8_t pin = 1;
        if (control(RT_IF_IN, UAC2_CUR, CX_CLOCK_SELECTOR << 8, uint16_t(c->id << 8 | fn_.ctrlIface), &pin, 1) < 1) pin = 1;
        id = (pin >= 1 && pin <= c->sources.size()) ? c->sources[pin - 1] : (c->sources.empty() ? 0 : c->sources[0]);
    }
    return 0;
}

void UsbDac::queryClockRates() {
    for (auto& a : fn_.alts) {
        const Terminal* it = fn_.input(a.terminalLink);
        uint8_t src = it ? resolveClock(it->clock) : 0;
        if (!src) continue;
        bool known = false;
        for (auto& cr : clockRates_) known |= cr.first == src;
        if (known) continue;
        uint8_t n[2] = {0, 0};
        int r = control(RT_IF_IN, UAC2_RANGE, CS_SAM_FREQ << 8, uint16_t(src << 8 | fn_.ctrlIface), n, 2);
        std::vector<uint32_t> rates;
        if (r == 2) {
            std::vector<uint8_t> b(2 + 12 * size_t(n[0] | (n[1] << 8)));
            r = control(RT_IF_IN, UAC2_RANGE, CS_SAM_FREQ << 8, uint16_t(src << 8 | fn_.ctrlIface), b.data(), uint16_t(b.size()));
            if (r > 0) rates = expandRateRanges(b.data(), size_t(r));
        }
        if (r < 0) LOGW("failed to get sample rate range info: %s", libusb_error_name(r));
        LOGI("clock %u: %zu sample rates", src, rates.size());
        clockRates_.emplace_back(src, rates);
    }
}

bool UsbDac::fits(const AltSetting& a, uint32_t rate) const {
    // An isochronous endpoint is served every 2^(bInterval-1) (micro)frames; one packet must carry that long of
    // audio (plus the one extra frame packet sizing can add) within wMaxPacketSize. f_uac1 at full speed, for
    // example, says bInterval 4 (8 ms) with 200-byte packets: only rates up to 6 kHz fit for 16-bit stereo.
    const uint32_t units = highSpeed ? 8000 : 1000;
    const int log2 = std::clamp(int(a.interval) - 1, 0, highSpeed ? 3 : 4);
    // Frames per packet: the nominal amount rounded up (a feedback request beyond wMaxPacketSize is clamped to it when
    // packets are sized, as Linux does), so an endpoint sized exactly for its top rate keeps that rate.
    const uint64_t num = uint64_t(rate) << log2;
    const uint64_t frames = (num + units - 1) / units;
    return a.maxPacket == 0 || frames * uint64_t(a.channels) * a.subslot <= a.maxPacket;
}

std::vector<uint32_t> UsbDac::playableRates(const AltSetting& a) const {
    std::vector<uint32_t> v;
    for (uint32_t r : ratesFor(a)) if (fits(a, r)) v.push_back(r);
    return v;
}

std::vector<uint32_t> UsbDac::ratesFor(const AltSetting& a) const {
    if (fn_.uac == 1) {
        if (!a.continuous) return a.rates;
        std::vector<uint32_t> v;
        for (size_t k = 0; k < kStdRateCount; k++) if (a.supportsRateUac1(kStdRates[k])) v.push_back(kStdRates[k]);
        return v;
    }
    const Terminal* it = fn_.input(a.terminalLink);
    if (!it) return {};
    // The source was resolved when the rates were read; find it again without touching the bus.
    uint8_t id = it->clock;
    for (int hop = 0; hop < 8 && id; hop++) {
        for (auto& cr : clockRates_) if (cr.first == id) return cr.second;
        const ClockEntity* c = fn_.clock(id);
        if (!c || c->sources.empty()) break;
        id = c->sources[0];
    }
    return clockRates_.size() == 1 ? clockRates_[0].second : std::vector<uint32_t>{};
}

std::string UsbDac::setRate(const AltSetting& a, uint32_t rate) {
    char msg[96];
    if (fn_.uac == 2) {
        const Terminal* it = fn_.input(a.terminalLink);
        uint8_t src = it ? resolveClock(it->clock) : 0;
        if (!src) return "didn't find CLOCK_SOURCE descriptor on control interface";
        const ClockEntity* c = fn_.clock(src);
        uint16_t idx = uint16_t(src << 8 | fn_.ctrlIface);
        uint8_t b[4] = {uint8_t(rate), uint8_t(rate >> 8), uint8_t(rate >> 16), uint8_t(rate >> 24)};
        if (c && (c->controls & 0x3) == 0x3) {
            int r = control(RT_IF_OUT, UAC2_CUR, CS_SAM_FREQ << 8, idx, b, 4);
            if (r < 0) { std::snprintf(msg, sizeof msg, "failed to set sample rate to %u: %s", rate, libusb_error_name(r)); return msg; }
        }
        uint8_t g[4] = {0, 0, 0, 0};
        int r = control(RT_IF_IN, UAC2_CUR, CS_SAM_FREQ << 8, idx, g, 4);
        uint32_t got = uint32_t(g[0] | (g[1] << 8) | (g[2] << 16)) | (uint32_t(g[3]) << 24);
        // A clock that reads back another rate would play at the wrong speed; 0 means it can't be read (as Linux, accept).
        if (r == 4 && got != 0 && got != rate) { std::snprintf(msg, sizeof msg, "asked for sample rate %u but got %u", rate, got); return msg; }
        if (c && (c->controls & 0xc)) {
            uint8_t valid = 1;
            r = control(RT_IF_IN, UAC2_CUR, CS_CLOCK_VALID << 8, idx, &valid, 1);
            if (r == 1 && !valid) return "clock source not valid at " + std::to_string(rate);
        }
        return {};
    }
    // UAC1: the rate is an endpoint control, set after the alt setting is selected.
    uint8_t b[3] = {uint8_t(rate), uint8_t(rate >> 8), uint8_t(rate >> 16)};
    int r = control(RT_EP_OUT, UAC1_SET_CUR, EP_SAMPLING_FREQ << 8, a.ep, b, 3);
    if (r < 0) {
        if (a.freqControl) { std::snprintf(msg, sizeof msg, "failed to set sample rate to %u: %s", rate, libusb_error_name(r)); return msg; }
        return {};   // fixed-rate alt setting without the control
    }
    uint8_t g[3] = {0, 0, 0};
    if (control(RT_EP_IN, UAC1_GET_CUR, EP_SAMPLING_FREQ << 8, a.ep, g, 3) == 3) {
        uint32_t got = uint32_t(g[0] | (g[1] << 8) | (g[2] << 16));
        if (got != 0 && got != rate) { std::snprintf(msg, sizeof msg, "asked for sample rate %u but got %u", rate, got); return msg; }
    }
    return {};
}

// ---- configuration ----

std::string UsbDac::configure(uint32_t rate, int channels, int srcBytes, bool srcFloat, int srcBits, Mode mode) {
    if (lost_) return "device lost";
    {
        std::unique_lock<std::mutex> l(m_);
        stopLocked(true);
        eos_ = false;
    }
    freeTransfers();
    // Wanted integer depth: DoP/dCS words are 24 bits; integer PCM keeps its container depth.
    int need = mode != MODE_PCM ? 24 : (srcFloat ? srcBits : srcBytes * 8);
    const AltSetting* best = nullptr;
    for (auto& a : fn_.alts) {
        if (!a.isPcm() || a.channels != channels) continue;
        if (mode != MODE_PCM && a.subslot < 3) continue;
        bool rateOk = false;
        for (uint32_t r : playableRates(a)) rateOk |= r == rate;
        if (!rateOk) continue;
        if (need > 0 && (a.bits < need || a.subslot * 8 < need)) continue;
        if (!best) { best = &a; continue; }
        // Exact depth first, then the smallest that holds the source; unknown depth (lossy float): the widest.
        auto score = [&](const AltSetting& x) { return need > 0 ? (x.bits == need ? -1000 : 0) + x.bits : -x.bits; };
        if (score(a) < score(*best)) best = &a;
    }
    if (!best) {
        char msg[128];
        std::snprintf(msg, sizeof msg, "no alt setting for %u Hz %d ch %d bit%s", rate, channels, need, mode == MODE_DOP ? " (DoP)" : mode == MODE_DCS ? " (dCS)" : "");
        return msg;
    }
    // Every (re)configuration starts from alt 0, so the device sees a clean stop before the new stream.
    if (activeIface_ != 0xff && activeIface_ != best->iface) libusb_set_interface_alt_setting(h_, activeIface_, 0);
    std::string e;
    int r = libusb_set_interface_alt_setting(h_, best->iface, 0);
    if (r < 0) return std::string("failed to set streaming interface altset: ") + libusb_error_name(r);
    if (fn_.uac == 2) {
        // UAC2: the clock rate is set while the interface is idle, then the alt setting.
        if (!(e = setRate(*best, rate)).empty()) return e;
        if ((r = libusb_set_interface_alt_setting(h_, best->iface, best->alt)) < 0) return std::string("failed to set streaming interface altset: ") + libusb_error_name(r);
    } else {
        if ((r = libusb_set_interface_alt_setting(h_, best->iface, best->alt)) < 0) return std::string("failed to set streaming interface altset: ") + libusb_error_name(r);
        if (!(e = setRate(*best, rate)).empty()) return e;
    }
    activeIface_ = best->iface;
    alt_ = best;
    rate_ = rate;
    pack_ = PackFormat{};
    pack_.channels = channels; pack_.srcBytes = srcBytes; pack_.srcFloat = srcFloat;
    pack_.srcBits = srcFloat ? (srcBits > 0 ? srcBits : best->bits) : srcBytes * 8;
    pack_.slot = best->subslot; pack_.mode = mode;
    frameBytes_ = pack_.dstFrameBytes();
    marker_ = silenceMarker_ = true;

    // Packet timing: high speed counts microframes, full speed frames; an isochronous endpoint is served
    // every 2^(bInterval-1) of them (usbfs takes urb->interval from the descriptor, so this follows it at
    // full speed too, where UAC1 DACs normally say 1).
    unitsPerSec_ = highSpeed ? 8000 : 1000;
    intervalLog2_ = std::clamp(int(best->interval) - 1, 0, highSpeed ? 3 : 4);
    packetsPerXfer_ = std::max(1, (int(unitsPerSec_ / 1000) * kMsPerTransfer) >> intervalLog2_);
    maxFrames_ = uint32_t(best->maxPacket / frameBytes_);
    nominal_ = uint32_t(((uint64_t(rate) << 16) + unitsPerSec_ / 2) / unitsPerSec_);
    acc_ = 0; phase_ = 0;
    fb_ = 0; fbShiftKnown_ = false; fbShift_ = 0;
    uint64_t perPacket = (uint64_t(rate) << intervalLog2_) / unitsPerSec_ + 1;
    if (!fits(*best, rate)) return "packet size exceeds wMaxPacketSize";
    perPacket = std::min<uint64_t>(perPacket, maxFrames_);

    ringFrames_ = std::max<int64_t>(int64_t(rate) * kRingMs / 1000, int64_t(perPacket) * packetsPerXfer_ * kTransfers * 2);
    ring_.assign(size_t(ringFrames_) * frameBytes_, 0);
    written_ = 0; read_ = 0; played_ = 0; inexact_ = 0;
    {
        std::lock_guard<std::mutex> s(statsM_);
        stats_ = Stats{};
        stats_.nominal = nominal_;
    }
    for (int i = 0; i < kTransfers; i++) {
        auto* x = new Xfer();
        x->dac = this;
        x->t = libusb_alloc_transfer(packetsPerXfer_);
        x->buf.resize(size_t(packetsPerXfer_) * best->maxPacket);
        libusb_fill_iso_transfer(x->t, h_, best->ep, x->buf.data(), int(x->buf.size()), packetsPerXfer_, dataCb, x, 0);
        data_.push_back(x);
    }
    if (best->fbEp && best->sync == SYNC_ASYNC) {
        for (int i = 0; i < kFbTransfers; i++) {
            auto* x = new Xfer();
            x->dac = this;
            x->t = libusb_alloc_transfer(1);
            // Exactly the endpoint's packet size: 3 bytes at full speed (10.14), 4 at high speed; usbfs rejects longer.
            x->buf.resize(std::max<size_t>(best->fbMaxPacket, 3));
            libusb_fill_iso_transfer(x->t, h_, best->fbEp, x->buf.data(), int(x->buf.size()), 1, fbCb, x, 0);
            libusb_set_iso_packet_lengths(x->t, unsigned(x->buf.size()));
            fbx_.push_back(x);
        }
    } else if (best->sync == SYNC_ASYNC) {
        LOGI("skipping feedback loop, sync_address=%d", best->synchAddress);
    }
    LOGI("set sample rate to %u: iface %u alt %u, %u-bit in %u-byte slots, %s, ep 0x%02x max %u, fb 0x%02x",
         rate, best->iface, best->alt, best->bits, best->subslot,
         best->sync == SYNC_ASYNC ? "async" : best->sync == SYNC_ADAPTIVE ? "adaptive" : best->sync == SYNC_SYNC ? "sync" : "none",
         best->ep, best->maxPacket, best->fbEp);
    return {};
}

void UsbDac::freeTransfers() {
    for (auto* x : data_) { libusb_free_transfer(x->t); delete x; }
    for (auto* x : fbx_) { libusb_free_transfer(x->t); delete x; }
    data_.clear(); fbx_.clear();
}

// ---- producer side ----

int UsbDac::write(const uint8_t* src, int bytes) {
    if (!alt_ || lost_) return 0;
    const int sfb = pack_.srcFrameBytes();
    int64_t w = written_.load(std::memory_order_relaxed);
    int64_t space = ringFrames_ - (w - read_.load(std::memory_order_acquire));
    int frames = int(std::min<int64_t>(bytes / sfb, space));
    int done = 0;
    while (done < frames) {
        int64_t pos = (w + done) % ringFrames_;
        int n = int(std::min<int64_t>(frames - done, ringFrames_ - pos));
        if (pack_.srcFloat) inexact_ += countInexact(pack_, src + size_t(done) * sfb, n);
        packFrames(pack_, src + size_t(done) * sfb, ring_.data() + size_t(pos) * frameBytes_, n, marker_);
        done += n;
    }
    written_.store(w + frames, std::memory_order_release);
    if (frames > 0) {
        std::lock_guard<std::mutex> l(m_);
        if (!running_) maybeStartLocked();
    }
    return frames * sfb;
}

void UsbDac::play() {
    std::lock_guard<std::mutex> l(m_);
    wantPlay_ = true;
    maybeStartLocked();
}

void UsbDac::pause() {
    std::unique_lock<std::mutex> l(m_);
    wantPlay_ = false;
    stopLocked(false);
}

void UsbDac::flush() {
    std::unique_lock<std::mutex> l(m_);
    bool want = wantPlay_;
    stopLocked(true);
    written_ = 0; read_ = 0; played_ = 0;
    acc_ = 0; phase_ = 0; marker_ = true;
    eos_ = false;
    wantPlay_ = want;
}

void UsbDac::endOfStream() {
    std::lock_guard<std::mutex> l(m_);
    eos_ = true;
    maybeStartLocked();
}

void UsbDac::clearEndOfStream() {
    std::lock_guard<std::mutex> l(m_);
    eos_ = false;
}

bool UsbDac::waitSpace(int frames, int timeoutMs) {
    std::unique_lock<std::mutex> l(m_);
    return cv_.wait_for(l, std::chrono::milliseconds(timeoutMs), [&] {
        return lost_ || ringFrames_ - (written_.load() - read_.load()) >= frames;
    }) && !lost_;
}

bool UsbDac::waitPlayed(int64_t frames, int timeoutMs) {
    std::unique_lock<std::mutex> l(m_);
    return cv_.wait_for(l, std::chrono::milliseconds(timeoutMs), [&] { return lost_ || played_.load() >= frames; }) && !lost_;
}

// ---- streaming ----

void UsbDac::maybeStartLocked() {
    if (!wantPlay_ || running_ || stopping_ || !alt_ || lost_) return;
    int64_t prime = std::min<int64_t>(ringFrames_ / 2, int64_t(packetsPerXfer_) * kTransfers * ((rate_ << intervalLog2_) / unitsPerSec_));
    int64_t avail = written_.load() - read_.load();
    if (avail >= prime || (eos_ && avail > 0)) startLocked();
}

void UsbDac::startLocked() {
    running_ = true;
    for (auto* x : fbx_) {
        int r = libusb_submit_transfer(x->t);
        if (r == 0) inflight_++;
        else { LOGW("failed to submit feedback transfer: %s", libusb_error_name(r)); if (r == LIBUSB_ERROR_NO_DEVICE) { markLost("submit"); return; } }
    }
    for (auto* x : data_) {
        fill(*x);
        int r = libusb_submit_transfer(x->t);
        if (r == 0) { inflight_++; dataInflight_++; }
        else {
            read_ -= x->real; x->real = 0;
            LOGW("failed to submit iso transfer: %s", libusb_error_name(r));
            if (r == LIBUSB_ERROR_NO_DEVICE) { markLost("submit"); break; }
        }
    }
}

// Called with m_ held. cancel: drop what is in flight (flush, teardown); otherwise let it play out (pause).
void UsbDac::stopLocked(bool cancel) {
    if (!running_ && inflight_ == 0) return;
    stopping_ = true;
    running_ = false;
    std::vector<libusb_transfer*> toCancel;
    for (auto* x : fbx_) toCancel.push_back(x->t);
    if (cancel) {
        // Newest first: what the bus is still taking stays in order, the queue behind it goes away before it starts.
        std::vector<Xfer*> d(data_);
        std::sort(d.begin(), d.end(), [](Xfer* a, Xfer* b) { return a->seq > b->seq; });
        for (auto* x : d) toCancel.push_back(x->t);
    }
    // Cancel outside our lock: completions need it.
    std::unique_lock<std::mutex> l(m_, std::adopt_lock);
    l.unlock();
    for (auto* t : toCancel) libusb_cancel_transfer(t);
    l.lock();
    if (!cv_.wait_for(l, std::chrono::seconds(2), [&] { return inflight_ == 0; })) {
        LOGW("transfers still in flight after 2 s, cancelling");
        l.unlock();
        for (auto* x : data_) libusb_cancel_transfer(x->t);
        l.lock();
        cv_.wait(l, [&] { return inflight_ == 0; });
    }
    l.release();
    stopping_ = false;
}

uint32_t UsbDac::nextPacketFrames() {
    uint32_t f = fb_.load(std::memory_order_relaxed);
    uint32_t n;
    if (f) {
        phase_ = (phase_ & 0xffff) + (f << intervalLog2_);
        n = phase_ >> 16;
    } else {
        acc_ += uint64_t(rate_) << intervalLog2_;
        n = uint32_t(acc_ / unitsPerSec_);
        acc_ -= uint64_t(n) * unitsPerSec_;
    }
    return std::min(n, maxFrames_);
}

// Fills one data transfer with the next packets. Called with m_ held (start, or the completion callback).
void UsbDac::fill(Xfer& x) {
    libusb_transfer* t = x.t;
    uint8_t* p = x.buf.data();
    int64_t r = read_.load(std::memory_order_relaxed);
    int64_t avail = written_.load(std::memory_order_acquire) - r;
    int real = 0, xruns = 0, wire = 0;
    size_t total = 0;
    for (int i = 0; i < packetsPerXfer_; i++) {
        int frames = int(nextPacketFrames());
        int take = int(std::min<int64_t>(frames, avail));
        int done = 0;
        while (done < take) {
            int64_t pos = (r + done) % ringFrames_;
            int n = int(std::min<int64_t>(take - done, ringFrames_ - pos));
            std::memcpy(p + size_t(done) * frameBytes_, ring_.data() + size_t(pos) * frameBytes_, size_t(n) * frameBytes_);
            done += n;
        }
        if (take < frames) {
            silenceFrames(pack_, p + size_t(take) * frameBytes_, frames - take, silenceMarker_);
            if (!eos_) xruns++;
        }
        r += take; avail -= take; real += take; wire += frames;
        t->iso_packet_desc[i].length = unsigned(frames * frameBytes_);
        p += size_t(frames) * frameBytes_;
        total += size_t(frames) * frameBytes_;
    }
    t->length = int(total);
    read_.store(r, std::memory_order_release);
    x.real = real;
    x.seq = ++seq_;
    std::lock_guard<std::mutex> s(statsM_);
    stats_.packets += packetsPerXfer_;
    stats_.framesSent += real;
    stats_.framesWire += wire;
    stats_.xrunPackets += xruns;
}

void UsbDac::dataCb(libusb_transfer* t) { static_cast<Xfer*>(t->user_data)->dac->onData(t); }
void UsbDac::fbCb(libusb_transfer* t) { static_cast<Xfer*>(t->user_data)->dac->onFeedback(t); }

void UsbDac::onData(libusb_transfer* t) {
    Xfer& x = *static_cast<Xfer*>(t->user_data);
    std::unique_lock<std::mutex> l(m_);
    if (t->status == LIBUSB_TRANSFER_COMPLETED) {
        played_.fetch_add(x.real);
        int bad = 0;
        for (int i = 0; i < t->num_iso_packets; i++) bad += t->iso_packet_desc[i].status != LIBUSB_TRANSFER_COMPLETED;
        if (bad) { std::lock_guard<std::mutex> s(statsM_); stats_.isoErrors += bad; }
    } else if (t->status == LIBUSB_TRANSFER_NO_DEVICE) {
        markLost("transfer: no device");
    } else if (t->status != LIBUSB_TRANSFER_CANCELLED) {
        std::lock_guard<std::mutex> s(statsM_);
        stats_.isoErrors += t->num_iso_packets;
    }
    x.real = 0;
    if (running_ && !stopping_ && !lost_) {
        if (dataInflight_ == 1) { std::lock_guard<std::mutex> s(statsM_); stats_.starved++; }
        fill(x);
        int r = libusb_submit_transfer(t);
        if (r == 0) { cv_.notify_all(); return; }
        read_ -= x.real; x.real = 0;
        LOGW("failed to submit iso transfer: %s", libusb_error_name(r));
        if (r == LIBUSB_ERROR_NO_DEVICE) markLost("resubmit");
    }
    inflight_--; dataInflight_--;
    cv_.notify_all();
}

void UsbDac::onFeedback(libusb_transfer* t) {
    if (t->status == LIBUSB_TRANSFER_COMPLETED && t->iso_packet_desc[0].status == LIBUSB_TRANSFER_COMPLETED) {
        unsigned len = t->iso_packet_desc[0].actual_length;
        const uint8_t* b = static_cast<Xfer*>(t->user_data)->buf.data();
        if (len >= 3) {
            uint32_t f = uint32_t(b[0] | (b[1] << 8) | (b[2] << 16)) | (len >= 4 ? uint32_t(b[3]) << 24 : 0u);
            // Same normalisation as Linux snd-usb-audio: find the power of two that brings the value
            // next to the nominal rate once (10.14 vs 16.16, per frame vs per packet), then keep it.
            if (!fbShiftKnown_ && f) {
                int shift = 0;
                uint64_t g = f;
                while (g < nominal_ - nominal_ / 4) { g <<= 1; shift++; }
                while (g > nominal_ + nominal_ / 2) { g >>= 1; shift--; }
                fbShift_ = shift; fbShiftKnown_ = true;
            }
            uint64_t g = fbShift_ >= 0 ? uint64_t(f) << fbShift_ : uint64_t(f) >> -fbShift_;
            if (g >= nominal_ - nominal_ / 8 && g <= nominal_ + nominal_ / 8) {
                fb_.store(uint32_t(g), std::memory_order_relaxed);
                std::lock_guard<std::mutex> s(statsM_);
                stats_.fbUpdates++; stats_.fbValue = uint32_t(g); stats_.fbShift = fbShift_;
            }
        }
    } else if (t->status == LIBUSB_TRANSFER_NO_DEVICE) {
        std::lock_guard<std::mutex> l(m_);
        markLost("feedback: no device");
    }
    std::lock_guard<std::mutex> l(m_);
    if (running_ && !stopping_ && !lost_ && libusb_submit_transfer(t) == 0) return;
    inflight_--;
    cv_.notify_all();
}

// Called with m_ held, on the event thread or a submitting thread.
void UsbDac::markLost(const char* why) {
    if (lost_.exchange(true)) return;
    LOGW("quit usb_output_thread due to device lost (%s)", why);
    running_ = false;
    cv_.notify_all();
    if (lostCb_) {
        auto cb = lostCb_;
        cb();
    }
}

// ---- volume ----

void UsbDac::probeVolume() {
    LOGI("initializing volume/mute controls");
    const AltSetting& a = fn_.alts.front();
    const FeatureUnit* fu = fn_.unitFor(a.terminalLink);
    if (!fu) { LOGI("no feature unit on the playback path: fixed volume"); return; }
    LOGI("found a %sfeature unit connected to our input terminal", fn_.uac == 2 ? "UAC2 " : "");
    std::vector<uint8_t> chans;
    if (fu->hasVolume(0, fn_.uac)) chans.push_back(0);
    else for (size_t c = 1; c < fu->controls.size(); c++) if (fu->hasVolume(int(c), fn_.uac)) chans.push_back(uint8_t(c));
    if (fu->hasMute(0, fn_.uac)) muteUnit_ = fu->id;
    if (chans.empty()) return;
    uint16_t idx = uint16_t(fu->id << 8 | fn_.ctrlIface);
    uint16_t val = uint16_t(FU_VOLUME << 8 | chans[0]);
    int16_t mn = 0, mx = 0, rs = 1;
    if (fn_.uac == 2) {
        uint8_t b[2 + 6 * 8] = {};
        int r = control(RT_IF_IN, UAC2_RANGE, val, idx, b, 8);
        if (r < 8) { LOGW("failed to get volume range info: %s", r < 0 ? libusb_error_name(r) : "short"); return; }
        mn = int16_t(b[2] | (b[3] << 8)); mx = int16_t(b[4] | (b[5] << 8)); rs = int16_t(b[6] | (b[7] << 8));
        LOGI("got volume range min=%d max=%d step=%d", mn, mx, rs);
    } else {
        uint8_t b[2];
        if (control(RT_IF_IN, UAC1_GET_MIN, val, idx, b, 2) != 2) { LOGW("failed to get volume min"); return; }
        mn = int16_t(b[0] | (b[1] << 8));
        if (control(RT_IF_IN, UAC1_GET_MAX, val, idx, b, 2) != 2) { LOGW("failed to get volume max"); return; }
        mx = int16_t(b[0] | (b[1] << 8));
        if (control(RT_IF_IN, UAC1_GET_RES, val, idx, b, 2) == 2) rs = int16_t(b[0] | (b[1] << 8));
        LOGI("got volume info min=%d max=%d res=%d", mn, mx, rs);
    }
    if (mx <= mn) return;
    volUnit_ = fu->id; volChannels_ = chans;
    volMin_ = mn; volMax_ = mx; volRes_ = rs > 0 ? rs : 1;
}

bool UsbDac::setVolumeRaw(int16_t v) {
    if (!volUnit_ || lost_) return false;
    v = std::clamp(v, volMin_, volMax_);
    uint8_t b[2] = {uint8_t(v), uint8_t(uint16_t(v) >> 8)};
    bool ok = true;
    for (uint8_t c : volChannels_)
        ok &= control(RT_IF_OUT, fn_.uac == 2 ? UAC2_CUR : UAC1_SET_CUR, uint16_t(FU_VOLUME << 8 | c), uint16_t(volUnit_ << 8 | fn_.ctrlIface), b, 2) == 2;
    return ok;
}

bool UsbDac::getVolumeRaw(int16_t& v) {
    if (!volUnit_ || lost_) return false;
    uint8_t b[2];
    int r = control(RT_IF_IN, fn_.uac == 2 ? UAC2_CUR : UAC1_GET_CUR, uint16_t(FU_VOLUME << 8 | volChannels_[0]), uint16_t(volUnit_ << 8 | fn_.ctrlIface), b, 2);
    if (r != 2) return false;
    v = int16_t(b[0] | (b[1] << 8));
    return true;
}

bool UsbDac::setVolumeLevel(float level) {
    if (!volUnit_) return false;
    level = std::clamp(level, 0.0f, 1.0f);
    double v = volMin_ + double(level) * (volMax_ - volMin_);
    int32_t steps = int32_t(std::lround((v - volMin_) / volRes_));
    return setVolumeRaw(int16_t(std::clamp<int32_t>(volMin_ + steps * volRes_, volMin_, volMax_)));
}

float UsbDac::volumeLevel() {
    int16_t v;
    if (!getVolumeRaw(v)) return -1;
    return float(v - volMin_) / float(volMax_ - volMin_);
}

bool UsbDac::setMute(bool on) {
    if (!muteUnit_ || lost_) return false;
    uint8_t b = on ? 1 : 0;
    return control(RT_IF_OUT, fn_.uac == 2 ? UAC2_CUR : UAC1_SET_CUR, FU_MUTE << 8, uint16_t(muteUnit_ << 8 | fn_.ctrlIface), &b, 1) == 1;
}

Stats UsbDac::stats() const {
    std::lock_guard<std::mutex> s(statsM_);
    Stats r = stats_;
    r.inexact = inexact_.load();
    return r;
}

// ---- description ----

std::string UsbDac::infoJson() const {
    auto esc = [](const std::string& s) {
        std::string o;
        for (char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; o += c; }
            else if (uint8_t(c) < 0x20) o += ' ';
            else o += c;
        }
        return o;
    };
    std::string j = "{";
    char b[160];
    std::snprintf(b, sizeof b, "\"vid\":%u,\"pid\":%u,\"uac\":%d,\"highSpeed\":%s,", vid, pid, fn_.uac, highSpeed ? "true" : "false");
    j += b;
    j += "\"manufacturer\":\"" + esc(manufacturer) + "\",\"product\":\"" + esc(product) + "\",\"serial\":\"" + esc(serial) + "\",";
    std::snprintf(b, sizeof b, "\"volume\":%s,\"mute\":%s,\"volMin\":%d,\"volMax\":%d,\"volRes\":%d,\"alts\":[",
                  volUnit_ ? "true" : "false", muteUnit_ ? "true" : "false", volMin_, volMax_, volRes_);
    j += b;
    bool first = true;
    for (auto& a : fn_.alts) {
        if (!first) j += ",";
        first = false;
        std::snprintf(b, sizeof b, "{\"iface\":%u,\"alt\":%u,\"channels\":%u,\"bits\":%u,\"subslot\":%u,\"pcm\":%s,\"raw\":%s,\"sync\":%u,\"rates\":[",
                      a.iface, a.alt, a.channels, a.bits, a.subslot, a.isPcm() ? "true" : "false", a.isRaw() ? "true" : "false", a.sync);
        j += b;
        bool f2 = true;
        for (uint32_t r : playableRates(a)) { if (!f2) j += ","; f2 = false; j += std::to_string(r); }
        j += "]}";
    }
    j += "]}";
    return j;
}

}  // namespace usbdac
