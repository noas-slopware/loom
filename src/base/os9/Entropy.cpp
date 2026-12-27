#include "Entropy.h"

#ifdef LOOM_OS9
#include "base/Paths.h"

#include <Events.h>
#include <OSUtils.h>
#include <Processes.h>
#include <Timer.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#endif

namespace loom::base {

#ifdef LOOM_OS9

namespace {

constexpr int kWords = kEntropyBytes / 4;
constexpr uint32_t kEnough = 256;   // bits
uint32_t g_pool[kWords];
volatile uint32_t g_next;    // a note at interrupt level may take the place of another: one sample less, nothing worse
volatile uint32_t g_credit;
uint32_t g_last, g_delta, g_delta2;
bool g_begun;

std::string seedFile() { return paths::stateDir() + "/random-seed"; }

void begin()
{
    g_begun = true;
    UnsignedWide us;
    Microseconds(&us);
    UInt32 seconds;
    GetDateTime(&seconds);
    Point mouse;
    GetGlobalMouse(&mouse);
    ProcessSerialNumber psn;
    GetCurrentProcess(&psn);
    uint32_t seed[16] = {};
    bool kept = false;
    if (FILE *f = std::fopen(seedFile().c_str(), "rb")) {
        kept = std::fread(seed, 1, sizeof seed, f) == sizeof seed;
        std::fclose(f);
    }
    for (int i = 0; i < 16; ++i)
        g_pool[kWords - 1 - i] ^= seed[i];
    const uint32_t start[] = {us.hi, us.lo, seconds, uint32_t(mouse.h) << 16 ^ uint32_t(mouse.v), psn.lowLongOfPSN, uint32_t(TickCount())};
    for (int i = 0; i < 6; ++i)
        g_pool[kWords - 17 - i] ^= start[i];
    if (kept)
        g_credit = g_credit + kEnough;
}

uint32_t stir(uint32_t what)
{
    uint32_t now;
    __asm__ volatile("mftb %0" : "=r"(now));
    const uint32_t n = g_next;
    g_next = n + 1;
    uint32_t &word = g_pool[n % kWords];
    word = (word << 7 | word >> 25) ^ now ^ what * 0x9e3779b9u;
    return now;
}

uint32_t distance(uint32_t a, uint32_t b) { return int32_t(a - b) < 0 ? b - a : a - b; }

} // namespace

// What a moment is worth: nothing when events come at an even pace, or ever faster or slower at an even pace. The three
// distances are those of Linux's add_timer_randomness, but in steps of 64 ticks of the time base (2 to 4 microseconds)
// where Linux takes milliseconds, so a moment never counts for more than 3 bits here.
void entropyNote(uint32_t what)
{
    const uint32_t now = stir(what);
    const uint32_t delta = distance(now, g_last), delta2 = distance(delta, g_delta), delta3 = distance(delta2, g_delta2);
    g_last = now;
    g_delta = delta;
    g_delta2 = delta2;
    const uint32_t least = std::min({delta, delta2, delta3}) >> 6;
    if (least > 1 && g_credit < kEnough * 16)
        g_credit = g_credit + std::min(31 - __builtin_clz(least), 3);
}

bool entropyReady()
{
    if (!g_begun)
        begin();
    return g_credit >= kEnough;
}

uint32_t entropyBits() { return g_credit; }

void entropyCopy(uint8_t (&out)[kEntropyBytes])
{
    stir(0);   // no credit: this moment was Loom's own choice
    std::memcpy(out, g_pool, kEntropyBytes);
}

void entropyKeep(const uint8_t *seed, size_t size)
{
    if (FILE *f = std::fopen(seedFile().c_str(), "wb")) {
        std::fwrite(seed, 1, size, f);
        std::fclose(f);
    }
}

#else
} // namespace loom::base

#include "base/System.h"

#include <cstring>

namespace loom::base {

void entropyNote(uint32_t) {}
bool entropyReady() { return true; }
uint32_t entropyBits() { return 256; }
void entropyCopy(uint8_t (&out)[kEntropyBytes]) { std::memcpy(out, randomBytes(kEntropyBytes).data(), kEntropyBytes); }
void entropyKeep(const uint8_t *, size_t) {}

#endif

} // namespace loom::base
