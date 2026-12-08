/* Physics calls: X4's physics step without two needless system calls; the simulation is unchanged.
 * X4 calls Sleep(0) after every Jolt job, though all jobs run on the simulation thread. It also signals
 * an event at the end of every read of its collision-ignore map, though no writer waits. Both calls go
 * to small stubs instead: a spin, and a signal only while a writer holds the lock.
 * On in every session (Windows gate, a client's own choice): native_gate_physics_calls = true.
 * Limits: a site someone else changes is left alone and counted; nothing stops.
 * History: docs/native/history/physics_calls.md */

/* How it works.
 * Each call's displacement is pointed at a slot near the image that holds the stub's address. The sites
 * are checked first (the code in front, the import), switched with every other thread suspended and none
 * inside the six bytes, and put back at the stop. Other modules' pins read X4's own bytes. */

/* Entry points.
 *   phyc_arm()                            Lua gate.physics_calls(), UI thread
 *   phyc_check()                          every gate tick: a site no longer ours is counted once
 *   phyc_restore()                        at the stop
 *   phyc_overlaps(), phyc_unpatch_copy()  core/gate.c's pin view: X4's original bytes for other modules' pins
 *   phyc_status(out, capacity)            Lua gate.physics_calls_status: the PHYSICS_CALLS row
 * The Lua methods are in determinism/physics/lua/physics_calls_lua.h. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_physics_calls   default on (Windows gate): the probe arms it */

/* ---- Sites and state ---- */

#define PHYC_SITES 2u
#define PHYC_PAGE 0x1000u /* the stubs; behind it, on a page of its own, the slots and the counters */
static const struct {
    unsigned rva, before;
    unsigned char bytes[25];
} phyc_sites[PHYC_SITES] = {
        {0xc5eb1u,
         12,
         {0x90, 0x40, 0x84, 0xf6, 0x0f, 0x85, 0xb5, 0x00, 0x00, 0x00, 0x33,
          0xc9}}, /* nop; test sil,sil; jne out; xor ecx,ecx */
        {0xb9136u, 25, {0xf0, 0x0f, 0xc1, 0x8f, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x74, 0x24, 0x20,
                        0x83, 0xf9, 0x01, 0x75, 0x0d, 0x48, 0x8b, 0x8f, 0xc0, 0x00, 0x00, 0x00}}};
typedef struct {
    void *slot[PHYC_SITES];
    void *set_event;
    volatile uint64_t yields, spared, signalled;
} phyc_data;
static unsigned char *phyc_page;
static phyc_data *phyc_live;
static unsigned char phyc_original[PHYC_SITES][6], phyc_patched[PHYC_SITES][6];
static volatile LONG phyc_any;
static int phyc_installed, phyc_restored, phyc_intact;
static unsigned phyc_busy;
static uint64_t phyc_failures;
static const char *phyc_stage = "idle";
static void *phyc_import_test[PHYC_SITES]; /* tests only: what X4's imports hold */

/* ---- The pin view: X4's own bytes for other modules ---- */

static int phyc_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&phyc_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        const unsigned char *at = X4P(phyc_sites[i].rva);
        if (p < at + 6 && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void phyc_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!*(volatile LONG *)&phyc_any || !image || !source || !bytes) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        const unsigned char *at = X4P(phyc_sites[i].rva);
        if (!(p < at + 6 && p + bytes > at)) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 6 > p + bytes ? (size_t)(p + bytes - at) : 6;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, phyc_patched[i] + lo, hi - lo)) {
            memcpy(c, phyc_original[i] + lo, hi - lo);
        }
    }
}

/* ---- The stubs and their pages ---- */

static unsigned char *phyc_put32(unsigned char *p, const void *target) {
    const int32_t d = (int32_t)((const unsigned char *)target - (p + 4));
    memcpy(p, &d, 4);
    return p + 4;
}
/* The two stubs use no stack. The signal stub leaves SetEvent out while the section is free: a writer owns
 * the section before it reads the count and waits, so a free section means nobody waits. */
static void phyc_write_stubs(unsigned char *page) {
    memset(page, 0xcc, 0x80);
    unsigned char *p = page; /* inc [yields]; pause; ret */
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->yields);
    *p++ = 0xf3;
    *p++ = 0x90;
    *p++ = 0xc3;
    /* cmp dword [rdi+0xa0],-1; jne set; inc [spared]; mov eax,1; ret; set: inc [signalled]; jmp [SetEvent] */
    p = page + 0x40;
    *p++ = 0x83;
    *p++ = 0xbf;
    *p++ = 0xa0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0xff;
    *p++ = 0x75;
    *p++ = 13;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->spared);
    *p++ = 0xb8;
    *p++ = 1;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0xc3;
    *p++ = 0x48;
    *p++ = 0xff;
    *p++ = 0x05;
    p = phyc_put32(p, (const void *)&phyc_live->signalled);
    *p++ = 0xff;
    *p++ = 0x25;
    p = phyc_put32(p, (const void *)&phyc_live->set_event);
}
/* Two pages within a 32-bit displacement of both sites: the stubs, then the slots and the counters. */
static unsigned char *phyc_alloc(void) {
    const uintptr_t base = (uintptr_t)(X4P(phyc_sites[0].rva)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? base - distance : base + distance),
                                            2 * PHYC_PAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < PHYC_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(phyc_sites[i].rva));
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

/* ---- Switching a site, with the other threads suspended ---- */

/* Six bytes from `from` to `to`, only while no other thread stands inside them. */
static int phyc_switch(unsigned i, const unsigned char *from, const unsigned char *to) {
    unsigned char *at = X4P(phyc_sites[i].rva);
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        int clear = 1;
        for (unsigned t = 0; t < pmath_frozen_count; t++) {
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(pmath_frozen[t], &c) ||
                (c.Rip > (uintptr_t)at && c.Rip < (uintptr_t)at + 6)) {
                clear = 0;
            }
        }
        if (!clear) {
            pmath_thaw();
            ++phyc_busy;
            Sleep(1);
            continue;
        }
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

/* ---- Arm, check, restore ---- */

/* Every gate tick: a site that is no longer ours is counted once; its calls are whoever's they are. */
static void phyc_check(void) {
    if (!phyc_installed || !phyc_intact) {
        return;
    }
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (memcmp(X4P(phyc_sites[i].rva), phyc_patched[i], 6)) {
            phyc_intact = 0;
            phyc_stage = "site_changed";
            ++phyc_failures;
            return;
        }
    }
}
/* The stop: X4's calls back. The pages stay: a thread may stand in a stub, or behind it in SetEvent. */
static void phyc_restore(void) {
    if (!phyc_installed) {
        return;
    }
    int clean = 1;
    for (unsigned i = PHYC_SITES; i-- > 0;) {
        if (!memcmp(X4P(phyc_sites[i].rva), phyc_original[i], 6)) {
            continue;
        }
        if (memcmp(X4P(phyc_sites[i].rva), phyc_patched[i], 6) ||
            !phyc_switch(i, phyc_patched[i], phyc_original[i])) {
            clean = 0;
        }
    }
    if (!clean) {
        phyc_stage = "restore_foreign";
        phyc_intact = 0;
        return;
    }
    InterlockedExchange(&phyc_any, 0);
    phyc_installed = 0;
    phyc_restored = 1;
    phyc_stage = "restored";
}
/* The code in front of the call is X4's, and the call's import holds `want` (Sleep or SetEvent). */
static int phyc_site_ok(unsigned i, void *want) {
    const unsigned char *at = X4P(phyc_sites[i].rva);
    int32_t d;
    void *held = NULL;
    if (memcmp(at - phyc_sites[i].before, phyc_sites[i].bytes, phyc_sites[i].before) || at[0] != 0xff ||
        at[1] != 0x15) {
        return 0;
    }
    memcpy(&d, at + 2, 4);
    return read_local(at + 6 + d, &held, 8) && held && held == want;
}
static int phyc_arm(void) {
    if (phyc_installed) {
        return 1;
    }
    if (!stats.active || !image || GetCurrentThreadId() != ui_thread) {
        phyc_stage = "state";
        return 0;
    }
    const HMODULE k = GetModuleHandleW(L"kernel32.dll");
    void *want[PHYC_SITES] = {(void *)(uintptr_t)GetProcAddress(k, "Sleep"),
                              (void *)(uintptr_t)GetProcAddress(k, "SetEvent")};
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (phyc_import_test[i]) {
            want[i] = phyc_import_test[i];
        }
        if (!want[i] || !phyc_site_ok(i, want[i])) {
            pin_failed_rva = phyc_sites[i].rva;
            phyc_stage = "pins";
            return 0;
        }
    }
    if (!phyc_page && !(phyc_page = phyc_alloc())) {
        phyc_stage = "page";
        return 0;
    }
    DWORD old;
    phyc_live = (phyc_data *)(phyc_page + PHYC_PAGE);
    if (!VirtualProtect(phyc_page, PHYC_PAGE, PAGE_READWRITE, &old)) {
        phyc_stage = "page";
        return 0;
    }
    memset(phyc_live, 0, sizeof(*phyc_live));
    phyc_live->set_event = want[1];
    phyc_write_stubs(phyc_page);
    if (!VirtualProtect(phyc_page, PHYC_PAGE, PAGE_EXECUTE_READ, &old)) {
        phyc_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), phyc_page, PHYC_PAGE);
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        unsigned char *at = X4P(phyc_sites[i].rva);
        phyc_live->slot[i] = phyc_page + 0x40u * i;
        const int32_t d = (int32_t)((unsigned char *)&phyc_live->slot[i] - (at + 6));
        memcpy(phyc_original[i], at, 6);
        phyc_patched[i][0] = 0xff;
        phyc_patched[i][1] = 0x15;
        memcpy(phyc_patched[i] + 2, &d, 4);
    }
    phyc_failures = 0;
    phyc_restored = 0;
    InterlockedExchange(&phyc_any, 1);
    for (unsigned i = 0; i < PHYC_SITES; i++) {
        if (!phyc_switch(i, phyc_original[i], phyc_patched[i])) {
            int left = 0;
            for (unsigned k2 = i; k2-- > 0;) {
                if (!phyc_switch(k2, phyc_patched[k2], phyc_original[k2])) {
                    left = 1;
                }
            }
            if (!left) {
                InterlockedExchange(&phyc_any, 0);
            }
            phyc_stage = "busy";
            return 0;
        }
    }
    phyc_installed = phyc_intact = 1;
    phyc_stage = "armed";
    return 1;
}

/* ---- Status ---- */

static int phyc_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_int(&row, "installed", phyc_installed);
    status_int(&row, "intact", phyc_intact);
    status_text(&row, "stage", phyc_stage);
    status_u64(&row, "yields", phyc_live ? (unsigned long long)phyc_live->yields : 0ull);
    status_u64(&row, "spared", phyc_live ? (unsigned long long)phyc_live->spared : 0ull);
    status_u64(&row, "signalled", phyc_live ? (unsigned long long)phyc_live->signalled : 0ull);
    status_u64(&row, "failures", phyc_failures);
    status_uint(&row, "busy", phyc_busy);
    status_int(&row, "restored", phyc_restored);
    return status_end(&row);
}
