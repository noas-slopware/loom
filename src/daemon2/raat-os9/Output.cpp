// raat-endpoint's output.h and platform.h on the Sound Manager.
//
// Eight buffers go round: when one has been played, the Sound Manager's callback fills it again from the stream and queues
// it. The callback comes at interrupt level, so sound goes on while a menu is held down, and so it must not allocate, wait or
// use floating point (nobody saves those registers for it). Everything it touches is under raat_lock; when the main program
// holds that, the callback only counts the buffer, and raat_unlock fills it.
#include "Net.h"
#include "pthread.h"

extern "C" {
#include "output.h"
#include "platform.h"
#include "stream.h"
#include "third_party/cjson/cJSON.h"
}

#include "base/Loop.h"

#include <Carbon.h>
#include <DriverServices.h>
#include <Sound.h>
#include <SoundComponents.h>
#include <SoundInput.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

int g_alsa_buffer_ms = 40;   // the library's settings for its own outputs
int64_t g_extra_delay_ns = 0;
char *g_null_sink_dir;

constexpr int kBuffers = 8, kFrames = 1024;   // 186 ms at 44.1 kHz; callbacks come up to 90 ms apart
constexpr int kTimes = 128;

struct output {
    pdev_t device;
    int rate, channels;
    double nsPerFrame;
    SndChannelPtr channel;
    ExtSoundHeader header[kBuffers];
    int16_t *samples;

    volatile uint32_t played;   // buffers. Written by the callback alone, like `at`
    AbsoluteTime at[kTimes];    // when the last ones were done
    uint32_t filled;

    stream_t *stream;
    bool playing, begun;
    int64_t startFrame;   // of the device's own count, `queued`
    int64_t queued;

    // Local time = base + frames played, smoothed: offset is what it is ahead of now_ns.
    int64_t base;
    double offset;
    uint32_t timed;   // buffers that are in it
};

namespace {

output_t *g_output;   // one at a time: the Mac has one output
volatile int g_locked;

inline int16_t *buffer(output_t *o, uint32_t n) { return o->samples + size_t(n % kBuffers) * kFrames * size_t(o->channels); }

void queue(output_t *o, uint32_t n)
{
    SndCommand c{bufferCmd, 0, long(&o->header[n % kBuffers])};
    SndDoCommand(o->channel, &c, true);
    c = {callBackCmd, 0, 0};
    SndDoCommand(o->channel, &c, true);
}

// stream_read, without its log and with the bytes turned round on the way.
void take(stream_t *s, int16_t *out, int32_t frames, int32_t channels)
{
    int32_t got = 0;
    if (!s->empty && s->rd >= s->lo && s->rd < s->hi)
        got = s->hi - s->rd < frames ? int32_t(s->hi - s->rd) : frames;
    int32_t slot = got ? int32_t(s->rd % s->capacity) : 0;
    const int32_t capacity = int32_t(s->capacity);
    for (int32_t left = got; left > 0;) {
        const int32_t n = capacity - slot < left ? capacity - slot : left;
        const auto *in = reinterpret_cast<const uint16_t *>(s->data) + slot * channels;
        for (int32_t i = n * channels; i > 0; --i)
            *out++ = int16_t(__builtin_bswap16(*in++));
        left -= n;
        slot = 0;
    }
    ++s->read_count;
    if (got < frames) {
        std::memset(out, 0, size_t(frames - got) * size_t(channels) * 2);
        ++s->dropout_count;
        s->samples_dropped += frames - got;
    }
    s->samples_out += got;
    s->rd += frames;
}

// The buffers that were played and not filled yet.
void refill(output_t *o)
{
    while (o->filled != o->played) {
        const uint32_t n = o->filled;
        o->filled = n + 1;
        int16_t *out = buffer(o, n);
        int32_t silent = kFrames;
        if (o->playing)
            silent = o->startFrame <= o->queued ? 0 : o->startFrame - o->queued < kFrames ? int32_t(o->startFrame - o->queued) : kFrames;
        if (silent)
            std::memset(out, 0, size_t(silent) * size_t(o->channels) * 2);
        if (silent < kFrames)
            take(o->stream, out + silent * o->channels, kFrames - silent, o->channels);
        o->queued += kFrames;
        queue(o, n);
    }
}

pascal void played(SndChannelPtr channel, SndCommand *)
{
    auto *o = reinterpret_cast<output_t *>(channel->userInfo);
    o->at[o->played % kTimes] = UpTime();
    o->played = o->played + 1;
    if (!g_locked)
        refill(o);
}

int64_t nanoseconds(AbsoluteTime t)
{
    const Nanoseconds n = AbsoluteToNanoseconds(t);
    return int64_t(uint64_t(n.hi) << 32 | n.lo);
}

// Takes in what the callback has noted since the last time. Its moments are as coarse as the driver's own buffers, so each
// one moves the clock by a little; after a long pause (a held menu) the last ones will do.
void updateClock(output_t *o)
{
    const uint32_t now = o->played;
    if (now - o->timed > kTimes / 2)
        o->timed = now - kTimes / 2;
    while (o->timed != now) {
        const int64_t t = nanoseconds(o->at[o->timed % kTimes]);
        const uint32_t n = ++o->timed;
        const double measured = double(o->base - t) + double(n) * kFrames * o->nsPerFrame;
        o->offset += (measured - o->offset) / std::min<uint32_t>(n, 64);   // the mean at first
    }
}

// The Mac's only output, or null when there are several (a USB one next to the built-in one).
Component onlyOutput()
{
    ComponentDescription want{};
    want.componentType = kSoundOutputDeviceType;
    return CountComponents(&want) == 1 ? FindNextComponent(nullptr, &want) : nullptr;
}

struct __attribute__((packed)) InfoList {
    short count;
    Handle values;
};

// Asked of the output that plays, the one chosen in the Sound control panel (no component).
template <typename T>
std::vector<T> available(OSType what, bool &range)
{
    InfoList list{};
    std::vector<T> out;
    range = false;
    if (GetSoundOutputInfo(nullptr, what, &list) != noErr || !list.values)
        return out;
    range = list.count == 0;   // then the least and the most
    const auto *v = reinterpret_cast<const T *>(*list.values);
    out.assign(v, v + (range ? 2 : list.count));
    DisposeHandle(list.values);
    return out;
}

std::string macText(ConstStr255Param s)
{
    std::string out;
    for (int i = 1; i <= s[0]; ++i)
        out += s[i] >= 32 && s[i] < 127 ? char(s[i]) : ' ';
    return out;
}

struct platform_uname g_system;

} // namespace

// ---- the lock, the clock -------------------------------------------------------------------------

void raat_lock(void) { g_locked = g_locked + 1; }

void raat_unlock(void)
{
    if (g_locked > 1) {
        g_locked = g_locked - 1;
        return;
    }
    do {   // the callback may count another one until the lock is open
        g_locked = 1;
        if (g_output)
            refill(g_output);
        g_locked = 0;
    } while (g_output && g_output->filled != g_output->played);
}

int raat_clock_gettime(int clock, timespec *ts)
{
    const int64_t ns = clock == CLOCK_REALTIME ? int64_t(loom::base::Loop::nowUsec(CLOCK_REALTIME)) * 1000 : nanoseconds(UpTime());
    ts->tv_sec = time_t(ns / 1000000000);
    ts->tv_nsec = long(ns % 1000000000);
    return 0;
}

// ---- output.h ------------------------------------------------------------------------------------

output_t *output_open(const pdev_t *pd, const char *sample_type, int rate, int bits, int channels, int, int64_t clock_base, const char **status)
{
    if (!sample_type || std::strcmp(sample_type, "pcm") || bits != 16 || !pdev_supports(pd, rate, bits, channels)) {
        *status = "RAAT__OUTPUT_PLUGIN_STATUS_FORMAT_NOT_SUPPORTED";
        return nullptr;
    }
    if (g_output) {
        *status = "RAAT__OUTPUT_PLUGIN_STATUS_DEVICE_IN_USE";
        return nullptr;
    }
    static const SndCallBackUPP upp = NewSndCallBackUPP(played);
    SndChannelPtr channel = nullptr;
    if (const OSErr e = SndNewChannel(&channel, sampledSynth, channels == 1 ? initMono : initStereo, upp); e != noErr) {
        LOGW("[sound] no channel: error %d", e);
        *status = "RAAT__OUTPUT_PLUGIN_STATUS_DEVICE_OPEN_FAILED";
        return nullptr;
    }
    auto *o = static_cast<output_t *>(xcalloc(1, sizeof(output_t)));
    pdev_copy(&o->device, pd);
    o->rate = rate;
    o->channels = channels;
    o->nsPerFrame = 1e9 / rate;
    o->channel = channel;
    o->samples = static_cast<int16_t *>(xcalloc(size_t(kBuffers) * kFrames * size_t(channels), 2));
    o->base = clock_base;
    o->offset = double(clock_base - now_ns());
    channel->userInfo = long(o);
    raat_lock();
    g_output = o;
    for (uint32_t n = 0; n < kBuffers; ++n) {   // silence: the output runs from here on, and so does its clock
        ExtSoundHeader &h = o->header[n];
        h.samplePtr = reinterpret_cast<Ptr>(buffer(o, n));
        h.numChannels = UInt32(channels);
        h.sampleRate = UInt32(rate) << 16;
        h.encode = extSH;
        h.baseFrequency = kMiddleC;
        h.numFrames = kFrames;
        h.sampleSize = 16;
        queue(o, n);
    }
    o->queued = kBuffers * kFrames;
    raat_unlock();
    *status = nullptr;
    return o;
}

int64_t output_close(output_t *o)
{
    if (!o)
        return 0;
    const int64_t end = output_local_time(o);
    SndDisposeChannel(o->channel, true);   // no callback after this
    g_output = nullptr;
    if (o->stream) {
        stream_end_read(o->stream);
        stream_unref(o->stream);
    }
    pdev_clear(&o->device);
    free(o->samples);
    free(o);
    return end;
}

int output_start(output_t *o, int64_t time_ns, int64_t stream_sample, stream_t *st, const char **err)
{
    if (st->rate != o->rate || st->bits != 16 || st->channels != o->channels || std::strcmp(st->sample_type, "pcm")) {
        *err = "RAAT__OUTPUT_PLUGIN_STATUS_FORMAT_NOT_SUPPORTED";
        return -1;
    }
    if (o->playing) {
        *err = "RAAT__OUTPUT_PLUGIN_STATUS_INVALID_STATE";
        return -1;
    }
    stream_ref(st);
    raat_lock();
    // Frame k of the output is heard at base + k frames. When that one is queued already, the stream starts late; nothing of
    // it is dropped.
    const auto frame = int64_t(std::ceil(double(time_ns - o->base) / o->nsPerFrame));
    const int64_t late = o->queued - frame;
    o->startFrame = late > 0 ? o->queued : frame;
    o->stream = st;
    stream_begin_read(st, stream_sample);
    o->playing = true;
    raat_unlock();
    if (late > 0)
        LOGW("[sound] start time is %lld frames late", static_cast<long long>(late));
    return 0;
}

int output_stop(output_t *o, const char **err)
{
    if (!o->playing) {
        *err = "RAAT__OUTPUT_PLUGIN_STATUS_INVALID_STATE";
        return -1;
    }
    raat_lock();
    stream_t *st = o->stream;
    o->stream = nullptr;
    o->playing = false;
    raat_unlock();
    stream_end_read(st);
    stream_unref(st);
    return 0;
}

bool output_is_playing(output_t *o) { return o->playing; }

int64_t output_local_time(output_t *o)
{
    updateClock(o);
    return now_ns() + std::llround(o->offset);
}

// How far ahead of the clock a frame lands that is written now: all the buffers, and one for the clock's own coarseness.
int64_t output_delay_ns(output_t *o) { return std::llround((kBuffers + 1) * kFrames * o->nsPerFrame); }

void output_set_remote_time(output_t *, double, bool) {}   // for groups of zones; samples are never dropped or doubled here

int output_event_fd(output_t *) { return -1; }   // the Mac's own output doesn't go away
bool output_lost(output_t *) { return false; }

char *output_signal_path_json(output_t *o)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *e = cJSON_CreateObject();
    cJSON_AddStringToObject(e, "type", "output");
    cJSON_AddStringToObject(e, "method", "os_mixer");
    cJSON_AddStringToObject(e, "quality", "high");
    cJSON *d = cJSON_AddObjectToObject(e, "alsa_device");
    cJSON_AddStringToObject(d, "name", o->device.name);
    cJSON_AddStringToObject(d, "id", o->device.card_id);
    cJSON_AddStringToObject(d, "longname", o->device.longname);
    cJSON_AddStringToObject(d, "components", o->device.card_id);
    cJSON_AddStringToObject(d, "driver", o->device.driver);
    cJSON_AddStringToObject(d, "mixername", o->device.mixername);
    cJSON_AddItemToArray(cJSON_AddArrayToObject(root, "signal_path"), e);
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return s;
}

// ---- platform.h ----------------------------------------------------------------------------------

int platform_init(const char *, bool)
{
    long v = 0;
    Gestalt(gestaltSystemVersion, &v);
    std::strcpy(g_system.sysname, "Mac OS");
    std::snprintf(g_system.release, sizeof g_system.release, "%lx.%lx.%lx", v >> 8, v >> 4 & 15, v & 15);
    std::strcpy(g_system.machine, "ppc");
    return 0;
}

void platform_shutdown(void) {}
const struct platform_uname *platform_uname(void) { return &g_system; }
bool platform_device_busy(const char *id) { return g_output && !std::strcmp(g_output->device.id, id); }
int platform_watch_fd(void) { return -1; }
void platform_watch_drain(int) {}

int platform_scan(pdev_t **out, int *n, const pdev_t *, int)
{
    *out = nullptr;
    *n = 0;
    ComponentDescription want{};
    want.componentType = kSoundOutputDeviceType;
    if (!CountComponents(&want))
        return 0;
    bool range, unused;
    std::vector<UnsignedFixed> offered = available<UnsignedFixed>(siSampleRateAvailable, range);
    std::vector<int> rates;
    if (range && offered.size() == 2)
        for (const int r : {44100, 48000}) {
            if (r >= int(offered[0] >> 16) && r <= int(offered[1] >> 16))
                rates.push_back(r);
        }
    else
        for (const UnsignedFixed r : offered)
            if (r >> 16 >= 32000)   // the slower ones are the Sound Manager's, and for speech
                rates.push_back(int(r >> 16));
    if (rates.empty())
        rates.push_back(44100);
    std::sort(rates.begin(), rates.end());
    rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
    const std::vector<short> channels = available<short>(siChannelAvailable, unused);
    const bool stereo = channels.empty() || std::find(channels.begin(), channels.end(), 2) != channels.end();

    auto *d = static_cast<pdev_t *>(xcalloc(1, sizeof(pdev_t)));
    std::string text;
    if (const Component c = onlyOutput()) {
        ComponentDescription is{};
        Handle name = NewHandle(0);
        if (GetComponentInfo(c, &is, name, nullptr, nullptr) == noErr && GetHandleSize(name) > 0) {
            HLock(name);
            text = macText(reinterpret_cast<ConstStr255Param>(*name));
        }
        DisposeHandle(name);
    }
    strlcpy0(d->id, "hw:CARD=Mac,DEV=0", sizeof d->id);
    strlcpy0(d->card_id, "Mac", sizeof d->card_id);
    strlcpy0(d->name, text.empty() ? "Sound Output" : text.c_str(), sizeof d->name);
    strlcpy0(d->longname, d->name, sizeof d->longname);
    strlcpy0(d->driver, "Sound Manager", sizeof d->driver);
    strlcpy0(d->mixername, "Sound Manager", sizeof d->mixername);
    d->backend = BACKEND_ALSA;
    d->fmts = static_cast<pcm_fmt_t *>(xcalloc(rates.size(), sizeof(pcm_fmt_t)));
    for (const int r : rates)
        d->fmts[d->nfmts++] = {r, 16, stereo ? 2 : 1};
    *out = d;
    *n = 1;
    return 0;
}

void platform_free_list(pdev_t *list, int n)
{
    for (int i = 0; i < n; ++i)
        pdev_clear(&list[i]);
    free(list);
}

void pdev_copy(pdev_t *dst, const pdev_t *src)
{
    *dst = *src;
    dst->fmts = nullptr;
    if (src->nfmts) {
        dst->fmts = static_cast<pcm_fmt_t *>(xmalloc(sizeof(pcm_fmt_t) * size_t(src->nfmts)));
        std::memcpy(dst->fmts, src->fmts, sizeof(pcm_fmt_t) * size_t(src->nfmts));
    }
}

void pdev_clear(pdev_t *d)
{
    free(d->fmts);
    d->fmts = nullptr;
    d->nfmts = 0;
}

bool pdev_same(const pdev_t *a, const pdev_t *b)
{
    return !std::strcmp(a->id, b->id) && !std::strcmp(a->name, b->name) && a->nfmts == b->nfmts &&
           (!a->nfmts || !std::memcmp(a->fmts, b->fmts, sizeof(pcm_fmt_t) * size_t(a->nfmts)));
}

bool pdev_supports(const pdev_t *d, int rate, int bits, int channels)
{
    return std::any_of(d->fmts, d->fmts + d->nfmts, [&](const pcm_fmt_t &f) { return f.rate == rate && f.bits == bits && f.channels == channels; });
}
