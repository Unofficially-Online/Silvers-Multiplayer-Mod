/* HoloMap slot 915 asks Camera::GetOffset for the frame used to build the bars.
 * Call it first even if the gate has stopped. The page remains valid for late calls.
 * The display-only adjustment runs only on the HUD radar's own bank. */
#define RRBARS_SITE 0xe198e4u          /* in U::HoloMap slot 915 0xe197f0: call Camera::GetOffset */
#define RRBARS_OFFSET 0x97a300u        /* Camera::GetOffset (pinned in rradar_pin_table) */
#define RRBARS_PAGE 0x1000u
static __attribute__((noinline)) void rrbars_entry(void *camera, float *out, double time, void *holomap) {
    const rrbars_offset_fn offset =
            rrbars.offset_test ? rrbars.offset_test : (rrbars_offset_fn)(void *)(X4P(RRBARS_OFFSET));
    offset(camera, out, time, holomap);
    const LONG mode = rrbars.mode;
    if (mode == RRBARS_OFF || !camera || !holomap || !out) {
        return;
    }

    rrbars_adjust(camera, out, holomap, mode);
}
static unsigned char *rrbars_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(RRBARS_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), RRBARS_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(RRBARS_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int rrbars_install(LONG mode) {
    int32_t rel = X4D(RRBARS_OFFSET, RRBARS_SITE + 5);
    rrbars.original[0] = 0xe8;
    memcpy(rrbars.original + 1, &rel, 4);
    if (memcmp(X4P(RRBARS_SITE), rrbars.original, 5) || !rradar_pins()) {
        pin_failed_rva = RRBARS_SITE;
        return rrbars_fail("pins");
    }
    DWORD old;
    if (!rrbars.page && !(rrbars.page = rrbars_alloc_page())) {
        return rrbars_fail("page");
    }
    if (!VirtualProtect(rrbars.page, RRBARS_PAGE, PAGE_READWRITE, &old)) {
        return rrbars_fail("page");
    }
    void *entry = (void *)rrbars_entry;
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};   /* jmp [rip]: no frame of its own */
    memset(rrbars.page, 0xcc, 0x40);
    memcpy(rrbars.page, jump, 6);
    memcpy(rrbars.page + 6, &entry, 8);
    if (!VirtualProtect(rrbars.page, RRBARS_PAGE, PAGE_EXECUTE_READ, &old)) {
        return rrbars_fail("page");
    }
    FlushInstructionCache(GetCurrentProcess(), rrbars.page, 0x40);
    rel = (int32_t)((intptr_t)rrbars.page - (intptr_t)(X4P(RRBARS_SITE) + 5));
    rrbars.patched[0] = 0xe8;
    memcpy(rrbars.patched + 1, &rel, 4);
    InterlockedExchange(&rrbars.mode, mode);
    if (!view_cas_bytes(RRBARS_SITE, rrbars.original, rrbars.patched, 5)) {
        InterlockedExchange(&rrbars.mode, RRBARS_OFF);
        return rrbars_fail("cas");
    }
    rrbars.installed = rrbars.intact = 1;
    rrbars.restored = 0;
    rrbars.stage = "live";
    return 1;
}

static int rrbars_site_changed(void) {
    return memcmp(X4P(RRBARS_SITE), rrbars.patched, 5) != 0;
}
static int rrbars_remove(void) {
    return !memcmp(X4P(RRBARS_SITE), rrbars.original, 5) ||
           view_cas_bytes(RRBARS_SITE, rrbars.patched, rrbars.original, 5);
}
