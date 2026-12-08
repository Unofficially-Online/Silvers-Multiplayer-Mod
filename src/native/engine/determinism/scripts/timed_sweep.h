/* Timed sweep: an object's timed influences are swept only by simulation reads, the same on every PC.
 * X4 deletes expired influences (hits, stances, region fields) at the first read after a sweep falls due.
 * The render reads what one client sees, so the sweeps, and the simulation reads between them, differed.
 * On in every session: native_gate_timed_sweep = true; 'observe' sweeps as X4 does and writes rows.
 * Limits: a read in a client's own scope may still see an expired entry (a glow, a weapon's look).
 * History: docs/native/history/timed_sweep.md */

/* How it works.
 * Every read of an object's influence list first calls X4's sweep (TSW_ENTRY), whose entry is hooked here.
 * Not due (most calls): X4's own path at once. Due in a client's own scope (render, camera, UI, presentation,
 * view, a cache build, X4's main thread): no sweep; the simulation's next read makes it.
 * Every other caller is the simulation's, so every sweep happens at a simulation read on every client. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/lua/timed_sweep_lua.h.
 *   tsw_arm(mode)                       gate.timed_sweep(1 on | 2 observe): before the first tick, frame thread
 *   tsw_entry(list)                     called by X4 through the entry jump, on any thread
 *   tsw_status(out, capacity)           the TIMED_SWEEP status row
 *   tsw_row_text(index, out, capacity)  gate.timed_sweep_row: one row of a sweep in a client's scope (observe)
 * Status: sim= sweeps at a simulation read / their hash; local= due in a client's own scope; by= those per
 * scope (render/camera/ui/present/view/cache/main); passed= not due. Two clients agree on the hash only when
 * they swept the same lists at the same steps. */

/* ---- X4 facts ---- */

#define TSW_ENTRY 0xa213a0u
#define TSW_HEAD 6u /* push rbp; push r12; push r14 */
#define TSW_PIN_A 0x28u /* entry .. the TLS init test */
#define TSW_PIN_B_AT 0x2du
#define TSW_PIN_B 0x1bu /* the compare of the next sweep time with TLS+0x300 and its ja */
#define TSW_NEXT X4_OFF_INFLUENCE_LIST_NEXT_SWEEP /* double: the list's next sweep time */
#define TSW_STUB 0x00u
#define TSW_TRAMPOLINE 0x20u
#define TSW_ROWS 4096u
static const unsigned char tsw_pin_a[TSW_PIN_A] = {
        0x40, 0x55, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x28, 0x65, 0x48,
        0x8b, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xe9, 0x41, 0xbf, 0x10, 0x00,
        0x00, 0x00, 0x4c, 0x8b, 0x30, 0x43, 0x80, 0x3c, 0x37, 0x00, 0x75, 0x05};
static const unsigned char tsw_pin_b[TSW_PIN_B] = {0xf2, 0x0f, 0x10, 0x45, 0x40, 0x41, 0xbc, 0x00, 0x03,
                                                   0x00, 0x00, 0x66, 0x43, 0x0f, 0x2f, 0x04, 0x34, 0x0f,
                                                   0x87, 0x77, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5c, 0x24};

/* ---- State ---- */

enum {
    TSW_OFF,
    TSW_ON,
    TSW_OBSERVE
};
enum {
    TSW_BY_RENDER,
    TSW_BY_CAMERA,
    TSW_BY_UI,
    TSW_BY_PRESENT,
    TSW_BY_VIEW,
    TSW_BY_CACHE,
    TSW_BY_MAIN,
    TSW_BY_N
};
static const char *const tsw_by_names[TSW_BY_N] = {"render", "camera", "ui",  "present",
                                                   "view",   "cache",  "main"};
typedef void (*tsw_fn)(void *list);
typedef struct {
    uint64_t tick;
    double next, now, after;
    unsigned by, swept;
} tsw_row_t;
static int tsw_mode, tsw_installed;
static const char *tsw_why = "off";
static unsigned char *tsw_page;
static unsigned char tsw_patched[5];
static volatile LONG64 tsw_sim, tsw_local, tsw_passed, tsw_by[TSW_BY_N], tsw_rows;
static volatile LONG64 tsw_hash;
static tsw_row_t tsw_ring[TSW_ROWS];
static CRITICAL_SECTION tsw_lock;
static volatile LONG tsw_lock_ready;
static tsw_fn tsw_original_test; /* tests: in place of the trampoline */
static int (*tsw_scope_test)(void); /* tests: the caller's scope (-1 the simulation) */
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */

/* ---- Whose read ---- */

/* The caller's own scope (TSW_BY_*), -1: the simulation's. */
static int tsw_scope(void) {
    if (tsw_scope_test) {
        return tsw_scope_test();
    }
    if (main_thread && GetCurrentThreadId() == main_thread) {
        return TSW_BY_MAIN;
    }
    switch (view_ui_scope()) {
        case VIEW_UI_RENDER:
            return TSW_BY_RENDER;
        case VIEW_UI_CAMERA:
            return TSW_BY_CAMERA;
        case VIEW_UI_SLOT6:
            return TSW_BY_UI;
        case VIEW_UI_PRESENT:
            return TSW_BY_PRESENT;
        case VIEW_UI_VIEW:
            return TSW_BY_VIEW;
        case VIEW_UI_NONE:
            return GetCurrentThreadId() == ui_thread && animl_local_context() ? TSW_BY_CACHE : -1;
        default:
            return -1; /* a replayed action's dispatch: every client's */
    }
}

/* ---- The sweep ---- */

static uint64_t tsw_mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    return h;
}
static void tsw_row(unsigned by, double next, double now, double after, unsigned swept) {
    if (!InterlockedCompareExchange(&tsw_lock_ready, 0, 0)) {
        return;
    }
    EnterCriticalSection(&tsw_lock);
    const LONG64 i = tsw_rows;
    tsw_row_t *r = &tsw_ring[(uint64_t)i % TSW_ROWS];
    r->tick = stats.issued;
    r->next = next;
    r->now = now;
    r->after = after;
    r->by = by;
    r->swept = swept;
    InterlockedExchange64(&tsw_rows, i + 1);
    LeaveCriticalSection(&tsw_lock);
}
static void tsw_dispatch(void *list) {
    tsw_fn original = tsw_original_test ? tsw_original_test : (tsw_fn)(void *)(tsw_page + TSW_TRAMPOLINE);
    const double *now = animc_now();
    double next = 0;
    if (!now || !list || !read_local((unsigned char *)list + TSW_NEXT, &next, 8) ||
        next > *now) { /* not due: X4 returns at once */
        InterlockedIncrement64(&tsw_passed);
        original(list);
        return;
    }
    const double t = *now;
    const int by = tsw_scope();
    if (by >= 0) {
        InterlockedIncrement64(&tsw_local);
        InterlockedIncrement64(&tsw_by[by]);
        if (tsw_mode == TSW_ON) {
            return; /* the simulation's next read sweeps (counted, no row: the render reads every frame) */
        }
        original(list);
        double after = 0;
        read_local((unsigned char *)list + TSW_NEXT, &after, 8);
        tsw_row((unsigned)by, next, t, after, 1);
        return;
    }
    original(list);
    double after = 0;
    read_local((unsigned char *)list + TSW_NEXT, &after, 8);
    InterlockedIncrement64(&tsw_sim);
    uint64_t tb = 0, ab = 0;
    memcpy(&tb, &t, 8);
    memcpy(&ab, &after, 8);
    for (;;) { /* order-free over the step's sweeps: a sum of per-sweep mixes */
        const LONG64 was = InterlockedCompareExchange64(&tsw_hash, 0, 0);
        const uint64_t add = tsw_mix(tsw_mix(tsw_mix(0x51ed270b2c7a5e1dULL, stats.issued), tb), ab);
        if (InterlockedCompareExchange64(&tsw_hash, (LONG64)((uint64_t)was + add), was) == was) {
            break;
        }
    }
}
__attribute__((noinline)) static void tsw_entry(void *list) {
    tsw_dispatch(list);
}

/* ---- Install ---- */

static int tsw_pins(void) {
    return image && !memcmp(X4P(TSW_ENTRY), tsw_pin_a, TSW_PIN_A) &&
           !memcmp(X4P(TSW_ENTRY) + TSW_PIN_B_AT, tsw_pin_b, TSW_PIN_B);
}
static unsigned char *tsw_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(TSW_ENTRY)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(TSW_ENTRY));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static void tsw_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
/* gate.timed_sweep(mode): 1 on, 2 observe, 0 off. Before the first tick, on the frame thread. 1: as asked. */
static int tsw_arm(int mode) {
    if (!InterlockedCompareExchange(&tsw_lock_ready, 0, 0)) {
        InitializeCriticalSection(&tsw_lock);
        InterlockedExchange(&tsw_lock_ready, 1);
    }
    if (mode == TSW_OFF) {
        if (tsw_installed && view_cas_bytes(TSW_ENTRY, tsw_patched, tsw_pin_a, 5)) {
            tsw_installed = 0;
            tsw_why = "off";
        } else if (tsw_installed) {
            tsw_why = "restore";
            return 0;
        }
        tsw_mode = TSW_OFF;
        return 1;
    }
    tsw_mode = mode == TSW_OBSERVE ? TSW_OBSERVE : TSW_ON;
    if (tsw_installed) {
        return 1;
    }
    if (!tsw_pins()) {
        tsw_why = "pins";
        tsw_mode = TSW_OFF;
        return 0;
    }
    if (!tsw_page && !(tsw_page = tsw_alloc_page())) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(tsw_page, 0x1000, PAGE_READWRITE, &old)) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    memset(tsw_page, 0xcc, 0x1000);
    tsw_abs_jump(tsw_page + TSW_STUB, (const void *)tsw_entry);
    memcpy(tsw_page + TSW_TRAMPOLINE, tsw_pin_a, TSW_HEAD);
    tsw_abs_jump(tsw_page + TSW_TRAMPOLINE + TSW_HEAD, X4P(TSW_ENTRY) + TSW_HEAD);
    if (!VirtualProtect(tsw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        tsw_why = "page";
        tsw_mode = TSW_OFF;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tsw_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)(tsw_page + TSW_STUB) - (intptr_t)(X4P(TSW_ENTRY) + 5));
    tsw_patched[0] = 0xe9;
    memcpy(tsw_patched + 1, &rel, 4);
    if (!view_cas_bytes(TSW_ENTRY, tsw_pin_a, tsw_patched, 5)) {
        tsw_why = "entry";
        tsw_mode = TSW_OFF;
        return 0;
    }
    tsw_installed = 1;
    tsw_why = "-";
    return 1;
}
/* 1 while the entry is ours (or the hook is off). */
static int tsw_intact(void) {
    return !tsw_installed || !memcmp(X4P(TSW_ENTRY), tsw_patched, 5);
}

/* ---- Status and rows ---- */

static int tsw_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", tsw_mode == TSW_ON ? "on" : tsw_mode == TSW_OBSERVE ? "observe" : "off");
    status_int(&row, "installed", tsw_installed);
    status_int(&row, "intact", tsw_intact());
    status_text(&row, "why", tsw_why);
    status_key(&row, "sim");
    status_append_i64(&row, tsw_sim);
    status_append_text(&row, "/");
    status_append_hex64(&row, InterlockedCompareExchange64(&tsw_hash, 0, 0));
    status_i64(&row, "local", tsw_local);
    status_key(&row, "by");
    status_append_i64(&row, tsw_by[0]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[1]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[2]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[3]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[4]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[5]);
    status_append_text(&row, "/");
    status_append_i64(&row, tsw_by[6]);
    status_i64(&row, "passed", tsw_passed);
    status_i64(&row, "rows", tsw_rows);
    return status_end(&row);
}
/* gate.timed_sweep_row(i): the row of index i, nil past the last (older ones evicted). */
static int tsw_row_text(uint64_t index, char *out, size_t capacity) {
    const LONG64 count = InterlockedCompareExchange64(&tsw_rows, 0, 0);
    if ((LONG64)index >= count) {
        return 0;
    }
    if (count > (LONG64)TSW_ROWS && index < (uint64_t)(count - (LONG64)TSW_ROWS)) {
        status_row row = status_begin(out, capacity);
        status_u64(&row, "index", index);
        status_text(&row, "evicted", "1");
        return status_end(&row);
    }
    tsw_row_t r;
    EnterCriticalSection(&tsw_lock);
    r = tsw_ring[index % TSW_ROWS];
    LeaveCriticalSection(&tsw_lock);
    status_row row = status_begin(out, capacity);
    status_u64(&row, "index", index);
    status_u64(&row, "tick", r.tick);
    status_text(&row, "scope", r.by < TSW_BY_N ? tsw_by_names[r.by] : "?");
    status_uint(&row, "swept", r.swept);
    status_fixed(&row, "next", r.next, 6);
    status_fixed(&row, "now", r.now, 6);
    status_fixed(&row, "after", r.after, 6);
    return status_end(&row);
}
