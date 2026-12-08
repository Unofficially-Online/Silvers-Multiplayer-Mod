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
    status_row row = status_begin(out, capacity);
    status_int(&row, "mask", nst_mask);
    status_text(&row, "stage", nst_stage);
    status_uint(&row, "walk_thread", path_det_walk_thread);
    status_uint(&row, "threads", threads);
    status_i64(&row, "full", nst_full);
    status_u64(&row, "stores", stores);
    status_u64(&row, "held", held);
    status_u64(&row, "unbatched", unbatched);
    return status_end(&row);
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
        status_row line = status_begin(out + at, capacity - at);
        status_word(&line, "NAV_STORES_THREAD");
        status_u64(&line, "tick", tick);
        status_uint(&line, "thread", tid);
        status_text(&line, "name", s->name);
        status_text(&line, "role", tid == path_det_walk_thread ? "walk" : tid == ui_thread ? "ui" : "-");
        status_u64(&line, "stores", s->stores);
        status_u64(&line, "held", s->held);
        status_u64(&line, "batched", s->batched);
        status_u64(&line, "unbatched", s->unbatched);
        status_u64(&line, "unknown", s->unknown);
        status_u64(&line, "first", s->first_tick);
        status_u64(&line, "last", s->last_tick);
        status_text(&line, "callers", c ? callers : "-");
        status_u64(&line, "other", s->caller_other);
        status_append_text(&line, "\n");
        const int n = status_end(&line);
        if (!n) {
            break; /* a line that does not fit whole ends the rows */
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
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", nrw_installed);
    status_int(&row, "restored", nrw_restored);
    status_text(&row, "stage", nrw_stage);
    status_key(&row, "window");
    status_append_u64(&row, nrw_from);
    status_append_text(&row, ":");
    status_append_u64(&row, nrw_to);
    status_hex_u64(&row, "owner", nrw_owner_only);
    status_i64(&row, "calls_ui", nrw_calls_ui);
    status_i64(&row, "calls_other", nrw_calls_other);
    status_i64(&row, "refresh_ui", nrw_refresh_ui);
    status_i64(&row, "refresh_other", nrw_refresh_other);
    status_i64(&row, "lost", nrw_lost);
    status_i64(&row, "rows", nrw_rows);
    status_i64(&row, "dropped", nrw_dropped);
    status_i64(&row, "failures", nrw_failures);
    return status_end(&row);
}
