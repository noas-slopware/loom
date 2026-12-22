// JNI of libarcusb: codes.noa.arc.player.usb.UsbDacNative (docs/arc-usb.md).
#include <jni.h>

#include <memory>
#include <string>

#include "usbdac.h"

using usbdac::UsbDac;

namespace {
JavaVM* gVm = nullptr;
thread_local std::string gError;

struct Handle {
    std::unique_ptr<UsbDac> dac;
    jobject listener = nullptr;   // global ref, UsbDacNative.LostListener
};

Handle* H(jlong h) { return reinterpret_cast<Handle*>(h); }

jstring str(JNIEnv* env, const std::string& s) { return env->NewStringUTF(s.c_str()); }

// Device lost: called on the libusb event thread (or the thread that hit it), with the driver's lock held.
// The Kotlin side only posts to its playback thread; it never calls back into the driver from here.
void callLost(jobject listener) {
    if (!gVm || !listener) return;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_EDETACHED) {
#ifdef __ANDROID__
        if (gVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
#else
        if (gVm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) != JNI_OK) return;
#endif
        attached = true;
    }
    jclass c = env->GetObjectClass(listener);
    jmethodID m = env->GetMethodID(c, "onLost", "()V");
    if (m) env->CallVoidMethod(listener, m);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(c);
    if (attached) gVm->DetachCurrentThread();
}
}  // namespace

extern "C" {

JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*) {
    gVm = vm;
    return JNI_VERSION_1_6;
}

#define FN(name) Java_codes_noa_arc_player_usb_UsbDacNative_##name

JNIEXPORT jlong JNICALL FN(nOpen)(JNIEnv*, jclass, jint fd) {
    std::string err;
    auto d = UsbDac::open(fd, err);
    if (!d) { gError = err; return 0; }
    auto* h = new Handle();
    h->dac = std::move(d);
    return reinterpret_cast<jlong>(h);
}

JNIEXPORT jstring JNICALL FN(nLastError)(JNIEnv* env, jclass) { return str(env, gError); }

JNIEXPORT void JNICALL FN(nClose)(JNIEnv* env, jclass, jlong h) {
    if (!h) return;
    Handle* x = H(h);
    x->dac.reset();   // joins the event thread: every transfer is reaped before this returns
    if (x->listener) env->DeleteGlobalRef(x->listener);
    delete x;
}

JNIEXPORT void JNICALL FN(nSetListener)(JNIEnv* env, jclass, jlong h, jobject listener) {
    Handle* x = H(h);
    jobject g = listener ? env->NewGlobalRef(listener) : nullptr;
    x->dac->setLostCallback(g ? std::function<void()>([g] { callLost(g); }) : std::function<void()>());
    if (x->listener) env->DeleteGlobalRef(x->listener);
    x->listener = g;
}

JNIEXPORT jstring JNICALL FN(nInfo)(JNIEnv* env, jclass, jlong h) { return str(env, H(h)->dac->infoJson()); }

JNIEXPORT jstring JNICALL FN(nConfigure)(JNIEnv* env, jclass, jlong h, jint rate, jint channels, jint srcBytes, jboolean srcFloat, jint srcBits, jint mode) {
    std::string e = H(h)->dac->configure(uint32_t(rate), channels, srcBytes, srcFloat, srcBits, usbdac::Mode(mode));
    return e.empty() ? nullptr : str(env, e);
}

// Active alt setting: [iface, alt, bits, subslot, sync] or null.
JNIEXPORT jintArray JNICALL FN(nActive)(JNIEnv* env, jclass, jlong h) {
    const usbdac::AltSetting* a = H(h)->dac->alt();
    if (!a) return nullptr;
    jint v[5] = {a->iface, a->alt, a->bits, a->subslot, a->sync};
    jintArray r = env->NewIntArray(5);
    env->SetIntArrayRegion(r, 0, 5, v);
    return r;
}

JNIEXPORT jint JNICALL FN(nWrite)(JNIEnv* env, jclass, jlong h, jobject buf, jint offset, jint length) {
    auto* p = static_cast<uint8_t*>(env->GetDirectBufferAddress(buf));
    if (!p) return -1;
    return H(h)->dac->write(p + offset, length);
}

JNIEXPORT jint JNICALL FN(nWriteArray)(JNIEnv* env, jclass, jlong h, jbyteArray a, jint offset, jint length) {
    jbyte* p = env->GetByteArrayElements(a, nullptr);
    int n = H(h)->dac->write(reinterpret_cast<uint8_t*>(p) + offset, length);
    env->ReleaseByteArrayElements(a, p, JNI_ABORT);
    return n;
}

JNIEXPORT void JNICALL FN(nPlay)(JNIEnv*, jclass, jlong h) { H(h)->dac->play(); }
JNIEXPORT void JNICALL FN(nPause)(JNIEnv*, jclass, jlong h) { H(h)->dac->pause(); }
JNIEXPORT void JNICALL FN(nFlush)(JNIEnv*, jclass, jlong h) { H(h)->dac->flush(); }
JNIEXPORT void JNICALL FN(nEndOfStream)(JNIEnv*, jclass, jlong h, jboolean on) {
    if (on) H(h)->dac->endOfStream(); else H(h)->dac->clearEndOfStream();
}
JNIEXPORT jlong JNICALL FN(nPlayed)(JNIEnv*, jclass, jlong h) { return H(h)->dac->played(); }
JNIEXPORT jlong JNICALL FN(nWritten)(JNIEnv*, jclass, jlong h) { return H(h)->dac->written(); }
JNIEXPORT jlong JNICALL FN(nCapacity)(JNIEnv*, jclass, jlong h) { return H(h)->dac->capacity(); }
JNIEXPORT jboolean JNICALL FN(nLost)(JNIEnv*, jclass, jlong h) { return H(h)->dac->lost(); }

JNIEXPORT jboolean JNICALL FN(nSetVolumeLevel)(JNIEnv*, jclass, jlong h, jfloat level) { return H(h)->dac->setVolumeLevel(level); }
JNIEXPORT jfloat JNICALL FN(nVolumeLevel)(JNIEnv*, jclass, jlong h) { return H(h)->dac->volumeLevel(); }
JNIEXPORT jboolean JNICALL FN(nSetMute)(JNIEnv*, jclass, jlong h, jboolean on) { return H(h)->dac->setMute(on); }

// [packets, framesSent, framesWire, xrunPackets, starved, isoErrors, fbUpdates, fbValue, nominal, fbShift, inexact]
JNIEXPORT jlongArray JNICALL FN(nStats)(JNIEnv* env, jclass, jlong h) {
    usbdac::Stats s = H(h)->dac->stats();
    jlong v[11] = {s.packets, s.framesSent, s.framesWire, s.xrunPackets, s.starved, s.isoErrors, s.fbUpdates, s.fbValue, s.nominal, s.fbShift, s.inexact};
    jlongArray r = env->NewLongArray(11);
    env->SetLongArrayRegion(r, 0, 11, v);
    return r;
}

// ---- pure helpers, for the JVM tests (no device) ----

JNIEXPORT jstring JNICALL FN(nParseConfig)(JNIEnv* env, jclass, jbyteArray cfg) {
    jsize n = env->GetArrayLength(cfg);
    std::string buf(size_t(n), '\0');
    env->GetByteArrayRegion(cfg, 0, n, reinterpret_cast<jbyte*>(&buf[0]));
    usbdac::AudioFunction f;
    std::string err;
    if (!usbdac::parseConfig(reinterpret_cast<const uint8_t*>(buf.data()), buf.size(), f, err)) return str(env, "error: " + err);
    std::string j = "uac=" + std::to_string(f.uac) + " ctrl=" + std::to_string(f.ctrlIface);
    for (auto& a : f.alts) {
        j += " | alt " + std::to_string(a.iface) + "." + std::to_string(a.alt) + " ch=" + std::to_string(a.channels) +
             " bits=" + std::to_string(a.bits) + " slot=" + std::to_string(a.subslot) + " pcm=" + (a.isPcm() ? "1" : "0") +
             " raw=" + (a.isRaw() ? "1" : "0") + " ep=" + std::to_string(a.ep) + " max=" + std::to_string(a.maxPacket) +
             " int=" + std::to_string(a.interval) + " sync=" + std::to_string(a.sync) + " fb=" + std::to_string(a.fbEp) +
             " link=" + std::to_string(a.terminalLink);
        if (f.uac == 1) {
            j += " rates=";
            for (size_t i = 0; i < a.rates.size(); i++) j += (i ? "," : "") + std::to_string(a.rates[i]);
            if (a.continuous) j += std::to_string(a.rateMin) + "-" + std::to_string(a.rateMax);
        }
    }
    const usbdac::FeatureUnit* fu = f.alts.empty() ? nullptr : f.unitFor(f.alts[0].terminalLink);
    if (fu) j += " | fu " + std::to_string(fu->id) + " vol=" + (fu->hasVolume(0, f.uac) ? "1" : "0") + " mute=" + (fu->hasMute(0, f.uac) ? "1" : "0");
    for (auto& c : f.clocks) j += " | clock " + std::to_string(c.id) + " kind=" + std::to_string(c.kind);
    return str(env, j);
}

JNIEXPORT jintArray JNICALL FN(nExpandRates)(JNIEnv* env, jclass, jbyteArray range) {
    jsize n = env->GetArrayLength(range);
    std::string buf(size_t(n), '\0');
    env->GetByteArrayRegion(range, 0, n, reinterpret_cast<jbyte*>(&buf[0]));
    auto rates = usbdac::expandRateRanges(reinterpret_cast<const uint8_t*>(buf.data()), buf.size());
    jintArray r = env->NewIntArray(jsize(rates.size()));
    for (size_t i = 0; i < rates.size(); i++) { jint v = jint(rates[i]); env->SetIntArrayRegion(r, jsize(i), 1, &v); }
    return r;
}

JNIEXPORT jbyteArray JNICALL FN(nPack)(JNIEnv* env, jclass, jint mode, jint channels, jint srcBytes, jboolean srcFloat, jint srcBits, jint slot, jbyteArray src) {
    usbdac::PackFormat f;
    f.mode = usbdac::Mode(mode); f.channels = channels; f.srcBytes = srcBytes; f.srcFloat = srcFloat;
    f.srcBits = srcFloat ? srcBits : srcBytes * 8; f.slot = slot;
    jsize n = env->GetArrayLength(src);
    int frames = n / f.srcFrameBytes();
    std::string in(size_t(n), '\0'), out(size_t(frames) * f.dstFrameBytes(), '\0');
    env->GetByteArrayRegion(src, 0, n, reinterpret_cast<jbyte*>(&in[0]));
    bool marker = true;
    usbdac::packFrames(f, reinterpret_cast<const uint8_t*>(in.data()), reinterpret_cast<uint8_t*>(&out[0]), frames, marker);
    jbyteArray r = env->NewByteArray(jsize(out.size()));
    env->SetByteArrayRegion(r, 0, jsize(out.size()), reinterpret_cast<const jbyte*>(out.data()));
    return r;
}

}  // extern "C"
