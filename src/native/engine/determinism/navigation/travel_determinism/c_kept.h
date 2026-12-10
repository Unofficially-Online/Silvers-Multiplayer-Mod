/* Travel determinism, kept C part (included by travel_determinism.h in the C build and by rust.h in the
 * Rust build): the two 8-byte code-word swaps to thunk slot TRAVEL_SLOT, the arming, the restore, the
 * pins' unpatched view and the ownership check. They read and write the Rust state by its C names.
 * RESHAPE CORE-REQUESTS: travel_determinism. */

/* ---- Install and restore ---- */

static int travel_swap(unsigned site, uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(site), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(site)), (LONG64)value,
                                                             (LONG64)expected);
    VirtualProtect(X4P(site), 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), X4P(site), 8);
    return actual == expected;
}
static int travel_patch_word(unsigned site, unsigned offset, uint64_t original, uint64_t *patched) {
    intptr_t distance = (intptr_t)(thunk + TRAVEL_SLOT) - (intptr_t)(X4P(site) + offset + 4);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        return 0;
    }
    int32_t relative = (int32_t)distance;
    *patched = original;
    memcpy((unsigned char *)patched + offset, &relative, 4);
    return 1;
}
static void travel_restore(void) {
    if (!travel_installed) {
        return;
    }
    InterlockedExchange(&travel_active, 0);
    const unsigned sites[2] = {TRAVEL_SITE_A, TRAVEL_SITE_B};
    for (unsigned i = 0; i < 2; i++) {
        if (travel_site_patched[i] && travel_swap(sites[i], travel_patched[i], travel_original[i])) {
            travel_site_patched[i] = 0;
        }
    }
    travel_restored = !travel_site_patched[0] && !travel_site_patched[1];
    if (travel_restored) {
        travel_installed = 0;
    }
}
static int travel_arm(void) {
    if (travel_installed) {
        return stats.active; /* Identical rerun after a loading-UI reload. */
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !thunk || !path_installed || !(path_options & 1) || !(path_det_mask & PATH_DET_BUDGET_BIT) ||
        !travel_pins() || !thunk_slot_ready(TRAVEL_SLOT)) {
        return 0;
    }
    memcpy(&travel_original[0], X4P(TRAVEL_SITE_A), 8);
    memcpy(&travel_original[1], X4P(TRAVEL_SITE_B), 8);
    if (!travel_patch_word(TRAVEL_SITE_A, 3, travel_original[0], &travel_patched[0]) ||
        !travel_patch_word(TRAVEL_SITE_B, 1, travel_original[1], &travel_patched[1])) {
        return 0;
    }
    travel_installed = 1;
    travel_site_patched[0] = travel_swap(TRAVEL_SITE_A, travel_original[0], travel_patched[0]);
    travel_site_patched[1] =
            travel_site_patched[0] && travel_swap(TRAVEL_SITE_B, travel_original[1], travel_patched[1]);
    if (!travel_site_patched[1]) {
        travel_restore();
        travel_installed = 0;
        return 0;
    }
    InterlockedExchange(&travel_active, 1);
    return 1;
}
/* Other modules' pins over RunPass see X4's two words (fp_patch_view); path_pass.h pins it whole after the
 * arm. */
static int travel_overlaps(const void *source, size_t bytes) {
    if (!travel_installed || !image || !source || !bytes) {
        return 0;
    }
    const unsigned char *p = source;
    return (p < X4P(TRAVEL_SITE_A) + 8 && p + bytes > X4P(TRAVEL_SITE_A)) ||
           (p < X4P(TRAVEL_SITE_B) + 8 && p + bytes > X4P(TRAVEL_SITE_B));
}
static void travel_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!travel_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *p = source;
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = i ? X4P(TRAVEL_SITE_B) : X4P(TRAVEL_SITE_A);
        if (p >= at + 8 || p + bytes <= at) {
            continue;
        }
        const size_t lo = at < p ? (size_t)(p - at) : 0,
                     hi = at + 8 > p + bytes ? (size_t)(p + bytes - at) : 8;
        unsigned char *c = (unsigned char *)copy + (at + lo - p);
        if (!memcmp(c, (const unsigned char *)&travel_patched[i] + lo, hi - lo)) {
            memcpy(c, (const unsigned char *)&travel_original[i] + lo, hi - lo);
        }
    }
}
static int travel_owned(void) {
    return !travel_installed || (*(volatile uint64_t *)(X4P(TRAVEL_SITE_A)) == travel_patched[0] &&
                                 *(volatile uint64_t *)(X4P(TRAVEL_SITE_B)) == travel_patched[1]);
}
