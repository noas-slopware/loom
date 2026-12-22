// JNI for codes.noa.arc.player.muse.MuseNative: one MUSE chain per stream format, fed and drained by the sink.
#include <jni.h>

#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "muse.h"

#define JNI_EXPORT extern "C" JNIEXPORT __attribute__((visibility("default")))

namespace {

struct Handle {
    std::unique_ptr<muse::Chain> chain;
    std::vector<uint8_t> pend;   // converted output not handed over yet
    size_t off = 0;
};

std::vector<muse::Band> bands(JNIEnv* env, jdoubleArray a) {
    std::vector<muse::Band> out;
    if (!a) return out;
    const jsize n = env->GetArrayLength(a);
    std::vector<double> v(static_cast<size_t>(n));
    env->GetDoubleArrayRegion(a, 0, n, v.data());
    for (size_t i = 0; i + 6 <= v.size(); i += 6) {
        muse::Band b;
        b.type = int(v[i]); b.enabled = v[i + 1] != 0; b.frequency = v[i + 2]; b.gainDb = v[i + 3]; b.q = v[i + 4]; b.slope = v[i + 5];
        out.push_back(b);
    }
    return out;
}

void compact(Handle* h) {
    if (h->off > 0 && h->off >= h->pend.size() / 2) {
        h->pend.erase(h->pend.begin(), h->pend.begin() + long(h->off));
        h->off = 0;
    }
}

}  // namespace

JNI_EXPORT jlong JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nCreate(JNIEnv* env, jclass, jintArray ints, jdoubleArray dbls,
                                                                            jdoubleArray peq, jdoubleArray hpeq) {
    jint iv[15] = {0};
    jdouble dv[9] = {0};
    if (env->GetArrayLength(ints) < 15 || env->GetArrayLength(dbls) < 9) return 0;
    env->GetIntArrayRegion(ints, 0, 15, iv);
    env->GetDoubleArrayRegion(dbls, 0, 9, dv);
    muse::Params p;
    p.inRate = iv[0]; p.inChannels = iv[1]; p.inFmt = iv[2]; p.dsdPcmRate = iv[3]; p.mono = iv[4] != 0; p.outRate = iv[5];
    p.srcLinearPhase = iv[6] != 0; p.srcSmooth = iv[7] != 0; p.crossfeed = iv[8] != 0; p.peq = iv[9] != 0; p.hpeq = iv[10] != 0;
    p.balance = iv[11] != 0; p.outFmt = iv[12]; p.outBits = iv[13]; p.outChannels = iv[14];
    p.dsdCutoffHz = dv[0]; p.dsdGainDb = dv[1]; p.gainDb = dv[2]; p.cfFreq = dv[3]; p.cfFeedDb = dv[4]; p.peqGainDb = dv[5];
    p.hpeqGainDb = dv[6]; p.balLDb = dv[7]; p.balRDb = dv[8];
    p.peqBands = bands(env, peq);
    p.hpeqBands = bands(env, hpeq);
    std::string err;
    auto c = muse::Chain::create(p, err);
    if (!c) {
        env->ThrowNew(env->FindClass("java/lang/IllegalArgumentException"), err.c_str());
        return 0;
    }
    auto* h = new Handle();
    h->chain = std::move(c);
    return jlong(reinterpret_cast<intptr_t>(h));
}

JNI_EXPORT jint JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nOutRate(JNIEnv*, jclass, jlong hp) {
    return reinterpret_cast<Handle*>(hp)->chain->outRate();
}

// Converts the whole frames of in[pos, pos+bytes) and keeps the output. Returns the bytes taken.
JNI_EXPORT jint JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nProcess(JNIEnv* env, jclass, jlong hp, jobject in, jint pos, jint bytes) {
    auto* h = reinterpret_cast<Handle*>(hp);
    auto* src = static_cast<const uint8_t*>(env->GetDirectBufferAddress(in));
    if (!src) return -1;
    const int fb = h->chain->inFrameBytes();
    const size_t frames = size_t(bytes / fb);
    if (frames == 0) return 0;
    compact(h);
    h->chain->process(src + pos, frames, h->pend);
    return jint(frames * size_t(fb));
}

// Copies up to [cap] pending output bytes (whole frames) to out[pos]. Returns the bytes copied.
JNI_EXPORT jint JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nRead(JNIEnv* env, jclass, jlong hp, jobject out, jint pos, jint cap) {
    auto* h = reinterpret_cast<Handle*>(hp);
    auto* dst = static_cast<uint8_t*>(env->GetDirectBufferAddress(out));
    if (!dst) return -1;
    const size_t fb = size_t(h->chain->outFrameBytes());
    size_t n = std::min(h->pend.size() - h->off, size_t(cap));
    n -= n % fb;
    std::memcpy(dst + pos, h->pend.data() + h->off, n);
    h->off += n;
    if (h->off == h->pend.size()) { h->pend.clear(); h->off = 0; }
    return jint(n);
}

JNI_EXPORT jint JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nPending(JNIEnv*, jclass, jlong hp) {
    auto* h = reinterpret_cast<Handle*>(hp);
    return jint(h->pend.size() - h->off);
}

JNI_EXPORT void JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nDrain(JNIEnv*, jclass, jlong hp) {
    auto* h = reinterpret_cast<Handle*>(hp);
    compact(h);
    h->chain->drain(h->pend);
}

JNI_EXPORT void JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nReset(JNIEnv*, jclass, jlong hp) {
    auto* h = reinterpret_cast<Handle*>(hp);
    h->pend.clear(); h->off = 0;
    h->chain->reset();
}

JNI_EXPORT jlong JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nClipped(JNIEnv*, jclass, jlong hp) {
    return jlong(reinterpret_cast<Handle*>(hp)->chain->clipped());
}

JNI_EXPORT void JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nRelease(JNIEnv*, jclass, jlong hp) {
    delete reinterpret_cast<Handle*>(hp);
}

JNI_EXPORT jint JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nPickRate(JNIEnv* env, jclass, jint src, jintArray rates, jint mode, jint fixed) {
    const jsize n = env->GetArrayLength(rates);
    std::vector<jint> v(static_cast<size_t>(n));
    env->GetIntArrayRegion(rates, 0, n, v.data());
    return muse::pickRate(src, std::vector<int>(v.begin(), v.end()), mode, fixed);
}

// Sections of one band [type, enabled, frequency, gain, q, slope] at fs: 5 coefficients each (b0 b1 b2 a1 a2).
JNI_EXPORT jdoubleArray JNICALL Java_codes_noa_arc_muse_jni_MuseNative_nDesign(JNIEnv* env, jclass, jdoubleArray band, jdouble fs) {
    auto b = bands(env, band);
    std::vector<double> out;
    if (!b.empty())
        for (auto& s : muse::designBand(b[0], fs)) { out.push_back(s.b0); out.push_back(s.b1); out.push_back(s.b2); out.push_back(s.a1); out.push_back(s.a2); }
    jdoubleArray r = env->NewDoubleArray(jsize(out.size()));
    env->SetDoubleArrayRegion(r, 0, jsize(out.size()), out.data());
    return r;
}
