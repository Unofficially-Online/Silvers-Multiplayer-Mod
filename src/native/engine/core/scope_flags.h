/* Scope flags: "is the frame thread inside function F" answered by entry counters, not by a stack walk.
 * A counter of zero proves the walk could find nothing, so the walk is spared and the answer stays the same.
 * Users: the view points' client-local scope and the animation listeners' cache build (about 1 ms a step).
 * Turn on: native_gate_scope_flags = 'active' (session default; true, 'verify', false).
 * Limits: Windows only; every 256th spared walk is checked, and a difference ends the flags for the session.
 * History: docs/native/history/scope_flags.md */

/* How it works.
 * Three X4 functions get a counter: the camera events' context change, Component::BuildCache and the render's
 * Move (the UI's Move has one already: the replay's uirep_ui_depth). Each entry jumps to a wrapper that
 * counts on the frame thread and calls X4's function through a trampoline; other threads pass through.
 * While a counter is not zero the walk runs as before and decides, so the answers are the walk's by
 * construction.
 * The flags are trusted from the first entry of the UI's Move whose stack holds none of the three bodies. */

/* Entry points.
 *   scf_arm(mode)                       gate.scope_flags: the UI thread, a running session
 *   scf_check()                         every gate tick (main thread): an entry no longer ours ends the flags
 *   scf_restore()                       at the stop
 *   scf_quick(query), scf_compare()     view_ui_scope (view points), animl_local_context (anim listeners)
 *   scf_frame_top()                     uirep_ui_move, the replay's UI Move hook (frame thread)
 *   scf_overlaps(), scf_unpatch_copy()  fp_patch_view in core/gate.c: other modules' pins see X4's bytes
 *   scf_camera, scf_cache, scf_render   called by X4 through the entry jumps
 *   scf_status(out, size)               gate.scope_flags_status() */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_scope_flags   'active' (default) | true | 'verify' (every walk compared) | false
 *   No stop reason: a difference or a foreign entry counts in failures= and the walks answer from then on. */

/* ---- Hooks and state ---- */

enum {
    SCF_CAMERA,
    SCF_CACHE,
    SCF_RENDER,
    SCF_HOOKS
};
enum {
    SCF_Q_VIEW,
    SCF_Q_CACHE,
    SCF_QUERIES
};
enum {
    SCF_OFF,
    SCF_ON,
    SCF_VERIFY,
    SCF_WALK
};
#define SCF_PAGE 0x1000u
#define SCF_STRIDE 0x40u
#define SCF_STUB 0x20u
#define SCF_CHECK_EVERY 256u
#define SCF_TOP_FRAMES 62u
typedef uint64_t (*scf_fn)(void *, void *, void *, void *);
typedef uint64_t (*scf_cache_fn)(void *, uint64_t, double, uint64_t);
static const struct {
    const char *name;
    unsigned rva, end, prefix;
    unsigned char bytes[8];
    unsigned pin;
    const char *sha;
} scf_hooks[SCF_HOOKS] = {
        /* mov [rsp+0x10],rdx (then mov [rsp+8],rcx): Camera 0x97dff0, CameraLeftEvent / CameraEnteredEvent */
        {"camera",
         0x97dff0u,
         0x97ee40u,
         5,
         {0x48, 0x89, 0x54, 0x24, 0x10},
         0x2bu,
         "6062cf6c43fb0d1d97c3d751976657d863b83ab9fa29b5492fd4cbe143fe60be"},
        /* mov rax,rsp; mov [rax+8],rbx: U::Component::BuildCache */
        {"cache",
         0x3d4a80u,
         0x3d517fu,
         7,
         {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x08},
         0x6ffu,
         "c8bd534299f639285476f5738e8674a4e14dec04d8004b792eadfa11d92ec91c"},
        /* sub rsp,0x28; cmp byte [rcx+8],0 (the je behind them takes the flags): X4::GameRender::Move */
        {"render",
         0x121c1f0u,
         0x121c25au,
         8,
         {0x48, 0x83, 0xec, 0x28, 0x80, 0x79, 0x08, 0x00},
         106u,
         "5d20ad384ae9ce74bb15625b923fd33638ad20d3f9e553c5d9cb7d264b20ed6f"}};
static unsigned char *scf_page;
static unsigned char scf_patched[SCF_HOOKS][5];
static scf_fn scf_original[SCF_HOOKS];       /* the trampolines; tests put their own functions here */
static volatile LONG scf_any;                /* the entries are (being) written: the pins' view is on */
static volatile LONG scf_depth[SCF_HOOKS];   /* the frame thread's alone */
static volatile LONG64 scf_enters[SCF_HOOKS], scf_asked[SCF_QUERIES], scf_spared[SCF_QUERIES],
        scf_compared[SCF_QUERIES], scf_failures;
static int scf_installed, scf_restored, scf_mode, scf_intact;
static DWORD scf_ready;                      /* the frame thread whose counts are whole (0: none yet) */
static unsigned scf_busy, scf_top_tries;
static const char *scf_stage = "idle";
static struct {
    uint64_t tick;
    unsigned query, walk, flags;
} scf_last;
static USHORT (*scf_capture_test)(void **frames, unsigned capacity); /* tests: the stack at the UI's Move */

/* ---- Wrappers ---- */

/* GetCurrentThreadId's answer from the TEB, without the call: every entry on every thread asks. */
static inline DWORD scf_thread(void) {
    return *(const DWORD *)((const unsigned char *)NtCurrentTeb() + 0x48);
}
#define SCF_WRAPPER(function, index, type, b_type, c_type)              \
    static uint64_t function(void *a, b_type b, c_type c, uint64_t d) { \
        const type next = (type)(void *)scf_original[index];            \
        uint64_t r = 0;                                                 \
        if (scf_thread() != ui_thread)                                  \
            return next(a, b, c, d);                                    \
        ++scf_depth[index];                                             \
        ++scf_enters[index];                                            \
        __try {                                                         \
            r = next(a, b, c, d);                                       \
        } __finally {                                                   \
            --scf_depth[index];                                         \
        }                                                               \
        return r;                                                       \
    }
typedef uint64_t (*scf_plain_fn)(void *, void *, void *, uint64_t);
SCF_WRAPPER(scf_camera, SCF_CAMERA, scf_plain_fn, void *, void *)
SCF_WRAPPER(scf_cache, SCF_CACHE, scf_cache_fn, uint64_t, double)
SCF_WRAPPER(scf_render, SCF_RENDER, scf_plain_fn, void *, void *)
static void *scf_wrapper(unsigned i) {
    return i == SCF_CAMERA ? (void *)scf_camera : i == SCF_CACHE ? (void *)scf_cache : (void *)scf_render;
}

/* ---- Questions ---- */

/* 'active': the cache question is also answered while a cache build runs on the frame thread, since its count
 * says the function is on the stack. scf_quick then answers 3 (yes, no walk) or 4 (yes, walk and compare). */
static int scf_active;
static volatile LONG64 scf_active_yes, scf_active_compared;
/* 0: walk, as before. 1: the walk could find nothing, it is spared. 2: the same, but this one is walked too
 * and compared (scf_compare). A question from another thread, before ready, or while one of its functions is
 * active: 0. */
static unsigned scf_quick(unsigned query) {
    InterlockedIncrement64(&scf_asked[query]);
    const DWORD me = scf_thread();
    if ((scf_mode != SCF_ON && scf_mode != SCF_VERIFY) || !scf_installed || !scf_intact || me != ui_thread ||
        scf_ready != me) {
        return 0;
    }
    if (query == SCF_Q_VIEW) {
        if (scf_depth[SCF_CAMERA] || scf_depth[SCF_RENDER] || !uirep_installed) {
            return 0;
        }
    } else if (scf_depth[SCF_CACHE]) {
        if (!scf_active) {
            return 0;
        }
        const LONG64 k = ++scf_active_yes;
        if (scf_mode == SCF_VERIFY || k % SCF_CHECK_EVERY == 0) {
            ++scf_active_compared;
            return 4;
        }
        return 3;
    }
    const LONG64 n = ++scf_spared[query];
    if (scf_mode == SCF_VERIFY || n % SCF_CHECK_EVERY == 0) {
        ++scf_compared[query];
        return 2;
    }
    return 1;
}
/* A compared question: the walk's answer beside the flags'. A difference ends their use for the session. */
static void scf_compare(unsigned query, unsigned walk, unsigned flags) {
    if (walk == flags) {
        return;
    }
    InterlockedIncrement64(&scf_failures);
    scf_last.tick = stats.issued;
    scf_last.query = query;
    scf_last.walk = walk;
    scf_last.flags = flags;
    scf_mode = SCF_WALK;
    scf_stage = "difference";
}

/* ---- Frame top (readiness) ---- */

/* The UI's Move entered on the frame thread at depth 1: once a stack walked to the root holds none of the
 * three bodies, every later activation on this thread has its count. */
static void scf_frame_top(void) {
    const DWORD me = scf_thread();
    if (!scf_installed || scf_ready == me || me != ui_thread) {
        return;
    }
    scf_ready = 0; /* another frame thread than before: its counts start here */
    if (scf_depth[SCF_CAMERA] || scf_depth[SCF_CACHE] || scf_depth[SCF_RENDER]) {
        return;
    }
    void *frames[SCF_TOP_FRAMES];
    const USHORT got = scf_capture_test ? scf_capture_test(frames, SCF_TOP_FRAMES)
                                        : unwind_capture(0, SCF_TOP_FRAMES, frames, NULL);
    ++scf_top_tries;
    if (!got || got >= SCF_TOP_FRAMES) {
        return; /* not to the root: a later entry */
    }
    const uintptr_t last = (uintptr_t)frames[got - 1];
    if (last >= (uintptr_t)image && last < (uintptr_t)X4P(0x6fa9000u)) {
        return; /* the root is the system's thread start, not X4's code */
    }
    for (USHORT k = 0; k < got; k++) {
        for (unsigned i = 0; i < SCF_HOOKS; i++) {
            const uintptr_t f = (uintptr_t)frames[k];
            if (f > (uintptr_t)X4P(scf_hooks[i].rva) && f <= (uintptr_t)X4P(scf_hooks[i].end)) {
                return;
            }
        }
    }
    scf_ready = me;
    scf_stage = "ready";
}

/* ---- Original-byte view (core/gate.c fp_patch_view) ---- */

static int scf_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&scf_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        const unsigned char *at = X4P(scf_hooks[i].rva);
        if (p < at + 5 && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void scf_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!*(volatile LONG *)&scf_any || !image || !source || !bytes) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        const unsigned char *at = X4P(scf_hooks[i].rva);
        if (!(p < at + 5 && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 5 > p + bytes ? (size_t)(p + bytes - at) : 5;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, scf_patched[i] + lo, hi - lo)) {
            memcpy(c, scf_hooks[i].bytes + lo, hi - lo);
        }
    }
}

/* ---- Entries: page, switch, check, restore ---- */

static unsigned char *scf_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(0x97dff0u)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, SCF_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < SCF_HOOKS; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(scf_hooks[i].rva) + 5);
                if (d <= INT32_MIN + 0x10000 || d >= INT32_MAX - 0x10000) {
                    reachable = 0;
                }
            }
            if (reachable) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static unsigned char *scf_stride(unsigned i) {
    return scf_page + SCF_STRIDE * i;
}
/* The trampoline (the entry's first instructions, then X4's next one) and, at SCF_STUB, the jump to the
 * wrapper. */
static void scf_write_hook(unsigned i, unsigned char *p) {
    static const unsigned char jmp[6] = {0xff, 0x25, 0, 0, 0, 0};
    const void *resume = X4P(scf_hooks[i].rva) + scf_hooks[i].prefix, *wrapper = scf_wrapper(i);
    memset(p, 0xcc, SCF_STRIDE);
    memcpy(p, scf_hooks[i].bytes, scf_hooks[i].prefix);
    memcpy(p + scf_hooks[i].prefix, jmp, 6);
    memcpy(p + scf_hooks[i].prefix + 6, &resume, 8);
    memcpy(p + SCF_STUB, jmp, 6);
    memcpy(p + SCF_STUB + 6, &wrapper, 8);
}
/* No frozen thread stands inside the entry's first instructions (at the entry itself it takes the jump or the
 * original). */
static int scf_entry_clear(unsigned i) {
    const uintptr_t lo = (uintptr_t)(X4P(scf_hooks[i].rva)), hi = lo + scf_hooks[i].prefix;
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(pmath_frozen[t], &c)) {
            return 0;
        }
        if (c.Rip > lo && c.Rip < hi) {
            return 0;
        }
    }
    return 1;
}
/* One entry's five bytes from one state to the other, every other thread suspended and none inside. */
static int scf_switch(unsigned i, const unsigned char *from, const unsigned char *to) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        if (!scf_entry_clear(i)) {
            pmath_thaw();
            ++scf_busy;
            Sleep(1);
            continue;
        }
        unsigned char *at = X4P(scf_hooks[i].rva);
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, 5) && VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, 5);
            ok = VirtualProtect(at, 5, old, &ignored) && FlushInstructionCache(GetCurrentProcess(), at, 5);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int scf_hook_owned(unsigned i) {
    return !memcmp(X4P(scf_hooks[i].rva), scf_patched[i], 5);
}
static int scf_owned(void) {
    if (!scf_installed) {
        return 1;
    }
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        if (!scf_hook_owned(i)) {
            return 0;
        }
    }
    return 1;
}
/* Every gate tick: an entry that is no longer ours has no count. No stop: the walks answer from here on. */
static void scf_check(void) {
    if (!scf_installed || !scf_intact || scf_owned()) {
        return;
    }
    scf_intact = 0;
    scf_stage = "site_changed";
    InterlockedIncrement64(&scf_failures);
}
static void scf_restore(void) {
    if (!scf_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = SCF_HOOKS; i-- > 0;) {
        if (!memcmp(X4P(scf_hooks[i].rva), scf_hooks[i].bytes, 5)) {
            continue; /* X4's already */
        }
        if (!scf_hook_owned(i) || !scf_switch(i, scf_patched[i], scf_hooks[i].bytes)) {
            clean = 0;
        }
    }
    scf_ready = 0;
    if (!clean) {
        scf_stage = "restore_foreign";
        scf_intact = 0;
        return;
    }
    InterlockedExchange(&scf_any, 0);
    scf_installed = 0;
    scf_restored = 1;
    scf_stage = "restored";
}

/* ---- Arm ---- */

/* gate.scope_flags(1 | 2): on, or 'verify'; again with the other mode: taken (after a difference: walks). */
static int scf_arm(int mode) {
    if (mode != SCF_ON && mode != SCF_VERIFY) {
        return 0;
    }
    if (scf_installed) {
        if (scf_mode != SCF_WALK) {
            scf_mode = mode;
        }
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        scf_stage = "state";
        return 0;
    }
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        if (!hash_ok(X4P(scf_hooks[i].rva), scf_hooks[i].pin, scf_hooks[i].sha) ||
            memcmp(X4P(scf_hooks[i].rva), scf_hooks[i].bytes, scf_hooks[i].prefix)) {
            pin_failed_rva = scf_hooks[i].rva;
            scf_stage = "pins";
            return 0;
        }
    }
    if (!scf_page && !(scf_page = scf_alloc_page())) {
        scf_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(scf_page, SCF_PAGE, PAGE_READWRITE, &old)) {
        scf_stage = "page";
        return 0;
    }
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        scf_write_hook(i, scf_stride(i));
    }
    if (!VirtualProtect(scf_page, SCF_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        scf_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), scf_page, SCF_PAGE);
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        const int32_t rel =
                (int32_t)((intptr_t)(scf_stride(i) + SCF_STUB) - (intptr_t)(X4P(scf_hooks[i].rva) + 5));
        scf_patched[i][0] = 0xe9;
        memcpy(scf_patched[i] + 1, &rel, 4);
        if (!scf_original[i]) {
            scf_original[i] = (scf_fn)(void *)scf_stride(i);
        }
        scf_depth[i] = 0;
        scf_enters[i] = 0;
    }
    for (unsigned q = 0; q < SCF_QUERIES; q++) {
        scf_asked[q] = scf_spared[q] = scf_compared[q] = 0;
    }
    scf_failures = 0;
    scf_ready = 0;
    scf_restored = 0;
    scf_top_tries = 0;
    memset(&scf_last, 0, sizeof(scf_last));
    InterlockedExchange(&scf_any, 1);
    for (unsigned i = 0; i < SCF_HOOKS; i++) {
        if (!scf_switch(i, scf_hooks[i].bytes, scf_patched[i])) {
            for (unsigned k = i; k-- > 0;) {
                scf_switch(k, scf_patched[k], scf_hooks[k].bytes);
            }
            int left = 0;
            for (unsigned k = 0; k < SCF_HOOKS; k++) {
                if (memcmp(X4P(scf_hooks[k].rva), scf_hooks[k].bytes, 5)) {
                    left = 1;
                }
            }
            if (!left) {
                InterlockedExchange(&scf_any, 0);
            }
            scf_stage = "busy";
            return 0;
        }
    }
    scf_mode = mode;
    scf_intact = 1;
    scf_installed = 1;
    scf_stage = "armed";
    return 1;
}

/* ---- Status row ---- */

static int scf_status(char *out, size_t capacity) {
    static const char *const modes[] = {"off", "on", "verify", "walk"};
    int n = snprintf(
            out, capacity,
            "installed=%d mode=%s ready=%d intact=%d stage=%s camera=%lld/%ld cache=%lld/%ld render=%lld/%ld "
            "view=%lld/%lld/%lld cache_q=%lld/%lld/%lld failures=%lld last=%u:%u/%u@%llu busy=%u top=%u restored=%d active=%d/%lld/%lld",
            scf_installed, modes[scf_mode & 3], scf_ready && scf_ready == ui_thread, scf_intact, scf_stage,
            (long long)scf_enters[SCF_CAMERA], (long)scf_depth[SCF_CAMERA], (long long)scf_enters[SCF_CACHE],
            (long)scf_depth[SCF_CACHE], (long long)scf_enters[SCF_RENDER], (long)scf_depth[SCF_RENDER],
            (long long)scf_asked[SCF_Q_VIEW], (long long)scf_spared[SCF_Q_VIEW],
            (long long)scf_compared[SCF_Q_VIEW], (long long)scf_asked[SCF_Q_CACHE],
            (long long)scf_spared[SCF_Q_CACHE], (long long)scf_compared[SCF_Q_CACHE],
            (long long)InterlockedCompareExchange64(&scf_failures, 0, 0), scf_last.query, scf_last.walk,
            scf_last.flags, (unsigned long long)scf_last.tick, scf_busy, scf_top_tries, scf_restored,
            scf_active, (long long)scf_active_yes, (long long)scf_active_compared);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
