// Randomness for keys. Mac OS 9 has no source of it, so Loom collects its own: the processor's time base at every event and
// at every piece of news from the network, and what an earlier run left in its preferences. The pool holds raw samples; the
// generator (Tls.cpp) hashes them.
#pragma once

#include <cstddef>
#include <cstdint>

namespace loom::base {

constexpr size_t kEntropyBytes = 512;

void entropyNote(uint32_t what = 0);   // something happened, now. Safe at interrupt level.
bool entropyReady();                   // enough of it for a key
uint32_t entropyBits();                // how much, at least
void entropyCopy(uint8_t (&out)[kEntropyBytes]);
void entropyKeep(const uint8_t *seed, size_t size);   // for the next run

} // namespace loom::base
