// malloc for Mac OS 9. The Memory Manager keeps a 16-byte header per block and searches its heap block by block, which a
// library with a million small objects can't afford. Small blocks come from 64 KB pages of one size each, with no header
// per block: the page an address lies in says how big it is. Larger ones go to the Memory Manager as they are.
// Every block is aligned to 16 bytes (AltiVec). One cooperative thread, so no locks; never call it at interrupt level.
#include <MacMemory.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <reent.h>

namespace {

constexpr size_t kPage = 0x10000, kHeader = 32, kRegionPages = 16;
constexpr uint16_t kSizes[] = {16, 32, 48, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 640, 768, 1024, 1344, 2048, 4096};
constexpr int kClasses = sizeof kSizes / sizeof *kSizes;
constexpr size_t kMaxSmall = 4096;

// Size in 16-byte units -> class. Built by the compiler: malloc runs before any static initializer.
struct ClassTable {
    unsigned char of[kMaxSmall / 16 + 1]{};
    constexpr ClassTable()
    {
        for (int c = 0, i = 0; c < kClasses; ++c)
            for (; i <= kSizes[c] / 16; ++i)
                of[i] = static_cast<unsigned char>(c);
    }
};
constexpr ClassTable kClassOf;

struct Free {
    Free *next;
};
struct Page {   // at the start of its 64 KB
    Page *next, *prev;
    Free *free;
    uint32_t fresh;   // offset of the part never handed out yet
    uint16_t used, cls;
};
static_assert(sizeof(Page) <= kHeader);

unsigned char g_small[0x10000];   // one per 64 KB of address space: 1 = a page of ours
Page *g_partial[kClasses];
Page *g_empty;

void link(Page *p)
{
    Page *&head = g_partial[p->cls];
    p->prev = nullptr;
    p->next = head;
    if (head)
        head->prev = p;
    head = p;
}

void unlink(Page *p)
{
    (p->prev ? p->prev->next : g_partial[p->cls]) = p->next;
    if (p->next)
        p->next->prev = p->prev;
}

bool full(const Page *p) { return !p->free && p->fresh + kSizes[p->cls] > kPage; }

Page *newPage(int cls)
{
    if (!g_empty) {
        size_t pages = kRegionPages;
        Ptr region = NewPtr(Size((pages + 1) * kPage));
        if (!region) {   // nearly full: just one
            pages = 1;
            region = NewPtr(Size(2 * kPage));
        }
        if (!region)
            return nullptr;
        uintptr_t a = (uintptr_t(region) + kPage - 1) & ~uintptr_t(kPage - 1);
        for (size_t i = 0; i < pages; ++i, a += kPage) {
            Page *p = reinterpret_cast<Page *>(a);
            p->next = g_empty;
            g_empty = p;
            g_small[a >> 16] = 1;
        }
    }
    Page *p = g_empty;
    g_empty = p->next;
    p->free = nullptr;
    p->fresh = kHeader;
    p->used = 0;
    p->cls = uint16_t(cls);
    link(p);
    return p;
}

void *allocate(size_t n)
{
    if (n > kMaxSmall)
        return NewPtr(Size(n));
    const int cls = kClassOf.of[(n + 15) / 16];
    Page *p = g_partial[cls];
    if (!p && !(p = newPage(cls)))
        return nullptr;
    void *r;
    if (p->free) {
        r = p->free;
        p->free = p->free->next;
    } else {
        r = reinterpret_cast<char *>(p) + p->fresh;
        p->fresh += kSizes[cls];
    }
    ++p->used;
    if (full(p))
        unlink(p);
    return r;
}

Page *pageOf(void *b)
{
    const uintptr_t a = uintptr_t(b);
    return g_small[a >> 16] ? reinterpret_cast<Page *>(a & ~uintptr_t(kPage - 1)) : nullptr;
}

void release(void *b)
{
    if (!b)
        return;
    Page *p = pageOf(b);
    if (!p) {
        DisposePtr(static_cast<Ptr>(b));
        return;
    }
    const bool wasFull = full(p);
    auto *f = static_cast<Free *>(b);
    f->next = p->free;
    p->free = f;
    --p->used;
    if (wasFull)
        link(p);
    if (p->used == 0 && (p->next || p->prev)) {   // keep one page per size, hand the others to any size
        unlink(p);
        p->next = g_empty;
        g_empty = p;
    }
}

size_t sizeOf(void *b)
{
    Page *p = pageOf(b);
    return p ? kSizes[p->cls] : size_t(GetPtrSize(static_cast<Ptr>(b)));
}

} // namespace

extern "C" {

void referenceMyMalloc(void) {}   // libretro's start-up code asks for its malloc by this name

void *_malloc_r(struct _reent *r, size_t n)
{
    void *p = allocate(n);
    if (!p)
        r->_errno = ENOMEM;
    return p;
}

void *_calloc_r(struct _reent *r, size_t a, size_t b)
{
    size_t n;
    if (__builtin_mul_overflow(a, b, &n)) {
        r->_errno = ENOMEM;
        return nullptr;
    }
    void *p = _malloc_r(r, n);
    if (p)
        std::memset(p, 0, n);
    return p;
}

void _free_r(struct _reent *, void *p) { release(p); }

void *_realloc_r(struct _reent *r, void *p, size_t n)
{
    if (!p)
        return _malloc_r(r, n);
    if (n == 0) {
        release(p);
        return nullptr;
    }
    const size_t old = sizeOf(p);
    if (pageOf(p) ? (n <= old && (n > old / 2 || old <= 64)) : (n <= old && n > kMaxSmall && n > old / 2))
        return p;
    void *q = _malloc_r(r, n);
    if (!q)
        return nullptr;
    std::memcpy(q, p, n < old ? n : old);
    release(p);
    return q;
}

void *malloc(size_t n) { return _malloc_r(_REENT, n); }
void free(void *p) { release(p); }
void *calloc(size_t a, size_t b) { return _calloc_r(_REENT, a, b); }
void *realloc(void *p, size_t n) { return _realloc_r(_REENT, p, n); }

void *memalign(size_t alignment, size_t n)
{
    if (alignment <= 16)
        return _malloc_r(_REENT, n);
    _REENT->_errno = ENOMEM;   // nothing in Loom asks for more
    return nullptr;
}

} // extern "C"
