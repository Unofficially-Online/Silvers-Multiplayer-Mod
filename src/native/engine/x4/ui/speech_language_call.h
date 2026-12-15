/* SpeakNextLine passes the current speech data in RSI. Verify its 9.00 call,
 * factor and argument setup before arming the duration callback. Restore only
 * a call we still own. The timer verifies the entire containing block. */
static const unsigned char slang_before[3] = {0x89, 0x46, 0x14}; /* Preceding count store. */
static const unsigned char slang_args[10] = {0x45, 0x33, 0xc0, 0x48, 0x8d,
                                             0x55, 0xe0, 0x48, 0x8b, 0x0d}; /* 0x5617a9.. */
static const unsigned char slang_factor_op[4] = {0xf2, 0x0f, 0x10, 0x1d}; /* Duration multiplier load. */
static const unsigned char slang_stub_head[3] = {0x49, 0x89,
                                                 0xf1}; /* Pass the speech state to our callback. */
/* 0x5617b7 through the page: the line's length without its language while a session runs (the
 * caller adds 0.6). */
static __attribute__((noinline)) double slang_duration(void *database, void *text, size_t start,
                                                       const unsigned char *speak) {
    uint32_t page = 0, line = 0, points = SLANG_MISS;
    if (slang.on && stats.active && speak && read_local(speak + SLANG_SPEAK_PAGE, &page, 4) &&
        read_local(speak + SLANG_SPEAK_LINE, &line, 4)) {
        if (slang_find(page, line, &points)) {
            InterlockedIncrement64(&slang.hits);
        } else {
            points = SLANG_MISS;
            InterlockedIncrement64(&slang.misses);
        }
        return speak_duration_seconds(points);
    }
    InterlockedIncrement64(&slang.x4);
    return (slang.count_test ? slang.count_test
                             : (slang_count_fn)(void *)X4P(SLANG_COUNT))(database, text, start, SLANG_FACTOR);
}
static int slang_pins(void) {
    if (!image || X4P(SLANG_SITE)[0] != 0xe8) {
        return 0;
    }
    int32_t rel = 0;
    memcpy(&rel, X4P(SLANG_SITE) + 1, 4);
    if (X4REL(SLANG_SITE + 5u, rel) != SLANG_COUNT) {
        return 0;
    }
    if (memcmp(X4P(0x56179eu), slang_before, 3) || memcmp(X4P(SLANG_FACTOR_LOAD + 8u), slang_args, 10)) {
        return 0;
    }
    if (memcmp(X4P(SLANG_FACTOR_LOAD), slang_factor_op, 4)) {
        return 0;
    }
    memcpy(&rel, X4P(SLANG_FACTOR_LOAD) + 4, 4);
    double factor =
            0; /* the constant on the running image (rip-relative: the load's end plus its displacement) */
    if (!read_local(X4P(SLANG_FACTOR_LOAD) + 8 + rel, &factor, 8) || factor != SLANG_FACTOR) {
        return 0;
    }
    return ((SLANG_SITE + 4u) & ~15u) == (SLANG_SITE & ~15u); /* one 16-byte block: one exchange */
}
static unsigned char *slang_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(SLANG_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(SLANG_SITE));
            if (d > INT32_MIN / 2 && d < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int slang_prepare_page(void) {
    if (!slang.page && !(slang.page = slang_alloc_page())) {
        slang.why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(slang.page, 0x1000, PAGE_READWRITE, &old)) {
        slang.why = "page";
        return 0;
    }
    memset(slang.page, 0xcc, 0x1000);
    memcpy(slang.page + SLANG_STUB, slang_stub_head, 3);
    {
        const void *target = (const void *)slang_duration;
        unsigned char *p = slang.page + SLANG_STUB + 3;
        p[0] = 0x48;
        p[1] = 0xb8;
        memcpy(p + 2, &target, 8);
        p[10] = 0xff;
        p[11] = 0xe0;
    } /* Transfer control to the callback. */
    if (!VirtualProtect(slang.page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        slang.why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), slang.page, 0x1000);
    return 1;
}

/* gate.speech_language(path): load the table (a missing or bad file: no entries) and arm.
 * Before the first tick, after the speak timer (its block pin must hold), on the frame
 * thread. 1 armed. */
static int slang_arm(const char *path) {
    if (!slang_load(path)) {
        free(slang.table);
        slang.table = NULL;
        slang.entries = 0;
    } /* every line SLANG_MISS: still the same everywhere */
    const char *loaded = slang.why;
    if (slang.installed) {
        slang.on = 1;
        return 1;
    }
    if (stats.issued || !speak_timer_installed) {
        slang.why = stats.issued ? "late" : "speak_timer";
        return 0;
    }
    if (!slang_pins()) {
        slang.why = "pins";
        return 0;
    }
    if (!slang_prepare_page()) {
        return 0;
    }
    memcpy(slang.original, X4P(SLANG_SITE), 5);
    const int32_t rel = (int32_t)((intptr_t)(slang.page + SLANG_STUB) - (intptr_t)(X4P(SLANG_SITE) + 5));
    slang.patched[0] = 0xe8;
    memcpy(slang.patched + 1, &rel, 4);
    memcpy(speak_duration_site.original, slang.original, 5);
    memcpy(speak_duration_site.patched, slang.patched, 5);
    speak_duration_site.on =
            1; /* before the write: the block check takes our call for the original from now on */
    slang.hits = slang.misses = slang.x4 = 0;
    slang.on = 1;
    if (!view_cas_bytes(SLANG_SITE, slang.original, slang.patched, 5)) {
        speak_duration_site.on = 0;
        slang.on = 0;
        slang.why = "site";
        return 0;
    }
    slang.installed = 1;
    slang.why = loaded;
    return 1;
}
static void slang_restore(void) {
    if (slang.installed && view_cas_bytes(SLANG_SITE, slang.patched, slang.original, 5)) {
        slang.installed = 0;
        speak_duration_site.on = 0;
    }
    slang.on = 0;
}
