// libarcflac: Xiph's reference FLAC decoder (flac/, libFLAC 1.5.0, BSD) for codes.noa.arc.player.flac.FlacNative.
// docs/arc-protocol.md section 15a: FLAC is decoded here, never by the platform's MediaCodec decoder (Samsung's gives
// corrupted float PCM).
//
// Media3's extractors (FLAC, Ogg, Matroska, MP4) hand over one FLAC frame per sample and the STREAMINFO block in the
// format. The decoder gets a synthetic stream: "fLaC" + that STREAMINFO (as the last metadata block), then each sample
// through the read callback. PCM comes out interleaved little-endian at the container of the stream's depth: 16 bit
// (4 to 16-bit sources), packed 24 bit (17 to 24) or 32 bit (25 to 32), left-justified (a 20-bit sample fills the top
// 20 bits of its 24, as Apple's ALAC decoder and `flac -d` to WAV do), so full scale stays full scale.
#include <jni.h>
#include <new>
#include <stdint.h>
#include <string.h>
#include <vector>
#include "FLAC/stream_decoder.h"

namespace {
constexpr int kStreamInfoSize = 34;

struct Ctx {
    FLAC__StreamDecoder* dec = nullptr;
    const uint8_t* in = nullptr;
    size_t inLen = 0;
    size_t inPos = 0;
    std::vector<uint8_t> out;
    uint32_t channels = 0;
    uint32_t bits = 0;
    uint32_t bytes = 0;   // container bytes per sample
    bool badFrame = false;

    ~Ctx() { if (dec != nullptr) FLAC__stream_decoder_delete(dec); }
};

uint32_t containerBytes(uint32_t bits) { return bits <= 16 ? 2 : bits <= 24 ? 3 : 4; }

FLAC__StreamDecoderReadStatus onRead(const FLAC__StreamDecoder*, FLAC__byte buffer[], size_t* bytes, void* data) {
    Ctx* c = static_cast<Ctx*>(data);
    size_t n = c->inLen - c->inPos;
    if (n == 0) { *bytes = 0; return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM; }
    if (n > *bytes) n = *bytes;
    memcpy(buffer, c->in + c->inPos, n);
    c->inPos += n;
    *bytes = n;
    return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
}

FLAC__StreamDecoderWriteStatus onWrite(const FLAC__StreamDecoder*, const FLAC__Frame* frame, const FLAC__int32* const buffer[], void* data) {
    Ctx* c = static_cast<Ctx*>(data);
    const uint32_t ch = frame->header.channels, bps = frame->header.bits_per_sample, n = frame->header.blocksize;
    // The output format is the STREAMINFO's: a frame that does not fit it is an error, not something to resample.
    if (ch != c->channels || bps == 0 || bps > c->bytes * 8) { c->badFrame = true; return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT; }
    const uint32_t shift = c->bytes * 8 - bps;
    size_t at = c->out.size();
    c->out.resize(at + static_cast<size_t>(n) * ch * c->bytes);
    uint8_t* p = c->out.data() + at;
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t k = 0; k < ch; k++) {
            const uint32_t v = static_cast<uint32_t>(buffer[k][i]) << shift;
            switch (c->bytes) {
                case 2: p[0] = static_cast<uint8_t>(v); p[1] = static_cast<uint8_t>(v >> 8); break;
                case 3: p[0] = static_cast<uint8_t>(v); p[1] = static_cast<uint8_t>(v >> 8); p[2] = static_cast<uint8_t>(v >> 16); break;
                default: p[0] = static_cast<uint8_t>(v); p[1] = static_cast<uint8_t>(v >> 8); p[2] = static_cast<uint8_t>(v >> 16); p[3] = static_cast<uint8_t>(v >> 24); break;
            }
            p += c->bytes;
        }
    }
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

void onMetadata(const FLAC__StreamDecoder*, const FLAC__StreamMetadata*, void*) {}

// Lost sync or a bad CRC: libFLAC skips that frame and looks for the next one; nothing is written for it.
void onError(const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) {}
}  // namespace

extern "C" {

// [streamInfo]: the 34-byte STREAMINFO block body. Returns a handle, or 0 when libFLAC does not accept it.
JNIEXPORT jlong JNICALL Java_codes_noa_arc_player_flac_FlacNative_nInit(JNIEnv* env, jclass, jbyteArray streamInfo) {
    if (env->GetArrayLength(streamInfo) != kStreamInfoSize) return 0;
    uint8_t head[8 + kStreamInfoSize] = {'f', 'L', 'a', 'C', 0x80, 0, 0, kStreamInfoSize};   // last block, STREAMINFO, 34 bytes
    env->GetByteArrayRegion(streamInfo, 0, kStreamInfoSize, reinterpret_cast<jbyte*>(head + 8));
    Ctx* c = new (std::nothrow) Ctx();
    if (c == nullptr) return 0;
    c->channels = ((head[8 + 12] >> 1) & 0x07) + 1;
    c->bits = (((head[8 + 12] & 0x01) << 4) | (head[8 + 13] >> 4)) + 1;
    c->bytes = containerBytes(c->bits);
    c->dec = FLAC__stream_decoder_new();
    if (c->dec == nullptr || c->bits < 4 ||
        FLAC__stream_decoder_init_stream(c->dec, onRead, nullptr, nullptr, nullptr, nullptr, onWrite, onMetadata, onError, c) != FLAC__STREAM_DECODER_INIT_STATUS_OK) {
        delete c;
        return 0;
    }
    c->in = head; c->inLen = sizeof(head); c->inPos = 0;
    bool ok = FLAC__stream_decoder_process_until_end_of_metadata(c->dec) &&
        FLAC__stream_decoder_get_state(c->dec) == FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC && FLAC__stream_decoder_flush(c->dec);
    c->in = nullptr; c->inLen = 0; c->inPos = 0;
    if (!ok) { delete c; return 0; }
    return reinterpret_cast<jlong>(c);
}

// Decodes every frame in [size] bytes of the direct buffer [in] from [offset]. Returns the PCM bytes ready for nTake
// (0: nothing decodable in it), or -1 when a frame does not match the STREAMINFO, -2 on a bad buffer, -3 when libFLAC
// failed for good.
JNIEXPORT jint JNICALL Java_codes_noa_arc_player_flac_FlacNative_nDecode(JNIEnv* env, jclass, jlong h, jobject in, jint offset, jint size) {
    Ctx* c = reinterpret_cast<Ctx*>(h);
    auto* src = static_cast<const uint8_t*>(env->GetDirectBufferAddress(in));
    if (src == nullptr || offset < 0 || size < 0 || static_cast<jlong>(offset) + size > env->GetDirectBufferCapacity(in)) return -2;
    c->out.clear();
    c->badFrame = false;
    c->in = src + offset; c->inLen = static_cast<size_t>(size); c->inPos = 0;
    jint result = 0;
    // One sample is one frame; a container that packs more is decoded through. The read callback runs dry at the end
    // of the sample (END_OF_STREAM), and the flush below makes the decoder search for the next frame sync again.
    for (;;) {
        if (!FLAC__stream_decoder_process_single(c->dec)) { result = c->badFrame ? -1 : -3; break; }
        FLAC__StreamDecoderState st = FLAC__stream_decoder_get_state(c->dec);
        if (st == FLAC__STREAM_DECODER_END_OF_STREAM) break;
        if (st != FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC && st != FLAC__STREAM_DECODER_READ_FRAME) { result = -3; break; }
    }
    c->in = nullptr; c->inLen = 0; c->inPos = 0;
    // Back to "search for a frame sync" with an empty bit reader. Every sample starts on a frame, so nothing carries over;
    // this also keeps libFLAC 1.5's missing-frame check from padding silence across a seek or a segment join.
    if (!FLAC__stream_decoder_flush(c->dec)) return -3;
    if (result < 0) return result;
    if (c->out.size() > 0x7fffffff) return -1;
    return static_cast<jint>(c->out.size());
}

// Copies the PCM of the last nDecode into the direct buffer [out]. Returns the bytes copied, or -2.
JNIEXPORT jint JNICALL Java_codes_noa_arc_player_flac_FlacNative_nTake(JNIEnv* env, jclass, jlong h, jobject out, jint capacity) {
    Ctx* c = reinterpret_cast<Ctx*>(h);
    auto* dst = static_cast<uint8_t*>(env->GetDirectBufferAddress(out));
    if (dst == nullptr || capacity < 0 || static_cast<size_t>(capacity) < c->out.size()) return -2;
    memcpy(dst, c->out.data(), c->out.size());
    return static_cast<jint>(c->out.size());
}

// After a seek: nothing of the old position is kept.
JNIEXPORT void JNICALL Java_codes_noa_arc_player_flac_FlacNative_nFlush(JNIEnv*, jclass, jlong h) {
    Ctx* c = reinterpret_cast<Ctx*>(h);
    FLAC__stream_decoder_flush(c->dec);
    c->out.clear();
}

JNIEXPORT void JNICALL Java_codes_noa_arc_player_flac_FlacNative_nRelease(JNIEnv*, jclass, jlong h) {
    delete reinterpret_cast<Ctx*>(h);
}

}  // extern "C"
