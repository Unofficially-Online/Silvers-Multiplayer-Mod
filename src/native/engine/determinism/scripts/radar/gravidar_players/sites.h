/* Gravidar players, part: the stubs on their page near the image, Run's two sites, arming and restore. */

/* ---- The stubs ---- */

static unsigned gplay_put(unsigned char *out, unsigned at, const void *bytes, unsigned n) {
    memcpy(out + at, bytes, n);
    return at + n;
}
static unsigned gplay_jump(unsigned char *out, unsigned at, const void *target) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    at = gplay_put(out, at, jump, 6);
    return gplay_put(out, at, &target, 8);
}
static void gplay_code(unsigned char out[GPLAY_CODE]) {
    static const unsigned char entry_store[8] = {0x49, 0x89, 0x94, 0x24,
                                                 0xd0, 0x68, 0x00, 0x00}; /* mov [r12+0x68d0],rdx */
    static const unsigned char state_load[2] = {0x48, 0xb8}; /* mov rax,imm64 */
    const gplay_table *state = &gplay_state;
    unsigned a, b, fix;
    memset(out, 0xcc, GPLAY_CODE);
    /* GPLAY_MORE: rax, rcx, rdx are free here (X4 loads rax now, ecx before it, rdx by the mul after it). */
    a = gplay_put(out, 0, state_load, 2);
    a = gplay_put(out, a, &state, 8);
    a = gplay_put(out, a, "\x8b\x48\x04", 3); /* mov ecx,[rax+4]: pos */
    a = gplay_put(out, a, "\x3b\x08", 2); /* cmp ecx,[rax]: count */
    a = gplay_put(out, a, "\x73\x00", 2);
    fix = a; /* jae done */
    a = gplay_put(out, a, "\xff\x40\x04", 3); /* inc dword [rax+4] */
    a = gplay_put(out, a, "\x48\x8b\x54\xc8\x10", 5); /* mov rdx,[rax+rcx*8+0x10]: index[pos] */
    a = gplay_put(out, a, entry_store, 8);
    a = gplay_jump(out, a, X4P(GPLAY_BLOCK));
    out[fix - 1] = (unsigned char)(a - fix); /* done: */
    a = gplay_put(out, a, "\x83\x38\x00", 3); /* cmp dword [rax],0: nothing was listed, +0x68d0 is X4's */
    a = gplay_put(out, a, "\x74\x0c", 2); /* je over the two moves */
    a = gplay_put(out, a, "\x48\x8b\x50\x08", 4); /* mov rdx,[rax+8]: own */
    a = gplay_put(out, a, entry_store, 8);
    a = gplay_put(out, a, "\xb9\x01\x00\x00\x00", 5); /* mov ecx,1 */
    a = gplay_put(out, a, gplay_expect_more, GPLAY_MORE_SIZE); /* X4's load */
    a = gplay_jump(out, a, X4P(GPLAY_MORE) + GPLAY_MORE_SIZE);
    /* GPLAY_TURN: rax, rcx are free (the scan's arguments are loaded after it). */
    b = GPLAY_STUB_TURN;
    b = gplay_put(out, b, gplay_expect_turn, 8); /* cmp r15,[r12+0x68d0] */
    b = gplay_put(out, b, "\x74\x00", 2);
    const unsigned own = b; /* je next */
    b = gplay_put(out, b, state_load, 2);
    b = gplay_put(out, b, &state, 8);
    b = gplay_put(out, b, "\x8b\x08", 2); /* mov ecx,[rax] */
    const unsigned loop = b;
    b = gplay_put(out, b, "\x85\xc9", 2); /* test ecx,ecx */
    b = gplay_put(out, b, "\x74\x00", 2);
    const unsigned scan = b; /* je scan */
    b = gplay_put(out, b, "\xff\xc9", 2); /* dec ecx */
    b = gplay_put(out, b, "\x4c\x3b\x7c\xc8\x10", 5); /* cmp r15,[rax+rcx*8+0x10] */
    b = gplay_put(out, b, "\x75\x00", 2);
    out[b - 1] = (unsigned char)(loop - b); /* jne loop */
    out[own - 1] = (unsigned char)(b - own); /* next: */
    b = gplay_jump(out, b, X4P(GPLAY_NEXT));
    out[scan - 1] = (unsigned char)(b - scan); /* scan: */
    b = gplay_jump(out, b, X4P(GPLAY_TURN) + GPLAY_TURN_SIZE);
    (void)a;
}
static unsigned char *gplay_page_near(void) {
    const uintptr_t at = (uintptr_t)(X4P(GPLAY_MORE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(GPLAY_MORE));
            DWORD old;
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                memset(p, 0xcc, 0x1000);
                gplay_code(p);
                if (VirtualProtect(p, 0x1000, PAGE_EXECUTE_READ, &old) &&
                    FlushInstructionCache(GetCurrentProcess(), p, 0x1000)) {
                    return p;
                }
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- The sites ---- */

static int gplay_prepare(void) {
    for (unsigned s = 0; s < 2; s++) {
        unsigned char *at = X4P(gplay_sites[s].rva);
        const unsigned n = gplay_sites[s].size;
        memcpy(gplay_original[s], at, n);
        memset(gplay_patched[s], 0x90, sizeof(gplay_patched[s]));
        const int32_t rel =
                (int32_t)((intptr_t)(gplay_page + (s ? GPLAY_STUB_TURN : 0)) - (intptr_t)(at + 5));
        gplay_patched[s][0] = 0xe9;
        memcpy(gplay_patched[s] + 1, &rel, 4);
    }
    int32_t next;
    memcpy(&next, gplay_original[1] + 10, 4);
    return !memcmp(gplay_original[0], gplay_expect_more, GPLAY_MORE_SIZE) &&
           !memcmp(gplay_original[1], gplay_expect_turn, 10) &&
           X4P(GPLAY_TURN) + GPLAY_TURN_SIZE + next == X4P(GPLAY_NEXT);
}
static int gplay_switch(unsigned char from[2][GPLAY_TURN_SIZE], unsigned char to[2][GPLAY_TURN_SIZE]) {
    for (unsigned attempt = 0; attempt < 200; attempt++) {
        if (!pmath_freeze()) {
            return 0;
        }
        int clear = 1, ok = 1;
        for (unsigned t = 0; t < pmath_frozen_count && clear; t++) {
            CONTEXT c;
            memset(&c, 0, sizeof(c));
            c.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(pmath_frozen[t], &c)) {
                clear = 0;
                break;
            }
            for (unsigned s = 0; s < 2; s++) {
                const uintptr_t at = (uintptr_t)(X4P(gplay_sites[s].rva));
                if (c.Rip > at && c.Rip < at + gplay_sites[s].size) {
                    clear = 0;
                }
            }
            if (gplay_page && c.Rip >= (uintptr_t)gplay_page && c.Rip < (uintptr_t)gplay_page + GPLAY_CODE) {
                clear = 0;
            }
        }
        if (!clear) {
            pmath_thaw();
            Sleep(1);
            continue;
        }
        for (unsigned s = 0; s < 2; s++) {
            if (memcmp(X4P(gplay_sites[s].rva), from[s], gplay_sites[s].size)) {
                ok = 0;
            }
        }
        for (unsigned s = 0; s < 2 && ok; s++) {
            unsigned char *at = X4P(gplay_sites[s].rva);
            const unsigned n = gplay_sites[s].size;
            DWORD old, ignored;
            if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) {
                ok = 0;
                break;
            }
            memcpy(at, to[s], n);
            VirtualProtect(at, n, old, &ignored);
            FlushInstructionCache(GetCurrentProcess(), at, n);
        }
        pmath_thaw();
        return ok;
    }
    return 0;
}
static int gplay_overlaps(const void *source, size_t bytes) {
    if (!*(volatile LONG *)&gplay_any || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    for (unsigned s = 0; s < 2; s++) {
        const unsigned char *at = X4P(gplay_sites[s].rva);
        if (p < at + gplay_sites[s].size && p + bytes > at) {
            return 1;
        }
    }
    return 0;
}
static void gplay_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!*(volatile LONG *)&gplay_any || !image || !source || !bytes) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned s = 0; s < 2; s++) {
        const unsigned char *at = X4P(gplay_sites[s].rva);
        const unsigned n = gplay_sites[s].size;
        if (p >= at + n || p + bytes <= at) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + n > p + bytes ? (size_t)(p + bytes - at) : n;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, gplay_patched[s] + lo, hi - lo)) {
            memcpy(c, gplay_original[s] + lo, hi - lo);
        }
    }
}
static int gplay_owned(void) {
    if (!gplay_installed) {
        return 1;
    }
    for (unsigned s = 0; s < 2; s++) {
        if (memcmp(X4P(gplay_sites[s].rva), gplay_patched[s], gplay_sites[s].size)) {
            return 0;
        }
    }
    return 1;
}

/* ---- Arming and restore ---- */

static void gplay_restore(void) {
    gscan_on = 0;
    gwide_scan_marks = NULL;
    gturn_restore();
    if (!gplay_installed) {
        return;
    }
    gplay_state.count = 0;
    if (!gplay_owned() || !gplay_switch(gplay_patched, gplay_original)) {
        gplay_stage = "stuck";
        return;
    }
    InterlockedExchange(&gplay_any, 0);
    gplay_installed = 0;
    gplay_restored = 1;
    gplay_stage = "restored";
}
/* gate.gravidar_players(): the UI thread before the first admitted frame, after the radar pass's overlap is
 * armed. */
static int gplay_arm(unsigned every) {
    if (gplay_installed) {
        return stats.active && every == gplay_every;
    }
    if (!stats.active || stats.issued || GetCurrentThreadId() != ui_thread ||
        InterlockedCompareExchange(&gravidar_overlap, 0, 0) != GRAVIDAR_OVERLAP_SHADOW) {
        gplay_stage = "state";
        return 0;
    }
    if (!hash_ok(X4P(GPLAY_RUN), GPLAY_RUN_SIZE, GPLAY_RUN_SHA)) {
        gplay_stage = "pins";
        return 0;
    }
    if (!gplay_page) {
        gplay_page = gplay_page_near();
    }
    if (!gplay_page || !gplay_prepare()) {
        gplay_stage = "sites";
        return 0;
    }
    gplay_state.count = 0;
    InterlockedExchange(&gplay_any, 1);
    if (!gplay_switch(gplay_original, gplay_patched)) {
        InterlockedExchange(&gplay_any, 0);
        gplay_stage = "busy";
        return 0;
    }
    gplay_every = every;
    gplay_installed = 1;
    gplay_restored = 0;
    gplay_stage = "armed";
    return 1;
}
