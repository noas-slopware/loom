#include "uac_desc.h"

#include <algorithm>

namespace usbdac {

const uint32_t kStdRates[] = {8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000,
                              176400, 192000, 352800, 384000, 705600, 768000};
const size_t kStdRateCount = sizeof(kStdRates) / sizeof(kStdRates[0]);

namespace {
constexpr uint8_t DT_INTERFACE = 0x04, DT_ENDPOINT = 0x05, DT_CS_INTERFACE = 0x24, DT_CS_ENDPOINT = 0x25;
constexpr uint8_t AUDIO = 0x01, AC = 0x01, AS = 0x02;
constexpr uint8_t PROTO_UAC1 = 0x00, PROTO_UAC2 = 0x20;
// Audio control subtypes (both versions).
constexpr uint8_t AC_HEADER = 0x01, AC_INPUT = 0x02, AC_OUTPUT = 0x03, AC_FEATURE = 0x06;
// Audio streaming subtypes.
constexpr uint8_t AS_GENERAL = 0x01, AS_FORMAT = 0x02;

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t le24(const uint8_t* p) { return uint32_t(p[0] | (p[1] << 8) | (p[2] << 16)); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0] | (p[1] << 8) | (p[2] << 16)) | (uint32_t(p[3]) << 24); }
}  // namespace

bool AltSetting::supportsRateUac1(uint32_t rate) const {
    if (continuous) return rate >= rateMin && rate <= rateMax;
    return std::find(rates.begin(), rates.end(), rate) != rates.end();
}

bool FeatureUnit::hasVolume(int ch, int uac) const {
    if (ch < 0 || size_t(ch) >= controls.size()) return false;
    return uac == 1 ? (controls[ch] & 0x2u) != 0 : ((controls[ch] >> 2) & 0x3u) == 0x3u;   // UAC2: host programmable
}

bool FeatureUnit::hasMute(int ch, int uac) const {
    if (ch < 0 || size_t(ch) >= controls.size()) return false;
    return uac == 1 ? (controls[ch] & 0x1u) != 0 : (controls[ch] & 0x3u) == 0x3u;
}

const Terminal* AudioFunction::input(uint8_t id) const {
    for (auto& t : inputs) if (t.id == id) return &t;
    return nullptr;
}

const ClockEntity* AudioFunction::clock(uint8_t id) const {
    for (auto& c : clocks) if (c.id == id) return &c;
    return nullptr;
}

const FeatureUnit* AudioFunction::unitFor(uint8_t terminal) const {
    for (auto& u : units) if (u.source == terminal) return &u;
    return nullptr;
}

bool parseConfig(const uint8_t* d, size_t n, AudioFunction& out, std::string& err) {
    out = AudioFunction{};
    if (n < 9 || d[1] != 0x02) { err = "not a configuration descriptor"; return false; }
    size_t total = std::min<size_t>(n, le16(d + 2));

    enum { NONE, CONTROL, STREAMING } cur = NONE;
    bool inFunction = false, done = false;
    int curIface = -1, curAlt = -1;
    AltSetting alt;           // streaming alt being collected
    bool altOpen = false;
    struct Ep { uint8_t addr, attrs, interval, synch; uint16_t size; };
    std::vector<Ep> altEps;

    auto closeAlt = [&]() {
        if (!altOpen) return;
        altOpen = false;
        // Data endpoint: the isochronous OUT endpoint; feedback: an isochronous IN endpoint (usage 1 or bSynchAddress).
        const Ep* data = nullptr;
        for (auto& e : altEps)
            if ((e.attrs & 0x3) == 1 && !(e.addr & 0x80)) { data = &e; break; }
        if (!data || alt.channels == 0 || alt.subslot == 0) { altEps.clear(); return; }
        alt.ep = data->addr;
        alt.maxPacket = data->size;
        alt.interval = data->interval;
        alt.sync = (data->attrs >> 2) & 0x3;
        alt.synchAddress = data->synch;
        for (auto& e : altEps) {
            if ((e.attrs & 0x3) != 1 || !(e.addr & 0x80)) continue;
            bool usageFb = ((e.attrs >> 4) & 0x3) == 1;
            if (usageFb || (alt.synchAddress && e.addr == alt.synchAddress)) {
                alt.fbEp = e.addr; alt.fbMaxPacket = e.size; alt.fbInterval = e.interval;
                break;
            }
        }
        alt.implicitFeedback = alt.sync == SYNC_ASYNC && alt.fbEp == 0;
        out.alts.push_back(alt);
        altEps.clear();
    };

    for (size_t p = 0; p + 2 <= total && !done;) {
        uint8_t len = d[p], type = d[p + 1];
        if (len < 2 || p + len > total) break;
        const uint8_t* x = d + p;
        if (type == DT_INTERFACE && len >= 9) {
            closeAlt();
            curIface = x[2]; curAlt = x[3];
            uint8_t cls = x[5], sub = x[6], proto = x[7];
            if (cls == AUDIO && sub == AC && (proto == PROTO_UAC1 || proto == PROTO_UAC2)) {
                if (inFunction && !out.alts.empty()) { done = true; break; }   // next audio function: stop
                if (!inFunction || out.ctrlIface != curIface) {
                    // A control interface without playback alts is not ours: start over with this one.
                    out = AudioFunction{};
                    out.uac = proto == PROTO_UAC2 ? 2 : 1;
                    out.ctrlIface = uint8_t(curIface);
                    inFunction = true;
                }
                cur = CONTROL;
            } else if (cls == AUDIO && sub == AS && inFunction) {
                cur = STREAMING;
                if (curAlt != 0) {
                    alt = AltSetting{};
                    alt.iface = uint8_t(curIface); alt.alt = uint8_t(curAlt);
                    altOpen = true;
                }
            } else {
                cur = NONE;
            }
        } else if (type == DT_CS_INTERFACE && len >= 3 && cur == CONTROL) {
            uint8_t st = x[2];
            if (st == AC_HEADER && len >= 5) {
                out.bcdADC = le16(x + 3);
            } else if (st == AC_INPUT) {
                Terminal t;
                if (out.uac == 2 && len >= 17) { t.id = x[3]; t.type = le16(x + 4); t.clock = x[7]; t.channels = x[8]; }
                else if (out.uac == 1 && len >= 12) { t.id = x[3]; t.type = le16(x + 4); t.channels = x[7]; }
                if (t.id) out.inputs.push_back(t);
            } else if (st == AC_OUTPUT) {
                Terminal t;
                if (out.uac == 2 && len >= 12) { t.id = x[3]; t.type = le16(x + 4); t.source = x[7]; t.clock = x[8]; }
                else if (out.uac == 1 && len >= 9) { t.id = x[3]; t.type = le16(x + 4); t.source = x[7]; }
                if (t.id) out.outputs.push_back(t);
            } else if (st == AC_FEATURE) {
                FeatureUnit u;
                if (out.uac == 2 && len >= 6) {
                    u.id = x[3]; u.source = x[4];
                    for (size_t i = 5; i + 4 <= size_t(len) - 1; i += 4) u.controls.push_back(le32(x + i));
                } else if (out.uac == 1 && len >= 7) {
                    u.id = x[3]; u.source = x[4];
                    uint8_t cs = x[5];
                    if (cs) for (size_t i = 6; i + cs <= size_t(len) - 1; i += cs)
                        u.controls.push_back(cs == 1 ? x[i] : le16(x + i));
                }
                if (u.id) out.units.push_back(u);
            } else if (out.uac == 2 && (st == CLOCK_SOURCE || st == CLOCK_SELECTOR || st == CLOCK_MULTIPLIER) && len >= 5) {
                ClockEntity c;
                c.id = x[3]; c.kind = st;
                if (st == CLOCK_SOURCE && len >= 8) { c.attributes = x[4]; c.controls = x[5]; }
                else if (st == CLOCK_SELECTOR) {
                    uint8_t pins = x[4];
                    for (uint8_t i = 0; i < pins && 5u + i < len; i++) c.sources.push_back(x[5 + i]);
                    if (5u + pins < len) c.controls = x[5 + pins];
                } else if (st == CLOCK_MULTIPLIER) {
                    c.sources.push_back(x[4]);
                    c.controls = len > 5 ? x[5] : 0;
                }
                out.clocks.push_back(c);
            }
        } else if (type == DT_CS_INTERFACE && len >= 3 && cur == STREAMING && altOpen) {
            uint8_t st = x[2];
            if (st == AS_GENERAL) {
                if (out.uac == 2 && len >= 16) {
                    alt.terminalLink = x[3]; alt.formatType = x[5]; alt.formats = le32(x + 6); alt.channels = x[10];
                } else if (out.uac == 1 && len >= 7) {
                    alt.terminalLink = x[3];
                    uint16_t tag = le16(x + 5);
                    alt.formats = tag == 0x0001 ? 1u : 0u;   // PCM; PCM8/IEEE float/others are not used
                }
            } else if (st == AS_FORMAT) {
                if (out.uac == 2 && len >= 6) {
                    alt.formatType = x[3]; alt.subslot = x[4]; alt.bits = x[5];
                } else if (out.uac == 1 && len >= 8) {
                    alt.formatType = x[3]; alt.channels = x[4]; alt.subslot = x[5]; alt.bits = x[6];
                    uint8_t nf = x[7];
                    if (nf == 0 && len >= 14) { alt.continuous = true; alt.rateMin = le24(x + 8); alt.rateMax = le24(x + 11); }
                    for (uint8_t i = 0; i < nf && 8u + 3u * i + 3u <= len; i++) alt.rates.push_back(le24(x + 8 + 3 * i));
                }
            }
        } else if (type == DT_ENDPOINT && len >= 7 && cur == STREAMING && altOpen) {
            altEps.push_back({x[2], x[3], x[6], uint8_t(len >= 9 ? x[8] : 0),
                              uint16_t((le16(x + 4) & 0x7ff) * (((le16(x + 4) >> 11) & 0x3) + 1))});
        } else if (type == DT_CS_ENDPOINT && len >= 4 && cur == STREAMING && altOpen && !altEps.empty()) {
            // EP_GENERAL of the data endpoint: UAC1 bit 0 = sampling frequency control.
            if (x[2] == 0x01 && out.uac == 1 && !(altEps.back().addr & 0x80)) alt.freqControl = (x[3] & 0x1) != 0;
        }
        p += len;
    }
    closeAlt();
    if (!inFunction) { err = "couldn't find an interface that supports USB Audio 1.0 or 2.0"; return false; }
    if (out.alts.empty()) { err = "no playback streaming interface"; return false; }
    return true;
}

std::vector<uint32_t> expandRateRanges(const uint8_t* d, size_t n) {
    std::vector<uint32_t> rates;
    if (n < 2) return rates;
    size_t count = le16(d);
    for (size_t i = 0; i < count && 2 + 12 * (i + 1) <= n; i++) {
        uint32_t lo = le32(d + 2 + 12 * i), hi = le32(d + 6 + 12 * i), res = le32(d + 10 + 12 * i);
        if (lo == hi) { rates.push_back(lo); continue; }
        for (size_t k = 0; k < kStdRateCount; k++) {
            uint32_t r = kStdRates[k];
            if (r >= lo && r <= hi && (res == 0 || (r - lo) % res == 0)) rates.push_back(r);
        }
    }
    std::sort(rates.begin(), rates.end());
    rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
    return rates;
}

}  // namespace usbdac
