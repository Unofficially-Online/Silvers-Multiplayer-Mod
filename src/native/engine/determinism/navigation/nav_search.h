/* Nav search: X4's nav graph search stops after a count of its own steps, not after wall-clock time.
 * X4 gives every search a time limit (0.1 s for dock paths and routes), so whether a search found a path
 * depended on how fast its PC ran it. Here the search loop's two clock reads come to us: within its budget
 * (limit x NAVS_RATE steps) no time has passed, beyond it an age past every limit, and X4 gives up as at its
 * own time-out, after the same number of nodes on every PC. 'observe' keeps X4's clock and counts.
 * On in every session: native_gate_nav_search = 'steps' (Windows gate; off in mixed sessions). Stop: 252.
 * Diagnostic: native_gate_nav_search_watch = {from, to}, one NAV_SEARCH row per search in that tick window.
 * History: docs/native/history/nav_search.md */

#ifndef X4MP_RUST_NAV_SEARCH /* the C module; Rust: src/native/rust/engine */

/* How it works.
 * The loop's two counter reads (call [rip+disp32]) point at slots on our page; the instructions keep their
 * length, so a thread inside one returns to X4's code either way. The start resets the thread's step count
 * and sets its budget from the limit; every step counts one. The watch's wrapper sits at the search's entry
 * and knows the caller and the result. The page stays after the restore: a thread may be inside. */

/* Entry points (callers in core/gate.c).
 *   navs_arm(mode, rate)               gate.nav_search: UI thread, before the first admitted frame
 *   navs_watch_arm(from, to)           gate.nav_search_watch: after the arm
 *   navs_start, navs_step              called by X4 through the loop's two counter reads, any thread
 *   navs_hook(...)                     called by X4 at the search's entry while the watch is on
 *   navs_check()                       every gate tick: flushes the rows; the sites still ours, else stop 252
 *   navs_owned()                       the gate's checks of every patched site
 *   navs_overlaps, navs_unpatch_copy   fp_patch_view: other modules' pins see X4's bytes
 *   navs_restore()                     at the stop
 *   navs_status(out, capacity)         gate.nav_search_status: the NAV_SEARCH status
 * The gate.* methods are in determinism/navigation/lua/nav_search_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_nav_search         'steps' (default) | 'observe'
 *   native_gate_nav_search_rate    steps a second of limit (default NAVS_RATE)
 *   native_gate_nav_search_watch   diagnostic: {from, to}
 * Stop reason 252 (NAVS_STOP_REASON): a site changed at a gate tick. */

/* ---- X4 facts, constants, X4's search entry and its callers ---- */

#include "determinism/navigation/nav_search/types.h"
#include "determinism/navigation/nav_search/c_kept_site.h"

/* Set on the UI thread at arm and restore; navs_any is read by any thread (the original-byte view). */
static int navs_installed, navs_restored, navs_wrapped, navs_mode;
static volatile LONG navs_any;
static uint64_t navs_rate = NAVS_RATE, navs_from, navs_to;
static const char *navs_stage = "idle";
/* Interlocked counters. */
static volatile LONG64 navs_searches, navs_steps, navs_stops, navs_timeouts, navs_max_steps, navs_max_free,
        navs_rows, navs_dropped, navs_failures, navs_calls_seen;
/* NAV_SEARCH rows: the sink (set at configuration time) and the buffer under navs_lock. */
static void (*navs_sink)(const char *, int);
static SRWLOCK navs_lock = SRWLOCK_INIT;
static char *navs_buffer;
static size_t navs_used, navs_capacity;

/* ---- One thread's search ---- */

static _Thread_local navs_thread_t navs_t;
static double navs_tick_seconds; /* read at the arm (tests: their own) */
static uint64_t navs_budget(double limit) {
    if (!(limit > NAVS_UNLIMITED) || !isfinite(limit)) {
        return UINT64_MAX;
    }
    const double b = limit * (double)navs_rate + 0.5;
    return b < 1 ? 1 : b > 1e18 ? (uint64_t)1e18 : (uint64_t)b;
}
static void navs_max(volatile LONG64 *at, LONG64 v) {
    LONG64 now = *at;
    while (v > now) {
        const LONG64 was = InterlockedCompareExchange64(at, v, now);
        if (was == now) {
            break;
        }
        now = was;
    }
}
/* The end of the thread's loop run (at its next start, or the wrapper's return): its nodes (a stopped
 * run: those taken before the stop) into the sums; one that ended by itself (a path, or the open set
 * empty) sets the largest such count. */
static void navs_close(void) {
    if (!navs_t.open) {
        return;
    }
    const uint64_t nodes = navs_t.stop ? navs_t.stop_steps : navs_t.steps;
    InterlockedAdd64(&navs_steps, (LONG64)nodes);
    navs_max(&navs_max_steps, (LONG64)nodes);
    if (!navs_t.stop) {
        navs_max(&navs_max_free, (LONG64)nodes);
    }
    navs_t.total += nodes;
    navs_t.open = 0;
}

/* ---- The counter reads ---- */

/* The loop's start: X4's counter read, and the thread's count reset with its
 * budget. frame: the loop's rbp. */
static __attribute__((noinline)) BOOL WINAPI navs_start(LARGE_INTEGER *out, const unsigned char *frame) {
    navs_close();
    double limit = NAVS_UNLIMITED - 1;
    if (frame) {
        memcpy(&limit, frame + NAVS_LIMIT_AT, 8);
    }
    navs_t.steps = 0;
    navs_t.stop = 0;
    navs_t.stop_steps = 0;
    navs_t.limit = limit;
    navs_t.budget = navs_budget(limit);
    navs_t.open = 1;
    navs_t.runs++;
    InterlockedIncrement64(&navs_searches);
    return QueryPerformanceCounter(out);
}
/* A step: 'steps' answers with the start (no time passed) within the budget and with an age past
 * every limit beyond it; 'observe' reads the clock and notes the step at which X4's own comparison
 * gives up. start: the loop's rbx. */
static __attribute__((noinline)) BOOL WINAPI navs_step(LARGE_INTEGER *out, LONGLONG start) {
    const uint64_t s = ++navs_t.steps;
    if (navs_mode == NAVS_STEPS) {
        if (s > navs_t.budget) {
            out->QuadPart = start + NAVS_PAST;
            if (!navs_t.stop) {
                navs_t.stop = 'b';
                navs_t.stop_steps = s - 1;
                InterlockedIncrement64(&navs_stops);
            }
        } else {
            out->QuadPart = start;
        }
        return TRUE;
    }
    const BOOL r = QueryPerformanceCounter(out);
    if (r && navs_t.limit > NAVS_UNLIMITED && !navs_t.stop) {
        const double age = (double)(out->QuadPart - start) * navs_tick_seconds; /* 0x108f4ca..0x108f4dd */
        if (age > navs_t.limit) {
            navs_t.stop = 't';
            navs_t.stop_steps = s - 1;
            InterlockedIncrement64(&navs_timeouts);
        }
    }
    return r;
}

/* ---- Rows ---- */

static void navs_append(const char *row, int n) {
    AcquireSRWLockExclusive(&navs_lock);
    if (navs_used + (size_t)n > navs_capacity && navs_capacity < NAVS_CAP) {
        size_t want = navs_capacity ? navs_capacity * 2 : (size_t)1 << 20;
        while (want < navs_used + (size_t)n) {
            want *= 2;
        }
        char *grown = (char *)realloc(navs_buffer, want);
        if (grown) {
            navs_buffer = grown;
            navs_capacity = want;
        }
    }
    if (navs_used + (size_t)n <= navs_capacity) {
        memcpy(navs_buffer + navs_used, row, (size_t)n);
        navs_used += (size_t)n;
        InterlockedIncrement64(&navs_rows);
    } else {
        InterlockedIncrement64(&navs_dropped);
    }
    ReleaseSRWLockExclusive(&navs_lock);
}
static void navs_flush(void) {
    if (!navs_sink) {
        return;
    }
    AcquireSRWLockExclusive(&navs_lock);
    if (navs_used) {
        navs_sink(navs_buffer, (int)navs_used);
        navs_used = 0;
    }
    ReleaseSRWLockExclusive(&navs_lock);
}
/* A NAV_SEARCH row: the tick, the caller (RVA of its return address), the thread (f the frame's, m main, o
 * other), the limit, the steps over the loop's runs and their number, how the last run stopped (-, t X4's
 * clock, b the budget) and at which step count, the result (-1 none: no path), the microseconds. */
static int navs_row(char *out, size_t capacity, uint64_t tick, unsigned caller, char thread, double limit,
                    uint64_t steps, unsigned runs, char stop, uint64_t stop_steps, float result,
                    long long us) {
    status_row row = status_begin(out, capacity);
    status_word(&row, "[X4LAN]");
    status_word(&row, "NATIVE_GATE");
    status_word(&row, "NAV_SEARCH");
    status_u64(&row, "tick", tick);
    status_hex(&row, "caller", caller);
    status_char(&row, "thread", thread);
    status_general(&row, "limit", limit, 6);
    status_u64(&row, "steps", steps);
    status_uint(&row, "runs", runs);
    status_char(&row, "stop", stop ? stop : '-');
    status_u64(&row, "at", stop_steps);
    status_int(&row, "found", result >= 0.0f);
    status_general(&row, "result", result, 9);
    status_key(&row, "us");
    status_append_i64(&row, us);
    status_append_text(&row, "\r\n");
    return status_end(&row);
}

/* ---- The watch's wrapper ---- */

static LONG64 navs_qpc_hz;
static __attribute__((noinline)) float navs_hook(void *a, void *b, void *c, void *d, float radius, void *f,
                                                 unsigned char g, double limit) {
    const uintptr_t back = (uintptr_t)__builtin_return_address(0);
    navs_close();
    const navs_thread_t saved = navs_t;
    navs_t.total = 0;
    navs_t.runs = 0;
    navs_t.stop = 0;
    navs_t.stop_steps = 0;
    navs_t.open = 0;
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const float result = ((navs_fn)(void *)(navs_page + NAVS_TRAMP))(a, b, c, d, radius, f, g, limit);
    QueryPerformanceCounter(&t1);
    navs_close();
    InterlockedIncrement64(&navs_calls_seen);
    const uint64_t tick = stats.issued;
    if (navs_to && tick >= navs_from && tick <= navs_to) {
        const DWORD id = GetCurrentThreadId();
        const char th = id == ui_thread ? 'f' : id == main_thread ? 'm' : 'o';
        const unsigned caller =
                image && back > (uintptr_t)image && X4R(back) < 0x7fffffffu ? (unsigned)(X4R(back)) : 0;
        char row[300];
        const int n =
                navs_row(row, sizeof(row), tick, caller, th, limit, navs_t.total, navs_t.runs,
                         (char)navs_t.stop, navs_t.stop_steps, result,
                         navs_qpc_hz ? (long long)((t1.QuadPart - t0.QuadPart) * 1000000 / navs_qpc_hz) : -1);
        if (n) {
            navs_append(row, n);
        } else {
            InterlockedIncrement64(&navs_dropped);
        }
    }
    navs_t = saved;
    navs_t.open = 0;
    return result;
}

/* ---- The page and the sites ---- */

#include "determinism/navigation/nav_search/c_kept.h"

/* gate.nav_search(mode[, rate]): 'steps' or 'observe', UI thread before the first admitted frame; the setup's
 * repeat accepts the same again. */
static int navs_arm(const char *mode, double rate) {
    const int m = mode && !strcmp(mode, "steps")     ? NAVS_STEPS
                  : mode && !strcmp(mode, "observe") ? NAVS_OBSERVE
                                                     : NAVS_OFF;
    if (!m) {
        navs_stage = "mode";
        return 0;
    }
    if (!(rate == 0 ||
          (isfinite(rate) && floor(rate) == rate && rate >= 1 && rate <= (double)NAVS_RATE_MAX))) {
        navs_stage = "rate";
        return 0;
    }
    if (navs_installed) {
        return navs_mode == m && (rate == 0 ? navs_rate == NAVS_RATE : navs_rate == (uint64_t)rate) &&
               navs_owned();
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        navs_stage = "state";
        return 0;
    }
    if (!navs_pins()) {
        navs_stage = "pins";
        return 0;
    }
    if (navs_site_state(NAVS_START_SITE) != 0 || navs_site_state(NAVS_STEP_SITE) != 0 ||
        navs_entry_state() != 0) {
        navs_stage = "site";
        return 0;
    }
    double seconds = 0;
    if (!read_local(X4P(NAVS_TICK_SECONDS), &seconds, 8) || !isfinite(seconds) || !(seconds > 0)) {
        navs_stage = "tick_seconds";
        return 0;
    }
    navs_tick_seconds = seconds;
    {
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        navs_qpc_hz = hz.QuadPart;
    }
    if (!navs_page) {
        navs_page = navs_alloc_page();
    }
    if (!navs_page || !navs_write_page() || !navs_page_ok()) {
        navs_stage = "page";
        return 0;
    }
    navs_rate = rate == 0 ? NAVS_RATE : (uint64_t)rate;
    navs_mode = m;
    navs_searches = navs_steps = navs_stops = navs_timeouts = navs_max_steps = navs_max_free = navs_failures =
            navs_calls_seen = 0;
    navs_restored = 0;
    InterlockedExchange(&navs_any, 1);
    if (!navs_switch_sites(1)) {
        InterlockedExchange(&navs_any, 0);
        navs_mode = NAVS_OFF;
        navs_stage = "busy";
        return 0;
    }
    navs_installed = 1;
    navs_stage = "armed";
    return 1;
}
/* gate.nav_search_watch(from,to): NAV_SEARCH rows in [from,to] through the entry wrapper (after the arm). */
static int navs_watch_arm(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        navs_stage = "window";
        return 0;
    }
    if (navs_to) {
        return (uint64_t)from == navs_from && (uint64_t)to == navs_to && navs_owned();
    }
    if (!navs_installed || stats.issued || GetCurrentThreadId() != ui_thread) {
        navs_stage = "watch_state";
        return 0;
    }
    navs_wrapped = 1; /* before the switch: the view hides the entry from the first byte written */
    if (!navs_switch_entry(1)) {
        navs_wrapped = 0;
        navs_stage = "entry_busy";
        return 0;
    }
    navs_rows = navs_dropped = 0;
    navs_from = (uint64_t)from;
    navs_to = (uint64_t)to;
    return 1;
}
static int navs_check(void) {
    navs_flush();
    if (InterlockedCompareExchange64(&navs_failures, 0, 0)) {
        return 0;
    }
    if (!navs_owned()) {
        navs_stage = "site_changed";
        InterlockedIncrement64(&navs_failures);
        return 0;
    }
    return 1;
}
static void navs_restore(void) {
    if (!navs_installed) {
        return;
    }
    if (navs_wrapped) {
        if (navs_entry_state() != 1) {
            navs_stage = "restore_foreign";
            return;
        }
        if (!navs_switch_entry(0)) {
            navs_stage = "restore_busy";
            return;
        }
        navs_wrapped = 0;
    }
    if (navs_site_state(NAVS_START_SITE) != 1 || navs_site_state(NAVS_STEP_SITE) != 1) {
        navs_stage = "restore_foreign";
        return;
    }
    if (!navs_switch_sites(0)) {
        navs_stage = "restore_busy";
        return;
    }
    navs_installed = 0;
    navs_restored = 1;
    navs_stage = "restored";
    navs_flush();
    InterlockedExchange(&navs_any, 0);
    navs_mode = NAVS_OFF; /* a thread still inside a step answers X4's clock from now on */
}

/* ---- Status ---- */

static int navs_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", navs_installed);
    status_int(&row, "restored", navs_restored);
    status_text(&row, "mode",
                navs_mode == NAVS_STEPS     ? "steps"
                : navs_mode == NAVS_OBSERVE ? "observe"
                                            : "off");
    status_text(&row, "stage", navs_stage);
    status_u64(&row, "rate", navs_rate);
    status_i64(&row, "searches", navs_searches);
    status_i64(&row, "steps", navs_steps);
    status_i64(&row, "stops", navs_stops);
    status_i64(&row, "timeouts", navs_timeouts);
    status_i64(&row, "max_steps", navs_max_steps);
    status_i64(&row, "max_free", navs_max_free);
    status_i64(&row, "calls", navs_calls_seen);
    status_key(&row, "window");
    status_append_u64(&row, navs_from);
    status_append_text(&row, ":");
    status_append_u64(&row, navs_to);
    status_int(&row, "wrapped", navs_wrapped);
    status_i64(&row, "rows", navs_rows);
    status_i64(&row, "dropped", navs_dropped);
    status_i64(&row, "failures", navs_failures);
    return status_end(&row);
}
#else
#include "determinism/navigation/nav_search/rust.h"
#endif
