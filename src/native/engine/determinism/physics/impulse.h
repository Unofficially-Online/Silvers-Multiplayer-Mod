/* Impulse: the impulses X4 gives a fixture ship's physics bodies in a tick window (diagnostic, read only).
 * Jolt's AddImpulse is detoured through a stub near the image. Each call on a fixture ship's body records
 * the impulse, the point, the body's pose and motion before, and its velocities after, as IMPULSE rows in
 * the Linux gate's text, so the two gates compare row for row.
 * Turn on: native_gate_impulse_diag = {from, to} (off by default; outside the world digest).
 * Limits: fixture ships, UI thread, 8 impulses per actor and tick. History: docs/native/history/impulse.md */

/* How it works.
 * The entry's first five bytes become a jump to the stub, written with the other threads frozen and none
 * inside them (determinism/flight/safe_pos_order.h's scheme). A trampoline runs the two moved instructions
 * and jumps back; its unwind entry is registered once and never revoked. Other modules' pins read X4's
 * bytes. */

/* Entry points.
 *   wai_arm(from, to)                 Lua gate.impulse_diag, UI thread, before the first step
 *   wai_hook(body, impulse, point)    called by X4 through the stub, any thread; records on the UI thread
 *   wai_check(), wai_restore()        core/gate.c: every gate tick (stop 207); the stop
 *   wai_overlaps(), wai_unpatch_copy()  core/gate.c's pin view
 *   wai_status(), wai_text(a, i)      Lua gate.impulse_status and gate.impulse: the IMPULSE rows
 * Arming again with the same window answers 1 and changes nothing; another window is refused.
 * A foreign value at the entry is never overwritten.
 * The Lua methods are in determinism/physics/lua/impulse_lua.h. */

/* ---- The site and the records ---- */

#define WAI_STOP_REASON 207u
#define WAI_ENTRY 0x1405910u
#define WAI_RESUME 0x140591au
#define WAI_SIZE 32u
#define WAI_SHA "e48d48afa25d92771f799f5ba42e86cec20a55502ab80549276cc879b645a946"
#define WAI_PAGE_ANCHOR 0x1400000u
#define WAI_STUB 0x00u
#define WAI_TRAMP 0x20u
#define WAI_TRAMP_SIZE 24u /* the 10 relocated bytes and a 14-byte jump */
#define WAI_UNWIND 0x40u /* UNWIND_INFO of the trampoline */
#define WAI_CODE 0x60u
#define WAI_MAX 8u
#define WAI_ACTORS 12u
static const unsigned char wai_original[5] = {0x48, 0x8b, 0xc4, 0x48, 0x81};
static const unsigned char wai_relocated[10] = {0x48, 0x8b, 0xc4, 0x48, 0x81,
                                                0xec, 0xd8, 0x00, 0x00, 0x00}; /* mov rax,rsp; sub rsp,0xd8 */
/* version 1, prolog 10 bytes, 2 codes: at 10 UWOP_ALLOC_LARGE (op 1, info 0) of 27 slots (0xd8 / 8) */
static const unsigned char wai_unwind_info[8] = {1, 10, 2, 0, 10, 0x01, 27, 0};
typedef void (*wai_fn)(void *body, const void *impulse, const void *point);
typedef struct {
    uint64_t seq, source, caller;
    unsigned which;
    uint32_t impulse[4], point[4], pose[8], motion[24], after[8];
} wai_record;
typedef struct {
    uint64_t tick;
    unsigned count;
    wai_record records[WAI_MAX];
} wai_trace;
static wai_trace wai_traces[WAI_ACTORS];
static int wai_installed, wai_restored, wai_unwind_added;
static unsigned char *wai_page;
static volatile LONG wai_any;
static uint64_t wai_from, wai_to;
static volatile LONG64 wai_calls, wai_recorded, wai_failures, wai_seq;
static const char *wai_stage = "idle";
static wai_fn wai_original_override; /* tests */
static RUNTIME_FUNCTION wai_unwind_function;

/* ---- The hook ---- */

/* The fixture actor and body (0 or 1) whose record the body holds; 0 when it is none of theirs. */
static int wai_record_of(void *body, unsigned *actor, unsigned *which) {
    void *record = NULL;
    if (!body || !sample_read((unsigned char *)body + 0x50, &record, 8) || !record) {
        return 0;
    }
    for (unsigned a = 1; a <= WAI_ACTORS; a++) {
        unsigned char *object = actor_components[a - 1];
        uint64_t id = 0;
        void *records[2] = {0};
        if (actor_role(a) != ACTOR_FIXTURE_SHIP || !object || !sample_read(object + 8, &id, 8) ||
            id != actor_ids[a - 1] || !sample_read(object + 0x260, records, 16)) {
            continue;
        }
        for (unsigned w = 0; w < 2; w++) {
            if (records[w] == record) {
                *actor = a;
                *which = w;
                return 1;
            }
        }
    }
    return 0;
}
/* A call inside the window on the UI thread, on a fixture ship's body, is recorded; every call runs X4's. */
static __attribute__((noinline)) void wai_hook(void *body, const void *impulse, const void *point) {
    wai_fn original = wai_original_override ? wai_original_override : (wai_fn)(void *)(wai_page + WAI_TRAMP);
    InterlockedIncrement64(&wai_calls);
    unsigned actor = 0, which = 0;
    unsigned char *motion = NULL;
    wai_record *r = NULL;
    const uint64_t tick = stats.issued;
    if (stats.active && wai_to && tick >= wai_from && tick <= wai_to && GetCurrentThreadId() == ui_thread &&
        wai_record_of(body, &actor, &which)) {
        wai_trace *trace = &wai_traces[actor - 1];
        if (trace->tick != tick) {
            trace->tick = tick;
            trace->count = 0;
        }
        if (trace->count < WAI_MAX && sample_read((unsigned char *)body + 0x48, &motion, 8) && motion) {
            r = &trace->records[trace->count++];
            memset(r, 0, sizeof(*r));
            r->seq = (uint64_t)InterlockedIncrement64(&wai_seq);
            r->which = which;
            const unsigned char *ret = __builtin_return_address(0);
            r->source = (uint64_t)(uintptr_t)(X4R(ret));
            void *frames[6] = {0};
            /* the caller's caller, when the walk finds it */
            const USHORT got = unwind_capture(0, 6, frames, NULL);
            for (USHORT k = 0; k + 1 < got; k++) {
                if (frames[k] == (void *)ret) {
                    r->caller = (uint64_t)(uintptr_t)(X4R((unsigned char *)frames[k + 1]));
                    break;
                }
            }
            if (!sample_read(impulse, r->impulse, 16) || !sample_read(point, r->point, 16) ||
                !sample_read(body, r->pose, 32) || !sample_read(motion, r->motion, 0x60)) {
                InterlockedIncrement64(&wai_failures);
            }
        } else {
            InterlockedIncrement64(&wai_failures);
        }
    }
    original(body, impulse, point);
    if (r) {
        if (!sample_read(motion, r->after, 32)) {
            InterlockedIncrement64(&wai_failures);
        } else {
            InterlockedIncrement64(&wai_recorded);
        }
    }
}
/* ---- The page and the entry ---- */
static void wai_code(unsigned char out[WAI_CODE]) {
    memset(out, 0xcc, WAI_CODE);
    spo_jump_to(out + WAI_STUB, (const void *)wai_hook);
    memcpy(out + WAI_TRAMP, wai_relocated, 10);
    spo_jump_to(out + WAI_TRAMP + 10, (const void *)(X4P(WAI_RESUME)));
    memcpy(out + WAI_UNWIND, wai_unwind_info, sizeof(wai_unwind_info));
}
static int wai_reach(const unsigned char *page) {
    const intptr_t d = (intptr_t)(page + WAI_STUB) - (intptr_t)(X4P(WAI_ENTRY) + 5);
    return d > INT32_MIN + 0x2000 && d < INT32_MAX - 0x2000;
}
static unsigned char *wai_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(WAI_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (wai_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int wai_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(wai_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(wai_page, 0xcc, 0x1000);
    wai_code(wai_page);
    if (!VirtualProtect(wai_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), wai_page, 0x1000);
    return 1;
}
static int wai_page_ok(void) {
    unsigned char want[WAI_CODE];
    if (!wai_page) {
        return 0;
    }
    wai_code(want);
    return !memcmp(wai_page, want, WAI_CODE);
}
/* The trampoline's unwind entry: registered once per page and never revoked (the page is never freed once
 * armed). */
static int wai_unwind_register(void) {
    if (wai_unwind_added) {
        return 1;
    }
    wai_unwind_function.BeginAddress = WAI_TRAMP;
    wai_unwind_function.EndAddress = WAI_TRAMP + WAI_TRAMP_SIZE;
    wai_unwind_function.UnwindData = WAI_UNWIND;
    if (!RtlAddFunctionTable(&wai_unwind_function, 1, (DWORD64)(uintptr_t)wai_page)) {
        return 0;
    }
    wai_unwind_added = 1;
    DWORD64 base = 0;
    return RtlLookupFunctionEntry((DWORD64)(uintptr_t)(wai_page + WAI_TRAMP + 12), &base, NULL) ==
                   &wai_unwind_function &&
           base == (DWORD64)(uintptr_t)wai_page;
}
static void wai_patch_bytes(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(wai_page + WAI_STUB) - (intptr_t)(X4P(WAI_ENTRY) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
static int wai_state(void) {
    unsigned char now[5], ours[5];
    memcpy(now, (const void *)(X4P(WAI_ENTRY)), 5);
    if (!memcmp(now, wai_original, 5)) {
        return 0;
    }
    if (wai_page && wai_reach(wai_page)) {
        wai_patch_bytes(ours);
        if (!memcmp(now, ours, 5)) {
            return 1;
        }
    }
    return -1;
}
static int wai_pins(void) {
    static unsigned char body[WAI_SIZE];
    return read_local(X4P(WAI_ENTRY), body, WAI_SIZE) && hash_ok(body, WAI_SIZE, WAI_SHA) &&
           !memcmp(body, wai_relocated, 10);
}
static int wai_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&wai_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(WAI_ENTRY)), hi = lo + 5;
    return a < hi && a + bytes > lo;
}
static void wai_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!wai_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(WAI_ENTRY));
    for (unsigned i = 0; i < 5; i++) {
        if (lo + i >= a && lo + i < a + bytes) {
            ((unsigned char *)copy)[lo + i - a] = wai_original[i];
        }
    }
}
static int wai_window_clear(void) {
    const uintptr_t entry = (uintptr_t)(X4P(WAI_ENTRY));
    for (unsigned i = 0; i < pmath_frozen_count; i++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[i], &c)) {
            return 0;
        }
        if (c.Rip > entry && c.Rip < entry + 5) {
            return 0;
        }
    }
    return 1;
}
static int wai_switch(int install) {
    unsigned char ours[5];
    wai_patch_bytes(ours);
    if (install) {
        InterlockedExchange(&wai_any, 1);
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!wai_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        const int ok =
                view_cas_bytes(WAI_ENTRY, install ? wai_original : ours, install ? ours : wai_original, 5);
        pmath_thaw();
        if (ok != install) {
            InterlockedExchange(&wai_any, 0);
        }
        return ok;
    }
    if (install) {
        InterlockedExchange(&wai_any, 0);
    }
    return 0;
}

/* ---- Arm, check, restore ---- */

/* gate.impulse_diag(from,to): UI thread, before the first admitted frame. The probe's arming block runs
 * again on a loading-UI reload: the same window answers 1 and changes nothing; another window is refused. */
static int wai_arm(double from, double to) {
    if (!isfinite(from) || !isfinite(to) || floor(from) != from || floor(to) != to || from < 1 || to < from ||
        to > 1e9) {
        if (!wai_installed) {
            wai_stage = "window";
        }
        return 0;
    }
    if (wai_installed) {
        return stats.active && (uint64_t)from == wai_from && (uint64_t)to == wai_to;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        wai_stage = "state";
        return 0;
    }
    if (!wai_pins()) {
        wai_stage = "pins";
        return 0;
    }
    if (wai_state() != 0) {
        wai_stage = "entry";
        return 0;
    }
    if (!wai_page) {
        wai_page = wai_alloc_page();
    }
    if (!wai_page || !wai_write_page() || !wai_page_ok()) {
        wai_stage = "page";
        return 0;
    }
    if (!wai_unwind_register()) {
        wai_stage = "unwind";
        return 0;
    }
    wai_from = (uint64_t)from;
    wai_to = (uint64_t)to;
    memset(wai_traces, 0, sizeof(wai_traces));
    wai_calls = wai_recorded = wai_failures = 0;
    wai_restored = 0;
    if (!wai_switch(1)) {
        wai_stage = "busy";
        return 0;
    }
    wai_installed = 1;
    wai_stage = "armed";
    return 1;
}
static int wai_owned(void) {
    return !wai_installed || (wai_state() == 1 && wai_page_ok());
}
static int wai_check(void) {
    if (InterlockedCompareExchange64(&wai_failures, 0, 0)) {
        wai_stage = "failures";
        return 0;
    }
    if (!wai_owned()) {
        wai_stage = "site_changed";
        InterlockedIncrement64(&wai_failures);
        return 0;
    }
    return 1;
}
static void wai_restore(void) {
    if (!wai_installed) {
        return;
    }
    if (wai_state() != 1) {
        wai_stage = "restore_foreign";
        return;
    }
    if (wai_switch(0)) {
        wai_installed = 0;
        wai_restored = 1;
        wai_stage = "restored";
    } else {
        wai_stage = "restore_busy";
    }
}

/* ---- Status and rows ---- */

static int wai_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_u64(&row, "tick", stats.issued);
    status_int(&row, "installed", wai_installed);
    status_int(&row, "restored", wai_restored);
    status_i64(&row, "calls", wai_calls);
    status_i64(&row, "recorded", wai_recorded);
    status_i64(&row, "failures", wai_failures);
    status_int(&row, "state", wai_state());
    status_text(&row, "stage", wai_stage);
    status_key(&row, "window");
    status_append_u64(&row, wai_from);
    status_append_text(&row, ":");
    status_append_u64(&row, wai_to);
    return status_end(&row);
}
/* The Linux gate's text, then caller= (the caller's caller, Windows only, 0 when the walk did not find
 * it). */
static int wai_text(unsigned actor, unsigned ordinal, char *out, size_t cap) {
    if (actor < 1 || actor > WAI_ACTORS || cap < 900) {
        return 0;
    }
    const wai_trace *trace = &wai_traces[actor - 1];
    const unsigned count = trace->tick == stats.issued ? trace->count : 0;
    if (ordinal < 1 || ordinal > count) {
        return 0;
    }
    const wai_record *r = &trace->records[ordinal - 1];
    status_row row = status_begin(out, cap);
    status_uint(&row, "which", r->which);
    status_u64(&row, "tick", trace->tick);
    status_u64(&row, "seq", r->seq);
    status_hex_u64(&row, "source", r->source);
    /* the words through hex_words, written at the row's end */
    status_key(&row, "impulse");
    status_counted(&row, hex_words(status_at(&row), status_room(&row), r->impulse, 4));
    status_key(&row, "point");
    status_counted(&row, hex_words(status_at(&row), status_room(&row), r->point, 4));
    status_key(&row, "pose");
    status_counted(&row, hex_words(status_at(&row), status_room(&row), r->pose, 8));
    status_key(&row, "motion");
    status_counted(&row, hex_words(status_at(&row), status_room(&row), r->motion, 24));
    status_key(&row, "after");
    status_counted(&row, hex_words(status_at(&row), status_room(&row), r->after, 8));
    status_hex_u64(&row, "caller", r->caller);
    return status_end(&row);
}
