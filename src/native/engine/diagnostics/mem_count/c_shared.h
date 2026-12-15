/* Memory count, the part both builds keep in C: the counters, the counting wrappers and the macros that
 * route every later module's malloc, calloc, realloc, free, VirtualAlloc and VirtualFree through them.
 * Every C module calls them by macro, so they stay C; the Rust status row reads the counters by C name.
 * Module: diagnostics/mem_count.h. */

#ifndef LOCKSTEP_MEM_COUNT_C_SHARED_H
#define LOCKSTEP_MEM_COUNT_C_SHARED_H
#include <stdlib.h>
#include <malloc.h>
#include <psapi.h>
#ifndef X4MP_ALL_RUST_DLL
#include "diagnostics/status_builder.h" /* C row writers and the native reference tests */
#endif

/* ---- Counters (any thread, interlocked) ---- */

static volatile LONG64 memc_heap_live, memc_heap_blocks, memc_heap_in, memc_heap_out, memc_virtual_live,
        memc_virtual_regions;

/* ---- Heap wrappers ---- */

static void memc_heap_add(void *p) {
    if (!p) {
        return;
    }
    const LONG64 n = (LONG64)_msize(p);
    InterlockedExchangeAdd64(&memc_heap_live, n);
    InterlockedExchangeAdd64(&memc_heap_in, n);
    InterlockedIncrement64(&memc_heap_blocks);
}
static void memc_heap_sub(void *p) {
    if (!p) {
        return;
    }
    const LONG64 n = (LONG64)_msize(p);
    InterlockedExchangeAdd64(&memc_heap_live, -n);
    InterlockedExchangeAdd64(&memc_heap_out, n);
    InterlockedDecrement64(&memc_heap_blocks);
}
static void *memc_malloc(size_t n) {
    void *p = (malloc)(n);
    memc_heap_add(p);
    return p;
}
static void *memc_calloc(size_t n, size_t size) {
    void *p = (calloc)(n, size);
    memc_heap_add(p);
    return p;
}
static void memc_free(void *p) {
    memc_heap_sub(p);
    (free)(p);
}
static void *memc_realloc(void *p, size_t n) {
    const size_t before = p ? _msize(p) : 0;
    void *q = (realloc)(p, n);
    if (q) { /* moved or resized: the old block is gone, the new one held */
        const LONG64 after = (LONG64)_msize(q);
        InterlockedExchangeAdd64(&memc_heap_live, after - (LONG64)before);
        InterlockedExchangeAdd64(&memc_heap_in, after);
        InterlockedExchangeAdd64(&memc_heap_out, (LONG64)before);
        if (!p) {
            InterlockedIncrement64(&memc_heap_blocks);
        }
    } else if (p && !n) { /* realloc(p,0) freed p */
        InterlockedExchangeAdd64(&memc_heap_live, -(LONG64)before);
        InterlockedExchangeAdd64(&memc_heap_out, (LONG64)before);
        InterlockedDecrement64(&memc_heap_blocks);
    }
    return q;
}

/* ---- Virtual memory wrappers ---- */

/* The committed bytes of the allocation that starts at base (its regions up to the next allocation). */
static SIZE_T memc_committed(void *base) {
    SIZE_T total = 0;
    unsigned char *at = (unsigned char *)base;
    MEMORY_BASIC_INFORMATION m;
    while (VirtualQuery(at, &m, sizeof(m)) == sizeof(m) && m.AllocationBase == base) {
        if (m.State == MEM_COMMIT) {
            total += m.RegionSize;
        }
        at = (unsigned char *)m.BaseAddress + m.RegionSize;
    }
    return total;
}
/* A commit is counted per call, also of pages already committed: an upper bound. */
/* Record the source of large committed regions for the release report. */
#define MEMC_SITE_MIN ((SIZE_T)1 << 20)
#define MEMC_SITES 256u
typedef struct {
    void *base;
    SIZE_T bytes;
    const char *file;
    int line;
} memc_site_t;
static struct {
    memc_site_t sites[MEMC_SITES];
    SRWLOCK site_lock;
    volatile LONG64 sites_dropped;
} memc_regions = {.site_lock = SRWLOCK_INIT};
static void memc_site_add(void *base, SIZE_T bytes, const char *file, int line) {
    AcquireSRWLockExclusive(&memc_regions.site_lock);
    unsigned i = 0;
    while (i < MEMC_SITES && memc_regions.sites[i].base) {
        i++;
    }
    if (i < MEMC_SITES) {
        memc_regions.sites[i] = (memc_site_t){base, bytes, file, line};
    } else {
        InterlockedIncrement64(&memc_regions.sites_dropped);
    }
    ReleaseSRWLockExclusive(&memc_regions.site_lock);
}
static void memc_site_remove(void *base) {
    AcquireSRWLockExclusive(&memc_regions.site_lock);
    for (unsigned i = 0; i < MEMC_SITES; i++) {
        if (memc_regions.sites[i].base == base) {
            memset(&memc_regions.sites[i], 0, sizeof(memc_regions.sites[i]));
            break;
        }
    }
    ReleaseSRWLockExclusive(&memc_regions.site_lock);
}
static LPVOID WINAPI memc_virtual_alloc_at(LPVOID at, SIZE_T size, DWORD type, DWORD protect,
                                           const char *file, int line) {
    LPVOID p = (VirtualAlloc)(at, size, type, protect);
    if (p && (type & MEM_COMMIT)) {
        InterlockedExchangeAdd64(&memc_virtual_live, (LONG64)((size + 0xfffu) & ~(SIZE_T)0xfffu));
        if (type & MEM_RESERVE) {
            InterlockedIncrement64(&memc_virtual_regions);
        }
    } else if (p && (type & MEM_RESERVE)) {
        InterlockedIncrement64(&memc_virtual_regions);
    }
    if (p && (type & MEM_RESERVE) && (type & MEM_COMMIT) && size >= MEMC_SITE_MIN) {
        memc_site_add(p, size, file, line);
    }
    return p;
}
/* The Rust allocator also reaches this ledger through x4/rust_bridge.h.
 * Reports use only the basename. Keep absolute build paths out of the DLL and its digest. */
#define memc_virtual_alloc(at, size, type, protect) \
    memc_virtual_alloc_at(at, size, type, protect, __FILE_NAME__, __LINE__)
static BOOL WINAPI memc_virtual_free(LPVOID at, SIZE_T size, DWORD type) {
    SIZE_T gone = 0;
    if (at && (type & MEM_RELEASE)) {
        gone = memc_committed(at);
    } else if (at && (type & MEM_DECOMMIT)) {
        gone = (size + 0xfffu) & ~(SIZE_T)0xfffu;
    }
    const BOOL ok = (VirtualFree)(at, size, type);
    if (ok) {
        InterlockedExchangeAdd64(&memc_virtual_live, -(LONG64)gone);
        if (type & MEM_RELEASE) {
            InterlockedDecrement64(&memc_virtual_regions);
            memc_site_remove(at);
        }
    }
    return ok;
}

/* Report the largest live sites and total bytes across all sites. */
static int memc_sites_text(char *out, size_t capacity, unsigned most, LONG64 *held) {
    memc_site_t copy[MEMC_SITES];
    AcquireSRWLockShared(&memc_regions.site_lock);
    memcpy(copy, memc_regions.sites, sizeof(copy));
    ReleaseSRWLockShared(&memc_regions.site_lock);
    LONG64 total = 0;
    for (unsigned i = 0; i < MEMC_SITES; i++) {
        if (copy[i].base) {
            total += (LONG64)copy[i].bytes;
        }
    }
    if (held) {
        *held = total;
    }
    int n = 0;
    if (capacity) {
        out[0] = 0;
    }
    for (unsigned k = 0; k < most; k++) {
        unsigned best = MEMC_SITES;
        for (unsigned i = 0; i < MEMC_SITES; i++) {
            if (copy[i].base && (best == MEMC_SITES || copy[i].bytes > copy[best].bytes)) {
                best = i;
            }
        }
        if (best == MEMC_SITES) {
            break;
        }
        const char *name = copy[best].file ? copy[best].file : "?";
        for (const char *c = name; *c; c++) {
            if (*c == '/' || *c == '\\') {
                name = c + 1;
            }
        }
        const int w = snprintf(out + n, capacity - (size_t)n, "%s%s:%d=%.1f", n ? "," : "", name,
                               copy[best].line, (double)copy[best].bytes / 1048576.0);
        if (w < 0 || (size_t)(n + w) >= capacity) {
            break;
        }
        n += w;
        copy[best].base = NULL;
    }
    return n;
}

/* Remember the address of each owning pointer once so that a resized buffer releases its latest
 * allocation. The owner outlives the session. Heap blocks and virtual allocations use different
 * release functions. */
#define MEMC_SESSION_MAX 128u
static struct {
    void *owner[MEMC_SESSION_MAX];
    unsigned char heap[MEMC_SESSION_MAX];
    unsigned n, lost;
    SRWLOCK lock;
} memc_session = {.lock = SRWLOCK_INIT};
static void memc_session_keep(void *owner, int heap) {
    AcquireSRWLockExclusive(&memc_session.lock);
    unsigned i = 0;
    while (i < memc_session.n && memc_session.owner[i] != owner) {
        i++;
    }
    if (i == memc_session.n) {
        if (i < MEMC_SESSION_MAX) {
            memc_session.owner[i] = owner;
            memc_session.heap[i] = (unsigned char)(heap != 0);
            memc_session.n++;
        } else {
            memc_session.lost++;
        }
    }
    ReleaseSRWLockExclusive(&memc_session.lock);
}
#define SESSION_BUFFER(var) memc_session_keep((void *)&(var), 0)
#define SESSION_HEAP(var) memc_session_keep((void *)&(var), 1)
/* Release each unique allocation, clear every owner and return the bytes freed. */
static LONG64 memc_session_free(unsigned *buffers) {
    LONG64 bytes = 0;
    unsigned n = 0;
    void *done[MEMC_SESSION_MAX];
    unsigned ndone = 0;
    AcquireSRWLockExclusive(&memc_session.lock);
    for (unsigned i = 0; i < memc_session.n; i++) {
        void *p;
        memcpy(&p, memc_session.owner[i], sizeof(p));
        if (!p) {
            continue;
        }
        void *const none = NULL;
        memcpy(memc_session.owner[i], &none, sizeof(none));
        int seen = 0;
        for (unsigned k = 0; k < ndone; k++) {
            if (done[k] == p) {
                seen = 1;
            }
        }
        if (seen) {
            continue;   /* two pointers to one buffer: freed once */
        }
        done[ndone++] = p;
        if (memc_session.heap[i]) {
            bytes += (LONG64)_msize(p);
            memc_free(p);
        } else {
            bytes += (LONG64)memc_committed(p);
            memc_virtual_free(p, 0, MEM_RELEASE);
        }
        n++;
    }
    ReleaseSRWLockExclusive(&memc_session.lock);
    if (buffers) {
        *buffers = n;
    }
    return bytes;
}

/* Keep duplicate handles until workers finish. If any handle was lost, the release check must refuse. */
#define MEMC_THREADS 128u
static struct {
    HANDLE threads[MEMC_THREADS];
    volatile LONG threads_lost;
    SRWLOCK thread_lock;
} memc_workers = {.thread_lock = SRWLOCK_INIT};
static HANDLE memc_track_thread(HANDLE h) {
    if (!h) {
        return h;
    }
    HANDLE own = NULL;
    if (!DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &own, SYNCHRONIZE, FALSE, 0)) {
        InterlockedExchange(&memc_workers.threads_lost, 1);
        return h;
    }
    AcquireSRWLockExclusive(&memc_workers.thread_lock);
    unsigned i = 0;
    for (; i < MEMC_THREADS; i++) {
        if (memc_workers.threads[i] && WaitForSingleObject(memc_workers.threads[i], 0) == WAIT_OBJECT_0) {
            CloseHandle(memc_workers.threads[i]);
            memc_workers.threads[i] = NULL;
        }
        if (!memc_workers.threads[i]) {
            break;
        }
    }
    if (i < MEMC_THREADS) {
        memc_workers.threads[i] = own;
    } else {
        CloseHandle(own);
        InterlockedExchange(&memc_workers.threads_lost, 1);
    }
    ReleaseSRWLockExclusive(&memc_workers.thread_lock);
    return h;
}
static int memc_threads_alive(void) {
    if (InterlockedCompareExchange(&memc_workers.threads_lost, 0, 0)) {
        return -1;
    }
    int alive = 0;
    AcquireSRWLockExclusive(&memc_workers.thread_lock);
    for (unsigned i = 0; i < MEMC_THREADS; i++) {
        if (memc_workers.threads[i]) {
            if (WaitForSingleObject(memc_workers.threads[i], 0) == WAIT_OBJECT_0) {
                CloseHandle(memc_workers.threads[i]);
                memc_workers.threads[i] = NULL;
            } else {
                alive++;
            }
        }
    }
    ReleaseSRWLockExclusive(&memc_workers.thread_lock);
    return alive;
}
#define CreateThread(attributes, stack, start, arg, flags, id) \
    memc_track_thread((CreateThread)(attributes, stack, start, arg, flags, id))

/* ---- The macros (last: every later module calls the wrappers) ---- */

#define malloc(n) memc_malloc(n)
#define calloc(n, size) memc_calloc(n, size)
#define realloc(p, n) memc_realloc(p, n)
#define free(p) memc_free(p)
#define VirtualAlloc(at, size, type, protect) memc_virtual_alloc(at, size, type, protect)
#define VirtualFree(at, size, type) memc_virtual_free(at, size, type)
#endif
