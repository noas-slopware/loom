#include "AppleAlac.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmultichar"   // Apple's four-char codes ('alac')
#include "ALACBitUtilities.h"
#include "ALACDecoder.h"
#pragma GCC diagnostic pop

#include <algorithm>
#include <cstring>

namespace arc::player {

namespace {
constexpr size_t kPadding = 64;
}

AppleAlac::AppleAlac() = default;
AppleAlac::~AppleAlac() = default;

bool AppleAlac::init(const uint8_t *cookie, size_t size)
{
    // ALACDecoder::Init looks at bytes 4..7 for the atom names before checking the size.
    if (!cookie || size < 24) {
        m_error = "no ALAC magic cookie";
        return false;
    }
    std::vector<uint8_t> c(cookie, cookie + size);
    c.resize(std::max<size_t>(size, 64), 0);
    m_dec = std::make_unique<ALACDecoder>();
    if (m_dec->Init(c.data(), uint32_t(size)) != 0 || m_dec->mConfig.frameLength == 0) {
        m_error = "the ALAC magic cookie does not parse";
        m_dec.reset();
        return false;
    }
    const auto &cfg = m_dec->mConfig;
    m_rate = int(cfg.sampleRate);
    m_channels = cfg.numChannels;
    m_bits = cfg.bitDepth;
    m_frameLength = cfg.frameLength;
    if (m_channels < 1 || m_channels > 2) {
        m_error = "ALAC with " + std::to_string(m_channels) + " channels";
        m_dec.reset();
        return false;
    }
    if (m_bits != 16 && m_bits != 20 && m_bits != 24 && m_bits != 32) {
        m_error = "ALAC with " + std::to_string(m_bits) + "-bit samples";
        m_dec.reset();
        return false;
    }
    const size_t bytes = m_bits == 16 ? 2 : m_bits == 32 ? 4 : 3;
    m_out.assign(size_t(m_frameLength) * size_t(m_channels) * bytes, 0);
    return true;
}

bool AppleAlac::decode(const uint8_t *data, size_t size)
{
    m_frames = 0;
    if (!m_dec || !data || size == 0)
        return false;
    m_in.assign(data, data + size);
    m_in.resize(size + kPadding, 0);
    BitBuffer bits;
    BitBufferInit(&bits, m_in.data(), uint32_t(size));
    uint32_t got = 0;
    if (m_dec->Decode(&bits, m_out.data(), m_frameLength, uint32_t(m_channels), &got) != 0)
        return false;
    m_frames = std::min(got, m_frameLength);
    return true;
}

void AppleAlac::toFloat(uint32_t from, uint32_t count, std::vector<float> &out) const
{
    const size_t ch = size_t(m_channels);
    out.resize(size_t(count) * ch);
    for (size_t i = 0; i < size_t(count) * ch; ++i) {
        const size_t k = size_t(from) * ch + i;
        // FFmpeg's ALAC decoder gives s16 for 16-bit and s32 left-aligned (<< (32 - bits)) above; Decoder.cpp's
        // toFloat turns those into float exactly like this.
        if (m_bits == 16) {
            int16_t v;
            std::memcpy(&v, &m_out[k * 2], 2);
            out[i] = float(v) / 32768.0f;
        } else if (m_bits == 32) {
            int32_t v;
            std::memcpy(&v, &m_out[k * 4], 4);
            out[i] = float(double(v) / 2147483648.0);
        } else {
            // packed little-endian 24-bit; Apple left-aligns 20-bit sources in it already
            const uint8_t *p = &m_out[k * 3];
            const int32_t v = int32_t(uint32_t(p[0]) << 8 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 24);   // << 8
            out[i] = float(double(v) / 2147483648.0);
        }
    }
}

} // namespace arc::player
