/* Nav refresh watch: two diagnostics on the local hold's hook (determinism/navigation/nav_local_hold.h).
 * The watch writes a NAV_REFRESH row for each call that refreshes in a window of ticks: who asked, and when.
 * The store counts tally each thread's refreshes off the walk; the store owner holds them.
 * Turn on: native_gate_nav_refresh_watch = {from, to} and native_gate_nav_stores, both off (diagnostic).
 * Limits: Windows gate. They arm before the first admitted step, and install the hook if the hold has not.
 * History: docs/native/history/nav_refresh_watch.md */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in diagnostics/watches/lua/nav_refresh_watch_lua.h.
 *   nrw_arm(from, to)           lua_nav_refresh_watch: the watch's window; its rows go to the crash notes
 *   nst_arm(mask)               lua_nav_stores: 1 count, 2 the batched split, 4 the store owner
 *   nrw_window(from, to)        lua_nav_refresh_watch_window: the probe's handover callback moves the window
 *   nrw_append, nrw_flush       the hook, the hold and nrw_check: a row in, the rows to the sink
 *   nst_note, nst_walk_call, nst_holds   the hook: a call counted, the walk's own call, the owner's decision
 *   nst_status, nst_rows, nrw_status   the Lua status and row functions */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_nav_refresh_watch            diagnostic, off: {from, to}, NAV_REFRESH rows in that window
 *   native_gate_nav_refresh_watch_owner      diagnostic, off: rows for one runtime ID, with the stack
 *   native_gate_nav_refresh_watch_handover   diagnostic, off: N, the window H-N..H+N once a join's H is known
 *   native_gate_nav_stores                   diagnostic, off: true or 'batched', refreshes off the walk
 *   native_gate_nav_store_owner              diagnostic, off: only the walk's thread may refresh
 *   Status: nst_status (NAV_STORES), nrw_status (NAV_REFRESH_WATCH_ARMED and _STOP); rows: nst_rows
 *   (NAV_STORES_THREAD), NAV_REFRESH rows to the crash notes. */

/* The hook and the hold these two ride on. */
#include "determinism/navigation/nav_local_hold.h"

/* ---- The watch's buffer ---- */

/* The watch's rows: any thread appends under nrw_lock; the gate tick flushes them to the crash notes. */
#define NRW_CAP ((size_t)32 << 20)
static void (*nrw_sink)(const char *, int);
static SRWLOCK nrw_lock = SRWLOCK_INIT;
static char *nrw_buffer;
static size_t nrw_used, nrw_capacity;
/* Appends a row to the buffer, which grows up to NRW_CAP; a row that does not fit counts as dropped. */
static void nrw_append(const char *row, int n) {
    AcquireSRWLockExclusive(&nrw_lock);
    if (nrw_used + (size_t)n > nrw_capacity && nrw_capacity < NRW_CAP) {
        size_t want = nrw_capacity ? nrw_capacity * 2 : (size_t)1 << 20;
        while (want < nrw_used + (size_t)n) {
            want *= 2;
        }
        char *grown = (char *)realloc(nrw_buffer, want);
        if (grown) {
            nrw_buffer = grown;
            nrw_capacity = want;
        }
    }
    if (nrw_used + (size_t)n <= nrw_capacity) {
        memcpy(nrw_buffer + nrw_used, row, (size_t)n);
        nrw_used += (size_t)n;
        InterlockedIncrement64(&nrw_rows);
    } else {
        InterlockedIncrement64(&nrw_dropped);
    }
    ReleaseSRWLockExclusive(&nrw_lock);
}
/* The buffer to the sink (the gate tick). */
static void nrw_flush(void) {
    if (!nrw_sink) {
        return;
    }
    AcquireSRWLockExclusive(&nrw_lock);
    if (nrw_used) {
        nrw_sink(nrw_buffer, (int)nrw_used);
        nrw_used = 0;
    }
    ReleaseSRWLockExclusive(&nrw_lock);
}

/* ---- NAV_STORES and the store owner ---- */

/* Each call that would refresh outside the walk, counted on its thread's slot: the thread's name, stored or
 * held, in the walk's set or not, its first callers. One writer per slot (its own thread); the probe reads
 * them on the UI thread, so a count may lag by a call. The store owner holds any other thread's refresh. */
#define NST_THREADS 48u
#define NST_CALLERS 4u
typedef struct {
    volatile LONG tid;
    char name[40];
    uint64_t stores, held, batched, unbatched, unknown, caller_other, first_tick, last_tick;
    uintptr_t caller[NST_CALLERS];
    uint64_t caller_n[NST_CALLERS];
} nst_slot;
static nst_slot nst_slots[NST_THREADS];
static volatile LONG64 nst_full;
static const char *nst_stage = "idle";
typedef HRESULT(WINAPI *nst_describe_fn)(HANDLE, PWSTR *);
static nst_describe_fn nst_describe;
/* The calling thread's name (X4 names its workers), printable; "-" without one. */
static void nst_name(char *out, size_t capacity) {
    PWSTR wide = NULL;
    size_t n = 0;
    if (nst_describe && SUCCEEDED(nst_describe(GetCurrentThread(), &wide)) && wide) {
        for (; wide[n] && n + 1 < capacity; n++) {
            const WCHAR c = wide[n];
            out[n] = (char)(c > 32 && c < 127 ? c : '_');
        }
        LocalFree(wide);
    }
    if (!n && capacity > 1) {
        out[n++] = '-';
    }
    out[n] = 0;
}
/* The calling thread's slot, taken at its first call; NULL when all are taken. */
static nst_slot *nst_slot_for(DWORD me) {
    for (unsigned i = 0; i < NST_THREADS; i++) {
        nst_slot *s = &nst_slots[i];
        const LONG tid = s->tid;
        if (tid == (LONG)me) {
            return s;
        }
        if (!tid && InterlockedCompareExchange(&s->tid, (LONG)me, 0) == 0) {
            nst_name(s->name, sizeof(s->name));
            return s;
        }
    }
    InterlockedIncrement64(&nst_full);
    return NULL;
}
/* One call that would refresh, on its thread's slot. */
static void nst_note(DWORD me, uintptr_t caller, uintptr_t controller, int held, uint64_t tick) {
    nst_slot *s = nst_slot_for(me);
    if (!s) {
        return;
    }
    if (held) {
        ++s->held;
    } else {
        ++s->stores;
    }
    const int in = path_det_set_has(controller);
    if (in < 0) {
        ++s->unknown;
    } else if (in) {
        ++s->batched;
    } else {
        ++s->unbatched;
    }
    unsigned i = 0;
    while (i < NST_CALLERS && s->caller_n[i] && s->caller[i] != caller) {
        ++i;
    }
    if (i == NST_CALLERS) {
        ++s->caller_other;
    } else {
        s->caller[i] = caller;
        ++s->caller_n[i];
    }
    if (!s->first_tick) {
        s->first_tick = tick ? tick : 1;
    }
    s->last_tick = tick;
}
/* 1: the call is the walk's own (the MoveWorker inside the walk): it runs, uncounted (the walk counts it). */
static int nst_walk_call(DWORD me) {
    return path_det_walking && me == path_det_walk_thread;
}
/* The store owner's decision for a call that would refresh: hold it unless the thread is the walk's. */
static int nst_holds(DWORD me) {
    return nst_owner_on && me != path_det_walk_thread;
}

/* ---- Arming the watch and the store counts ---- */

/* gate.nav_refresh_watch(from,to): UI thread, before the first admitted frame. Armed again with the same
 * window it answers 1 and changes nothing, since the probe's arming block runs twice; another window is
 * refused. The hook may be in place already for the hold: the watch then only opens its window. */
static int nrw_arm(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        if (!nrw_watching) {
            nrw_stage = "window";
        }
        return 0;
    }
    if (nrw_watching) {
        return stats.active && (uint64_t)from == nrw_from && (uint64_t)to == nrw_to;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        nrw_stage = "state";
        return 0;
    }
    nrw_calls_ui = nrw_calls_other = nrw_refresh_ui = nrw_refresh_other = nrw_lost = nrw_rows = nrw_dropped =
            nrw_failures = 0;
    nrw_from = (uint64_t)from;
    nrw_to = (uint64_t)to;
    InterlockedExchange(&nrw_watching, 1);
    if (!nrw_install()) {
        InterlockedExchange(&nrw_watching, 0);
        nrw_from = nrw_to = 0;
        return 0;
    }
    return 1;
}
/* gate.nav_stores(mask): 1 count, 2 also the batched split (the walk's set), 4 the store owner. UI thread,
 * before the first admitted frame, with the hook. Again with the same mask: 1; another: refused. */
static LONG nst_mask;
static int nst_arm(unsigned mask) {
    if (!mask || mask > 7 || ((mask & 2) && !(mask & 1))) {
        nst_stage = "mask";
        return 0;
    }
    if (nst_mask) {
        return (unsigned)nst_mask == mask;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        nst_stage = "state";
        return 0;
    }
    if ((mask & 2) && !path_det_armed) {
        nst_stage = "no_walk";
        return 0;
    }
    if ((mask & 4) && !(path_det_armed && (path_det_mask & PATH_DET_REFRESH_BIT))) {
        nst_stage = "no_walk";
        return 0;
    }
    if (!nst_describe) {
        HMODULE k = GetModuleHandleA("kernelbase.dll");
        if (!k) {
            k = GetModuleHandleA("kernel32.dll");
        }
        if (k) {
            nst_describe = (nst_describe_fn)(void *)GetProcAddress(k, "GetThreadDescription");
        }
    }
    memset(nst_slots, 0, sizeof(nst_slots));
    nst_full = 0;
    if (!nrw_install()) {
        nst_stage = nrw_stage;
        return 0;
    }
    if (mask & 2) {
        InterlockedExchange(&path_det_set_on, 1);
    }
    nst_mask = (LONG)mask;
    if (mask & 1) {
        InterlockedExchange(&nst_counting, 1);
    }
    if (mask & 4) {
        InterlockedExchange(&nst_owner_on, 1);
    }
    nst_stage = "armed";
    return 1;
}
/* The NAV_STORES status row: the slots' sums. */
static int nst_status(char *out, size_t capacity) {
    uint64_t stores = 0, held = 0, unbatched = 0;
    unsigned threads = 0;
    for (unsigned i = 0; i < NST_THREADS; i++) {
        if (nst_slots[i].tid) {
            ++threads;
            stores += nst_slots[i].stores;
            held += nst_slots[i].held;
            unbatched += nst_slots[i].unbatched;
        }
    }
    const int n = snprintf(
            out, capacity,
            "mask=%ld stage=%s walk_thread=%lu threads=%u full=%lld stores=%llu held=%llu unbatched=%llu",
            (long)nst_mask, nst_stage, (unsigned long)path_det_walk_thread, threads, (long long)nst_full,
            (unsigned long long)stores, (unsigned long long)held, (unsigned long long)unbatched);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
/* One NAV_STORES_THREAD line per thread that asked: its id, name, role (walk, ui), the counts, its first
 * four callers (image offsets) with their counts. */
static size_t nst_rows(char *out, size_t capacity, uint64_t tick) {
    size_t at = 0;
    for (unsigned i = 0; i < NST_THREADS; i++) {
        const nst_slot *s = &nst_slots[i];
        if (!s->tid) {
            continue;
        }
        char callers[NST_CALLERS * 28];
        size_t c = 0;
        callers[0] = 0;
        for (unsigned j = 0; j < NST_CALLERS && s->caller_n[j]; j++) {
            c += (size_t)snprintf(callers + c, sizeof(callers) - c, "%s%llx:%llu", j ? "," : "",
                                  (unsigned long long)s->caller[j], (unsigned long long)s->caller_n[j]);
        }
        const DWORD tid = (DWORD)s->tid;
        const int n = snprintf(
                out + at, capacity - at,
                "NAV_STORES_THREAD tick=%llu thread=%lu name=%s role=%s stores=%llu held=%llu batched=%llu "
                "unbatched=%llu unknown=%llu first=%llu last=%llu callers=%s other=%llu\n",
                (unsigned long long)tick, (unsigned long)tid, s->name,
                tid == path_det_walk_thread ? "walk"
                : tid == ui_thread          ? "ui"
                                            : "-",
                (unsigned long long)s->stores, (unsigned long long)s->held, (unsigned long long)s->batched,
                (unsigned long long)s->unbatched, (unsigned long long)s->unknown,
                (unsigned long long)s->first_tick, (unsigned long long)s->last_tick, c ? callers : "-",
                (unsigned long long)s->caller_other);
        if (n <= 0 || (size_t)n >= capacity - at) {
            break;
        }
        at += (size_t)n;
    }
    return at;
}
/* gate.nav_refresh_watch_window(from,to): another window for an armed watch. The probe's handover callback
 * sets H-N..H+N once H is known, the same tick on every client. */
static int nrw_window(double from, double to) {
    if (!nrw_watching || !isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to ||
        from < 1 || to < from || to > 1e9) {
        return 0;
    }
    nrw_from = (uint64_t)from;
    nrw_to = (uint64_t)to;
    return 1;
}

/* ---- The watch's status ---- */

static int nrw_status(char *out, size_t capacity) {
    const int n = snprintf(
            out, capacity,
            "installed=%d restored=%d stage=%s window=%llu:%llu owner=%llx calls_ui=%lld calls_other=%lld refresh_ui=%lld refresh_other=%lld lost=%lld rows=%lld dropped=%lld failures=%lld",
            nrw_installed, nrw_restored, nrw_stage, (unsigned long long)nrw_from, (unsigned long long)nrw_to,
            (unsigned long long)nrw_owner_only, (long long)nrw_calls_ui, (long long)nrw_calls_other,
            (long long)nrw_refresh_ui, (long long)nrw_refresh_other, (long long)nrw_lost, (long long)nrw_rows,
            (long long)nrw_dropped, (long long)nrw_failures);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
