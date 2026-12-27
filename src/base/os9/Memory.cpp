// memcpy, memmove and memcmp for the G3 and G4. The C library's go byte by byte as soon as the two sides are not aligned to
// each other, which strings and network data rarely are; both processors read and write a word at any address, and only one
// that crosses 8 bytes takes a second cycle. Nothing of the system's here: tasks on the other processor call these too.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

using Byte = unsigned char;

// A word at any address; the compiler makes one lwz or stw of it.
struct __attribute__((packed)) Word {
    uint32_t v;
};
inline uint32_t load(const Byte *p) { return reinterpret_cast<const Word *>(p)->v; }
inline void store(Byte *p, uint32_t v) { reinterpret_cast<Word *>(p)->v = v; }

} // namespace

// The compiler would see a copy in these loops and call memcpy for it.
#pragma GCC optimize("O2", "no-tree-loop-distribute-patterns")

namespace {

// Also right for a target that begins before the source and reaches into it: everything is read before it is written over.
// So no __restrict here, which would let the compiler change that order.
inline void forwards(Byte *d, const Byte *s, size_t n)
{
    if (n >= 32) {
        for (; reinterpret_cast<uintptr_t>(d) & 3; --n)   // of the two, the stores gain more from it
            *d++ = *s++;
        for (size_t blocks = n >> 5; blocks; --blocks, s += 32, d += 32) {
            __builtin_prefetch(s + 96);
            const uint32_t a = load(s), b = load(s + 4), c = load(s + 8), e = load(s + 12);
            store(d, a);
            store(d + 4, b);
            store(d + 8, c);
            store(d + 12, e);
            const uint32_t f = load(s + 16), g = load(s + 20), h = load(s + 24), i = load(s + 28);
            store(d + 16, f);
            store(d + 20, g);
            store(d + 24, h);
            store(d + 28, i);
        }
        n &= 31;
    }
    for (; n >= 4; n -= 4, s += 4, d += 4)
        store(d, load(s));
    for (; n; --n)
        *d++ = *s++;
}

} // namespace

extern "C" {

void *memcpy(void *to, const void *from, size_t n)
{
    forwards(static_cast<Byte *>(to), static_cast<const Byte *>(from), n);
    return to;
}

void *memmove(void *to, const void *from, size_t n)
{
    Byte *d = static_cast<Byte *>(to);
    const Byte *s = static_cast<const Byte *>(from);
    if (reinterpret_cast<uintptr_t>(d) - reinterpret_cast<uintptr_t>(s) >= n) {   // the target does not begin inside of the source
        forwards(d, s, n);
        return to;
    }
    s += n;
    d += n;
    for (; n && reinterpret_cast<uintptr_t>(d) & 3; --n)
        *--d = *--s;
    for (; n >= 16; n -= 16) {
        s -= 16;
        d -= 16;
        const uint32_t a = load(s), b = load(s + 4), c = load(s + 8), e = load(s + 12);
        store(d + 12, e);
        store(d + 8, c);
        store(d + 4, b);
        store(d, a);
    }
    for (; n >= 4; n -= 4) {
        s -= 4;
        d -= 4;
        store(d, load(s));
    }
    for (; n; --n)
        *--d = *--s;
    return to;
}

int memcmp(const void *left, const void *right, size_t n)
{
    const Byte *a = static_cast<const Byte *>(left), *b = static_cast<const Byte *>(right);
    for (; n >= 4; n -= 4, a += 4, b += 4) {
        const uint32_t x = load(a), y = load(b);
        if (x != y)
            return x < y ? -1 : 1;   // big-endian: the first byte that differs decides
    }
    for (; n; --n, ++a, ++b)
        if (*a != *b)
            return *a < *b ? -1 : 1;
    return 0;
}

} // extern "C"
