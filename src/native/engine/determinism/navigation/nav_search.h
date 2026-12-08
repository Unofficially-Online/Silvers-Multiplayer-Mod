/* Nav search: X4's nav graph search stops after a count of its own steps, not after wall-clock time.
 * X4 gives every search a time limit (0.1 s for dock paths and routes), so whether a search found a path
 * depended on how fast its PC ran it. Here the search loop's two clock reads come to us: within its budget
 * (limit x NAVS_RATE steps) no time has passed, beyond it an age past every limit, and X4 gives up as at its
 * own time-out, after the same number of nodes on every PC. 'observe' keeps X4's clock and counts.
 * On in every session: native_gate_nav_search = 'steps' (Windows gate; off in mixed sessions). Stop: 252.
 * Diagnostic: native_gate_nav_search_watch = {from, to}, one NAV_SEARCH row per search in that tick window.
 * History: docs/native/history/nav_search.md */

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

/* ---- X4 facts ---- */

#define NAVS_SEARCH 0x108cc00u
#define NAVS_SEARCH_SIZE 3396u
#define NAVS_SEARCH_SHA "409a61833dec6d292d2ca6cb1f1209fea563b21c4ed3a9a9b5a5c39e51c8c188"
#define NAVS_RESUME X4_RVA_NAV_GRAPH_SEARCH_RESUME
#define NAVS_LOOP 0x108f2a0u
#define NAVS_LOOP_SIZE 2231u
#define NAVS_LOOP_SHA "09f45187e94b066c694889e577a1bb7208193915bd0bc6dda816498b685e262d"
#define NAVS_START_SITE 0x108f44bu /* ff 15 disp32: call [QueryPerformanceCounter] at the loop's start */
#define NAVS_STEP_SITE 0x108f4abu /* ff 15 disp32: the same at every step */
#define NAVS_QPC_SLOT X4_RVA_IMPORT_QUERY_PERFORMANCE_COUNTER
#define NAVS_TICK_SECONDS X4_RVA_TIMER_SECONDS_PER_COUNTER_TICK /* X4's double: seconds per counter tick */
/* [rbp+0x1c8]: the limit, rbp the loop's frame */
#define NAVS_LIMIT_AT X4_OFF_NAV_GRAPH_SEARCH_LOOP_FRAME_LIMIT

/* ---- Constants, X4's search entry and its callers, state ---- */

#define NAVS_STOP_REASON 252u /* 250 anim load, 251 present rng */
#define NAVS_UNLIMITED (-0.9999)
/* The budget: about ten times the largest search that found a path, far below a stock time-out. */
#define NAVS_RATE 100000ull
#define NAVS_RATE_MAX 1000000000ull
#define NAVS_PAST 0x4000000000000000ll
#define NAVS_PAGE_ANCHOR 0x108f000u
#define NAVS_SLOT_START 0x00u
#define NAVS_SLOT_STEP 0x08u
#define NAVS_STUB_START 0x10u
#define NAVS_STUB_STEP 0x30u
#define NAVS_ENTRY_STUB 0x50u
#define NAVS_TRAMP 0x70u
#define NAVS_CODE 0x90u
#define NAVS_CAP ((size_t)8 << 20)
enum {
    NAVS_OFF = 0,
    NAVS_OBSERVE = 1,
    NAVS_STEPS = 2
};
static const unsigned char navs_original[7] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08};
/* The ten calls of 0x108cc00 (E8 rel32) and the limit each passes (a double constant of .rdata). */
#define NAVS_CALLERS 10u
static const struct {
    unsigned site, limit;
} navs_calls[NAVS_CALLERS] = {{0x53b8bau, X4_RVA_RDATA_DOUBLE_0_1}, {0x53b916u, X4_RVA_RDATA_DOUBLE_0_1},
                              {0x579802u, X4_RVA_RDATA_DOUBLE_0_1}, {0x57983au, X4_RVA_RDATA_DOUBLE_0_1},
                              {0x8b2ca8u, X4_RVA_RDATA_DOUBLE_0_1}, {0xa33a83u, X4_RVA_RDATA_DOUBLE_0_01},
                              {0xebe0b3u, X4_RVA_RDATA_DOUBLE_0_1}, {0xecc808u, X4_RVA_RDATA_DOUBLE_0_1},
                              {0xecc849u, X4_RVA_RDATA_DOUBLE_0_1}, {0xecc887u, X4_RVA_RDATA_DOUBLE_0_1}};
typedef float (*navs_fn)(void *, void *, void *, void *, float, void *, unsigned char, double);
/* Set on the UI thread at arm and restore; navs_any is read by any thread (the original-byte view). */
static int navs_installed, navs_restored, navs_wrapped, navs_mode;
static unsigned char *navs_page;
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

/* One thread's search in progress: steps of the loop's current run, its budget and limit, how it
 * stopped ('b' the budget, 't' X4's clock in 'observe', 0 by itself); the wrapper's sum over the
 * loop runs of one 0x108cc00 call. */
typedef struct {
    uint64_t steps, budget, total, stop_steps;
    double limit;
    uint32_t runs;
    unsigned char stop, open;
} navs_thread_t;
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

static void navs_code(unsigned char out[NAVS_CODE]) {
    memset(out, 0xcc, NAVS_CODE);
    const void *start = (const void *)(navs_page + NAVS_STUB_START),
               *step = (const void *)(navs_page + NAVS_STUB_STEP);
    memcpy(out + NAVS_SLOT_START, &start, 8);
    memcpy(out + NAVS_SLOT_STEP, &step, 8);
    static const unsigned char rdx_rbp[3] = {0x48, 0x89, 0xea},
                               rdx_rbx[3] = {0x48, 0x89, 0xda}; /* mov rdx,rbp / mov rdx,rbx */
    memcpy(out + NAVS_STUB_START, rdx_rbp, 3);
    spo_jump_to(out + NAVS_STUB_START + 3, (const void *)navs_start);
    memcpy(out + NAVS_STUB_STEP, rdx_rbx, 3);
    spo_jump_to(out + NAVS_STUB_STEP + 3, (const void *)navs_step);
    spo_jump_to(out + NAVS_ENTRY_STUB, (const void *)navs_hook);
    memcpy(out + NAVS_TRAMP, navs_original, 7);
    spo_jump_to(out + NAVS_TRAMP + 7, (const void *)(X4P(NAVS_RESUME)));
}
static int navs_page_ok(void) {
    unsigned char want[NAVS_CODE];
    if (!navs_page) {
        return 0;
    }
    navs_code(want);
    return !memcmp(navs_page, want, NAVS_CODE);
}
/* A counter site's disp32: X4's (to the import slot) or ours (to our slot). */
static int navs_disp(unsigned site, int ours, int32_t *out) {
    const unsigned char *target =
            ours ? navs_page + (site == NAVS_START_SITE ? NAVS_SLOT_START : NAVS_SLOT_STEP)
                 : X4P(NAVS_QPC_SLOT);
    if (ours && !navs_page) {
        return 0;
    }
    const intptr_t d = (intptr_t)target - (intptr_t)(X4P(site) + 6);
    if (d < INT32_MIN || d > INT32_MAX) {
        return 0;
    }
    *out = (int32_t)d;
    return 1;
}
static int navs_site_state(unsigned site) { /* 0 X4's, 1 ours, -1 other */
    unsigned char now[6];
    memcpy(now, (const void *)(X4P(site)), 6);
    if (now[0] != 0xff || now[1] != 0x15) {
        return -1;
    }
    int32_t d, x;
    memcpy(&d, now + 2, 4);
    if (navs_disp(site, 0, &x) && d == x) {
        return 0;
    }
    if (navs_page && navs_disp(site, 1, &x) && d == x) {
        return 1;
    }
    return -1;
}
static int navs_entry_state(void) { /* 0 X4's, 1 ours, -1 other */
    unsigned char now[7];
    memcpy(now, (const void *)(X4P(NAVS_SEARCH)), 7);
    if (!memcmp(now, navs_original, 7)) {
        return 0;
    }
    if (navs_page) {
        const intptr_t d = (intptr_t)(navs_page + NAVS_ENTRY_STUB) - (intptr_t)(X4P(NAVS_SEARCH) + 5);
        unsigned char ours[7] = {0xe9, 0, 0, 0, 0, 0xcc, 0xcc};
        const int32_t r = (int32_t)d;
        memcpy(ours + 1, &r, 4);
        if (d > INT32_MIN && d < INT32_MAX && !memcmp(now, ours, 7)) {
            return 1;
        }
    }
    return -1;
}
static int navs_entry_bytes(unsigned char out[7]) {
    const intptr_t d = (intptr_t)(navs_page + NAVS_ENTRY_STUB) - (intptr_t)(X4P(NAVS_SEARCH) + 5);
    if (!navs_page || d <= INT32_MIN || d >= INT32_MAX) {
        return 0;
    }
    const int32_t r = (int32_t)d;
    out[0] = 0xe9;
    memcpy(out + 1, &r, 4);
    out[5] = out[6] = 0xcc;
    return 1;
}
static int navs_reach(const unsigned char *page) {
    const unsigned sites[3] = {NAVS_START_SITE, NAVS_STEP_SITE, NAVS_SEARCH};
    for (unsigned i = 0; i < 3; i++) {
        const intptr_t d = (intptr_t)page - (intptr_t)(X4P(sites[i]));
        if (d < INT32_MIN + 0x10000 || d > INT32_MAX - 0x10000) {
            return 0;
        }
    }
    return 1;
}
static unsigned char *navs_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(NAVS_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (navs_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int navs_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(navs_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(navs_page, 0xcc, 0x1000);
    navs_code(navs_page);
    if (!VirtualProtect(navs_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), navs_page, 0x1000);
    return 1;
}

/* ---- Original-byte view (core/gate.c fp_patch_view) ---- */

/* The view: X4's bytes at the sites while ours are in. */
static int navs_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&navs_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source;
    const unsigned sites[2] = {NAVS_START_SITE, NAVS_STEP_SITE};
    for (unsigned k = 0; k < 2; k++) {
        const uintptr_t s = (uintptr_t)(X4P(sites[k]) + 2);
        if (a < s + 4 && a + bytes > s) {
            return 1;
        }
    }
    if (navs_wrapped) {
        const uintptr_t lo = (uintptr_t)(X4P(NAVS_SEARCH));
        if (a < lo + 7 && a + bytes > lo) {
            return 1;
        }
    }
    return 0;
}
static void navs_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!navs_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source;
    const unsigned sites[2] = {NAVS_START_SITE, NAVS_STEP_SITE};
    for (unsigned k = 0; k < 2; k++) {
        int32_t d;
        if (!navs_disp(sites[k], 0, &d)) {
            continue;
        }
        unsigned char o[4];
        memcpy(o, &d, 4);
        const uintptr_t s = (uintptr_t)(X4P(sites[k]) + 2);
        for (unsigned i = 0; i < 4; i++) {
            if (s + i >= a && s + i < a + bytes) {
                ((unsigned char *)copy)[s + i - a] = o[i];
            }
        }
    }
    if (navs_wrapped) {
        const uintptr_t lo = (uintptr_t)(X4P(NAVS_SEARCH));
        for (unsigned i = 0; i < 7; i++) {
            if (lo + i >= a && lo + i < a + bytes) {
                ((unsigned char *)copy)[lo + i - a] = navs_original[i];
            }
        }
    }
}

/* ---- Pins ---- */

/* The pins (through the view: hash_ok applies it). */
static int navs_call_pins(void) {
    for (unsigned i = 0; i < NAVS_CALLERS; i++) {
        unsigned char c[5];
        int32_t r;
        double limit = 0;
        if (!read_local(X4P(navs_calls[i].site), c, 5) || c[0] != 0xe8) {
            return 0;
        }
        memcpy(&r, c + 1, 4);
        if (navs_calls[i].site + 5u + (uint32_t)r != NAVS_SEARCH) {
            return 0;
        }
        if (!read_local(X4P(navs_calls[i].limit), &limit, 8) || !(limit == 0.1 || limit == 0.01)) {
            return 0;
        }
    }
    return 1;
}
static int navs_pins(void) {
    unsigned char a[9], b[8];
    int32_t d;
    if (!hash_ok(X4P(NAVS_LOOP), NAVS_LOOP_SIZE, NAVS_LOOP_SHA) ||
        !hash_ok(X4P(NAVS_SEARCH), NAVS_SEARCH_SIZE, NAVS_SEARCH_SHA)) {
        return 0;
    }
    /* the limit's load, the seconds per tick and the result of a give-up (inside the hashed loop: read for the record) */
    if (!read_local(X4P(0x108f47c), a, 9) || memcmp(a, "\xf2\x44\x0f\x10\x8d\xc8\x01\x00\x00", 9)) {
        return 0;
    }
    if (!read_local(X4P(0x108f4d5), b, 8) || memcmp(b, "\xf2\x0f\x59\x05", 4)) {
        return 0;
    }
    memcpy(&d, b + 4, 4);
    if (X4REL(0x108f4ddu, d) != NAVS_TICK_SECONDS) {
        return 0;
    }
    return navs_call_pins();
}

/* ---- Install, check, restore ---- */

static int navs_switch_sites(int install) {
    const unsigned sites[2] = {NAVS_START_SITE, NAVS_STEP_SITE};
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        unsigned done = 0;
        int ok = 1;
        for (unsigned k = 0; k < 2 && ok; k++) {
            int32_t from, to;
            if (!navs_disp(sites[k], !install, &from) || !navs_disp(sites[k], install, &to)) {
                ok = 0;
                break;
            }
            if (view_cas_bytes(sites[k] + 2, (const unsigned char *)&from, (const unsigned char *)&to, 4)) {
                done |= 1u << k;
            } else {
                ok = 0;
            }
        }
        if (!ok) {
            for (unsigned k = 0; k < 2; k++) {
                if (done & (1u << k)) {
                    int32_t from, to;
                    navs_disp(sites[k], !install, &from);
                    navs_disp(sites[k], install, &to);
                    view_cas_bytes(sites[k] + 2, (const unsigned char *)&to, (const unsigned char *)&from, 4);
                }
            }
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int navs_entry_window_clear(void) {
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        const uintptr_t e = (uintptr_t)(X4P(NAVS_SEARCH));
        if (c.Rip > e && c.Rip < e + 7) {
            return 0;
        }
    }
    return 1;
}
static int navs_switch_entry(int install) {
    unsigned char ours[7];
    if (!navs_entry_bytes(ours)) {
        return 0;
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!navs_entry_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        const int ok = view_cas_bytes(NAVS_SEARCH, install ? navs_original : ours,
                                      install ? ours : navs_original, 7);
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int navs_owned(void) {
    if (!navs_installed) {
        return 1;
    }
    if (navs_site_state(NAVS_START_SITE) != 1 || navs_site_state(NAVS_STEP_SITE) != 1 || !navs_page_ok()) {
        return 0;
    }
    return !navs_wrapped || navs_entry_state() == 1;
}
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
