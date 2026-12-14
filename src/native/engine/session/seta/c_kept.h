/* SETA, kept part: our page of six stubs near X4's code, the call sites written through view_points'
 * compare-and-swap, and the fingerprint view of them. They stay C while the core has no page of several
 * stubs whose sites are written outside the patch library (CORE-REQUESTS.md "session/seta"); with the
 * module in Rust the generated rust.h includes this file and the Rust calls them by C name. */

static unsigned char *seta_page;
static unsigned char seta_was[SETA_SITES][5], seta_now[SETA_SITES][5];
static int seta_patched[SETA_SITES], seta_pins_checked;

static void *seta_site_fn(unsigned i) {
    switch (i) {
        case SETA_SITE_FRAME:
            return (void *)seta_frame;
        case SETA_SITE_ENTER:
            return (void *)seta_enter;
        case SETA_SITE_LEAVE:
            return (void *)seta_leave;
        case SETA_SITE_MD:
            return (void *)seta_md_available;
        default:
            return (void *)seta_cancel;
    }
}

/* ---- The sites ---- */

static int seta_site_ok(unsigned i) {
    const unsigned char *at = X4P(seta_sites[i].call);
    int32_t rel = 0;
    if (at[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, at + 1, 4);
    return X4REL(seta_sites[i].call + 5u, rel) == seta_sites[i].target;
}
static int seta_pins(void) {
    if (!seta_pins_checked) {
        int ok = hash_ok(X4P(SETA_COND), SETA_COND_SIZE, SETA_COND_SHA) &&
                 hash_ok(X4P(SETA_CANCEL), SETA_CANCEL_SIZE, SETA_CANCEL_SHA) &&
                 hash_ok(X4P(SETA_ADVANCE), SETA_ADVANCE_SIZE, SETA_ADVANCE_SHA) &&
                 hash_ok(X4P(SETA_CHARGED), SETA_CHARGED_SIZE, SETA_CHARGED_SHA);
        for (unsigned i = 0; ok && i < SETA_SITES; i++) {
            ok = seta_site_ok(i);
        }
        seta_pins_checked = ok ? 1 : -1;
    }
    return seta_pins_checked == 1;
}
static unsigned char *seta_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(SETA_COND)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            int reachable = 1;
            for (unsigned i = 0; i < SETA_SITES; i++) {
                const intptr_t d = (intptr_t)p - (intptr_t)(X4P(seta_sites[i].call) + 5);
                if (d <= INT32_MIN / 2 || d >= INT32_MAX / 2) {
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
static void seta_abs_jump(unsigned char *p, const void *target) {
    p[0] = 0x48;
    p[1] = 0xb8;
    memcpy(p + 2, &target, 8);
    p[10] = 0xff;
    p[11] = 0xe0;
}
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */
static void seta_unpatch(void) {
    for (unsigned i = 0; i < SETA_SITES; i++) {
        if (seta_patched[i] && view_cas_bytes(seta_sites[i].call, seta_now[i], seta_was[i], 5)) {
            seta_patched[i] = 0;
        }
    }
}
static int seta_install(void) {
    if (!seta_page && !(seta_page = seta_alloc_page())) {
        return seta_fail("page");
    }
    DWORD old, ignored;
    if (!VirtualProtect(seta_page, 0x1000, PAGE_READWRITE, &old)) {
        return seta_fail("page");
    }
    memset(seta_page, 0xcc, 0x1000);
    for (unsigned i = 0; i < SETA_SITES; i++) {
        seta_abs_jump(seta_page + i * SETA_STUB, seta_site_fn(i));
    }
    if (!VirtualProtect(seta_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return seta_fail("page");
    }
    FlushInstructionCache(GetCurrentProcess(), seta_page, 0x1000);
    for (unsigned i = 0; i < SETA_SITES; i++) {
        const unsigned char *at = X4P(seta_sites[i].call);
        const int32_t rel = (int32_t)((intptr_t)(seta_page + i * SETA_STUB) - (intptr_t)(at + 5));
        memcpy(seta_was[i], at, 5);
        seta_now[i][0] = 0xe8;
        memcpy(seta_now[i] + 1, &rel, 4);
        if (!view_cas_bytes(seta_sites[i].call, seta_was[i], seta_now[i], 5)) {
            seta_unpatch();
            return seta_fail("site");
        }
        seta_patched[i] = 1;
    }
    return 1;
}
/* While a site is ours, another module's pin over it reads X4's own bytes (fp_patch_view in core/gate.c). */
static int seta_overlaps(const void *source, size_t bytes) {
    const unsigned char *s = source;
    if (!image || s + bytes <= image || s >= X4P(0x6fa9000u)) {
        return 0;
    }
    for (unsigned i = 0; i < SETA_SITES; i++) {
        if (!seta_patched[i]) {
            continue;
        }
        const unsigned char *p = X4P(seta_sites[i].call);
        if (p < s + bytes && p + 5 > s) {
            return 1;
        }
    }
    return 0;
}
static void seta_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!seta_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *s = source;
    for (unsigned i = 0; i < SETA_SITES; i++) {
        if (!seta_patched[i]) {
            continue;
        }
        for (unsigned j = 0; j < 5; j++) {
            const unsigned char *p = X4P(seta_sites[i].call) + j;
            if (p >= s && p < s + bytes) {
                ((unsigned char *)copy)[p - s] = seta_was[i][j];
            }
        }
    }
}
