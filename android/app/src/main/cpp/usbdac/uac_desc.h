// USB Audio Class 1.0 / 2.0 descriptor model and parser (docs/arc-usb.md).
// Pure code: no libusb, so it is unit tested on canned descriptor blobs.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace usbdac {

enum SyncType : uint8_t { SYNC_NONE = 0, SYNC_ASYNC = 1, SYNC_ADAPTIVE = 2, SYNC_SYNC = 3 };

// One playback (host -> device) streaming alternate setting with an isochronous OUT data endpoint.
struct AltSetting {
    uint8_t iface = 0, alt = 0;
    uint8_t terminalLink = 0;   // bTerminalLink: the USB streaming input terminal this alt feeds
    uint8_t formatType = 0;     // 1 = Type I
    uint32_t formats = 0;       // UAC2 bmFormats; UAC1: bit 0 set for wFormatTag PCM (0x0001)
    uint8_t channels = 0;
    uint8_t subslot = 0;        // bytes per sample on the wire
    uint8_t bits = 0;           // valid bits
    // UAC1 only: the rates are per alt setting (UAC2 rates come from the clock source).
    std::vector<uint32_t> rates;
    uint32_t rateMin = 0, rateMax = 0;
    bool continuous = false;
    bool freqControl = false;   // UAC1 CS endpoint: sampling frequency control present
    // Data endpoint.
    uint8_t ep = 0;
    uint16_t maxPacket = 0;     // bytes per (micro)frame, high-bandwidth multiplier applied
    uint8_t interval = 0;       // bInterval
    uint8_t sync = SYNC_NONE;
    uint8_t synchAddress = 0;   // UAC1 bSynchAddress
    bool implicitFeedback = false;
    // Explicit feedback endpoint (async), 0 when none.
    uint8_t fbEp = 0;
    uint16_t fbMaxPacket = 0;
    uint8_t fbInterval = 0;

    bool isPcm() const { return formatType == 1 && (formats & 1u); }
    // UAC2 Type I raw data (native DSD on DACs that expose it): reported, not used (ARC sends DSD as DoP).
    bool isRaw() const { return formatType == 1 && (formats & 0x80000000u); }
    bool supportsRateUac1(uint32_t rate) const;
};

struct Terminal {
    uint8_t id = 0;
    uint16_t type = 0;
    uint8_t source = 0;   // output terminal: bSourceID
    uint8_t clock = 0;    // UAC2 bCSourceID
    uint8_t channels = 0;
};

struct FeatureUnit {
    uint8_t id = 0, source = 0;
    std::vector<uint32_t> controls;   // [0] = master, [1..n] = channels; UAC1 bit0 mute bit1 volume, UAC2 2-bit pairs
    bool hasVolume(int ch, int uac) const;
    bool hasMute(int ch, int uac) const;
};

enum ClockKind : uint8_t { CLOCK_SOURCE = 0x0a, CLOCK_SELECTOR = 0x0b, CLOCK_MULTIPLIER = 0x0c };
struct ClockEntity {
    uint8_t id = 0;
    uint8_t kind = CLOCK_SOURCE;
    uint8_t attributes = 0, controls = 0;
    std::vector<uint8_t> sources;   // selector pins / multiplier source
};

struct AudioFunction {
    int uac = 0;                    // 1 or 2
    uint8_t ctrlIface = 0;
    uint16_t bcdADC = 0;
    std::vector<Terminal> inputs, outputs;
    std::vector<FeatureUnit> units;
    std::vector<ClockEntity> clocks;
    std::vector<AltSetting> alts;

    const Terminal* input(uint8_t id) const;
    const ClockEntity* clock(uint8_t id) const;
    // The feature unit fed by input terminal [terminal] (ARC: "a feature unit connected to our input terminal").
    const FeatureUnit* unitFor(uint8_t terminal) const;
};

// Parses a full configuration descriptor (as GET_DESCRIPTOR(CONFIGURATION) returns it).
// Picks the first audio function (UAC1 protocol 0x00 or UAC2 0x20) with a playback streaming interface.
bool parseConfig(const uint8_t* d, size_t n, AudioFunction& out, std::string& err);

// UAC2 RANGE (layout 3) answer of a clock source's sampling frequency control -> concrete rates.
std::vector<uint32_t> expandRateRanges(const uint8_t* d, size_t n);

// The standard rates tried inside continuous ranges.
extern const uint32_t kStdRates[];
extern const size_t kStdRateCount;

}  // namespace usbdac
