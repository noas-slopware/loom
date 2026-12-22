// Sample packing for the USB wire (docs/arc-usb.md "Formats"). Pure code, unit tested.
//
// Integer PCM is never altered: a sample of [srcBytes] goes into a [slot]-byte subslot left-justified
// (zeros below), which is the same value for the DAC. Float input (MediaCodec's float output when the
// USB route is on) is turned back into the source's integer samples: Android's FLAC decoder makes the
// float as int << (32 - bits) / 2^31, exact for bits <= 24, so lrint(f * 2^(bits-1)) restores it.
// DSD goes out as DoP v1.0 (marker 0x05/0xFA alternating per frame) or the initial dCS method
// (constant marker 0xAA), the two strategies ARC offers for its USB driver (RAAT__pack_dop_samples,
// RAAT__pack_dcs_samples in libplaybackengine_wrappers.so).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace usbdac {

enum Mode : int { MODE_PCM = 0, MODE_DOP = 1, MODE_DCS = 2 };

struct PackFormat {
    int channels = 2;
    int srcBytes = 2;      // 2, 3, 4 (int) or 4 (float); DSD: 2 bytes per channel per frame
    bool srcFloat = false;
    int srcBits = 16;      // integer bit depth the float stands for (float input only)
    int slot = 2;          // wire subslot bytes
    Mode mode = MODE_PCM;
    int srcFrameBytes() const { return mode == MODE_PCM ? channels * srcBytes : channels * 2; }
    int dstFrameBytes() const { return channels * slot; }
};

// Writes one little-endian [bits]-bit integer left-justified into a [slot]-byte subslot.
inline void putSlot(uint8_t* dst, int32_t v, int bits, int slot) {
    uint32_t u = uint32_t(v) << (slot * 8 - bits);
    for (int b = 0; b < slot; b++) dst[b] = uint8_t(u >> (8 * b));
}

inline int32_t floatToInt(float f, int bits) {
    const double scale = double(1u << (bits - 1));
    double v = std::nearbyint(double(f) * scale);
    if (v > scale - 1) v = scale - 1;
    if (v < -scale) v = -scale;
    return int32_t(v);
}

// Float samples that are not an exact [srcBits]-bit integer (then the stream is not bit-perfect).
inline int64_t countInexact(const PackFormat& f, const uint8_t* src, int frames) {
    const double scale = double(1u << (f.srcBits - 1));
    int64_t n = 0;
    for (int i = 0; i < frames * f.channels; i++) {
        float v; std::memcpy(&v, src + size_t(i) * 4, 4);
        double x = double(v) * scale;
        n += x != std::nearbyint(x) || x > scale - 1 || x < -scale;   // fractional, or clipped
    }
    return n;
}

// Converts [frames] frames from [src] (source layout) to [dst] (wire layout). [marker] carries the
// DoP marker phase across calls (true = next frame is 0x05).
inline void packFrames(const PackFormat& f, const uint8_t* src, uint8_t* dst, int frames, bool& marker) {
    const int ch = f.channels;
    if (f.mode == MODE_PCM && !f.srcFloat) {
        if (f.srcBytes == f.slot) { std::memcpy(dst, src, size_t(frames) * ch * f.slot); return; }
        const int pad = f.slot - f.srcBytes;
        for (int i = 0; i < frames * ch; i++) {
            std::memset(dst, 0, size_t(pad));
            std::memcpy(dst + pad, src, size_t(f.srcBytes));
            src += f.srcBytes; dst += f.slot;
        }
        return;
    }
    if (f.mode == MODE_PCM) {
        for (int i = 0; i < frames * ch; i++) {
            float v; std::memcpy(&v, src, 4);
            putSlot(dst, floatToInt(v, f.srcBits), f.srcBits, f.slot);
            src += 4; dst += f.slot;
        }
        return;
    }
    // DSD source frame, as ARC lays it out: two bytes per channel, channels interleaved byte by byte, oldest
    // byte first ([L0 R0 L1 R1] for stereo). Each 24-bit word is marker | older byte | newer byte.
    for (int i = 0; i < frames; i++) {
        uint8_t m = f.mode == MODE_DCS ? 0xAA : (marker ? 0x05 : 0xFA);
        for (int c = 0; c < ch; c++) {
            int32_t s = (int32_t(m) << 16) | (int32_t(src[c]) << 8) | int32_t(src[ch + c]);
            if (s & 0x800000) s -= 0x1000000;   // sign-extend the 24-bit word
            putSlot(dst + c * f.slot, s, 24, f.slot);
        }
        marker = !marker;
        src += 2 * ch; dst += ch * f.slot;
    }
}

// Silence on the wire: zero PCM, or the DSD idle pattern 0x69 inside DoP/dCS framing.
inline void silenceFrames(const PackFormat& f, uint8_t* dst, int frames, bool& marker) {
    if (f.mode == MODE_PCM) { std::memset(dst, 0, size_t(frames) * f.dstFrameBytes()); return; }
    uint8_t idle[16];
    std::memset(idle, 0x69, sizeof idle);
    for (int i = 0; i < frames; i++) {
        packFrames(f, idle, dst, 1, marker);
        dst += f.dstFrameBytes();
    }
}

}  // namespace usbdac
