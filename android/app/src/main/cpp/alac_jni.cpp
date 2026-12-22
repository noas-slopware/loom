// libarcalac: Apple's ALAC reference decoder (alac/, Apache-2.0) for codes.noa.arc.player.alac.AlacNative.
// docs/arc-protocol.md section 15: ARC decodes ALAC with this decoder; FFmpeg's fails on real files.
#include <jni.h>
#include <new>
#include <stdint.h>
#include <string.h>
#include <vector>
#include "alac/ALACBitUtilities.h"
#include "alac/ALACDecoder.h"

namespace {
struct Ctx {
    ALACDecoder dec;
    std::vector<uint8_t> in;   // a padded copy of each packet: the bit reader may look a few bytes past its end
};

uint32_t bytesPerSample(uint32_t bitDepth) { return bitDepth == 16 ? 2 : bitDepth == 32 ? 4 : 3; }
}  // namespace

extern "C" {

// Returns a handle, or 0 when the magic cookie (with or without its 'frma'/'alac' atom headers) is not valid ALAC.
JNIEXPORT jlong JNICALL Java_codes_noa_arc_player_alac_AlacNative_nInit(JNIEnv* env, jclass, jbyteArray cookie) {
    jsize n = env->GetArrayLength(cookie);
    std::vector<uint8_t> c(static_cast<size_t>(n));
    env->GetByteArrayRegion(cookie, 0, n, reinterpret_cast<jbyte*>(c.data()));
    Ctx* ctx = new (std::nothrow) Ctx();
    if (ctx == nullptr) return 0;
    if (ctx->dec.Init(c.data(), static_cast<uint32_t>(n)) != 0 || ctx->dec.mConfig.numChannels == 0 || ctx->dec.mConfig.frameLength == 0) {
        delete ctx;
        return 0;
    }
    return reinterpret_cast<jlong>(ctx);
}

// {frameLength, bitDepth, numChannels, sampleRate, maxFrameBytes}
JNIEXPORT jintArray JNICALL Java_codes_noa_arc_player_alac_AlacNative_nConfig(JNIEnv* env, jclass, jlong h) {
    const ALACSpecificConfig& c = reinterpret_cast<Ctx*>(h)->dec.mConfig;
    jint v[5] = {static_cast<jint>(c.frameLength), c.bitDepth, c.numChannels, static_cast<jint>(c.sampleRate), static_cast<jint>(c.maxFrameBytes)};
    jintArray out = env->NewIntArray(5);
    env->SetIntArrayRegion(out, 0, 5, v);
    return out;
}

// Decodes one packet (one MP4 sample) from the direct buffer [in] into [out] as interleaved little-endian PCM
// (16 bit, 24 bit packed for 20/24-bit sources, or 32 bit). Returns frames (samples per channel), or a negative error.
JNIEXPORT jint JNICALL Java_codes_noa_arc_player_alac_AlacNative_nDecode(JNIEnv* env, jclass, jlong h, jobject in, jint inSize, jobject out, jint outCapacity) {
    Ctx* ctx = reinterpret_cast<Ctx*>(h);
    const ALACSpecificConfig& c = ctx->dec.mConfig;
    auto* src = static_cast<uint8_t*>(env->GetDirectBufferAddress(in));
    auto* dst = static_cast<uint8_t*>(env->GetDirectBufferAddress(out));
    if (src == nullptr || dst == nullptr || inSize < 0) return -2;
    uint64_t need = static_cast<uint64_t>(c.frameLength) * c.numChannels * bytesPerSample(c.bitDepth);
    if (static_cast<uint64_t>(outCapacity) < need) return -3;
    ctx->in.assign(static_cast<size_t>(inSize) + 16, 0);
    memcpy(ctx->in.data(), src, static_cast<size_t>(inSize));
    BitBuffer bits;
    BitBufferInit(&bits, ctx->in.data(), static_cast<uint32_t>(inSize));
    uint32_t frames = 0;
    int32_t status = ctx->dec.Decode(&bits, dst, c.frameLength, c.numChannels, &frames);
    if (status != 0) return status < 0 ? status : -status;
    return static_cast<jint>(frames);
}

JNIEXPORT void JNICALL Java_codes_noa_arc_player_alac_AlacNative_nRelease(JNIEnv*, jclass, jlong h) {
    delete reinterpret_cast<Ctx*>(h);
}

}  // extern "C"
