/* Own solver, part: the call site and arming. */

/* ---- The call site ---- */

static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */
static int32_t osolv_rel(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(OSOLV_SITE) + 5));
}
/* 0 X4's call, 1 ours, -1 anything else (read raw: read_local shows the view). */
static int osolv_site(void) {
    unsigned char now[5];
    int32_t d;
    memcpy(now, (const void *)(X4P(OSOLV_SITE)), 5);
    if (now[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, now + 1, 4);
    if (d == osolv_rel(X4P(OSOLV_TARGET))) {
        return 0;
    }
    return osolv_page && d == osolv_rel(osolv_page) ? 1 : -1;
}
static int osolv_swap(const void *expected, const void *value) {
    const int32_t e = osolv_rel(expected), v = osolv_rel(value);
    unsigned char eb[4], vb[4];
    memcpy(eb, &e, 4);
    memcpy(vb, &v, 4);
    return view_cas_bytes(OSOLV_SITE + 1, eb, vb, 4);
}
static int osolv_overlaps(const void *source, size_t bytes) {
    if (!*(volatile int *)&osolv_installed || !image || !source) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, s = (uintptr_t)(X4P(OSOLV_SITE) + 1);
    return s < a + bytes && s + 4 > a;
}
static void osolv_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!osolv_overlaps(source, bytes)) {
        return;
    }
    const int32_t d = osolv_rel(X4P(OSOLV_TARGET));
    unsigned char rel[4];
    memcpy(rel, &d, 4);
    const uintptr_t a = (uintptr_t)source, s = (uintptr_t)(X4P(OSOLV_SITE) + 1);
    for (unsigned k = 0; k < 4; k++) {
        if (s + k >= a && s + k < a + bytes) {
            ((unsigned char *)copy)[s + k - a] = rel[k];
        }
    }
}
static int osolv_pins(void) {
    return hash_ok(X4P(OSOLV_UPDATE), OSOLV_UPDATE_SIZE, OSOLV_UPDATE_SHA) &&
           hash_ok(X4P(OSOLV_TARGET), OSOLV_TARGET_SIZE, OSOLV_TARGET_SHA) &&
           hash_ok(X4P(OSOLV_REQUEST), OSOLV_REQUEST_SIZE, OSOLV_REQUEST_SHA);
}
static unsigned char *osolv_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(OSOLV_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 4096,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(OSOLV_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int osolv_memory(void) {
    if (!osolv_posts) {
        osolv_posts = VirtualAlloc(NULL, (OSOLV_RING + 2u) * sizeof(osolv_state), MEM_COMMIT | MEM_RESERVE,
                                   PAGE_READWRITE);
    }
    if (!osolv_deltas) {
        osolv_deltas = VirtualAlloc(NULL, OSOLV_RING * sizeof(osolv_delta), MEM_COMMIT | MEM_RESERVE,
                                    PAGE_READWRITE);
    }
    if (!osolv_posts || !osolv_deltas) {
        return 0;
    }
    osolv_pre = osolv_posts + OSOLV_RING;
    osolv_work = osolv_pre + 1;
    return 1;
}
static void osolv_restore(void) {
    osolv_armed = 0;
    if (opred_solver_path == osolv_path) {
        opred_solver_path = NULL;
    }
    if (!osolv_installed) {
        return;
    }
    const int s = osolv_site();
    if (s == 0 || (s == 1 && osolv_swap(osolv_page, X4P(OSOLV_TARGET)))) {
        osolv_installed = 0;
        if (!osolv_failed) {
            osolv_stage = "restored";
        }
    } else {
        osolv_stage = "restore_foreign"; /* the site is someone else's: the stub stays, it only passes on */
    }
}

/* ---- Arming ---- */

/* The UI thread, with the own-ship prediction armed. A refusal leaves everything as it was. */
static int osolv_arm(int draws, int checks) {
    if (osolv_installed) {
        return osolv_armed && stats.active && draws == osolv_draws &&
               checks == osolv_checks; /* again after a loading-UI reload */
    }
    if (!draws && !checks) {
        osolv_stage = "mode";
        return 0;
    }
    if (!stats.active || GetCurrentThreadId() != ui_thread || !opred_armed || !stats.slot ||
        stats.slot > PILOT_SLOTS) {
        osolv_stage = "state";
        return 0;
    }
    if (osolv_site() != 0) {
        osolv_stage = "site";
        return 0;
    }
    if (((uintptr_t)(X4P(OSOLV_SITE) + 1) & 15u) > 12u) {
        osolv_stage = "line";
        return 0;
    }
    if (!osolv_pins()) {
        osolv_stage = "pins";
        return 0;
    }
    if (!osolv_memory()) {
        osolv_stage = "memory";
        return 0;
    }
    if (!osolv_page) {
        osolv_page = osolv_alloc_page();
    }
    DWORD old, ignored;
    if (!osolv_page || !VirtualProtect(osolv_page, 4096, PAGE_READWRITE, &old)) {
        osolv_stage = "page";
        return 0;
    }
    {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *target = (void *)osolv_hook;
        memset(osolv_page, 0xcc, 64);
        memcpy(osolv_page, jump, 6);
        memcpy(osolv_page + 6, &target, 8);
    }
    if (!VirtualProtect(osolv_page, 4096, PAGE_EXECUTE_READ, &ignored)) {
        osolv_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), osolv_page, 64);
    memset(osolv_notes, 0, sizeof(osolv_notes));
    memset(osolv_held, 0, sizeof(osolv_held));
    memset(osolv_free, 0, sizeof(osolv_free));
    memset(osolv_deltas, 0, OSOLV_RING * sizeof(osolv_delta));
    osolv_installed = 1;
    if (!osolv_swap(X4P(OSOLV_TARGET), osolv_page)) {
        osolv_installed = 0;
        osolv_stage = "cas";
        return 0;
    }
    osolv_armed = 1;
    osolv_failed = 0;
    osolv_off = 0;
    osolv_draws = draws;
    osolv_checks = checks;
    opred_solver_path = draws ? osolv_path : NULL;
    osolv_stage = "armed";
    return 1;
}
