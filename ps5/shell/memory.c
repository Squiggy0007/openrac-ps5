/* The launcher's memory: malloc for many threads at once. SPDX-License-Identifier: GPL-3.0-or-later
 * The kit's own (malloc_shim.c) has one lock for everything and asks the system for each block above 12 KB; a dozen Python
 * interpreters then do little but wait for each other. Here every thread has a store of its own (one of 64, by its address), blocks go
 * back to the store they came from, and large blocks are kept to be used again.
 * 32 bytes before each block say what it is. Blocks above 256 KB begin on a 16 KB page. */
#include <errno.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#define EXPORT __attribute__((visibility("default")))
#define HDR 32
#define PAGE 0x4000ul
#define GRAN 0x10000ul
#define ARENA (4ul << 20)
#define SMALL_MAX (256ul << 10)
#define LARGE_MAX (64ul << 20)      /* above it: back to the system when freed */
#define KEEP (768ul << 20)          /* free large blocks kept, together */
#define SMALL_N 48                  /* 32 to 256 by 32, then four sizes to each doubling */
#define LARGE_N 80
#define STORES 64
enum { SMALL = 0x4f52534d, LARGE = 0x4f524c47, MOVED = 0x4f52414c };   /* MOVED: inside a block, off bytes in, for its alignment */

typedef struct head { uint32_t magic, cls, store, off; uint64_t total; long phys; } head;   /* off: from the start of the mapping */
_Static_assert(sizeof(head) == HDR, "32 bytes");
typedef struct node { struct node *next; } node;
typedef struct { _Alignas(128) atomic_int lock; uint8_t *cur, *end; node *free[SMALL_N]; } store;
static store g_store[STORES];
static struct { atomic_int lock; node *free[LARGE_N]; size_t kept; } g_large;
static _Atomic uint64_t g_live, g_fail;

#ifdef MEMORY_TEST
#include <sys/mman.h>
static _Atomic uintptr_t g_at = 1ul << 44;     /* on 64 KB, as the console's */
static void *map(size_t n, long *phys) { *phys = -1; void *p = mmap((void *)atomic_fetch_add(&g_at, (n + 2 * GRAN - 1) & ~(GRAN - 1)), n, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p == MAP_FAILED ? 0 : p; }
static void unmap(void *p, size_t n, long phys) { (void)phys; munmap(p, n); }
#else
extern int sceKernelMapNamedFlexibleMemory(void **, size_t, int, int, const char *);
extern int sceKernelMunmap(void *, size_t);
extern int sceKernelAllocateDirectMemory(long, long, size_t, size_t, int, long *);
extern int sceKernelMapDirectMemory(void **, size_t, int, int, long, size_t);
extern int sceKernelReleaseDirectMemory(long, size_t);
/* direct memory (cached, type 11: most of what an app has), else flexible */
static void *map(size_t n, long *phys)
{
    void *p = 0;
    *phys = -1;
    long at = 0;
    if (sceKernelAllocateDirectMemory(0, 16l << 30, n, GRAN, 11, &at) == 0) {
        if (sceKernelMapDirectMemory(&p, n, 3, 0, at, GRAN) == 0 && p) { *phys = at; return p; }
        sceKernelReleaseDirectMemory(at, n);
    }
    p = 0;
    return sceKernelMapNamedFlexibleMemory(&p, n, 3, 0, "openrac") == 0 ? p : 0;
}
static void unmap(void *p, size_t n, long phys) { sceKernelMunmap(p, n); if (phys >= 0) sceKernelReleaseDirectMemory(phys, n); }
#endif

static void take(atomic_int *l)
{
    for (unsigned n = 0; atomic_exchange_explicit(l, 1, memory_order_acquire);) {
        while (atomic_load_explicit(l, memory_order_relaxed)) {
            if (++n < 200) __builtin_ia32_pause();
            else { int e = errno; usleep(20); errno = e; }     /* its holder may be waiting for this processor */
        }
    }
}
static void give(atomic_int *l) { atomic_store_explicit(l, 0, memory_order_release); }

static unsigned my_store(void)
{
    uintptr_t t;
    __asm__("mov %%fs:0, %0" : "=r"(t));
    return (unsigned)(((uint64_t)t >> 4) * 0x9e3779b97f4a7c15ull >> 58);
}

/* n > 0; size = the class's room. steps: sizes to each doubling, as a power of two. */
static unsigned small_class(size_t n, size_t *size)
{
    if (n <= 256) { unsigned c = (unsigned)((n + 31) / 32); c = c ? c : 1; *size = c * 32ul; return c - 1; }
    unsigned top = 63u - (unsigned)__builtin_clzl(n - 1);           /* 2^top < n <= 2^(top+1) */
    size_t step = 1ul << (top - 2);
    unsigned k = (unsigned)((n - (1ul << top) + step - 1) / step);  /* 1..4 */
    *size = (1ul << top) + k * step;
    return 8 + (top - 8) * 4 + k - 1;
}
static unsigned large_class(size_t total, size_t *size)             /* above 256 KB */
{
    unsigned top = 63u - (unsigned)__builtin_clzl(total - 1);
    size_t step = 1ul << (top - 3);
    unsigned k = (unsigned)((total - (1ul << top) + step - 1) / step);
    *size = ((1ul << top) + k * step + GRAN - 1) & ~(GRAN - 1);
    return (top - 18) * 8 + k - 1;
}

static void drop_kept(void)
{
    for (unsigned c = 0; c < LARGE_N; c++) {
        take(&g_large.lock);
        node *n = g_large.free[c];
        g_large.free[c] = 0;
        for (node *k = n; k; k = k->next) g_large.kept -= ((head *)k - 1)->total + PAGE;
        give(&g_large.lock);
        while (n) {
            node *next = n->next;
            head *h = (head *)n - 1;
            size_t size = h->total + h->off;
            unmap((uint8_t *)n - h->off, size, h->phys);
            n = next;
        }
    }
}

static void *large_alloc(size_t n)
{
    size_t size;
    if (n > (1ul << 46)) { errno = ENOMEM; return 0; }
    size_t total = n + PAGE;
    unsigned c = LARGE_N;
    if (total <= LARGE_MAX) {
        c = large_class(total, &size);
        take(&g_large.lock);
        node *b = g_large.free[c];
        if (b) { g_large.free[c] = b->next; g_large.kept -= size; }
        give(&g_large.lock);
        if (b) return b;
    } else size = (total + GRAN - 1) & ~(GRAN - 1);
    long phys;
    uint8_t *p = map(size, &phys);
    if (!p) { drop_kept(); p = map(size, &phys); }
    if (!p) { atomic_fetch_add(&g_fail, 1); errno = ENOMEM; return 0; }
    atomic_fetch_add_explicit(&g_live, size, memory_order_relaxed);
    head *h = (head *)(p + PAGE) - 1;
    *h = (head){LARGE, c, 0, PAGE, size - PAGE, phys};
    return p + PAGE;
}

static void *small_alloc(size_t n)
{
    size_t size;
    const unsigned c = small_class(n, &size), s = my_store();
    store *g = &g_store[s];
    take(&g->lock);
    node *b = g->free[c];
    if (b) { g->free[c] = b->next; give(&g->lock); return b; }
    if ((size_t)(g->end - g->cur) < size + HDR) {
        long phys;
        uint8_t *a = map(ARENA, &phys);
        if (!a) { give(&g->lock); drop_kept(); a = map(ARENA, &phys); take(&g->lock); }
        if (!a) { give(&g->lock); atomic_fetch_add(&g_fail, 1); errno = ENOMEM; return 0; }
        atomic_fetch_add_explicit(&g_live, ARENA, memory_order_relaxed);
        g->cur = a; g->end = a + ARENA;
    }
    head *h = (head *)g->cur;
    g->cur += size + HDR;
    give(&g->lock);
    *h = (head){SMALL, c, s, 0, size, 0};
    return h + 1;
}

EXPORT void *malloc(size_t n) { return n <= SMALL_MAX ? small_alloc(n) : large_alloc(n); }

EXPORT void free(void *p)
{
    if (!p) return;
    head *h = (head *)p - 1;
    if (h->magic == MOVED) { p = (uint8_t *)p - h->off; h->magic = 0; h = (head *)p - 1; }
    if (h->magic == SMALL) {
        store *g = &g_store[h->store];
        take(&g->lock);
        ((node *)p)->next = g->free[h->cls];
        g->free[h->cls] = p;
        give(&g->lock);
    } else if (h->magic == LARGE) {
        const size_t size = h->total + PAGE;
        if (h->cls < LARGE_N) {
            take(&g_large.lock);
            const int keep = g_large.kept + size <= KEEP;
            if (keep) { ((node *)p)->next = g_large.free[h->cls]; g_large.free[h->cls] = p; g_large.kept += size; }
            give(&g_large.lock);
            if (keep) return;
        }
        atomic_fetch_sub_explicit(&g_live, size, memory_order_relaxed);
        unmap((uint8_t *)p - PAGE, size, h->phys);
    }   /* anything else came from the console's own library: left alone */
}

EXPORT size_t malloc_usable_size(void *p)
{
    if (!p) return 0;
    const head *h = (const head *)p - 1;
    return h->magic == SMALL || h->magic == LARGE || h->magic == MOVED ? h->total : 0;
}

EXPORT void *calloc(size_t a, size_t b)
{
    size_t n;
    if (__builtin_mul_overflow(a, b, &n)) { errno = ENOMEM; return 0; }
    void *p = malloc(n);
    if (p) memset(p, 0, n);
    return p;
}

EXPORT void *realloc(void *p, size_t n)
{
    if (!p) return malloc(n);
    if (!n) { free(p); return 0; }
    const size_t old = malloc_usable_size(p);
    if (n <= old && (old <= 4096 || n >= old / 2)) return p;
    void *q = malloc(n);
    if (!q) return n <= old ? p : 0;
    memcpy(q, p, old ? (old < n ? old : n) : (n < PAGE ? n : PAGE));
    if (old) free(p);
    return q;
}

EXPORT void *reallocarray(void *p, size_t a, size_t b)
{
    size_t n;
    if (__builtin_mul_overflow(a, b, &n)) { errno = ENOMEM; return 0; }
    return realloc(p, n);
}

EXPORT int posix_memalign(void **out, size_t align, size_t n)
{
    *out = 0;
    if (!align || align & (align - 1) || align > PAGE) return EINVAL;
    if (align <= HDR || n > SMALL_MAX) return (*out = malloc(n)) ? 0 : ENOMEM;
    uint8_t *p = malloc(n + align);
    if (!p) return ENOMEM;
    const uint32_t off = (uint32_t)(-(uintptr_t)p & (align - 1));     /* a multiple of 32 */
    if (off) {
        const size_t left = malloc_usable_size(p) - off;
        p += off;
        *((head *)p - 1) = (head){MOVED, 0, 0, off, left, 0};
    }
    *out = p;
    return 0;
}
EXPORT void *aligned_alloc(size_t align, size_t n) { void *p; int e = posix_memalign(&p, align, n); if (e) errno = e; return p; }
EXPORT void *memalign(size_t align, size_t n) { return aligned_alloc(align, n); }
EXPORT void *valloc(size_t n) { return aligned_alloc(PAGE, n); }

/* what the kit's other files ask */
void evo_alloc_stats(uint64_t *live, uint64_t *peak, uint64_t *large_n) { if (live) *live = g_live; if (peak) *peak = g_live; if (large_n) *large_n = 0; }
void openrac_memory(uint64_t *live, uint64_t *fails) { *live = g_live; *fails = g_fail; }
