/* Memory count: the process's memory and the part the gate's own code holds, as one status row.
 * A long session's X4 grows, and this row tells how much of that is the mod's own allocations.
 * Every malloc, calloc, realloc, free, VirtualAlloc and VirtualFree in the gate goes through a counter.
 * Always on: the wrappers are compiled in. The probe logs a MEMORY row every native_gate_memory_rows ticks
 * (absent: 1800, one game minute; false: none), and the session info box shows the private bytes.
 * Limits: VirtualAlloc bytes are what the gate asked for, an upper bound; X4's own memory is not split up.
 * History: docs/native/history/mem_count.md */

/* Entry points.
 * The gate.* methods are in diagnostics/lua/mem_count_lua.h.
 *   malloc, calloc, realloc, free       every module of the gate: the macros at the end of this file
 *   VirtualAlloc, VirtualFree           every module of the gate: the same calls, counted
 *   memory_status(out, capacity)        lua_memory_status: gate.memory_status()
 * Include it first in core/gate.c, after the system headers: the macros must be seen by every module. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_memory_rows   the probe's MEMORY row every N ticks; absent 1800, false none (measurement)
 *   Status: memory_status, one row; tools/dev/memgrow.py and the session info box read its keys. */

#ifndef LOCKSTEP_MEM_COUNT_H
#define LOCKSTEP_MEM_COUNT_H
#include <stdlib.h>
#include <malloc.h>
#include <psapi.h>
#include "diagnostics/status_builder.h" /* memory_status; core/gate.c includes this file first */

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
static LPVOID WINAPI memc_virtual_alloc(LPVOID at, SIZE_T size, DWORD type, DWORD protect) {
    LPVOID p = (VirtualAlloc)(at, size, type, protect);
    if (p && (type & MEM_COMMIT)) {
        InterlockedExchangeAdd64(&memc_virtual_live, (LONG64)((size + 0xfffu) & ~(SIZE_T)0xfffu));
        if (type & MEM_RESERVE) {
            InterlockedIncrement64(&memc_virtual_regions);
        }
    } else if (p && (type & MEM_RESERVE)) {
        InterlockedIncrement64(&memc_virtual_regions);
    }
    return p;
}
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
        }
    }
    return ok;
}

/* ---- Status row ---- */

typedef BOOL(WINAPI *memc_counters_fn)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
/* The process's figures (" process=unread" when the system call fails) and the gate's counters. */
static int memory_status(char *out, size_t capacity) {
    static memc_counters_fn counters;
    if (!counters) {
        counters = (memc_counters_fn)(void (*)(void))GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                                                    "K32GetProcessMemoryInfo");
    }
    PROCESS_MEMORY_COUNTERS_EX m;
    memset(&m, 0, sizeof(m));
    m.cb = sizeof(m);
    const int got = counters && counters(GetCurrentProcess(), (PPROCESS_MEMORY_COUNTERS)&m, sizeof(m));
    status_row row = status_begin(out, capacity);
    status_u64(&row, "private", got ? m.PrivateUsage : 0);
    status_u64(&row, "ws", got ? m.WorkingSetSize : 0);
    status_u64(&row, "peak_ws", got ? m.PeakWorkingSetSize : 0);
    status_i64(&row, "heap", memc_heap_live);
    status_i64(&row, "heap_n", memc_heap_blocks);
    status_i64(&row, "heap_in", memc_heap_in);
    status_i64(&row, "heap_out", memc_heap_out);
    status_i64(&row, "virtual", memc_virtual_live);
    status_key(&row, "virtual_n");
    status_append_i64(&row, memc_virtual_regions);
    status_append_text(&row, got ? "" : " process=unread");
    return status_end(&row);
}

/* ---- The macros (last: every later module calls the wrappers) ---- */

#define malloc(n) memc_malloc(n)
#define calloc(n, size) memc_calloc(n, size)
#define realloc(p, n) memc_realloc(p, n)
#define free(p) memc_free(p)
#define VirtualAlloc(at, size, type, protect) memc_virtual_alloc(at, size, type, protect)
#define VirtualFree(at, size, type) memc_virtual_free(at, size, type)
#endif
