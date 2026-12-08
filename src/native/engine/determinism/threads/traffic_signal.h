/* Traffic signal: X4's reader locks signal their writer only while one waits; the simulation is unchanged.
 * The last reader to leave a mass-traffic or view-cache lock signalled its event, a system call, even with no
 * writer waiting: up to 2 ms of a busy step. Thirteen such calls go through stubs that skip a free lock.
 * On in every session: native_gate_traffic_signal = true (Windows gate; a client's own choice).
 * Limits: a site someone else changes is left alone and counted (failures=); nothing stops.
 * History: docs/native/history/traffic_signal.md */

/* How it works.
 * A writer takes the lock's critical section, resets the event, and waits while the reader count is above 0.
 * The last reader takes the count to 0, then reads the section's LockCount. Both are locked instructions, so a
 * waiting writer is always seen; a free section (LockCount -1) means nobody waits and the signal is left out.
 * Each site's `call [SetEvent]` goes to a stub that makes that test; the stubs use no stack.
 * A site is checked byte for byte first, written with every other thread suspended, restored at the stop. */

/* Entry points (callers in core/gate.c; the gate.* ones in lua/traffic_signal_lua.h).
 *   tsig_arm()                         gate.traffic_signal: before the first tick, UI thread
 *   tsig_check()                       every gate tick: counts a site no longer ours, no stop
 *   tsig_restore()                     at the stop; the pages stay
 *   tsig_overlaps, tsig_unpatch_copy   fp_patch_view: other modules' pins read X4's bytes
 *   tsig_status(out, capacity)         the TRAFFIC_SIGNAL status row
 * The stubs are called by X4 at the thirteen sites, on any thread. */

/* ---- X4 facts ---- */

enum {
    TSIG_RSI,
    TSIG_RAX,
    TSIG_R14,
    TSIG_R15,
    TSIG_VIEW
}; /* where the lock is; TSIG_VIEW: the view caches' */
#define TSIG_SITES 13u
#define TSIG_VIEW_COUNT 0x3d79110u
#define TSIG_VIEW_SECTION 0x3d79118u
#define TSIG_VIEW_EVENT 0x3d79140u
#define TSIG_PAGE 0x1000u /* the stubs; behind it, on a page of its own, the slots and the counters */
#define TSIG_STRIDE 0x40u
#define TSIG_BEFORE 18u
static const struct {
    unsigned rva, lock, before;
    unsigned char bytes[TSIG_BEFORE];
} tsig_sites[TSIG_SITES] = {
        /* lock xadd [lock],-1; cmp,1; jne behind the call; rcx = the lock's event */
        // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {0x83141fu,TSIG_RSI,13,{0xf0,0x0f,0xc1,0x0e,0x83,0xf9,0x01,0x75,0x0a,0x48,0x8b,0x4e,0x30}},                          /* the network's ready test 0x831390 */
    {0x834d6du,TSIG_RSI,13,{0xf0,0x0f,0xc1,0x06,0x83,0xf8,0x01,0x75,0x0a,0x48,0x8b,0x4e,0x30}},                          /* U::Zone::Move, twice */
    {0x834e16u,TSIG_RSI,13,{0xf0,0x0f,0xc1,0x2e,0x83,0xfd,0x01,0x75,0x0a,0x48,0x8b,0x4e,0x30}},
    {0x82f364u,TSIG_RSI,13,{0xf0,0x0f,0xc1,0x06,0x83,0xf8,0x01,0x75,0x0a,0x48,0x8b,0x4e,0x30}},
    {0x8acce3u,TSIG_RAX,18,{0xf0,0x0f,0xc1,0x18,0x83,0xfb,0x01,0x75,0x0f,0x48,0x8b,0x4c,0x24,0x48,0x48,0x8b,0x49,0x30}},
    {0x8beb5du,TSIG_RAX,17,{0xf0,0x0f,0xc1,0x38,0x83,0xff,0x01,0x75,0x0e,0x48,0x8b,0x4d,0x60,0x48,0x8b,0x49,0x30}},      /* the temp component update 0x8be450, twice */
    {0x8be928u,TSIG_R14,14,{0xf0,0x41,0x0f,0xc1,0x06,0x83,0xf8,0x01,0x75,0x0a,0x49,0x8b,0x4e,0x30}},
    {0x82f1c5u,TSIG_RSI,13,{0xf0,0x0f,0xc1,0x06,0x83,0xf8,0x01,0x75,0x0a,0x48,0x8b,0x4e,0x30}},                          /* a network's switch-off 0x82f110 */
    {0x8314fdu,TSIG_R15,14,{0xf0,0x41,0x0f,0xc1,0x07,0x83,0xf8,0x01,0x75,0x0a,0x49,0x8b,0x4f,0x30}},                     /* its update 0x831440 */
    {0x82ee8cu,TSIG_R14,14,{0xf0,0x41,0x0f,0xc1,0x06,0x83,0xf8,0x01,0x75,0x0a,0x49,0x8b,0x4e,0x30}},                     /* its switch-on 0x82ed50 */
    /* the view caches' lock: before = 20 (a short jump over the call) or 24 (a long one); tsig_view_ok reads the operands */
        // clang-format on
        {0x83f2cbu, TSIG_VIEW, 20, {0}},
        {0x83f28du, TSIG_VIEW, 24, {0}}, /* the zone test 0x83ef20, twice */
        {0xee64b3u, TSIG_VIEW, 20, {0}}}; /* a view's region fields 0xee62f0 */

/* ---- State ---- */

typedef struct {
    void *slot[TSIG_SITES];
    void *set_event;
    volatile uint64_t spared, signalled;
} tsig_data;
_Static_assert(offsetof(CRITICAL_SECTION, LockCount) == 8, "the lock's LockCount is at +0x10");
static unsigned char *tsig_page;
static tsig_data *tsig_live;
static unsigned char tsig_original[TSIG_SITES][6], tsig_patched[TSIG_SITES][6];
static volatile LONG tsig_any;
static int tsig_installed, tsig_restored, tsig_intact;
static unsigned tsig_busy;
static uint64_t tsig_failures;
static const char *tsig_stage = "idle";
static void *tsig_set_event_test; /* tests only: what X4's import holds */

/* ---- X4's bytes for other modules' pins (core/gate.c fp_patch_view) ---- */

static int tsig_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&tsig_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        const unsigned char *at = X4P(tsig_sites[i].rva);
        if (p < at + 6 && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void tsig_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!*(volatile LONG *)&tsig_any || !image || !source || !bytes) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        const unsigned char *at = X4P(tsig_sites[i].rva);
        if (!(p < at + 6 && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 6 > p + bytes ? (size_t)(p + bytes - at) : 6;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, tsig_patched[i] + lo, hi - lo)) {
            memcpy(c, tsig_original[i] + lo, hi - lo);
        }
    }
}

/* ---- The stubs ---- */

static unsigned char *tsig_put32(unsigned char *p, const void *target) {
    const int32_t d = (int32_t)((const unsigned char *)target - (p + 4));
    memcpy(p, &d, 4);
    return p + 4;
}
/* cmp dword [lock+0x10],-1; jne set; inc [spared]; mov eax,1; ret; set: inc [signalled]; jmp [SetEvent] */
static void tsig_write_stub(unsigned i, unsigned char *start) {
    static const unsigned char test[4][5] = {{0x83, 0x7e, 0x10, 0xff},
                                             {0x83, 0x78, 0x10, 0xff},
                                             {0x41, 0x83, 0x7e, 0x10, 0xff},
                                             {0x41, 0x83, 0x7f, 0x10, 0xff}};
    const unsigned kind = tsig_sites[i].lock, n = kind >= TSIG_R14 ? 5u : 4u;
    unsigned char *p = start;
    memset(start, 0xcc, TSIG_STRIDE);
    /* cmp dword [rip + the section's LockCount],-1: the displacement counts from the byte behind the -1 */
    if (kind == TSIG_VIEW) {
        const int32_t d =
                (int32_t)((intptr_t)(X4P(TSIG_VIEW_SECTION) + offsetof(CRITICAL_SECTION, LockCount)) -
                          (intptr_t)(p + 7));
        *p++ = 0x83;
        *p++ = 0x3d;
        memcpy(p, &d, 4);
        p += 4;
        *p++ = 0xff;
    } else {
        memcpy(p, test[kind], n);
        p += n;
    }
    *p++ = 0x75;
    *p++ = 13;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = tsig_put32(p, (const void *)&tsig_live->spared);
    *p++ = 0xb8;
    *p++ = 1;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0xc3;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = tsig_put32(p, (const void *)&tsig_live->signalled);
    *p++ = 0xff;
    *p++ = 0x25;
    p = tsig_put32(p, (const void *)&tsig_live->set_event);
}
static unsigned char *tsig_alloc_page(void) {
    const uintptr_t base = (uintptr_t)(X4P(tsig_sites[0].rva)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? base - distance : base + distance),
                                            2 * TSIG_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < TSIG_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(tsig_sites[i].rva));
                if (d <= INT32_MIN + 0x10000 || d >= INT32_MAX - 0x10000) {
                    reachable = 0;
                }
            }
            const intptr_t v = (intptr_t)p - (intptr_t)(X4P(TSIG_VIEW_SECTION));
            if (v <= INT32_MIN + 0x10000 || v >= INT32_MAX - 0x10000) {
                reachable = 0;
            }
            if (reachable) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- Install, check, restore ---- */

/* No suspended thread stands inside the call (at it, it takes the old or the new one whole). */
static int tsig_clear(unsigned i) {
    const uintptr_t lo = (uintptr_t)(X4P(tsig_sites[i].rva)), hi = lo + 6;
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
static int tsig_switch(unsigned i, const unsigned char *from, const unsigned char *to) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        if (!tsig_clear(i)) {
            pmath_thaw();
            ++tsig_busy;
            Sleep(1);
            continue;
        }
        unsigned char *at = X4P(tsig_sites[i].rva);
        DWORD old, ignored;
        int ok = 0;
        if (!memcmp(at, from, 6) && VirtualProtect(at, 6, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(at, to, 6);
            ok = VirtualProtect(at, 6, old, &ignored) && FlushInstructionCache(GetCurrentProcess(), at, 6);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
/* Every gate tick: a site that is no longer ours is counted once; its calls are whoever's they are. */
static void tsig_check(void) {
    if (!tsig_installed || !tsig_intact) {
        return;
    }
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        if (memcmp(X4P(tsig_sites[i].rva), tsig_patched[i], 6)) {
            tsig_intact = 0;
            tsig_stage = "site_changed";
            ++tsig_failures;
            return;
        }
    }
}
/* The stop: X4's calls back. The pages stay: a thread may stand in a stub, or behind it in SetEvent. */
static void tsig_restore(void) {
    if (!tsig_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = TSIG_SITES; i-- > 0;) {
        if (!memcmp(X4P(tsig_sites[i].rva), tsig_original[i], 6)) {
            continue;
        }
        if (memcmp(X4P(tsig_sites[i].rva), tsig_patched[i], 6) ||
            !tsig_switch(i, tsig_patched[i], tsig_original[i])) {
            clean = 0;
        }
    }
    if (!clean) {
        tsig_stage = "restore_foreign";
        tsig_intact = 0;
        return;
    }
    InterlockedExchange(&tsig_any, 0);
    tsig_installed = 0;
    tsig_restored = 1;
    tsig_stage = "restored";
}
/* A release of the view caches' lock in front of a call: lock xadd [count],r32; cmp r32,1; jne (short or long); mov rcx,[event]. */
static int tsig_view_ok(const unsigned char *at, unsigned before) {
    const unsigned char *p = at - before;
    int32_t d;
    if (p[0] != 0xf0 || p[1] != 0x0f || p[2] != 0xc1 || (p[3] & 0xc7) != 0x05) {
        return 0;
    }
    const unsigned r = (p[3] >> 3) & 7u;
    memcpy(&d, p + 4, 4);
    if (p + 8 + d != X4P(TSIG_VIEW_COUNT)) {
        return 0;
    }
    p += 8;
    if (p[0] != 0x83 || p[1] != (0xf8 | r) || p[2] != 1) {
        return 0;
    }
    p += 3;
    if (before == 20) {
        if (p[0] != 0x75 || p[1] != 13) {
            return 0;
        }
        p += 2;
    } else {
        if (p[0] != 0x0f || p[1] != 0x85) {
            return 0;
        }
        p += 6;
    } /* the long one goes past more than the call */
    memcpy(&d, p + 3, 4);
    return p[0] == 0x48 && p[1] == 0x8b && p[2] == 0x0d && p + 7 + d == X4P(TSIG_VIEW_EVENT) && p + 7 == at;
}
/* The site is X4's: the release in front of a call through an import that holds SetEvent. */
static int tsig_site_ok(unsigned i, void *set_event) {
    const unsigned char *at = X4P(tsig_sites[i].rva);
    int32_t d;
    void *held = NULL;
    if (tsig_sites[i].lock == TSIG_VIEW
                ? !tsig_view_ok(at, tsig_sites[i].before)
                : memcmp(at - tsig_sites[i].before, tsig_sites[i].bytes, tsig_sites[i].before) != 0) {
        return 0;
    }
    if (at[0] != 0xff || at[1] != 0x15) {
        return 0;
    }
    memcpy(&d, at + 2, 4);
    return read_local(at + 6 + d, &held, 8) && held && held == set_event;
}
static int tsig_arm(void) {
    if (tsig_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        tsig_stage = "state";
        return 0;
    }
    void *set_event =
            tsig_set_event_test
                    ? tsig_set_event_test
                    : (void *)(uintptr_t)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetEvent");
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        if (!set_event || !tsig_site_ok(i, set_event)) {
            pin_failed_rva = tsig_sites[i].rva;
            tsig_stage = "pins";
            return 0;
        }
    }
    if (!tsig_page && !(tsig_page = tsig_alloc_page())) {
        tsig_stage = "page";
        return 0;
    }
    DWORD old;
    tsig_live = (tsig_data *)(tsig_page + TSIG_PAGE);
    if (!VirtualProtect(tsig_page, TSIG_PAGE, PAGE_READWRITE, &old)) {
        tsig_stage = "page";
        return 0;
    }
    tsig_live->set_event = set_event;
    tsig_live->spared = tsig_live->signalled = 0;
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        tsig_write_stub(i, tsig_page + TSIG_STRIDE * i);
        tsig_live->slot[i] = tsig_page + TSIG_STRIDE * i;
    }
    if (!VirtualProtect(tsig_page, TSIG_PAGE, PAGE_EXECUTE_READ, &old)) {
        tsig_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tsig_page, TSIG_PAGE);
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        unsigned char *at = X4P(tsig_sites[i].rva);
        const int32_t d = (int32_t)((unsigned char *)&tsig_live->slot[i] - (at + 6));
        memcpy(tsig_original[i], at, 6);
        tsig_patched[i][0] = 0xff;
        tsig_patched[i][1] = 0x15;
        memcpy(tsig_patched[i] + 2, &d, 4);
    }
    tsig_failures = 0;
    tsig_restored = 0;
    InterlockedExchange(&tsig_any, 1);
    for (unsigned i = 0; i < TSIG_SITES; i++) {
        if (!tsig_switch(i, tsig_original[i], tsig_patched[i])) {
            for (unsigned k = i; k-- > 0;) {
                tsig_switch(k, tsig_patched[k], tsig_original[k]);
            }
            int left = 0;
            for (unsigned k = 0; k < TSIG_SITES; k++) {
                if (memcmp(X4P(tsig_sites[k].rva), tsig_original[k], 6)) {
                    left = 1;
                }
            }
            if (!left) {
                InterlockedExchange(&tsig_any, 0);
            }
            tsig_stage = "busy";
            return 0;
        }
    }
    tsig_installed = tsig_intact = 1;
    tsig_stage = "armed";
    return 1;
}

/* ---- Status ---- */

static int tsig_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", tsig_installed);
    status_int(&row, "intact", tsig_intact);
    status_text(&row, "stage", tsig_stage);
    status_u64(&row, "spared", tsig_live ? (unsigned long long)tsig_live->spared : 0ull);
    status_u64(&row, "signalled", tsig_live ? (unsigned long long)tsig_live->signalled : 0ull);
    status_u64(&row, "failures", tsig_failures);
    status_uint(&row, "busy", tsig_busy);
    status_int(&row, "restored", tsig_restored);
    return status_end(&row);
}
