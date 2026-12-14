/* Turret boot, part kept in C in both builds: the near page with its trampoline to tboot_update, the pins of
 * the site and the two moves before it, the 5-byte call swap through view_cas_bytes, the stop's swap back and
 * the gate tick's check. The core has no near-page trampoline or call-site swap yet (RESHAPE/CORE-REQUESTS.md
 * "turret_boot"); the Rust module calls tboot_pins / tboot_install by their C names. */

static const unsigned char tboot_head[10] = {0x48, 0x8b, 0x8b, 0xb0, 0x06, 0x00, 0x00, 0x48, 0x8b, 0xd7};
/* jmp [rip]; abs64 tboot_update */
static void tboot_write_trampoline(unsigned char *p) {
    static const unsigned char code[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *t = (void *)tboot_update;
    memcpy(p, code, 6);
    memcpy(p + 6, &t, 8);
}
static void tboot_original(unsigned char out[5]) {
    const int32_t rel = (int32_t)((intptr_t)(X4P(TBOOT_UPDATE)) - (intptr_t)(X4P(TBOOT_SITE) + 5));
    out[0] = 0xe8;
    memcpy(out + 1, &rel, 4);
}
static int tboot_pins(void) {
    unsigned char want[5], now[5], head[10];
    tboot_original(want);
    if (!read_local(X4P(TBOOT_HEAD), head, 10) || memcmp(head, tboot_head, 10)) {
        pin_failed_rva = TBOOT_HEAD;
        return 0;
    }
    if (!read_local(X4P(TBOOT_SITE), now, 5) || memcmp(now, want, 5)) {
        pin_failed_rva = TBOOT_SITE;
        return 0;
    }
    return 1;
}
static unsigned char *tboot_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(TBOOT_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), TBOOT_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(TBOOT_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* The trampoline and the site (CAS of the call). 0 refused, nothing written. */
static int tboot_install(void) {
    if (tboot_installed) {
        return 1;
    }
    if (!tboot_page) {
        tboot_page = tboot_alloc_page();
    }
    if (!tboot_page) {
        tboot_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(tboot_page, TBOOT_PAGE, PAGE_READWRITE, &old)) {
        tboot_why = "page";
        return 0;
    }
    memset(tboot_page, 0xcc, 64);
    tboot_write_trampoline(tboot_page);
    if (!VirtualProtect(tboot_page, TBOOT_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        tboot_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), tboot_page, TBOOT_PAGE);
    unsigned char original[5];
    tboot_original(original);
    const int32_t rel = (int32_t)((intptr_t)tboot_page - (intptr_t)(X4P(TBOOT_SITE) + 5));
    tboot_patched[0] = 0xe8;
    memcpy(tboot_patched + 1, &rel, 4);
    tboot_installed = 1; /* before the site: a call that reaches it already decides */
    if (!view_cas_bytes(TBOOT_SITE, original, tboot_patched, 5)) {
        tboot_installed = 0;
        tboot_why = "site";
        return 0;
    }
    return 1;
}
static void tboot_uninstall(void) {
    if (!tboot_installed) {
        return;
    }
    tboot_installed = 0; /* every call runs X4's update from here on */
    unsigned char original[5];
    tboot_original(original);
    if (!view_cas_bytes(TBOOT_SITE, tboot_patched, original, 5)) {
        tboot_why = "restore";
    }
}
/* Every gate tick (core/gate.c, stop 257). */
static int tboot_check(void) {
    if (!tboot_installed) {
        return 1;
    }
    unsigned char now[5];
    if (read_local(X4P(TBOOT_SITE), now, 5) && !memcmp(now, tboot_patched, 5)) {
        return 1;
    }
    if (!strcmp(tboot_check_why, "-")) {
        tboot_check_why = "site_lost";
    }
    return 0;
}
