// ALAC with Apple's reference decoder (third_party/alac), as Roon ARC decodes it (docs/arc-protocol.md 15). FFmpeg
// still demuxes the MP4; each ALAC packet (one MP4 sample) goes to Apple's ALACDecoder, which stops once every
// channel of a frame is decoded, where FFmpeg's decoder rejects frames Apple's encoder ends with stray bits.
//
// The PCM comes out the way FFmpeg's ALAC decoder hands it over (16-bit as s16, deeper sources left-aligned in s32)
// and is turned into float with the same arithmetic, so a file both decoders read gives bit-identical floats.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class ALACDecoder;

namespace arc::player {

class AppleAlac {
public:
    AppleAlac();
    ~AppleAlac();
    AppleAlac(const AppleAlac &) = delete;
    AppleAlac &operator=(const AppleAlac &) = delete;

    // The magic cookie: FFmpeg's extradata (the 'alac' atom), with or without a 'frma' atom, or a bare
    // ALACSpecificConfig. False (with error()) when it is not one, or for more than two channels (the Roon Core
    // transcodes those to stereo FLAC before they reach a client, docs/arc-protocol.md 6.4).
    bool init(const uint8_t *cookie, size_t size);
    const std::string &error() const { return m_error; }
    int sampleRate() const { return m_rate; }
    int channels() const { return m_channels; }
    int bitDepth() const { return m_bits; }

    // One packet: false when it does not decode. frames() then holds what it gave.
    bool decode(const uint8_t *data, size_t size);
    uint32_t frames() const { return m_frames; }
    // Frames [from, from + count) of the last packet, interleaved float.
    void toFloat(uint32_t from, uint32_t count, std::vector<float> &out) const;
    // The same as the file's own integers, left-aligned in 32 bits.
    void toInt(uint32_t from, uint32_t count, std::vector<int32_t> &out) const;

private:
    std::unique_ptr<ALACDecoder> m_dec;
    std::vector<uint8_t> m_in;    // the packet with zero padding (the bit reader looks past its end)
    std::vector<uint8_t> m_out;   // Apple's output: s16, packed 24-bit (20- and 24-bit sources) or s32, interleaved
    uint32_t m_frames = 0;
    uint32_t m_frameLength = 0;
    int m_rate = 0, m_channels = 0, m_bits = 0;
    std::string m_error;
};

} // namespace arc::player
