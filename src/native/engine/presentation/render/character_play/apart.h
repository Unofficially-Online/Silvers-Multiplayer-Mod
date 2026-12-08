/* Character play, part: the looks' draws apart, slot 18 and the idle draw on derived words. */

/* ---- The looks' draws apart (slot 18 and the idle draw) ---- */

/* 'sync' only. A body near a player starts small animations of its own and draws the time of the next one,
 * and only its drawing decides when: each client's own camera. Slot 18 and the idle draw's call run on a word
 * derived from the caller's and the tick, put back afterwards, so what the simulation draws next does not
 * depend on it. Admitted frames on the simulation thread; everything else passes through. */
static int cplay_apart; /* both in place */
static unsigned char *cplay_idle_page; /* jmp [rip] -> cplay_idle */
static uint64_t cplay_overlay_calls, cplay_overlay_drew, cplay_idle_calls;
/* The word for the call, derived from the caller's: the same on every client that makes the call. */
static uint64_t cplay_apart_seed(uint64_t caller, unsigned kind) {
    return lockstep_seed(CPLAY_APART_DOMAIN, stats.issued, caller, kind, 0, 0);
}
/* 1 when a draw of the looks runs on a derived word: 'sync', admitted frames, the MoveWorker. */
static int cplay_apart_live(const uint64_t *word) {
    return word && cplay_mode == CPLAY_SYNC && cplay_live();
}
/* Testable cores: the original and the thread's word as arguments. */
static uint64_t cplay_overlay_with(cplay_overlay_fn original, uint64_t *word, void *self,
                                   const uint64_t a[8]) {
    if (!cplay_apart_live(word)) {
        return original(self, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    }
    const uint64_t caller = *word, seed = cplay_apart_seed(caller, 0);
    volatile uint64_t result = 0;
    ++cplay_overlay_calls;
    *word = seed;
    __try {
        result = original(self, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
    } __finally {
        if (*word != seed) {
            ++cplay_overlay_drew;
        }
        *word = caller;
    }
    return result;
}
/* The idle draw on a derived word. */
static double cplay_idle_with(cplay_idle_fn original, uint64_t *word, double mean) {
    if (!cplay_apart_live(word)) {
        return original(mean);
    }
    const uint64_t caller = *word;
    volatile double result = 0;
    ++cplay_idle_calls;
    *word = cplay_apart_seed(caller, 1);
    __try {
        result = original(mean);
    } __finally {
        *word = caller;
    }
    return result;
}
/* Slot 18, through its vtable entry. */
static uint64_t cplay_overlay(void *self, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5,
                              uint64_t a6, uint64_t a7, uint64_t a8) {
    /* the two doubles are on the stack: passed on bit for bit */
    const uint64_t a[8] = {a1, a2, a3, a4, a5, a6, a7, a8};
    return cplay_overlay_with((cplay_overlay_fn)(void *)(X4P(CPLAY_OVERLAY)), interrupt_rng(), self, a);
}
/* The idle draw's call, through the stub on our page. */
static double cplay_idle(double mean) {
    return cplay_idle_with((cplay_idle_fn)(void *)(X4P(CPLAY_IDLE_DRAW)), interrupt_rng(), mean);
}
static void cplay_idle_stub(unsigned char *p) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *to = (void *)cplay_idle;
    memcpy(p, jump, 6);
    memcpy(p + 6, &to, 8);
}
static int32_t cplay_idle_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(CPLAY_IDLE_SITE) + 5));
}
/* The call: 0 X4's, 1 ours, -1 anything else. */
static int cplay_idle_state(void) {
    unsigned char now[5];
    int32_t d;
    if (!read_local(X4P(CPLAY_IDLE_SITE), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, now + 1, 4);
    if (d == cplay_idle_rel(X4P(CPLAY_IDLE_DRAW))) {
        return 0;
    }
    return cplay_idle_page && d == cplay_idle_rel(cplay_idle_page) ? 1 : -1;
}
/* The block around the call (our displacement read as X4's), the draw and slot 18. */
static int cplay_apart_pins(void) {
    unsigned char copy[CPLAY_IDLE_BLOCK_SIZE];
    if (cplay_idle_state() < 0 || !read_local(X4P(CPLAY_IDLE_BLOCK), copy, CPLAY_IDLE_BLOCK_SIZE)) {
        return 0;
    }
    const int32_t d = cplay_idle_rel(X4P(CPLAY_IDLE_DRAW));
    memcpy(copy + (CPLAY_IDLE_SITE - CPLAY_IDLE_BLOCK) + 1, &d, 4);
    return hash_ok(copy, CPLAY_IDLE_BLOCK_SIZE, CPLAY_IDLE_BLOCK_SHA) &&
           hash_ok(X4P(CPLAY_IDLE_DRAW), 0x5fu,
                   "cca73587dce4c90d126c16cd16ffaec2174c462efd5b9acba378ca5e5ceeabd5") &&
           hash_ok(X4P(CPLAY_OVERLAY), 0xb6u,
                   "b3f408963cba30530f611b218a74cd4496f8c5622750d0f458a357e13dae4e52");
}
/* A page within a rel32's reach of the idle draw's call. */
static unsigned char *cplay_idle_alloc(void) {
    const uintptr_t at = (uintptr_t)(X4P(CPLAY_IDLE_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(CPLAY_IDLE_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The call's displacement from expected to value, by compare-and-swap. */
static int cplay_idle_cas(const void *expected, const void *value) {
    const int32_t e = cplay_idle_rel(expected), v = cplay_idle_rel(value);
    unsigned char eb[4], vb[4];
    memcpy(eb, &e, 4);
    memcpy(vb, &v, 4);
    return view_cas_bytes(CPLAY_IDLE_SITE + 1, eb, vb, 4);
}
/* Slot 18's vtable entry from expected to value, by compare-and-swap. */
static int cplay_overlay_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(CPLAY_OVERLAY_SLOT), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual =
            InterlockedCompareExchangePointer((void *volatile *)(X4P(CPLAY_OVERLAY_SLOT)), value, expected);
    VirtualProtect(X4P(CPLAY_OVERLAY_SLOT), 8, old, &ignored);
    return actual == expected;
}
/* Both back to X4's; a value of someone else's stays. 1 when neither is ours any more. */
static int cplay_apart_restore(void) {
    if (!cplay_apart) {
        return 1;
    }
    int all = 1;
    if (cplay_idle_state() == 1 && !cplay_idle_cas(cplay_idle_page, X4P(CPLAY_IDLE_DRAW))) {
        all = 0;
    }
    if (*(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT)) == (void *)cplay_overlay &&
        !cplay_overlay_swap((void *)cplay_overlay, X4P(CPLAY_OVERLAY))) {
        all = 0;
    }
    if (all) {
        cplay_apart = 0;
    }
    return all;
}
/* Before the first admitted frame (cplay_arm): both or none. */
static int cplay_apart_install(void) {
    DWORD old, ignored;
    if (cplay_apart) {
        return 1;
    }
    if (!cplay_apart_pins() || cplay_idle_state() != 0 ||
        *(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT)) != (void *)(X4P(CPLAY_OVERLAY))) {
        return 0;
    }
    if (!cplay_idle_page) {
        cplay_idle_page = cplay_idle_alloc();
    }
    if (!cplay_idle_page || !VirtualProtect(cplay_idle_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    cplay_idle_stub(cplay_idle_page);
    if (!VirtualProtect(cplay_idle_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), cplay_idle_page, 0x1000);
    cplay_overlay_calls = cplay_overlay_drew = cplay_idle_calls = 0;
    if (!cplay_overlay_swap(X4P(CPLAY_OVERLAY), (void *)cplay_overlay)) {
        return 0;
    }
    if (!cplay_idle_cas(X4P(CPLAY_IDLE_DRAW), cplay_idle_page)) {
        cplay_overlay_swap((void *)cplay_overlay, X4P(CPLAY_OVERLAY));
        return 0;
    }
    cplay_apart = 1;
    return 1;
}
/* 1 when both are still ours, or not installed. */
static int cplay_apart_owned(void) {
    unsigned char want[14];
    if (!cplay_apart) {
        return 1;
    }
    cplay_idle_stub(want);
    return cplay_idle_state() == 1 && !memcmp(cplay_idle_page, want, sizeof(want)) &&
           *(void *volatile *)(X4P(CPLAY_OVERLAY_SLOT)) == (void *)cplay_overlay;
}
