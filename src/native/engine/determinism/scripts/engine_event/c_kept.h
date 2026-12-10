/* Engine event, kept C part (both builds; RESHAPE CORE-REQUESTS "engine_event"): the pins, the stub on an own
 * near page (mov r9,rdi; jmp [rip] to eev_clear), the E8 at ClearOwner's removal call by view_cas_bytes, the
 * owned check and the restore. The tests drive these by their C names. */

/* ---- Install ---- */

static int eev_pins(void) {
    return image &&
           hash_ok(X4P(EEV_CLEAR_OWNER), 364,
                   "a4e5a29a47b9256cd0ca82b0426acef96db4341c8186ed913d9f70deb4553b4f") &&
           hash_ok(X4P(EEV_TRANSFER), 654,
                   "5094ca3adf5fe63c6a9f6cd6e98020e405c4ed5f461469ce935973fd7a9afaf1") &&
           hash_ok(X4P(EEV_REMOVE), 543,
                   "89f7a46ec199ad14ddf041c5b9ceefba36518a2e87fd3b1565c9f93efcde51b6") &&
           hash_ok(X4P(EEV_POST), 807, "5ca12a5d17041238645af6d6028c718bb3714cc53e9dd6963769d51827087c0d");
}
/* mov r9,rdi (ClearOwner's controller); jmp [rip]; abs64 eev_clear */
static void eev_write_stub(unsigned char *p) {
    static const unsigned char code[9] = {0x4c, 0x8b, 0xcf, 0xff, 0x25, 0, 0, 0, 0};
    const void *target = (const void *)eev_clear;
    memcpy(p, code, 9);
    memcpy(p + 9, &target, 8);
}
static unsigned char *eev_alloc_page(void) {
    const uintptr_t at = (uintptr_t)(X4P(EEV_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), 0x1000,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            const intptr_t d = (intptr_t)p - (intptr_t)(X4P(EEV_SITE) + 5);
            if (d > INT32_MIN + 0x1000 && d < INT32_MAX - 0x1000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int eev_install(void) {
    if (eev_installed) {
        return 1;
    }
    if (!eev_pins()) {
        eev_why = "pins";
        return 0;
    }
    if (!eev_page && !(eev_page = eev_alloc_page())) {
        eev_why = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(eev_page, 0x1000, PAGE_READWRITE, &old)) {
        eev_why = "page";
        return 0;
    }
    eev_write_stub(eev_page);
    if (!VirtualProtect(eev_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        eev_why = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), eev_page, 0x1000);
    const int32_t rel = (int32_t)((intptr_t)eev_page - (intptr_t)(X4P(EEV_SITE) + 5));
    memcpy(eev_original, X4P(EEV_SITE), 5);
    eev_patched[0] = 0xe8;
    memcpy(eev_patched + 1, &rel, 4);
    eev_kept = eev_removed = 0;
    eev_ships = eev_missing = eev_posted = eev_repair_tick = eev_passes = eev_all = eev_us = 0;
    if (eev_original[0] != 0xe8 || !view_cas_bytes(EEV_SITE, eev_original, eev_patched, 5)) {
        eev_why = "site";
        return 0;
    }
    eev_installed = 1;
    eev_why = "-";
    return 1;
}
static int eev_owned(void) {
    unsigned char want[EEV_STUB];
    if (!eev_installed) {
        return 1;
    }
    eev_write_stub(want);
    return !memcmp(X4P(EEV_SITE), eev_patched, 5) && !memcmp(eev_page, want, EEV_STUB);
}
static void eev_restore(void) {
    if (!eev_installed) {
        return;
    }
    if (view_cas_bytes(EEV_SITE, eev_patched, eev_original, 5)) {
        eev_installed = 0;
        eev_why = "off";
    } else {
        eev_why = "restore";
    }
}
