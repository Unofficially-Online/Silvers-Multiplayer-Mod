/* Nav local hold, C build only (Rust since part 2): the page, the entry, the pins and
 * the install. */

/* ---- The page and the entry (determinism/flight/safe_pos_order.h's scheme) ---- */

/* The page's code: the stub's jump to the hook, then the trampoline (X4's first instruction, a jump back). */
static void nrw_code(unsigned char out[NRW_CODE]) {
    memset(out, 0xcc, NRW_CODE);
    spo_jump_to(out + NRW_STUB, (const void *)nrw_hook);
    memcpy(out + NRW_TRAMP, nrw_original, 5);
    spo_jump_to(out + NRW_TRAMP + 5, (const void *)(X4P(NRW_RESUME)));
}
/* The page is within a rel32 jump of the entry. */
static int nrw_reach(const unsigned char *page) {
    const intptr_t d = (intptr_t)(page + NRW_STUB) - (intptr_t)(X4P(NRW_ENTRY) + 5);
    return d > INT32_MIN + 0x2000 && d < INT32_MAX - 0x2000;
}
/* A page near X4's code, searched outward in 64 KB steps. */
static unsigned char *nrw_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(NRW_PAGE_ANCHOR)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            if (nrw_reach(p)) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int nrw_write_page(void) {
    DWORD old, ignored;
    if (!VirtualProtect(nrw_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(nrw_page, 0xcc, 0x1000);
    nrw_code(nrw_page);
    if (!VirtualProtect(nrw_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), nrw_page, 0x1000);
    return 1;
}
static int nrw_page_ok(void) {
    unsigned char want[NRW_CODE];
    if (!nrw_page) {
        return 0;
    }
    nrw_code(want);
    return !memcmp(nrw_page, want, NRW_CODE);
}
static void nrw_patch_bytes(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(nrw_page + NRW_STUB) - (intptr_t)(X4P(NRW_ENTRY) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
}
/* The entry: 0 X4's own bytes, 1 our jump, -1 anything else. */
static int nrw_state(void) {
    unsigned char now[5], ours[5];
    memcpy(now, (const void *)(X4P(NRW_ENTRY)), 5);
    if (!memcmp(now, nrw_original, 5)) {
        return 0;
    }
    if (nrw_page && nrw_reach(nrw_page)) {
        nrw_patch_bytes(ours);
        if (!memcmp(now, ours, 5)) {
            return 1;
        }
    }
    return -1;
}
/* X4's whole function is the pinned one. */
static int nrw_pins(void) {
    static unsigned char body[NRW_SIZE];
    return read_local(X4P(NRW_ENTRY), body, NRW_SIZE) && hash_ok(body, NRW_SIZE, NRW_SHA) &&
           !memcmp(body, nrw_original, 5);
}
/* For the gate's pins and copies: whether a range covers our patch, and X4's own bytes in a copy of it. */
static int nrw_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&nrw_any || !image || !source || !bytes) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(NRW_ENTRY)), hi = lo + 5;
    return a < hi && a + bytes > lo;
}
static void nrw_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!nrw_overlaps(source, bytes)) {
        return;
    }
    const uintptr_t a = (uintptr_t)source, lo = (uintptr_t)(X4P(NRW_ENTRY));
    for (unsigned i = 0; i < 5; i++) {
        if (lo + i >= a && lo + i < a + bytes) {
            ((unsigned char *)copy)[lo + i - a] = nrw_original[i];
        }
    }
}
/* No frozen thread stands inside the entry's first five bytes. */
static int nrw_window_clear(void) {
    const uintptr_t entry = (uintptr_t)(X4P(NRW_ENTRY));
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
/* Writes our jump (install) or X4's bytes back with every other thread frozen; retried up to 200 times. */
static int nrw_switch(int install) {
    unsigned char ours[5];
    nrw_patch_bytes(ours);
    if (install) {
        InterlockedExchange(&nrw_any, 1);
    }
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            break;
        }
        if (!nrw_window_clear()) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        const int ok =
                view_cas_bytes(NRW_ENTRY, install ? nrw_original : ours, install ? ours : nrw_original, 5);
        pmath_thaw();
        if (ok != install) {
            InterlockedExchange(&nrw_any, 0);
        }
        return ok;
    }
    if (install) {
        InterlockedExchange(&nrw_any, 0);
    }
    return 0;
}
/* The entry hook for either user (the watch, the hold): UI thread, before the first admitted frame; once. */
static int nrw_install(void) {
    if (nrw_installed) {
        return 1;
    }
    if (!stats.active || stats.issued || (boot_mode && boot_phase) || GetCurrentThreadId() != ui_thread) {
        nrw_stage = "state";
        return 0;
    }
    if (!nrw_pins()) {
        nrw_stage = "pins";
        return 0;
    }
    if (nrw_state() != 0) {
        nrw_stage = "entry";
        return 0;
    }
    if (!nrw_page) {
        nrw_page = nrw_alloc_page();
    }
    if (!nrw_page || !nrw_write_page() || !nrw_page_ok()) {
        nrw_stage = "page";
        return 0;
    }
    nrw_selector = (volatile uint32_t *)(X4P(NRW_SELECTOR));
    nrw_restored = 0;
    if (!nrw_switch(1)) {
        nrw_stage = "busy";
        return 0;
    }
    nrw_installed = 1;
    nrw_stage = "armed";
    return 1;
}
