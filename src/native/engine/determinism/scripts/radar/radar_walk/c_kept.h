/* Radar walk, kept C part (both builds; RESHAPE CORE-REQUESTS "radar_walk"): the pins, the own page, the
 * call site's swap, the per-tick check and the restore. */

/* X4's walk as it was read: its code, and that its three addresses are the ones this module uses. */
static int rwalk_pinned(void) {
    unsigned char copy[RWALK_WALK_SIZE];
    char hex[65];
    const unsigned char *const at = X4P(RWALK_WALK);
    const unsigned char *const target[3] = {X4P(RWALK_BANK), X4P(RWALK_BANK_MOVER), X4P(RWALK_GROW)};
    memcpy(copy, at, sizeof(copy));
    for (unsigned i = 0; i < 3; i++) {
        int32_t d;
        memcpy(&d, copy + rwalk_masks[i], 4);
        if (at + rwalk_masks[i] + 4 + d != target[i]) {
            return 0;
        }
        memset(copy + rwalk_masks[i], 0, 4);
    }
    return digest_hex(copy, sizeof(copy), hex) && !strcmp(hex, RWALK_WALK_SHA);
}
/* A page within 2 GB of the site, for the call's rel32. */
static unsigned char *rwalk_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(RWALK_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), RWALK_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(RWALK_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int rwalk_arm(int mode) {
    if (mode < RWALK_ON || mode > RWALK_LEAN_CHECK || !stats.active || !image ||
        GetCurrentThreadId() != ui_thread) {
        if (!rwalk_installed) {
            rwalk_stage = "state";
        }
        return 0;
    }
    if (mode >= RWALK_LEAN) {
        rwalk_lean_pinned = rwalk_lean_pins();
    }
    if (rwalk_installed) {
        if (!rwalk_failures) {
            InterlockedExchange(&rwalk_mode, mode);
        }
        return 1;
    }
    int32_t rel = (int32_t)((intptr_t)(X4P(RWALK_WALK)) - (intptr_t)(X4P(RWALK_SITE) + 5));
    rwalk_original[0] = 0xe8;
    memcpy(rwalk_original + 1, &rel, 4);
    if (memcmp(X4P(RWALK_SITE), rwalk_original, 5) || !rwalk_pinned()) {
        pin_failed_rva = RWALK_SITE;
        rwalk_stage = "pins";
        return 0;
    }
    DWORD old;
    if (!rwalk_page && !(rwalk_page = rwalk_alloc_page())) {
        rwalk_stage = "page";
        return 0;
    }
    if (!VirtualProtect(rwalk_page, RWALK_PAGE, PAGE_READWRITE, &old)) {
        rwalk_stage = "page";
        return 0;
    }
    void *entry = (void *)rwalk_entry;
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0}; /* jmp [rip]: no frame of its own */
    memset(rwalk_page, 0xcc, 0x40);
    memcpy(rwalk_page, jump, 6);
    memcpy(rwalk_page + 6, &entry, 8);
    if (!VirtualProtect(rwalk_page, RWALK_PAGE, PAGE_EXECUTE_READ, &old)) {
        rwalk_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), rwalk_page, 0x40);
    rel = (int32_t)((intptr_t)rwalk_page - (intptr_t)(X4P(RWALK_SITE) + 5));
    rwalk_patched[0] = 0xe8;
    memcpy(rwalk_patched + 1, &rel, 4);
    rwalk_failures = 0;
    rwalk_restored = 0;
    InterlockedExchange(&rwalk_mode, mode);
    InterlockedExchange(&rwalk_any, 1);
    if (!view_cas_bytes(RWALK_SITE, rwalk_original, rwalk_patched, 5)) {
        InterlockedExchange(&rwalk_any, 0);
        rwalk_stage = "cas";
        return 0;
    }
    rwalk_installed = rwalk_intact = 1;
    rwalk_stage = "armed";
    return 1;
}
/* Every gate tick: a site that is no longer ours is counted once. */
static void rwalk_check(void) {
    rwarm_check();
    if (!rwalk_installed || !rwalk_intact || !memcmp(X4P(RWALK_SITE), rwalk_patched, 5)) {
        return;
    }
    rwalk_intact = 0;
    rwalk_stage = "site_changed";
    ++rwalk_failures;
}
/* The stop: X4's call back; the page stays (the radar thread may be in the walk). */
static void rwalk_restore(void) {
    rwarm_restore();
    if (!rwalk_installed) {
        return;
    }
    InterlockedExchange(&rwalk_mode, RWALK_OFF);
    if (memcmp(X4P(RWALK_SITE), rwalk_original, 5) &&
        !view_cas_bytes(RWALK_SITE, rwalk_patched, rwalk_original, 5)) {
        rwalk_stage = "restore_foreign";
        rwalk_intact = 0;
        return;
    }
    InterlockedExchange(&rwalk_any, 0);
    rwalk_installed = 0;
    rwalk_restored = 1;
    rwalk_stage = "restored";
}
